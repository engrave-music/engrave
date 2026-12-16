module;
#include <loia/macros/assert.h>

module engrave.score.dom;

import loia;
import engrave.score.types;

namespace engrave::score {

TransactionJournal::~TransactionJournal() noexcept {
    LOIA_DEBUG_ASSERT(phase == Phase::IDLE);
    reclaim(false);
}

void TransactionJournal::begin() {
    LOIA_DEBUG_ASSERT(phase == Phase::IDLE);
    ++active_count;
    stats = {};
    phase = Phase::RECORDING;
}

void *TransactionJournal::allocate(loia::usize bytes, loia::usize alignment) {
    LOIA_DEBUG_ASSERT(phase == Phase::RECORDING || phase == Phase::PREPARING);
    alignment = loia::max(alignment, alignof(Block));
    auto offset = blocks_ ? (blocks_->used + alignment - 1) & ~(alignment - 1) : 0;
    if (!blocks_ || alignment > blocks_->alignment || offset + bytes > blocks_->size) {
        offset = (sizeof(Block) + alignment - 1) & ~(alignment - 1);
        const auto size = loia::max<loia::usize>(4096, offset + bytes);
        auto *mem = static_cast<Block *>(loia::alloc_bytes(size, alignment));
        if (!mem) loia::oom_abort();
        blocks_ = loia::construct_at(mem, Block{blocks_, size, 0, alignment});
    }
    blocks_->used = offset + bytes;
    stats.bytes += bytes;
    return reinterpret_cast<loia::u8 *>(blocks_) + offset;
}

void TransactionJournal::abort() noexcept {
    LOIA_DEBUG_ASSERT(covered());
    if (abort_probe) abort_probe(true);
    phase = Phase::ABORTING;
    for (auto *n = ranges_; n; n = n->older) {
        n->ops->restore(*n);
        ++stats.visits;
    }
    for (auto *n = images_; n; n = n->older)
        if (n->ops->retire) n->ops->retire(*n);
    for (auto *n = images_; n; n = n->older) {
        n->ops->restore(*n);
        ++stats.visits;
    }
    for (auto *n = images_; n; n = n->older)
        if (n->ops->finish) n->ops->finish(*n);
    reclaim();
    if (abort_probe) abort_probe(false);
}

void TransactionJournal::publish() noexcept {
    LOIA_DEBUG_ASSERT(covered());
    phase = Phase::PUBLISHING;
    reclaim();
}

void TransactionJournal::reclaim(bool retain) noexcept {
    if (phase != Phase::IDLE) --active_count;
    phase = Phase::RECLAIMING;
    for (auto *n = ranges_; n; n = n->older)
        if (n->ops->dispose) n->ops->dispose(*n);
    for (auto *n = images_; n; n = n->older)
        if (n->ops->dispose) n->ops->dispose(*n);
    ranges_ = images_ = nullptr;
    added_layout.clear();
    changed_output.clear();
    new_shells.clear();
#ifndef NDEBUG
    stamps.clear();
    writes_by_table = {};
    splice_writes = 0;
#endif
    // Keep a small working set warm without pinning a large edit's high water mark.
    if (retain && first_.capacity() <= 256)
        first_.clear();
    else
        first_ = {};
    Block *spare = nullptr;
    while (blocks_) {
        auto *block = blocks_;
        blocks_ = block->older;
        if (retain && !spare && block->size == 4096) {
            spare = block;
            spare->older = nullptr;
            spare->used = sizeof(Block);
        } else {
            loia::free_bytes(block, block->size, block->alignment);
        }
    }
    blocks_ = spare;
    phase = Phase::IDLE;
}

template <typename Entry>
struct DomPoolSnapshotSlot {
    typename TypedDomPool<typename Entry::Type, Entry::chunk_size>::PoolSnapshot snap;
};

template <typename Registry>
struct DomPoolSnapshotSet;

template <typename... Entries>
struct DomPoolSnapshotSet<DomPoolRegistry<Entries...>> : DomPoolSnapshotSlot<Entries>... {};

struct DomPoolSnapshot::Data : DomPoolSnapshotSet<PooledDomTypes> {};

DomPoolSnapshot::DomPoolSnapshot() noexcept = default;

DomPoolSnapshot::DomPoolSnapshot(loia::Box<Data> data) noexcept : data_(loia::move(data)) {}

DomPoolSnapshot::DomPoolSnapshot(DomPoolSnapshot &&) noexcept = default;
DomPoolSnapshot &DomPoolSnapshot::operator=(DomPoolSnapshot &&) noexcept = default;
DomPoolSnapshot::~DomPoolSnapshot() noexcept = default;

#ifndef NDEBUG
// A read-only walk independent of the checkpoint and transaction image machinery.
void DomPoolStore::inspect_slots(loia::Vec<loia::u64> &out) const {
    pools_->for_each_slot([&]<typename Entry>(const DomPoolSlot<Entry> &slot) {
        const auto &p = slot.pool;
        out.push_back(static_cast<loia::u64>(p.type_tag_));
        out.push_back(p.live_count_);
        out.push_back(p.next_fresh_);
        out.push_back(p.free_head_);
        out.push_back(p.chunks_.size());
        for (const auto *chunk : p.chunks_) {
            out.push_back(chunk->live_mask);
            out.push_back(chunk->destroying_mask);
            for (loia::usize i = 0; i < Entry::chunk_size; ++i) {
                out.push_back(chunk->gen[i]);
                out.push_back(chunk->next_free[i]);
                if (!(chunk->live_mask & p.bit(i))) continue;
                const EngravingObject &obj = *p.payload(*chunk, i);
                out.push_back(obj.dom_id().slot);
                out.push_back(obj.dom_id().gen_type);
                out.push_back(obj.parent_id().id.slot);
                out.push_back(obj.parent_id().id.gen_type);
                out.push_back(obj.link_group_id());
                out.push_back(reinterpret_cast<loia::usize>(obj.score()));
                const auto ids = [&](const auto &handles) {
                    out.push_back(handles.size());
                    for (auto h : handles) {
                        out.push_back(h.id.slot);
                        out.push_back(h.id.gen_type);
                    }
                };
                if (obj.is_chord()) {
                    auto *chord = to_chord(&obj);
                    ids(chord->starting_spanner_ids());
                    ids(chord->ending_spanner_ids());
                }
                if (obj.is_note()) {
                    auto *note = to_note(&obj);
                    ids(note->spanner_for_ids());
                    ids(note->spanner_back_ids());
                    out.push_back(note->pitch());
                    out.push_back(note->tpc1());
                    out.push_back(note->tpc2());
                }
            }
        }
    });
}

#endif
DomPoolSnapshot DomPoolStore::capture_snapshot() const {
    LOIA_DEBUG_ASSERT(!is_layout_pool());
    auto data = loia::make_box<DomPoolSnapshot::Data>();
    pools_->for_each_slot([&data]<typename Entry>(const DomPoolSlot<Entry> &slot) {
        static_cast<DomPoolSnapshotSlot<Entry> &>(*data).snap = slot.pool.capture_snapshot();
    });
    return DomPoolSnapshot(loia::move(data));
}

void DomPoolStore::restore_snapshot(DomPoolSnapshot &&snap) {
    LOIA_DEBUG_ASSERT(!is_layout_pool());
    LOIA_DEBUG_ASSERT(snap.data_.has_value());
    DomPoolSnapshot::Data &data = **snap.data_;
    pools_->for_each_slot([&data]<typename Entry>(DomPoolSlot<Entry> &slot) {
        slot.pool.restore_snapshot(loia::move(static_cast<DomPoolSnapshotSlot<Entry> &>(data).snap), true);
    });
    pools_->for_each_slot([&data]<typename Entry>(DomPoolSlot<Entry> &slot) {
        slot.pool.finalize_snapshot(static_cast<DomPoolSnapshotSlot<Entry> &>(data).snap);
    });
    snap.data_.reset();
}

} // namespace engrave::score
