/* SPDX-License-Identifier: GPL-3.0-only */
#include "rendering/score/layoutdatastore.h"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <stdexcept>
#include <type_traits>
#include <utility>

#include <loia/box.h>
#include <loia/hash_map.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "dom/dummyparent.h"
#include "dom/factory.h"
#include "dom/masterscore.h"
#include "dom/ownedptr.h"
#include "dom/page.h"
#include "dom/system.h"
#include "global/slab_pool.h"
#include "infrastructure/domchildren.h"
#include "rendering/score/layoutdatadispatch.h"
#include "rendering/score/scorerenderer.h"

namespace mu::engraving::rendering::score {
namespace {
struct BoolGuard {
    bool &flag;
    bool previous;

    BoolGuard(bool &target, bool next) : flag(target), previous(target) { flag = next; }

    ~BoolGuard() { flag = previous; }
};

bool contains_retired(loia::Span<const EngravingItem *const> targets, const EngravingItem *item) {
    if (!item || targets.empty()) return false;
    if (targets.size() <= 16) return std::find(targets.begin(), targets.end(), item) != targets.end();
    return std::binary_search(targets.begin(), targets.end(), item, std::less<>{});
}

void collect_owned_subtree(const EngravingItem &item, loia::Vec<const EngravingItem *> &out, loia::HashSet<const EngravingItem *> &seen) {
    if (!seen.insert(&item).second) return;
    out.push_back(&item);
    const auto visit = [&](const EngravingItem *child) {
        if (child) collect_owned_subtree(*child, out, seen);
    };
    if (item.has_layout_data()) for_each_layout_payload_child(item, *item.ldata(), visit);
    for_each_owned_item_child(item, visit);
}

template <typename Fn>
void for_each_score_chord(Score *score, Fn &&visit) {
    if (!score || !Score::is_alive(score)) return;
    for (Measure *measure = score->first_measure(); measure; measure = measure->next_measure()) {
        for (Segment *seg = measure->first(SegmentType::CHORD_REST); seg; seg = seg->next(SegmentType::CHORD_REST)) {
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

struct LayoutDataStore::RetireEntry {
    LayoutDataStore *store = nullptr;
    loia::Vec<const EngravingItem *> retired;
};

namespace {
template <typename Binding>
using LayoutPool = muse::SlabPool<typename Binding::Data, EngravingItem, Binding::chunk_size>;

template <typename Dispatch>
struct LayoutDataPools;

template <typename... Bindings>
struct LayoutDataPools<LayoutDataDispatch<Bindings...>> : LayoutPool<Bindings>... {
    template <typename Data>
    auto &pool() {
        constexpr auto chunk_size = (std::size_t{0} + ... + (std::is_same_v<Data, typename Bindings::Data> ? Bindings::chunk_size : 0));
        return static_cast<muse::SlabPool<Data, EngravingItem, chunk_size> &>(*this);
    }

    void for_each_live(loia::FnRef<void(EngravingItem &, ItemLayoutData &)> visit) { (LayoutPool<Bindings>::for_each_live(visit), ...); }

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
    void for_each_spanner_data(Fn &&visit) {
        (
            [&] {
                if constexpr (std::is_base_of_v<Spanner::LayoutData, typename Bindings::Data>) {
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
                if constexpr (std::is_base_of_v<Base, typename Bindings::Data>) {
                    LayoutPool<Bindings>::for_each_live_data(visit);
                }
            }(),
            ...);
    }
};

template <typename Pool, typename Data>
struct SlotDestroyGuard {
    Pool &pool;
    std::uint32_t slot;
    Data *data;

    ~SlotDestroyGuard() noexcept { pool.finish_destroy(slot, data); }
};
} // namespace

struct LayoutDataStore::Records : LayoutDataPools<LayoutDataTypes> {};

LayoutDataStore::RetireScope::RetireScope(LayoutDataStore &store, loia::Vec<const EngravingItem *> retired) {
    if (retired.empty()) return;
    entry_ = loia::make_box<RetireEntry>(RetireEntry{&store, loia::move(retired)});
    store.in_flight_retired_.push_back(entry_->get());
}

LayoutDataStore::RetireScope::RetireScope(RetireScope &&) noexcept = default;

LayoutDataStore::RetireScope &LayoutDataStore::RetireScope::operator=(RetireScope &&other) noexcept {
    if (this != &other) {
        reset();
        entry_ = loia::move(other.entry_);
    }
    return *this;
}

LayoutDataStore::RetireScope::~RetireScope() { reset(); }

void LayoutDataStore::RetireScope::reset() {
    if (!entry_) return;
    if ((*entry_)->store) muse::remove((*entry_)->store->in_flight_retired_, entry_->get());
    entry_.reset();
}

LayoutDataStore::LayoutDataStore(Score &score) : records_(loia::make_box<Records>()), score_(&score) {}

LayoutDataStore::~LayoutDataStore() {
    for (auto *entry : in_flight_retired_) entry->store = nullptr;
    in_flight_retired_.clear();
    detach_score();
}

void LayoutDataStore::register_layout_copy(const EngravingItem &source, EngravingItem &display) {
    if (&source == &display) return;
    const auto collect_direct_children = [](const EngravingItem &owner) {
        loia::Vec<EngravingItem *> result;
        const auto add = [&](const EngravingItem *child) {
            if (!child) return;
            auto *mutable_child = const_cast<EngravingItem *>(child);
            if (!muse::contains(result, mutable_child)) result.push_back(mutable_child);
        };
        for_each_owned_item_child(owner, add);
        return result;
    };
    const auto source_children = collect_direct_children(source);
    const auto display_children = collect_direct_children(display);
    display.set_layout_copy(true);
    if (auto it = layout_copy_sources_.find(&source); it != layout_copy_sources_.end()) {
        auto origins = std::move(it->second);
        layout_copy_sources_.erase(it);
        auto &dest_origins = layout_copy_sources_[&display];
        for (const auto *origin : origins) {
            layout_copies_[origin] = &display;
            dest_origins.push_back(origin);
        }
    }
    if (auto prev = layout_copies_.find(&source); prev != layout_copies_.end()) {
        if (auto rev = layout_copy_sources_.find(prev->second); rev != layout_copy_sources_.end()) {
            muse::remove(rev->second, &source);
            if (rev->second.empty()) layout_copy_sources_.erase(rev);
        }
    }
    layout_copies_[&source] = &display;
    layout_copy_sources_[&display].push_back(&source);
    // Composite annotations (e.g. a fret diagram's harmony) keep their own IDs.
    // Reconnected ties can move relative to other types; order within a type is stable.
    loia::HashMap<ElementType, size_t> ordinals;
    for (const auto *child : source_children) {
        size_t ordinal = ordinals[child->type()]++;
        const auto match = std::find_if(display_children.begin(), display_children.end(), [&](const auto *copy) {
            if (copy->type() != child->type()) return false;
            return ordinal-- == 0;
        });
        if (match != display_children.end()) register_layout_copy(*child, **match);
    }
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
            muse::remove(rev->second, &item);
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

void LayoutDataStore::register_shape_borrower(EngravingItem &owner) { shape_borrowers_.insert(&owner); }

size_t LayoutDataStore::size() const { return total_size_; }

const ItemLayoutData *LayoutDataStore::find(const EngravingItem &item) const {
    return item.layout_store_ == this ? item.layout_data_ : nullptr;
}

ItemLayoutData *LayoutDataStore::mut_data(EngravingItem &item) {
    if (item.layout_data_) {
        if (item.layout_store_ != this) throw std::logic_error("layout payload belongs to a different store");
        return item.layout_data_;
    }
    return LayoutDataTypes::dispatch(item.type(), [&]<typename Data>() -> ItemLayoutData * {
        const auto [slot, data] = records_->pool<Data>().emplace(&item);
        data->item_ = &item;
        item.layout_store_ = this;
        item.layout_data_ = data;
        item.layout_slot_ = slot;
        ++total_size_;
        return data;
    });
}

void LayoutDataStore::erase(EngravingItem &item) {
    if (item.layout_store_ != this) return;
    if (item.is_measure_base()) {
        const auto *data = static_cast<const MeasureBase::LayoutData *>(item.layout_data_);
        // The base destructor has already unlinked placement before erasing here.
        if (auto *system = data->system) system->remove_measure(to_measure_base(&item));
    }
    if (auto *shared = item.shared_item()) EngravingItem::disconnect_shared_item(shared, &item);
    EngravingItem::disconnect_all_origin_items(&item);

    LayoutDataTypes::dispatch(item.type(), [&]<typename Data>() {
        auto &pool = records_->pool<Data>();
        const auto slot = item.layout_slot_;
        auto *data = pool.detach(slot);
        if (data->in_shape_borrowers_) shape_borrowers_.erase(&item);
        --total_size_;
        item.layout_data_ = nullptr;
        item.layout_store_ = nullptr;
        item.layout_slot_ = EngravingItem::invalid_layout_slot;

        // Keep the retirement scope active while the payload destroys owned children.
        RetireScope scope;
        const SlotDestroyGuard guard{pool, slot, data};
        data->disconnect_snapped_items();
        scope = retire_payload_children(item, *data);
    });
}

LayoutDataStore::RetireScope LayoutDataStore::retire_payload_children(const EngravingItem &item, const ItemLayoutData &data) {
    if (clearing_ || suppress_shape_prune_) return {};
    loia::Vec<const EngravingItem *> targets;
    loia::HashSet<const EngravingItem *> seen;
    if (!is_retired_in_flight(item)) {
        targets.push_back(&item);
        seen.insert(&item);
    }
    for_each_layout_payload_child(item, data, [&](const EngravingItem *child) {
        if (child && !is_retired_in_flight(*child)) collect_owned_subtree(*child, targets, seen);
    });
    targets.erase_if([&](const EngravingItem *candidate) { return is_retired_in_flight(*candidate); });
    return begin_retire_scope(loia::move(targets));
}

void LayoutDataStore::for_each_output(loia::FnRef<void(EngravingItem &, ItemLayoutData &)> complete) { records_->for_each_live(complete); }

void LayoutDataStore::drain_records() {
    BoolGuard guard(clearing_, true);
    // Erasing a payload can delete other owners, including owners in the same pool.
    while (total_size_ > 0) {
        records_->drain_owners([&](EngravingItem &owner) { erase(owner); });
    }
    records_->release_all_chunks();
}

void LayoutDataStore::detach_score() {
    discard_score_output();
    drain_records();
    if (score_ && score_->layout_data_store() == this) score_->bind_layout_data_store(nullptr);
    score_ = nullptr;
}

void LayoutDataStore::clear() {
    if (score_) {
        if (score_->master_score()->cmd_state().locked()) throw std::logic_error("cannot discard output during layout");
        score_->invalidate_layout(Fraction(0, 1), Fraction(-1, 1));
    }
    discard_score_output();
    drain_records();
}

static void clear_output_anchors(Score &score, const Measure *measure = nullptr) {
    const auto retired = [&](const EngravingItem *item) {
        return item && !source_object(*item) && (!measure || item->find_measure() == measure);
    };
    for (auto *spanner : score.spanner_list()) {
        if (retired(spanner->start_element())) spanner->set_start_element(nullptr);
        if (retired(spanner->end_element())) spanner->set_end_element(nullptr);
    }
}

Beam *LayoutDataStore::create_beam() {
    auto beam = OwnedPtr<Beam>(Factory::create_beam(score_));
    beam->set_layout_copy(true);
    beam->set_generated(true);
    output_.beams.push_back(beam.get());
    return beam.release();
}

bool LayoutDataStore::is_retired_in_flight(const EngravingItem &item) const {
    const auto *target = &item;
    for (const auto *entry : in_flight_retired_) {
        if (contains_retired(entry->retired, target)) return true;
    }
    return false;
}

bool LayoutDataStore::has_borrower_containers() const { return total_size_ != 0 || !output_.pages.empty() || !output_.systems.empty(); }

LayoutDataStore::RetireScope LayoutDataStore::begin_retire_scope(loia::Vec<const EngravingItem *> targets) {
    if (clearing_ || suppress_shape_prune_ || targets.empty()) return {};
    std::sort(targets.begin(), targets.end(), std::less<>{});
    targets.erase(std::unique(targets.begin(), targets.end()), targets.end());
    const bool has_spanner = std::ranges::any_of(targets, [](const EngravingItem *item) { return item && item->is_spanner(); });
    if (has_borrower_containers() || has_spanner) prune_shape_borrowers(targets, nullptr);
    return RetireScope(*this, loia::move(targets));
}

LayoutDataStore::RetireScope LayoutDataStore::retire_for_disposal(const EngravingItem &item) {
    if (clearing_ || suppress_shape_prune_ || is_retired_in_flight(item)) return {};
    loia::Vec<const EngravingItem *> targets;
    loia::HashSet<const EngravingItem *> seen;
    collect_owned_subtree(item, targets, seen);
    targets.erase_if([&](const EngravingItem *candidate) { return is_retired_in_flight(*candidate); });
    return begin_retire_scope(loia::move(targets));
}

loia::Vec<LayoutDataStore::RetireScope> LayoutDataStore::retire_batch_for_disposal(loia::Span<EngravingItem *const> roots) {
    loia::Vec<const EngravingItem *> collected;
    loia::HashSet<const EngravingItem *> seen;
    for (const auto *root : roots) {
        if (root) collect_owned_subtree(*root, collected, seen);
    }
    loia::HashMap<LayoutDataStore *, loia::Vec<const EngravingItem *>> by_store;
    for (const auto *item : collected) {
        LayoutDataStore *score_store = (item->score() && Score::is_alive(item->score())) ? item->score()->layout_data_store() : nullptr;
        LayoutDataStore *bound_store = item->layout_store_;
        if (score_store && !score_store->is_retired_in_flight(*item)) by_store[score_store].push_back(item);
        if (bound_store && bound_store != score_store && !bound_store->is_retired_in_flight(*item)) by_store[bound_store].push_back(item);
    }
    loia::Vec<RetireScope> scopes;
    scopes.reserve(by_store.size());
    for (auto &[store, targets] : by_store) scopes.push_back(store->begin_retire_scope(loia::move(targets)));
    return scopes;
}

void LayoutDataStore::prune_shape_borrowers(loia::Span<const EngravingItem *const> retired, const BeamBase *beam) {
    if (!retired.empty()) {
        loia::Vec<const EngravingItem *> borrowed;
        loia::Vec<const EngravingItem *> retired_spanners;
        for (const EngravingItem *item : retired) {
            if (!item) continue;
            if (item->is_borrowed_in_layout()) borrowed.push_back(item);
            if (item->is_spanner()) retired_spanners.push_back(item);
        }
        if (!borrowed.empty() && has_borrower_containers()) {
            const auto borrows_retired = [&](const ShapeElement &element) { return contains_retired(borrowed, element.item()); };
            for (EngravingItem *owner : shape_borrowers_) {
                if (auto *data = owner->layout_data_) {
                    if (data->is_set_shape()) data->mut_shape().remove_if(borrows_retired);
                    if (data->is_set_mask()) data->mut_mask().remove_if(borrows_retired);
                }
            }
            const auto prune_skyline = [&](System &system) {
                for (auto *staff : system.staves()) {
                    staff->skyline().north().elements().erase_if(borrows_retired);
                    staff->skyline().south().elements().erase_if(borrows_retired);
                }
            };
            // Reusable tail systems live outside ScoreOutput during a range pass.
            records_->pool<System::LayoutData>().for_each_live(
                [&](EngravingItem &owner, System::LayoutData &) { prune_skyline(*to_system(&owner)); });
            for (auto *system : output_.systems) {
                if (!system->has_layout_data()) prune_skyline(*system);
            }
            records_->pool<Segment::LayoutData>().for_each_live([&](EngravingItem &owner, Segment::LayoutData &) {
                auto *segment = to_segment(&owner);
                const auto size = std::as_const(*segment).shapes().size();
                for (size_t i = 0; i < size; ++i) segment->staff_shape(i).remove_if(borrows_retired);
            });
        }
        if (!retired_spanners.empty()) {
            // Chord spanner sets live on source DOM chords across discard_score_output(),
            // even after borrowed_in_layout_ is cleared and Chord::LayoutData is drained.
            const auto is_retired_spanner = [&](const Spanner *span) { return contains_retired(retired_spanners, span); };
            records_->pool<Chord::LayoutData>().for_each_live(
                [&](EngravingItem &owner, Chord::LayoutData &) { to_chord(&owner)->remove_spanner_borrowers(is_retired_spanner); });
            for_each_score_chord(score_, [&](Chord &chord) {
                if (!find(chord)) chord.remove_spanner_borrowers(is_retired_spanner);
            });
        }
#ifndef NDEBUG
        if (has_borrower_containers()) {
            const auto has_retired_ref = [&](const ShapeElement &element) { return contains_retired(retired, element.item()); };
            records_->for_each_live([&](EngravingItem &owner, ItemLayoutData &data) {
                if (contains_retired(retired, &owner)) return;
                if (data.is_set_shape()) {
                    for (const ShapeElement &el : data.shape_.elements()) assert(!has_retired_ref(el));
                }
                if (data.is_set_mask()) {
                    for (const ShapeElement &el : data.mask_.elements()) assert(!has_retired_ref(el));
                }
            });
            const auto verify_skyline = [&](System &system) {
                for (auto *staff : system.staves()) {
                    for (const ShapeElement &el : staff->skyline().north().elements()) assert(!has_retired_ref(el));
                    for (const ShapeElement &el : staff->skyline().south().elements()) assert(!has_retired_ref(el));
                }
            };
            records_->pool<System::LayoutData>().for_each_live(
                [&](EngravingItem &owner, System::LayoutData &) { verify_skyline(*to_system(&owner)); });
            for (auto *system : output_.systems) {
                if (!system->has_layout_data()) verify_skyline(*system);
            }
            records_->pool<Segment::LayoutData>().for_each_live([&](EngravingItem &owner, Segment::LayoutData &) {
                auto *segment = to_segment(&owner);
                for (const auto &shape : std::as_const(*segment).shapes()) {
                    for (const ShapeElement &el : shape.elements()) assert(!has_retired_ref(el));
                }
            });
        }
        const auto verify_chord_spanners = [&](const Chord &chord) {
            for (const auto *span : chord.starting_spanners()) assert(!contains_retired(retired, span));
            for (const auto *span : chord.ending_spanners()) assert(!contains_retired(retired, span));
        };
        records_->pool<Chord::LayoutData>().for_each_live(
            [&](EngravingItem &owner, Chord::LayoutData &) { verify_chord_spanners(*to_chord(&owner)); });
        if (!retired_spanners.empty()) {
            for_each_score_chord(score_, [&](const Chord &chord) {
                if (!find(chord)) verify_chord_spanners(chord);
            });
        }
#endif
    }
    if (beam && has_borrower_containers()) {
        records_->for_each_beam_data([&](BeamBase::LayoutData &data) {
            if (data.beam == beam) data.beam = nullptr;
            if (data.trem == beam) data.trem = nullptr;
        });
        records_->for_each_chord_rest_data([&](ChordRest::LayoutData &data) {
            if (data.rendered_beam == beam) data.rendered_beam = nullptr;
            if (data.beamlet && data.beamlet->parent_element == beam) data.beamlet = nullptr;
        });
    }
}

void LayoutDataStore::retire_beam_borrowers(const BeamBase &beam) {
    if (clearing_ || suppress_shape_prune_ || !has_borrower_containers()) return;
    loia::Vec<const EngravingItem *> targets;
    if (!is_retired_in_flight(beam)) {
        loia::HashSet<const EngravingItem *> seen;
        collect_owned_subtree(beam, targets, seen);
        targets.erase_if([&](const EngravingItem *candidate) { return is_retired_in_flight(*candidate); });
        std::sort(targets.begin(), targets.end(), std::less<>{});
        targets.erase(std::unique(targets.begin(), targets.end()), targets.end());
    }
    prune_shape_borrowers(targets, &beam);
}

void LayoutDataStore::delete_layout_child(EngravingItem *item) {
    if (!item) return;
    loia::Vec<RetireScope> scopes;
    LayoutDataStore *score_store = (item->score() && Score::is_alive(item->score())) ? item->score()->layout_data_store() : nullptr;
    if (score_store) scopes.push_back(score_store->retire_for_disposal(*item));
    if (item->layout_store_ && item->layout_store_ != score_store) scopes.push_back(item->layout_store_->retire_for_disposal(*item));
    delete item;
}

void LayoutDataStore::delete_unborrowed_scratch(EngravingItem *item) {
    if (!item) return;
    assert(!item->layout_data_ || (!item->layout_data_->item_snapped_before() && !item->layout_data_->item_snapped_after()));
    assert(!item->shared_item());
    assert(item->origin_items().empty());
#ifndef NDEBUG
    for_each_owned_item_child(*item, [](const EngravingItem *child) { assert(!child); });
#endif

    auto *score_store = item->score() && Score::is_alive(item->score()) ? item->score()->layout_data_store() : nullptr;
    auto *bound_store = item->layout_store_;
    if (bound_store == score_store) bound_store = nullptr;
    bool unused_score = false;
    bool unused_bound = false;
    BoolGuard score_guard(score_store ? score_store->suppress_shape_prune_ : unused_score, true);
    BoolGuard bound_guard(bound_store ? bound_store->suppress_shape_prune_ : unused_bound, true);
    delete item;
}

void LayoutDataStore::retire_spanner_borrowers(const SpannerSegment &segment) { retire_shape_borrowers(segment); }

void LayoutDataStore::retire_shape_borrowers(const EngravingItem &retired) {
    if (clearing_ || suppress_shape_prune_ || is_retired_in_flight(retired)) return;
    if (!has_borrower_containers() && !retired.is_spanner()) return;
    loia::Vec<const EngravingItem *> targets;
    loia::HashSet<const EngravingItem *> seen;
    collect_owned_subtree(retired, targets, seen);
    targets.erase_if([&](const EngravingItem *candidate) { return is_retired_in_flight(*candidate); });
    if (targets.empty()) return;
    std::sort(targets.begin(), targets.end(), std::less<>{});
    targets.erase(std::unique(targets.begin(), targets.end()), targets.end());
    prune_shape_borrowers(targets, nullptr);
}

void LayoutDataStore::retire_item_borrowers(const EngravingItem &item) {
    if (clearing_ || suppress_shape_prune_ || is_retired_in_flight(item)) return;
    if (!has_borrower_containers() && !item.is_spanner()) return;
    const EngravingItem *target = &item;
    prune_shape_borrowers({&target, 1}, nullptr);
}

void LayoutDataStore::prune_spanner_segments() {
    loia::Vec<Spanner *> spanners;
    records_->for_each_spanner_data([&](EngravingItem &owner, Spanner::LayoutData &) {
        if (owner.is_spanner()) spanners.push_back(to_spanner(&owner));
    });
    for (auto *spanner : spanners) spanner->erase_detached_segments();
    output_.beams.erase_if([](Beam *beam) {
        if (!beam->rendered_elements().empty()) return false;
        delete beam;
        return true;
    });
}

void LayoutDataStore::retire_measure_borrowers(Measure &measure) {
    if (!score_) return;
    clear_output_anchors(*score_, &measure);
    auto *system = measure.system();
    if (!system) return;
    for (auto *staff : system->staves()) staff->skyline().clear();
    records_->pool<Segment::LayoutData>().for_each_live([&](EngravingItem &owner, Segment::LayoutData &) {
        auto *segment = to_segment(&owner);
        if (segment->measure()->system() == system) segment->clear_shapes();
    });
    if (score_->master_score()->cmd_state().locked()) return;
    retire_shared_auxiliary_output();
    // An edit can delete a source node together with its generated children
    // before the next pass. Rebuild every system whose borrowed views we cleared.
    if (auto *first = system->first_measure()) {
        auto *last = system->last_measure();
        score_->invalidate_layout(first->tick(), last ? last->end_tick() : first->end_tick());
    }
}

loia::Vec<Spanner *> LayoutDataStore::rendered_spanners(int first_tick, int last_tick) const {
    loia::Vec<Spanner *> result;
    for (auto interval : score_->spanner_map().find_overlapping(first_tick, last_tick)) {
        if (std::find(output_.suppressed_shared_spanners.begin(), output_.suppressed_shared_spanners.end(), interval.value) ==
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

void LayoutDataStore::retire_shared_auxiliary_output() {
    if (!output_.shared_spanners.empty() || !output_.shared_tuplets.empty()) {
        // Auxiliary output may span systems beyond the edited measure.
        for (auto *system : output_.systems)
            for (auto *staff : system->staves()) staff->skyline().clear();
        const loia::HashSet<Spanner *> retired(output_.shared_spanners.begin(), output_.shared_spanners.end());
        records_->pool<Segment::LayoutData>().for_each_live(
            [](EngravingItem &owner, Segment::LayoutData &) { to_segment(&owner)->clear_shapes(); });
        // A range pass can retain display chords after their shared spanners are retired.
        if (!retired.empty()) {
            const auto is_retired = [&](Spanner *span) { return retired.contains(span); };
            records_->pool<Chord::LayoutData>().for_each_live(
                [&](EngravingItem &owner, Chord::LayoutData &) { to_chord(&owner)->remove_spanner_borrowers(is_retired); });
            for_each_score_chord(score_, [&](Chord &chord) {
                if (!find(chord)) chord.remove_spanner_borrowers(is_retired);
            });
        }
    }
    // Note borrowers must be detached while the display notes are still alive.
    for (auto *spanner : output_.shared_spanners) {
        if (auto *parent = spanner->ownership_parent_item(); parent && parent->is_note()) parent->remove(spanner);
    }
    muse::delete_all(output_.shared_spanners);
    output_.shared_spanners.clear();
    muse::delete_all(output_.shared_tuplets);
    output_.shared_tuplets.clear();
}

void LayoutDataStore::discard_score_output() {
    // Payload destruction can retire spanners after notes and their dots. Clear
    // every copied collision before the first display child can be freed.
    records_->for_each_live([](EngravingItem &owner, ItemLayoutData &data) {
        owner.clear_borrowed_in_layout();
        data.clear_shape();
        data.clear_mask();
        data.in_shape_borrowers_ = false;
    });
    shape_borrowers_.clear();
    if (score_) {
        clear_output_anchors(*score_);
        // These legacy L5 caches can retain pointers to output-owned ledger and
        // Harmony parenthesis shells. Retire their views before deleting shells.
        for (auto *system : output_.systems) {
            for (auto *staff : system->staves()) staff->skyline().clear();
        }
        // Staff shapes live on the segment even when its layout payload is absent.
        const auto clear_measure_segments = [&](auto &&self, Measure &measure) -> void {
            for (Segment *seg = measure.first(); seg; seg = seg->next()) {
                if (!find(*seg)) seg->clear_shapes();
            }
            if (find(measure)) {
                const auto *meas_data = measure.ldata();
                if (meas_data->mm_rest) self(self, *meas_data->mm_rest);
                for (auto *seg : meas_data->segments) {
                    if (seg && !find(*seg)) seg->clear_shapes();
                }
            }
        };
        for (MeasureBase *mb = score_->first(); mb; mb = mb->next()) {
            if (mb->is_measure()) clear_measure_segments(clear_measure_segments, *to_measure(mb));
        }
        if (auto *dummy = score_->dummy()) {
            for (auto *child : dummy->owned()) {
                if (child->score() != score_) continue;
                if (child->is_segment()) {
                    if (!find(*to_segment(child))) to_segment(child)->clear_shapes();
                } else if (child->is_measure()) {
                    clear_measure_segments(clear_measure_segments, *to_measure(child));
                }
            }
        }
        for (auto *child : score_->owned_children()) {
            if (child->score() != score_) continue;
            if (child->is_segment() && !find(*to_segment(child))) to_segment(child)->clear_shapes();
        }
    }
    records_->pool<Segment::LayoutData>().for_each_live(
        [](EngravingItem &owner, Segment::LayoutData &) { to_segment(&owner)->clear_shapes(); });
    records_->for_each_beam_data([](auto &data) {
        if constexpr (std::is_same_v<std::remove_reference_t<decltype(data)>, Beam::LayoutData>) data.members.reset();
        data.beam = nullptr;
        data.trem = nullptr;
    });
    records_->for_each_chord_rest_data([](ChordRest::LayoutData &data) {
        data.beamlet = nullptr;
        data.rendered_beam.reset();
    });
    layout_copies_.clear();
    layout_copy_sources_.clear();
    output_.stave_sharing_states.clear();
    output_.suspended_shared_parts.clear();
    output_.suppressed_shared_spanners.clear();
    {
        BoolGuard guard(suppress_shape_prune_, true);
        // Systems unlink their borrowers while pages and source owners are alive.
        muse::delete_all(output_.systems);
        output_.systems.clear();
        muse::delete_all(output_.beams);
        output_.beams.clear();
        retire_shared_auxiliary_output();
        muse::delete_all(output_.pages);
        output_.pages.clear();
    }
}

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
    const auto it = std::ranges::find_if(stores, [&](const auto &store) { return store->score() == &score; });
    if (it == stores.end()) return loia::nullopt;
    auto result = loia::move(*it);
    stores.erase(it);
    return result;
}

void ScoreRenderer::release_layout_data_store(Score &score) {
    auto scratch = take_layout_data_store(score);
    if (auto *store = score.layout_data_store()) store->detach_score();
}
} // namespace mu::engraving::rendering::score
