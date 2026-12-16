module;
#include <loia/macros/assert.h>

module engrave.score.dom;

import loia;
import engrave.score.types;

namespace engrave::score {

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
