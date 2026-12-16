module;
#include <loia/macros/assert.h>

module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.render;

/* SPDX-License-Identifier: GPL-3.0-only */

namespace engrave::score {
namespace {
thread_local const rendering::score::LayoutDataStore *allocation_store = nullptr;
thread_local rendering::score::LayoutDataStore *allocation_mut_store = nullptr;
thread_local rendering::score::LayoutDataStore *active_pass = nullptr;
} // namespace

ScopedLayoutAllocation::ScopedLayoutAllocation(const Score *score) noexcept
    : previous_(allocation_store), previous_mut_(allocation_mut_store) {
    if (score) {
        allocation_store = score->layout_data_store();
        if (active_pass && active_pass->score() == score) allocation_mut_store = active_pass;
    }
}

ScopedLayoutAllocation::ScopedLayoutAllocation(Score *score) noexcept : previous_(allocation_store), previous_mut_(allocation_mut_store) {
    if (score) {
        allocation_mut_store = score->layout_data_store();
        allocation_store = allocation_mut_store;
    }
}

ScopedLayoutAllocation::ScopedLayoutAllocation(Store &store) noexcept
    : previous_(loia::exchange(allocation_store, &store)), previous_mut_(loia::exchange(allocation_mut_store, &store)) {}

ScopedLayoutAllocation::~ScopedLayoutAllocation() noexcept {
    allocation_store = previous_;
    allocation_mut_store = previous_mut_;
}

bool Score::is_layout_allocation_active() const noexcept { return allocation_store && allocation_store == layout_data_store(); }

bool Score::is_layout_locked() const noexcept {
    if (layout_data_store_ && layout_data_store_->is_layout_locked()) return true;
    // Command invalidation fans out to siblings through the master.
    return active_pass && active_pass->score()->master_score() == master_score();
}
} // namespace engrave::score

namespace engrave::score::rendering::score {
LayoutDataStore::LayoutPass::LayoutPass(LayoutDataStore &store) : store_(store), previous_(active_pass) {
    if (store_.layout_in_progress_) loia::panic("recursive layout");
    active_pass = &store_;
    store_.layout_in_progress_ = true;
}

LayoutDataStore::LayoutPass::~LayoutPass() {
    store_.layout_in_progress_ = false;
    active_pass = previous_;
}

DummyParent *LayoutDataStore::layout_dummy() noexcept { return score_ ? score_->dummy() : nullptr; }

DummyParent *LayoutDataStore::active_layout_dummy(const Score *score) noexcept {
    if (!score) return nullptr;
    if (allocation_mut_store && allocation_mut_store->score() == score) return allocation_mut_store->layout_dummy();
    if (active_pass && active_pass->score() == score) return active_pass->layout_dummy();
    LOIA_DEBUG_ASSERT(false && "active layout store required for const layout parent");
    return nullptr;
}

Text *LayoutDataStore::create_header_text(TextStyleType type) {
    ScopedLayoutAllocation allocation(*this);
    return Factory::create_text(score_->dummy(), type);
}

Page *LayoutDataStore::create_page() { return Factory::create_page(score_); }

System *LayoutDataStore::create_system() { return Factory::create_system(score_); }

Measure *LayoutDataStore::create_mm_rest() {
    ScopedLayoutAllocation allocation(*this);
    return Factory::create_measure(score_);
}

LyricsLine *LayoutDataStore::copy_lyrics_line(const LyricsLine &source) {
    ScopedLayoutAllocation allocation(*this);
    return Factory::copy_lyrics_line(score_, source);
}

namespace {
struct BoolGuard {
    bool &flag;
    bool previous;

    BoolGuard(bool &target, bool next) : flag(target), previous(target) { flag = next; }

    ~BoolGuard() { flag = previous; }
};

const Measure *enclosing_measure_by_ownership(const EngravingItem &item) noexcept {
    for (const EngravingObject *cur = &item; cur; cur = cur->ownership_parent()) {
        if (cur->is_measure()) return to_measure(cur);
    }
    return nullptr;
}

template <typename Fn>
void for_each_score_chord(Score *score, Fn &&visit) {
    if (!score || !Score::is_alive(score)) return;
    for (auto *measure : score->measures_view()) {
        for (auto *seg : measure->segments_view(SegmentType::CHORD_REST)) {
            for (EngravingItem *el : seg->elist()) {
                if (!el || !el->is_chord()) continue;
                auto *chord = to_chord(el);
                visit(*chord);
                for (Chord *grace : chord->grace_notes()) {
                    if (grace) visit(*grace);
                }
            }
        }
    }
}
} // namespace

namespace {
template <typename Binding>
using LayoutPool = engrave::base::SlabPool<typename Binding::Data, const EngravingItem, Binding::chunk_size>;

template <typename Dispatch>
struct LayoutDataPools;

template <typename... Bindings>
struct LayoutDataPools<LayoutDataDispatch<Bindings...>> : LayoutPool<Bindings>... {
    template <typename Data>
    auto &pool() {
        constexpr auto chunk_size = (loia::usize{0} + ... + (loia::is_same_v<Data, typename Bindings::Data> ? Bindings::chunk_size : 0));
        return static_cast<engrave::base::SlabPool<Data, const EngravingItem, chunk_size> &>(*this);
    }

    void for_each_live(loia::FnRef<void(const EngravingItem &, ItemLayoutData &)> visit) {
        (LayoutPool<Bindings>::for_each_live(visit), ...);
    }

    void for_each_live_data(loia::FnRef<void(ItemLayoutData &)> visit) { (LayoutPool<Bindings>::for_each_live_data(visit), ...); }

    template <typename Fn>
    void drain_owners(Fn &&visit) {
        (LayoutPool<Bindings>::drain_owners(visit), ...);
    }

    void release_all_chunks() noexcept { (LayoutPool<Bindings>::release_all_chunks(), ...); }

    template <typename Fn>
    void for_each_beam_data(Fn &&visit) {
        for_each_derived_data<BeamBase::LayoutData>(visit);
    }

    template <typename Fn>
    void for_each_chord_rest_data(Fn &&visit) {
        for_each_derived_data<ChordRest::LayoutData>(visit);
    }

    template <typename Fn>
    void for_each_measure_base_data(Fn &&visit) {
        for_each_derived_data<MeasureBase::LayoutData>(visit);
    }

    template <typename Fn>
    void for_each_spanner_data(Fn &&visit) {
        (
            [&] {
                if constexpr (loia::is_base_of_v<Spanner::LayoutData, typename Bindings::Data>) {
                    LayoutPool<Bindings>::for_each_live(visit);
                }
            }(),
            ...);
    }

private:
    template <typename Base, typename Fn>
    void for_each_derived_data(Fn &visit) {
        (
            [&] {
                if constexpr (loia::is_base_of_v<Base, typename Bindings::Data>) {
                    LayoutPool<Bindings>::for_each_live_data(visit);
                }
            }(),
            ...);
    }
};

template <typename Pool, typename Data>
struct SlotDestroyGuard {
    Pool &pool;
    loia::u32 slot;
    Data *data;

    ~SlotDestroyGuard() noexcept { pool.finish_destroy(slot, data); }
};
} // namespace

struct LayoutDataStore::Records : LayoutDataPools<LayoutDataTypes> {};

LayoutDataStore::LayoutDataStore(Score &score)
    : layout_dom_pool_(loia::make_box<DomPoolStore>(DomPoolKind::LayoutPool)), records_(loia::make_box<Records>()), score_(&score) {}

LayoutDataStore::~LayoutDataStore() { detach_score(); }

void LayoutDataStore::register_layout_copy(const EngravingItem &source, EngravingItem &display) {
    if (&source == &display) return;
    LOIA_DEBUG_ASSERT(display.is_layout_owned());
    const auto collect_direct_children = [](auto &owner) {
        using Pointer = decltype(&owner);
        loia::Vec<Pointer> result;
        const auto add = [&](Pointer child) {
            if (child && !engrave::base::contains(result, child)) result.push_back(child);
        };
        for_each_owned_item_child(owner, add);
        return result;
    };
    const auto source_children = collect_direct_children(source);
    const auto display_children = collect_direct_children(display);
    display.set_layout_copy(true);
    if (auto it = layout_copy_sources_.find(&source); it != layout_copy_sources_.end()) {
        auto origins = loia::move(it->second);
        layout_copy_sources_.erase(it);
        auto &dest_origins = layout_copy_sources_[&display];
        for (const auto *origin : origins) {
            layout_copies_[origin] = &display;
            dest_origins.push_back(origin);
        }
    }
    if (auto prev = layout_copies_.find(&source); prev != layout_copies_.end()) {
        if (auto rev = layout_copy_sources_.find(prev->second); rev != layout_copy_sources_.end()) {
            engrave::base::remove(rev->second, &source);
            if (rev->second.empty()) layout_copy_sources_.erase(rev);
        }
    }
    layout_copies_[&source] = &display;
    layout_copy_sources_[&display].push_back(&source);
    // Composite annotations (e.g. a fret diagram's harmony) keep their own IDs.
    // Reconnected ties can move relative to other types; order within a type is stable.
    loia::HashMap<ElementType, loia::usize> ordinals;
    for (const auto *child : source_children) {
        loia::usize ordinal = ordinals[child->type()]++;
        const auto match = loia::find_if(display_children.begin(), display_children.end(), [&](const auto *copy) {
            if (copy->type() != child->type()) return false;
            return ordinal-- == 0;
        });
        if (match != display_children.end()) register_layout_copy(*child, **match);
    }
}

EngravingItem *LayoutDataStore::layout_copy(const EngravingItem &source) {
    const auto found = layout_copies_.find(&source);
    return found != layout_copies_.end() ? found->second : nullptr;
}

const EngravingItem *LayoutDataStore::layout_copy(const EngravingItem &source) const {
    const auto found = layout_copies_.find(&source);
    return found != layout_copies_.end() ? found->second : nullptr;
}

void LayoutDataStore::clear_layout_copies(const Measure &display) {
    loia::Vec<const EngravingItem *> doomed;
    for (const auto &[copy, _] : layout_copy_sources_) {
        if (copy->find_measure() == &display) doomed.push_back(copy);
    }
    for (const auto *copy : doomed) retire_layout_copy(*copy);
}

void LayoutDataStore::retire_layout_copy(const EngravingItem &item) {
    if (auto it = layout_copies_.find(&item); it != layout_copies_.end()) {
        if (auto rev = layout_copy_sources_.find(it->second); rev != layout_copy_sources_.end()) {
            engrave::base::remove(rev->second, &item);
            if (rev->second.empty()) layout_copy_sources_.erase(rev);
        }
        layout_copies_.erase(it);
    }
    if (auto rev = layout_copy_sources_.find(&item); rev != layout_copy_sources_.end()) {
        for (const auto *origin : rev->second) {
            if (auto it = layout_copies_.find(origin); it != layout_copies_.end() && it->second == &item) {
                layout_copies_.erase(it);
            }
        }
        layout_copy_sources_.erase(rev);
    }
}

Parenthesis *LayoutDataStore::layout_left_paren(const EngravingItem &item) const noexcept {
    if (layout_parens_.empty()) return nullptr;
    const auto found = layout_parens_.find(&item);
    return found != layout_parens_.end() ? found->second.left : nullptr;
}

Parenthesis *LayoutDataStore::layout_right_paren(const EngravingItem &item) const noexcept {
    if (layout_parens_.empty()) return nullptr;
    const auto found = layout_parens_.find(&item);
    return found != layout_parens_.end() ? found->second.right : nullptr;
}

Parenthesis *LayoutDataStore::ensure_layout_paren(const EngravingItem &item, DirectionH dir) {
    LOIA_DEBUG_ASSERT(dir == DirectionH::LEFT || dir == DirectionH::RIGHT);
    auto &slot = layout_parens_[&item];
    Parenthesis *&target = (dir == DirectionH::LEFT) ? slot.left : slot.right;
    if (!target) {
        ScopedLayoutAllocation allocation(*this);
        EngravingItem *parent = item.dom_id().is_layout_pool() ? layout_dom_pool_->get_unchecked(ItemId{item.dom_id()}) :
                                                                 score_->resolve(ItemId{item.dom_id()});
        Parenthesis *paren = parent ? Factory::create_parenthesis(parent) : Factory::create_parenthesis(score_->dummy());
        paren->set_track(item.track());
        paren->set_direction(dir);
        paren->set_generated(true);
        paren->set_visible(item.visible());
        target = paren;
    } else {
        target->set_track(item.track());
        target->set_visible(item.visible());
    }
    return target;
}

void LayoutDataStore::remove_layout_paren(const EngravingItem &item, DirectionH dir) {
    if (layout_parens_.empty()) return;
    auto it = layout_parens_.find(&item);
    if (it == layout_parens_.end()) return;
    Parenthesis *to_delete_left = nullptr;
    Parenthesis *to_delete_right = nullptr;
    if (dir == DirectionH::AUTO || dir == DirectionH::LEFT) {
        to_delete_left = loia::exchange(it->second.left, nullptr);
    }
    if (dir == DirectionH::AUTO || dir == DirectionH::RIGHT) {
        to_delete_right = loia::exchange(it->second.right, nullptr);
    }
    if (!it->second.left && !it->second.right) {
        layout_parens_.erase(it);
    }
    delete to_delete_left;
    delete to_delete_right;
}

void LayoutDataStore::retire_layout_parens(const EngravingItem &item) { remove_layout_paren(item, DirectionH::AUTO); }

void LayoutDataStore::note_shape_written() noexcept {
    all_shapes_cleared_ = false;
    if (!retired_measures_.empty()) retired_measures_.clear();
}

loia::usize LayoutDataStore::size() const { return total_size_; }

namespace {
// The singleton representation avoids allocating either bitmap for a rare type.
// Once promoted, select a packed child by the rank of its bit in the directory.
template <loia::usize Words, typename Child>
struct SparseLevel {
    struct Bitmap {
        loia::Array<loia::u64, Words> present{};
        loia::Array<loia::u16, Words> before_word{};
        loia::Vec<Child> child;

        inline loia::usize rank(loia::u32 key) const noexcept {
            const auto w = key >> 6;
            const auto bit = loia::u64{1} << (key & 63);
            return before_word[w] + loia::popcount(present[w] & (bit - 1));
        }

        Child &insert(loia::u32 key, Child value) {
            const auto index = rank(key);
            child.insert(child.begin() + index, loia::move(value));
            present[key >> 6] |= loia::u64{1} << (key & 63);
            for (loia::usize w = (key >> 6) + 1; w < Words; ++w) ++before_word[w];
            return child[index];
        }
    };

    loia::Optional<loia::Box<Bitmap>> bitmap;
    loia::u32 single_key = 0;
    loia::Optional<Child> single_child;

    inline auto get(this auto &self, loia::u32 key) noexcept -> decltype(&*self.single_child) {
        if (!self.bitmap) return self.single_child && key == self.single_key ? &*self.single_child : nullptr;
        auto &bits = **self.bitmap;
        if (!(bits.present[key >> 6] & (loia::u64{1} << (key & 63)))) return nullptr;
        return &bits.child[bits.rank(key)];
    }

    Child &insert(loia::u32 key, Child value) {
        LOIA_DEBUG_ASSERT(!get(key));
        if (!bitmap) {
            if (!single_child) {
                single_key = key;
                return single_child.emplace(loia::move(value));
            }
            bitmap = loia::make_box<Bitmap>();
            (*bitmap)->insert(single_key, loia::move(*single_child));
            single_child.reset();
        }
        return (*bitmap)->insert(key, loia::move(value));
    }

    // Returns true when the level became empty.
    bool erase(loia::u32 key) noexcept {
        LOIA_DEBUG_ASSERT(get(key));
        if (!bitmap) {
            single_child.reset();
            return true;
        }
        auto &bits = **bitmap;
        bits.child.erase(bits.child.begin() + bits.rank(key));
        bits.present[key >> 6] &= ~(loia::u64{1} << (key & 63));
        for (loia::usize w = (key >> 6) + 1; w < Words; ++w) --bits.before_word[w];
        if (bits.child.size() == 1) {
            loia::usize w = 0;
            while (!bits.present[w]) ++w;
            single_key = static_cast<loia::u32>(64 * w + loia::countr_zero(bits.present[w]));
            single_child.emplace(loia::move(bits.child.front()));
            bitmap.reset();
        } else if (bits.child.size() * 4 < bits.child.capacity())
            bits.child.shrink_to_fit();
        return false;
    }
};

bool valid_address(DomId id) noexcept {
    return id && id.generation() && id.type() != ElementType::INVALID && static_cast<loia::usize>(id.type()) < tot_element_types;
}
} // namespace

struct LayoutDirectory::Directory {
    struct Page {
        loia::u64 occupied = 0;
        loia::Array<Entry, 64> cell{};
    };

    static_assert(sizeof(Page) == 1032);
    using Low = SparseLevel<64, loia::Box<Page>>;
    using High = SparseLevel<128, Low>;
    SparseLevel<(2 * tot_element_types + 63) / 64, High> roots;
    loia::usize page_count_ = 0;

    static inline loia::u32 root(DomId id) noexcept {
        return id.is_layout_pool() * tot_element_types + static_cast<loia::usize>(id.type());
    }

    static inline loia::u32 hi(DomId id) noexcept { return id.index() >> 18; }

    static inline loia::u32 lo(DomId id) noexcept { return (id.index() >> 6) & 4095; }

    inline const Page *page(DomId id) const noexcept {
        const auto *upper = roots.get(root(id));
        const auto *lower = upper ? upper->get(hi(id)) : nullptr;
        const auto *entry = lower ? lower->get(lo(id)) : nullptr;
        return entry ? entry->get() : nullptr;
    }

    Page &ensure_page(DomId id) {
        auto *upper = roots.get(root(id));
        if (!upper) upper = &roots.insert(root(id), {});
        auto *lower = upper->get(hi(id));
        if (!lower) lower = &upper->insert(hi(id), {});
        if (auto *entry = lower->get(lo(id))) return **entry;
        ++page_count_;
        return *lower->insert(lo(id), loia::make_box<Page>());
    }

    void retire(DomId id) noexcept {
        auto &upper = *roots.get(root(id));
        auto &lower = *upper.get(hi(id));
        auto &page = **lower.get(lo(id));
        const auto lane = id.index() & 63;
        page.cell[lane] = {};
        page.occupied &= ~(loia::u64{1} << lane);
        if (page.occupied) return;
        --page_count_;
        if (lower.erase(lo(id)) && upper.erase(hi(id))) roots.erase(root(id));
    }
};

LayoutDirectory::LayoutDirectory() = default;
LayoutDirectory::~LayoutDirectory() = default;

loia::usize LayoutDirectory::page_count() const noexcept { return directory_ ? (*directory_)->page_count_ : 0; }

const LayoutDirectory::Entry *LayoutDirectory::find(DomId id, const EngravingItem &item) const noexcept {
    if (!directory_ || !valid_address(id)) return nullptr;
    const auto *page = (*directory_)->page(id);
    const auto lane = id.index() & 63;
    if (!page || !(page->occupied & (loia::u64{1} << lane))) return nullptr;
    const auto &entry = page->cell[lane];
    return entry.generation == id.generation() && entry.data && entry.data->item_ == &item ? &entry : nullptr;
}

bool LayoutDirectory::publish(DomId id, const EngravingItem &item, ItemLayoutData &data, loia::u32 slot) {
    if (!valid_address(id) || data.item_ != &item) return false;
    if (!directory_) directory_ = loia::make_box<Directory>();
    auto &page = (*directory_)->ensure_page(id);
    const auto lane = id.index() & 63;
    const auto bit = loia::u64{1} << lane;
    if (page.occupied & bit) return false;
    page.cell[lane] = {&data, slot, id.generation()};
    page.occupied |= bit;
    return true;
}

bool LayoutDirectory::retire(DomId id, const EngravingItem &item) noexcept {
    if (!find(id, item)) return false;
    (*directory_)->retire(id);
    if (!page_count()) directory_.reset();
    return true;
}

const LayoutDirectory::Entry *LayoutDataStore::lookup(const EngravingItem &item) const noexcept {
    const DomId id = item.dom_id();
    if (id) return directory_.find(id, item);
    auto it = unpooled_.find(&item);
    return it == unpooled_.end() ? nullptr : &it->second;
}

const ItemLayoutData *LayoutDataStore::find(const EngravingItem &item) const {
    const auto *entry = lookup(item);
    return entry ? entry->data : nullptr;
}

ItemLayoutData *LayoutDataStore::mut_data(const EngravingItem &item) {
    LOIA_DEBUG_ASSERT(!EngravingObject::is_tx_snapshot_active());
    if (auto *entry = lookup(item)) {
        if (score_) {
            if (auto *tx = score_->dom_pool()->recorder) tx->changed_output.insert(score_);
        }
        entry->data->mark_needs_completion();
        return entry->data;
    }
    if (!score_ || item.score() != score_ || score_->layout_data_store() != this)
        loia::panic("layout payload requires the item's bound store");
    const auto id = item.dom_id();
    if (id && (!valid_address(id) || id.type() != item.type() || score_->resolve_object(id) != &item))
        loia::panic("layout payload requires a live pool handle");
    return LayoutDataTypes::dispatch(item.type(), [&]<typename Data>() -> ItemLayoutData * {
        const auto [slot, data] = records_->pool<Data>().emplace(&item);
        data->item_ = &item;
        if constexpr (loia::is_same_v<Data, Segment::LayoutData>)
            data->shapes.resize(to_segment(&item)->ntracks() / ::engrave::score::voices);
        if (id) {
            if (!id.is_layout_pool()) {
                if (auto *tx = score_->dom_pool()->recorder) tx->added_layout.emplace_back(score_, id);
            }
            if (!directory_.publish(id, item, *data, slot)) loia::panic("unretired layout slot");
        } else
            unpooled_[&item] = {data, slot, 0};
        ++total_size_;
        return data;
    });
}

void LayoutDataStore::retire_lyrics_line(LyricsLine *&line) {
    if (!line) return;
    engrave::base::remove(output_.lyrics_lines, line);
    delete loia::exchange(line, nullptr);
}

void LayoutDataStore::discard_provisional(DomId id) {
    auto *object = score_->resolve_object(id);
    if (!object || !object->is_engraving_item()) return;
    // No committed shape can borrow a payload created during this attempt.
    BoolGuard guard(clearing_, true);
    erase_payload(*to_engraving_item(object), true);
}

void LayoutDataStore::erase(const EngravingItem &item) { erase_payload(item, false); }

void LayoutDataStore::erase_payload(const EngravingItem &item, bool spanner_retired) {
    const auto *entry = lookup(item);
    if (!entry) return;
    if (score_ && !clearing_) {
        if (auto *tx = score_->dom_pool()->recorder) tx->changed_output.insert(score_);
    }
    const auto [payload, slot, generation] = *entry;
    if (!clearing_) {
        if (item.is_spanner()) {
            if (!spanner_retired && !already_retired(item.dom_id())) {
                loia::HashSet<const Spanner *> spanners;
                spanners.insert(to_spanner(&item));
                loia::HashSet<const Measure *> measures;
                sweep_borrowers(spanners, measures, Sweep::PAYLOAD);
            }
        } else if (!is_layout_locked() && has_borrower_containers() && !item.is_page() && !item.is_system()) {
            if (auto *measure = enclosing_measure_by_ownership(item)) {
                retire_measure_borrowers(*measure);
            } else {
                retire_all_shape_borrowers();
            }
        }
    }
    if (item.is_measure()) retired_measures_.erase(to_measure(&item));
    if (item.is_measure_base()) {
        const auto *data = static_cast<const MeasureBase::LayoutData *>(payload);
        // The base destructor has already unlinked placement before erasing here.
        if (auto *system = data->system) system->measures().erase_if([&](const MeasureBase *mb) { return mb == &item; });
    }
    if (auto *shared = payload->sharing_links.shared_item) {
        shared->mut_sharing_links().origin_items.erase_if([&](const EngravingItem *origin) { return origin == &item; });
    }
    for (const auto *origin : payload->sharing_links.origin_items) mut_data(*origin)->sharing_links.shared_item = nullptr;
    retire_layout_parens(item);

    LayoutDataTypes::dispatch(item.type(), [&]<typename Data>() {
        auto &pool = records_->pool<Data>();
        auto *data = pool.detach(slot);
        --total_size_;
        // Unpublish before a recursive destructor can recycle either identity.
        if (item.dom_id()) {
            if (!directory_.retire(item.dom_id(), item)) loia::panic("layout ownership changed during retirement");
        } else
            unpooled_.erase(&item);

        const SlotDestroyGuard guard{pool, slot, data};
        if constexpr (loia::is_same_v<Data, Lyrics::LayoutData>) retire_lyrics_line(data->separator);
        data->disconnect_snapped_items();
    });
}

void LayoutDataStore::for_each_output(loia::FnRef<void(const EngravingItem &, ItemLayoutData &)> complete) {
    records_->for_each_live(complete);
}

void LayoutDataStore::drain_records() {
    BoolGuard guard(clearing_, true);
    // Erasing a payload can delete other owners, including owners in the same pool.
    while (total_size_ > 0) {
        records_->drain_owners([&](const EngravingItem &owner) { erase(owner); });
    }
    while (!layout_parens_.empty()) {
        auto it = layout_parens_.begin();
        auto parens = it->second;
        layout_parens_.erase(it);
        delete parens.left;
        delete parens.right;
    }
    records_->release_all_chunks();
    LOIA_DEBUG_ASSERT(directory_.page_count() == 0);
    unpooled_.clear();
}

void LayoutDataStore::detach_score() {
    discard_score_output();
    drain_records();
    layout_dom_pool_->release_all_empty_chunks();
    if (score_ && score_->layout_data_store() == this) score_->bind_layout_data_store(nullptr);
    score_ = nullptr;
}

void LayoutDataStore::clear() {
    if (score_) {
        if (is_layout_locked()) loia::panic("cannot discard output during layout");
        if (auto *tx = score_->dom_pool()->recorder) tx->changed_output.insert(score_);
        score_->invalidate_layout(Fraction(0, 1), Fraction(-1, 1));
    }
    discard_score_output();
    drain_records();
    layout_dom_pool_->release_all_empty_chunks();
}

static void clear_output_anchors(Score &score, const loia::HashSet<const Measure *> *measures = nullptr) {
    const auto retired = [&](const EngravingItem *item) {
        return item && !source_object(*item) && (!measures || measures->contains(enclosing_measure_by_ownership(*item)));
    };
    for (const auto &[_, spanner] : score.spanner()) {
        if (retired(spanner->start_element())) spanner->set_start_element(nullptr);
        if (retired(spanner->end_element())) spanner->set_end_element(nullptr);
    }
}

Beam *LayoutDataStore::create_beam() {
    ScopedLayoutAllocation layout_alloc(score_);
    auto beam = OwnedPtr<Beam>(Factory::create_beam(score_));
    beam->set_layout_copy(true);
    beam->set_generated(true);
    output_.beams.push_back(beam.get());
    return beam.release();
}

bool LayoutDataStore::has_borrower_containers() const { return total_size_ != 0 || !output_.pages.empty() || !output_.systems.empty(); }

bool LayoutDataStore::already_retired(DomId id) const noexcept {
    if (id)
        for (auto *batch = retiring_; batch; batch = batch->previous_)
            if (batch->completed_.contains(id)) return true;
    return false;
}

LayoutDataStore::RetirementBatch::~RetirementBatch() {
    if (completed_.empty()) return;
    LOIA_DEBUG_ASSERT(store_.retiring_ == this);
    store_.retiring_ = previous_;
}

void LayoutDataStore::RetirementBatch::add_live(const Spanner &spanner) {
    if (!store_.clearing_ && !store_.already_retired(spanner.dom_id())) spanners_.insert(&spanner);
}

void LayoutDataStore::RetirementBatch::add_live(const Measure &measure) {
    if (!store_.clearing_ && !store_.already_retired(measure.dom_id())) measures_.insert(&measure);
}

void LayoutDataStore::RetirementBatch::flush_before_destroy() {
    if (!store_.clearing_ && (!spanners_.empty() || !measures_.empty())) {
        // The sweep may discover other measures. Only the explicitly quarantined
        // roots will be destroyed, and only those may skip destructor cleanup.
        const bool first = completed_.empty();
        for (auto *sp : spanners_)
            if (auto id = sp->dom_id()) completed_.insert(id);
        for (auto *m : measures_)
            if (auto id = m->dom_id()) completed_.insert(id);
        if (first && !completed_.empty()) {
            previous_ = store_.retiring_;
            store_.retiring_ = this;
        }
        store_.sweep_borrowers(spanners_, measures_, Sweep::BORROWERS);
    }
    spanners_.clear();
    measures_.clear();
}

void LayoutDataStore::retire_spanner_refs(const Spanner &spanner) {
    if (clearing_ || already_retired(spanner.dom_id())) return;
    loia::HashSet<const Spanner *> spanners;
    spanners.insert(&spanner);
    loia::HashSet<const Measure *> measures;
    sweep_borrowers(spanners, measures, Sweep::BORROWERS);
}

void LayoutDataStore::retire_measure_borrowers(const Measure &measure) {
    if (clearing_ || already_retired(measure.dom_id())) return;
    loia::HashSet<const Measure *> measures;
    measures.insert(&measure);
    sweep_borrowers({}, measures, Sweep::BORROWERS);
}

namespace {
// A block key includes pool kind and type. A recycled lane can never retire
// a borrower from a different generation.
struct RetiredSpanners {
    struct Block {
        loia::u64 mask = 0;
        loia::Array<loia::u32, 64> generations{};
    };

    loia::HashMap<loia::u64, Block> blocks;

    static loia::u64 key(DomId id) noexcept {
        return (static_cast<loia::u64>(id.type()) << 32) | (id.slot & DomId::layout_pool_bit) | (id.index() >> 6);
    }

    void add(DomId id) {
        if (!id) return;
        auto &block = blocks[key(id)];
        const auto lane = id.index() & 63;
        block.mask |= loia::u64{1} << lane;
        block.generations[lane] = id.generation();
    }

    bool contains(SpannerId handle) const noexcept {
        if (!handle) return false;
        const auto it = blocks.find(key(handle.id));
        const auto lane = handle.index() & 63;
        return it != blocks.end() && (it->second.mask & (loia::u64{1} << lane)) && it->second.generations[lane] == handle.generation();
    }
};
} // namespace

void LayoutDataStore::sweep_borrowers(const loia::HashSet<const Spanner *> &spanners, loia::HashSet<const Measure *> &measures,
                                      Sweep mode) {
    if (!score_) return;
    RetiredSpanners retired;
    loia::HashSet<const EngravingItem *> shapes;
    loia::HashSet<const EngravingItem *> fallback;
    loia::HashSet<System *> systems;
    const auto record_measure = [&](const EngravingItem *owner) {
        if (owner) {
            if (const auto *m = enclosing_measure_by_ownership(*owner)) measures.insert(m);
        }
    };
    for (const auto *sp : spanners) {
        retired.add(sp->dom_id());
        if (clearing_ || !has_borrower_containers()) continue;
        if (mode != Sweep::PAYLOAD && !all_shapes_cleared_ && (sp->is_guitar_bend() || sp->is_laissez_vib())) {
            shapes.insert(sp);
            if (mode == Sweep::BORROWERS) {
                record_measure(sp->start_element());
                record_measure(sp->end_element());
                record_measure(sp->ownership_parent_item());
            }
        }
        bool direct = false;
        const auto detach = [&](System *&sys) {
            if (!sys) return;
            systems.insert(sys);
            direct = true;
            sys = nullptr;
        };
        if (find(*sp)) {
            if (sp->is_slur_tie()) {
                for (auto &seg : mut_data(static_cast<const SlurTie &>(*sp))->slur_segments) detach(seg.system);
            } else if (sp->is_s_line() || sp->is_lyrics_line()) {
                const auto &line = static_cast<const SLine &>(*sp);
                auto *live = score_->resolve(SpannerId{sp->dom_id()});
                const auto n = line.raw_value_line_segment_count();
                for (loia::usize i = 0; i < n; ++i) {
                    if (live == sp) {
                        if (auto *seg = static_cast<SLine *>(live)->raw_value_line_segment_at(i)) detach(seg->system);
                    } else if (const auto *seg = line.raw_value_line_segment_at(i); seg && seg->system) {
                        systems.insert(seg->system);
                        direct = true;
                    }
                }
                if (sp->is_text_line_base()) {
                    auto &segs = mut_data(static_cast<const TextLineBase &>(*sp))->segments;
                    for (loia::u32 i = 0; i < segs.size(); ++i)
                        clear_snap_peer_links(SnapNode{sp, i}, segs[i].snapped_before, segs[i].snapped_after);
                }
                if (sp->is_guitar_bend()) {
                    for (auto &seg : mut_data(static_cast<const GuitarBend &>(*sp))->hold_segments) detach(seg.system);
                }
            }
        }
        if (!direct) fallback.insert(sp);
    }
    if (!spanners.empty() && mode != Sweep::PAYLOAD) {
        // The endpoint sets belong to the authored chord even when a layout
        // borrower sweep initiates the removal. Capture only matching chords.
        const auto retire = [&](Chord &chord) {
            chord.remove_spanner_borrowers([&](SpannerId id) noexcept {
                if (!retired.contains(id)) return false;
                chord.before_write();
                return true;
            });
        };
        records_->pool<Chord::LayoutData>().for_each_live([&](const EngravingItem &owner, Chord::LayoutData &) {
            if (auto *chord = score_->resolve(ChordId{owner.dom_id()}); chord == &owner) retire(*chord);
        });
        for_each_score_chord(score_, [&](Chord &chord) {
            if (!find(chord)) retire(chord);
        });
    }
    if (clearing_) return;
    const auto mentions = [](const auto &shape, const auto &items) {
        for (const auto &el : shape.elements())
            if (items.contains(el.item())) return true;
        return false;
    };
    if (!shapes.empty()) {
        const auto clear = [&](const EngravingItem &owner, ItemLayoutData &data) {
            if (!data.has_shape_ || !mentions(data.shape_, shapes)) return;
            data.clear_shape();
            if (mode == Sweep::BORROWERS) record_measure(&owner);
        };
        records_->pool<Note::LayoutData>().for_each_live(clear);
        records_->pool<Chord::LayoutData>().for_each_live(clear);
        if (mode == Sweep::BORROWERS) {
            records_->pool<Segment::LayoutData>().for_each_live([&](const EngravingItem &owner, Segment::LayoutData &data) {
                for (const auto &shape : data.shapes) {
                    if (!mentions(shape, shapes)) continue;
                    data.clear_shapes();
                    record_measure(&owner);
                    break;
                }
            });
        }
    }
    loia::HashSet<const Measure *> dirty;
    loia::HashSet<System *> measure_systems;
    loia::HashSet<System *> invalidate;
    if (!measures.empty()) {
        clear_output_anchors(*score_, &measures);
        for (const Measure *m : measures) {
            const auto *data = find(*m);
            if (data && data->system) invalidate.insert(data->system);
            if (all_shapes_cleared_ || !retired_measures_.insert(m).second) continue;
            dirty.insert(m);
            for (const auto *seg : m->segments_view()) {
                if (seg->has_layout_data()) mut_data(*seg)->clear_shapes();
            }
            if (!data) continue;
            for (auto *seg : data->segments)
                if (seg) seg->clear_shapes();
            if (data->system) measure_systems.insert(data->system);
        }
        if (!dirty.empty())
            records_->for_each_live([&](const EngravingItem &owner, ItemLayoutData &data) {
                if (data.is_set_shape() && dirty.contains(enclosing_measure_by_ownership(owner))) data.clear_shape();
            });
    }
    if (!measure_systems.empty() || mode == Sweep::AUXILIARY) {
        records_->pool<Segment::LayoutData>().for_each_live([&](const EngravingItem &owner, Segment::LayoutData &data) {
            if (mode == Sweep::AUXILIARY) {
                data.clear_shapes();
                return;
            }
            const auto *m = to_segment(&owner)->measure();
            const auto *md = m ? find(*m) : nullptr;
            if (md && measure_systems.contains(md->system)) data.clear_shapes();
        });
    }
    for (auto *sys : measure_systems) systems.insert(sys);
    if (mode == Sweep::AUXILIARY)
        for (auto *sys : output_.systems) systems.insert(sys);
    const auto scrub = [&](System &sys, bool forced) {
        const bool removed = !spanners.empty() && sys.remove_spanner_refs(spanners);
        if (!forced && !removed) {
            if (all_shapes_cleared_) return;
            bool matched = false;
            for (const auto *staff : sys.staves()) {
                const auto &sky = staff->skyline();
                if (mentions(sky.north(), fallback) || mentions(sky.south(), fallback)) {
                    matched = true;
                    break;
                }
            }
            if (!matched) return;
        }
        for (auto *staff : sys.staves()) staff->skyline().clear();
        invalidate.insert(&sys);
    };
    if (!fallback.empty()) {
        records_->pool<System::LayoutData>().for_each_live([&](const EngravingItem &owner, System::LayoutData &) {
            if (auto *sys = score_->resolve(DomHandle<System>{owner.dom_id()}); sys == &owner && !systems.contains(sys)) scrub(*sys, false);
        });
        for (auto *sys : output_.systems)
            if (!find(*sys) && !systems.contains(sys)) scrub(*sys, false);
    }
    for (auto *sys : systems) scrub(*sys, true);
    if (!is_layout_locked() && Score::is_alive(score_)) {
        for (auto *sys : invalidate) {
            if (auto *first = sys->first_measure()) {
                auto *last = sys->last_measure();
                score_->invalidate_layout(first->tick(), last ? last->end_tick() : first->end_tick());
            } else if (!spanners.empty())
                score_->invalidate_layout(Fraction(0, 1), Fraction(-1, 1));
        }
        if (!measures.empty()) retire_shared_auxiliary_output();
    }
}

void LayoutDataStore::retire_beam_borrowers(const BeamBase &beam) {
    if (clearing_ || !has_borrower_containers()) return;
    records_->for_each_beam_data([&](BeamBase::LayoutData &data) {
        if (data.beam == &beam) data.beam = nullptr;
        if (data.trem == &beam) data.trem = nullptr;
    });
    records_->for_each_chord_rest_data([&](ChordRest::LayoutData &data) {
        if (data.rendered_beam == &beam) {
            data.rendered_beam = nullptr;
            data.mark_needs_completion();
        }
        if (data.beamlet && data.beamlet->beam == &beam) {
            data.beamlet.reset();
            data.mark_needs_completion();
        }
    });
}

void LayoutDataStore::retire_all_shape_borrowers() {
    if (clearing_ || all_shapes_cleared_ || !has_borrower_containers()) return;
    all_shapes_cleared_ = true;
    retired_measures_.clear();
    records_->for_each_live([](const EngravingItem &owner, ItemLayoutData &data) {
        if (owner.is_page() || owner.is_system()) return;
        if (data.is_set_shape()) data.clear_shape();
    });
    const auto clear_skyline = [](const System &system) {
        for (auto *staff : system.staves()) staff->skyline().clear();
    };
    records_->pool<System::LayoutData>().for_each_live(
        [&](const EngravingItem &owner, System::LayoutData &) { clear_skyline(*to_system(&owner)); });
    for (auto *system : output_.systems) {
        if (!system->has_layout_data()) clear_skyline(*system);
    }
    records_->pool<Segment::LayoutData>().for_each_live([](const EngravingItem &, Segment::LayoutData &data) { data.clear_shapes(); });
    if (score_ && Score::is_alive(score_) && !is_layout_locked()) {
        score_->invalidate_layout(Fraction(0, 1), Fraction(-1, 1));
    }
}

void LayoutDataStore::retire_destroyed_item(const EngravingItem &item) {
    if (clearing_) return;
    retire_layout_parens(item);
    if (item.is_spanner()) {
        retire_spanner_refs(*to_spanner(&item));
        return;
    }
    if (item.is_measure()) retired_measures_.erase(to_measure(&item));
}

void LayoutDataStore::prune_spanner_segments() {
    loia::Vec<Spanner *> spanners;
    records_->for_each_spanner_data([&](const EngravingItem &owner, Spanner::LayoutData &) {
        if (owner.is_spanner()) spanners.push_back(score_->resolve(SpannerId{owner.dom_id()}));
    });
    for (auto *spanner : spanners)
        if (spanner) spanner->erase_detached_segments();
    output_.beams.erase_if([](Beam *beam) {
        if (!beam->rendered_elements().empty()) return false;
        delete beam;
        return true;
    });
}

loia::Vec<const Spanner *> LayoutDataStore::rendered_spanners(int first_tick, int last_tick) const {
    loia::Vec<const Spanner *> result;
    for (auto interval : static_cast<const Score *>(score_)->spanner_map().find_overlapping(first_tick, last_tick)) {
        if (loia::find(output_.suppressed_shared_spanners.begin(), output_.suppressed_shared_spanners.end(), interval.value) ==
            output_.suppressed_shared_spanners.end())
            result.push_back(interval.value);
    }
    for (auto *span : output_.shared_spanners) {
        if (!span->is_tie() && span->anchor() != Spanner::Anchor::NOTE && span->tick().ticks() <= last_tick &&
            span->tick2().ticks() >= first_tick)
            result.push_back(span);
    }
    return result;
}

void LayoutDataStore::reconcile_output_segments(bool scan_all) {
    for (auto *m : score_->measures_view()) {
        if (m->needs_output_reconciliation(scan_all)) m->reconcile_output_segments();
        if (auto *mmr = m->mm_rest(); mmr && mmr->needs_output_reconciliation(scan_all)) mmr->reconcile_output_segments();
    }
    output_.reconciled_ntracks = score_->ntracks();
}

void LayoutDataStore::retire_shared_auxiliary_output() {
    auto shared_spanners = loia::move(output_.shared_spanners);
    output_.shared_spanners.clear();
    auto shared_tuplets = loia::move(output_.shared_tuplets);
    output_.shared_tuplets.clear();
    if (shared_spanners.empty() && shared_tuplets.empty()) return;

    const loia::HashSet<const Spanner *> retired(shared_spanners.begin(), shared_spanners.end());
    loia::HashSet<const Measure *> measures;
    sweep_borrowers(retired, measures, Sweep::AUXILIARY);
    if (!clearing_ && !is_layout_locked() && score_ && Score::is_alive(score_)) score_->invalidate_layout(Fraction(0, 1), Fraction(-1, 1));
    BoolGuard guard(clearing_, true);
    // Note borrowers must be detached while the display notes are still alive.
    for (auto *spanner : shared_spanners) {
        if (auto *parent = spanner->ownership_parent_item(); parent && parent->is_note()) parent->remove(spanner);
    }
    engrave::base::delete_all(shared_spanners);
    engrave::base::delete_all(shared_tuplets);
}

void LayoutDataStore::discard_score_output() {
    // Clear every cached shape and mask before any layout-owned item or shared spanner is freed.
    records_->for_each_live([](const EngravingItem &, ItemLayoutData &data) {
        data.clear_shape();
        data.clear_mask();
        data.sharing_links.shared_item = nullptr;
        data.sharing_links.origin_items.clear();
    });
    all_shapes_cleared_ = true;
    retired_measures_.clear();
    if (score_) {
        clear_output_anchors(*score_);
        // Retire system skylines before deleting layout-owned systems and shared output.
        for (auto *system : output_.systems) {
            for (auto *staff : system->staves()) staff->skyline().clear();
        }
    }
    records_->pool<Segment::LayoutData>().for_each_live([](const EngravingItem &, Segment::LayoutData &data) { data.clear_shapes(); });
    records_->for_each_beam_data([](auto &data) {
        if constexpr (loia::is_same_v<loia::remove_reference_t<decltype(data)>, Beam::LayoutData>) data.members.reset();
        data.beam = nullptr;
        data.trem = nullptr;
    });
    records_->for_each_chord_rest_data([](ChordRest::LayoutData &data) {
        data.beamlet.reset();
        data.rendered_beam.reset();
    });
    layout_copies_.clear();
    layout_copy_sources_.clear();
    output_.stave_sharing_states.clear();
    output_.suspended_shared_parts.clear();
    output_.suppressed_shared_spanners.clear();
    {
        BoolGuard guard(clearing_, true);
        while (!layout_parens_.empty()) {
            auto it = layout_parens_.begin();
            auto parens = it->second;
            layout_parens_.erase(it);
            delete parens.left;
            delete parens.right;
        }
        // Systems unlink their borrowers while pages, layout payloads, and source owners are alive.
        // Call explicitly because Score::~Score() clears Score::is_alive() before detach_score().
        for (auto *system : output_.systems) system->detach_layout_refs(*this);
        engrave::base::delete_all(output_.systems);
        output_.systems.clear();
        records_->for_each_measure_base_data([](MeasureBase::LayoutData &data) { data.system = nullptr; });
        records_->pool<Lyrics::LayoutData>().for_each_live_data([](Lyrics::LayoutData &data) { data.separator = nullptr; });
        engrave::base::delete_all(output_.lyrics_lines);
        output_.lyrics_lines.clear();
        engrave::base::delete_all(output_.beams);
        output_.beams.clear();
        retire_shared_auxiliary_output();
        engrave::base::delete_all(output_.pages);
        output_.pages.clear();
    }
}
} // namespace engrave::score::rendering::score

extern "C++" {
namespace engrave::score::rendering::score {

struct ScoreRenderer::ScratchLayouts {
    loia::Vec<loia::Box<LayoutDataStore>> stores;
};

ScoreRenderer::ScoreRenderer() = default;
ScoreRenderer::~ScoreRenderer() = default;

LayoutDataStore &ScoreRenderer::layout_data_store(Score &score) {
    if (auto *master = score.master_score(); master && master->layout_boundaries && (*master->layout_boundaries)->store)
        return (*master->layout_boundaries)->store(score);
    if (auto *store = score.layout_data_store()) return *store;
    return create_layout_data_store(score);
}

LayoutDataStore &ScoreRenderer::create_layout_data_store(Score &score) {
    if (!scratch_layouts_) scratch_layouts_ = loia::make_box<ScratchLayouts>();
    auto store = loia::make_box<LayoutDataStore>(score);
    auto *result = store.get();
    (*scratch_layouts_)->stores.push_back(loia::move(store));
    score.bind_layout_data_store(result);
    return *result;
}

loia::Optional<loia::Box<LayoutDataStore>> ScoreRenderer::take_layout_data_store(Score &score) {
    if (!scratch_layouts_) return loia::nullopt;
    auto &stores = (*scratch_layouts_)->stores;
    const auto it = loia::find_if(stores.begin(), stores.end(), [&](const auto &store) noexcept { return store->score() == &score; });
    if (it == stores.end()) return loia::nullopt;
    auto result = loia::move(*it);
    stores.erase(it);
    return result;
}

void ScoreRenderer::release_layout_data_store(Score &score) {
    auto scratch = take_layout_data_store(score);
    if (auto *store = score.layout_data_store()) store->detach_score();
}
} // namespace engrave::score::rendering::score
} // extern "C++"
