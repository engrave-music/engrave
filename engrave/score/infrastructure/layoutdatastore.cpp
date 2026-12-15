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
thread_local rendering::score::LayoutDataStore *active_pass = nullptr;
} // namespace

ScopedLayoutAllocation::ScopedLayoutAllocation(const Score *score) noexcept : previous_(allocation_store) {
    if (score) allocation_store = score->layout_data_store();
}

ScopedLayoutAllocation::ScopedLayoutAllocation(Store &store) noexcept : previous_(loia::exchange(allocation_store, &store)) {}

ScopedLayoutAllocation::~ScopedLayoutAllocation() noexcept { allocation_store = previous_; }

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

void LayoutDataStore::note_shape_written() noexcept {
    all_shapes_cleared_ = false;
    if (!retired_measures_.empty()) retired_measures_.clear();
}

loia::usize LayoutDataStore::size() const { return total_size_; }

auto *LayoutDataStore::lookup(this auto &self, const EngravingItem &item) noexcept {
    const DomId id = item.dom_id();
    if (!id) {
        auto it = self.unpooled_.find(&item);
        return it == self.unpooled_.end() ? nullptr : &it->second;
    }
    auto &entries = self.tables_[id.is_layout_pool()][static_cast<loia::u8>(id.type())];
    if (id.index() < entries.size()) {
        auto &entry = entries[id.index()];
        if (entry.generation == id.generation() && entry.data && entry.data->item_ == &item) return &entry;
    }
    return static_cast<decltype(&entries[0])>(nullptr);
}

const ItemLayoutData *LayoutDataStore::find(const EngravingItem &item) const {
    const auto *entry = lookup(item);
    return entry ? entry->data : nullptr;
}

ItemLayoutData *LayoutDataStore::mut_data(const EngravingItem &item) {
    LOIA_DEBUG_ASSERT(!EngravingObject::is_checkpoint_copy_active());
    if (auto *entry = lookup(item)) {
        entry->data->mark_needs_completion();
        return entry->data;
    }
    if (!score_ || item.score() != score_ || score_->layout_data_store() != this)
        loia::panic("layout payload requires the item's bound store");
    const auto id = item.dom_id();
    if (id) {
        auto &entries = tables_[id.is_layout_pool()][static_cast<loia::u8>(id.type())];
        if (entries.size() <= id.index()) entries.resize(id.index() + 1);
        if (entries[id.index()].data) loia::panic("unretired layout slot");
    }
    return LayoutDataTypes::dispatch(item.type(), [&]<typename Data>() -> ItemLayoutData * {
        const auto [slot, data] = records_->pool<Data>().emplace(&item);
        data->item_ = &item;
        if constexpr (loia::is_same_v<Data, Segment::LayoutData>)
            data->shapes.resize(to_segment(&item)->ntracks() / ::engrave::score::voices);
        auto &entry = id ? tables_[id.is_layout_pool()][static_cast<loia::u8>(id.type())][id.index()] : unpooled_[&item];
        entry = {data, slot, id.generation()};
        ++total_size_;
        return data;
    });
}

void LayoutDataStore::retire_lyrics_line(LyricsLine *&line) {
    if (!line) return;
    engrave::base::remove(output_.lyrics_lines, line);
    delete loia::exchange(line, nullptr);
}

void LayoutDataStore::erase(const EngravingItem &item) {
    const auto *entry = lookup(item);
    if (!entry) return;
    const auto [payload, slot, generation] = *entry;
    if (!clearing_) {
        if (item.is_spanner()) {
            clear_spanner_segment_skylines(*to_spanner(&item));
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
    for (auto *origin : payload->sharing_links.origin_items) origin->mut_sharing_links().shared_item = nullptr;

    LayoutDataTypes::dispatch(item.type(), [&]<typename Data>() {
        auto &pool = records_->pool<Data>();
        auto *data = pool.detach(slot);
        --total_size_;
        // Unpublish before a recursive destructor can recycle either identity.
        if (item.dom_id())
            *lookup(item) = {};
        else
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
    records_->release_all_chunks();
    for (auto &table : tables_)
        for (auto &row : table) row = {};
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
        score_->invalidate_layout(Fraction(0, 1), Fraction(-1, 1));
    }
    discard_score_output();
    drain_records();
    layout_dom_pool_->release_all_empty_chunks();
}

static void clear_output_anchors(Score &score, const Measure *measure = nullptr) {
    const auto retired = [&](const EngravingItem *item) {
        return item && !source_object(*item) && (!measure || enclosing_measure_by_ownership(*item) == measure);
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

void LayoutDataStore::clear_spanner_segment_skylines(const Spanner &spanner) {
    if (!has_borrower_containers()) return;
    const auto invalidate_system = [&](System &sys) {
        if (is_layout_locked() || !score_ || !Score::is_alive(score_)) return;
        if (auto *first = sys.first_measure()) {
            auto *last = sys.last_measure();
            score_->invalidate_layout(first->tick(), last ? last->end_tick() : first->end_tick());
        } else {
            score_->invalidate_layout(Fraction(0, 1), Fraction(-1, 1));
        }
    };
    loia::Vec<System *> affected;
    const auto add_system = [&](System *sys) {
        if (sys && !engrave::base::contains(affected, sys)) affected.push_back(sys);
    };
    const auto &sp = spanner;
    if (sp.has_layout_data()) {
        if (sp.is_slur_tie()) {
            for (const auto &seg : mut_data(static_cast<const SlurTie &>(sp))->slur_segments) add_system(seg.system);
        } else if (sp.is_s_line() || sp.is_lyrics_line()) {
            const auto &line = static_cast<const SLine &>(sp);
            const loia::usize n = line.raw_value_line_segment_count();
            for (loia::usize i = 0; i < n; ++i) {
                if (const auto *seg = line.raw_value_line_segment_at(i)) add_system(seg->system);
            }
            if (sp.is_text_line_base()) {
                auto &segs = mut_data(static_cast<const TextLineBase &>(sp))->segments;
                for (loia::u32 i = 0; i < static_cast<loia::u32>(segs.size()); ++i) {
                    clear_snap_peer_links(SnapNode{&sp, i}, segs[i].snapped_before, segs[i].snapped_after);
                }
            }
            if (sp.is_guitar_bend()) {
                for (const auto &hseg : mut_data(static_cast<const GuitarBend &>(sp))->hold_segments) add_system(hseg.system);
            }
        }
    }
    if (!affected.empty()) {
        for (System *sys : affected) {
            sys->remove_spanner_refs(&sp);
            for (auto *staff : sys->staves()) staff->skyline().clear();
            invalidate_system(*sys);
        }
        return;
    }
    const auto skyline_mentions = [&](const System &sys) {
        for (const auto *staff : sys.staves()) {
            for (const ShapeElement &el : staff->skyline().north().elements()) {
                if (el.item() == &sp) return true;
            }
            for (const ShapeElement &el : staff->skyline().south().elements()) {
                if (el.item() == &sp) return true;
            }
        }
        return false;
    };
    const auto scrub_system = [&](System &sys) {
        const loia::usize before = sys.segment_refs().size();
        sys.remove_spanner_refs(&sp);
        if (sys.segment_refs().size() != before || (!all_shapes_cleared_ && skyline_mentions(sys))) {
            for (auto *staff : sys.staves()) staff->skyline().clear();
            invalidate_system(sys);
        }
    };
    records_->pool<System::LayoutData>().for_each_live([&](const EngravingItem &owner, System::LayoutData &) {
        if (auto *sys = score_->resolve(DomHandle<System>{owner.dom_id()})) scrub_system(*sys);
    });
    for (auto *sys : output_.systems) {
        if (!sys->has_layout_data()) scrub_system(*sys);
    }
}

void LayoutDataStore::retire_spanner_refs(const Spanner &spanner) {
    if (clearing_) return;
    clear_spanner_segment_skylines(spanner);
    if ((spanner.is_guitar_bend() || spanner.is_laissez_vib()) && !all_shapes_cleared_ && has_borrower_containers()) {
        loia::Vec<const Measure *> affected_measures;
        const auto record_measure = [&](const EngravingItem *item) {
            if (!item) return;
            if (const Measure *m = enclosing_measure_by_ownership(*item); m && !engrave::base::contains(affected_measures, m)) {
                affected_measures.push_back(m);
            }
        };
        record_measure(spanner.start_element());
        record_measure(spanner.end_element());
        record_measure(spanner.ownership_parent_item());
        const auto has_ref = [&](const Shape &s) {
            for (const ShapeElement &el : s.elements()) {
                if (el.item() == &spanner) return true;
            }
            return false;
        };
        records_->pool<Note::LayoutData>().for_each_live([&](const EngravingItem &owner, Note::LayoutData &data) {
            if (data.has_shape_ && has_ref(data.shape_)) {
                data.clear_shape();
                record_measure(&owner);
            }
        });
        records_->pool<Chord::LayoutData>().for_each_live([&](const EngravingItem &owner, Chord::LayoutData &data) {
            if (data.has_shape_ && has_ref(data.shape_)) {
                data.clear_shape();
                record_measure(&owner);
            }
        });
        records_->pool<Segment::LayoutData>().for_each_live([&](const EngravingItem &owner, Segment::LayoutData &data) {
            for (const Shape &s : data.shapes) {
                if (has_ref(s)) {
                    data.clear_shapes();
                    record_measure(&owner);
                    break;
                }
            }
        });
        for (const Measure *m : affected_measures) {
            retire_measure_borrowers(*m);
        }
    }
    const SpannerId retired_id{spanner.dom_id()};
    const auto is_retired = [retired_id](SpannerId id) noexcept { return id == retired_id; };
    records_->pool<Chord::LayoutData>().for_each_live([&](const EngravingItem &owner, Chord::LayoutData &) {
        if (auto *chord = score_->resolve(ChordId{owner.dom_id()})) chord->remove_spanner_borrowers(is_retired);
    });
    for_each_score_chord(score_, [&](Chord &chord) {
        if (!find(chord)) chord.remove_spanner_borrowers(is_retired);
    });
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

void LayoutDataStore::retire_measure_borrowers(const Measure &measure) {
    if (clearing_ || !score_) return;
    clear_output_anchors(*score_, &measure);
    if (!all_shapes_cleared_ && retired_measures_.insert(&measure).second) {
        for (Segment *seg = measure.first(); seg; seg = seg->next()) seg->clear_shapes();
        const auto *data = static_cast<const Measure::LayoutData *>(find(measure));
        if (data) {
            for (auto *seg : data->segments) {
                if (seg) seg->clear_shapes();
            }
        }
        if (auto *system = data ? data->system : nullptr) {
            for (auto *staff : system->staves()) staff->skyline().clear();
            records_->pool<Segment::LayoutData>().for_each_live([&](const EngravingItem &owner, Segment::LayoutData &data) {
                if (const auto *m = to_segment(&owner)->measure()) {
                    const auto *other = static_cast<const Measure::LayoutData *>(find(*m));
                    if (other && other->system == system) data.clear_shapes();
                }
            });
        }
        records_->for_each_live([&](const EngravingItem &owner, ItemLayoutData &data) {
            if (data.is_set_shape() && enclosing_measure_by_ownership(owner) == &measure) data.clear_shape();
        });
    }
    if (is_layout_locked()) return;
    retire_shared_auxiliary_output();
    // An edit can delete a source node together with its generated children
    // before the next pass. Rebuild every system whose borrowed views we cleared.
    if (const auto *data = static_cast<const Measure::LayoutData *>(find(measure)); data && data->system) {
        auto *system = data->system;
        if (auto *first = system->first_measure()) {
            auto *last = system->last_measure();
            score_->invalidate_layout(first->tick(), last ? last->end_tick() : first->end_tick());
        }
    }
}

loia::Vec<Spanner *> LayoutDataStore::rendered_spanners(int first_tick, int last_tick) const {
    loia::Vec<Spanner *> result;
    for (auto interval : score_->spanner_map().find_overlapping(first_tick, last_tick)) {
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

void LayoutDataStore::retire_shared_auxiliary_output() {
    auto shared_spanners = loia::move(output_.shared_spanners);
    output_.shared_spanners.clear();
    auto shared_tuplets = loia::move(output_.shared_tuplets);
    output_.shared_tuplets.clear();
    if (shared_spanners.empty() && shared_tuplets.empty()) return;

    // Auxiliary output may span systems beyond the edited measure.
    for (auto *system : output_.systems)
        for (auto *staff : system->staves()) staff->skyline().clear();
    if (!clearing_ && !is_layout_locked() && score_ && Score::is_alive(score_)) {
        score_->invalidate_layout(Fraction(0, 1), Fraction(-1, 1));
    }
    const loia::HashSet<const EngravingItem *> retired(shared_spanners.begin(), shared_spanners.end());
    records_->pool<Segment::LayoutData>().for_each_live([](const EngravingItem &, Segment::LayoutData &data) { data.clear_shapes(); });
    // A range pass can retain display chords/notes after their shared spanners are retired.
    if (!retired.empty()) {
        loia::HashSet<SpannerId> retired_ids;
        retired_ids.reserve(shared_spanners.size());
        for (const Spanner *sp : shared_spanners) {
            if (sp && !sp->dom_id().is_null()) retired_ids.insert(SpannerId{sp->dom_id()});
        }
        const auto is_retired = [&retired_ids](SpannerId id) noexcept { return retired_ids.contains(id); };
        records_->pool<Chord::LayoutData>().for_each_live([&](const EngravingItem &owner, Chord::LayoutData &) {
            if (auto *chord = score_->resolve(ChordId{owner.dom_id()})) chord->remove_spanner_borrowers(is_retired);
        });
        for_each_score_chord(score_, [&](Chord &chord) {
            if (!find(chord)) chord.remove_spanner_borrowers(is_retired);
        });
        const bool has_note_shape_spanner = loia::any_of(shared_spanners.begin(), shared_spanners.end(),
                                                         [](const Spanner *s) { return s->is_guitar_bend() || s->is_laissez_vib(); });
        if (has_note_shape_spanner && !all_shapes_cleared_) {
            const auto has_retired_ref = [&](const Shape &s) {
                for (const ShapeElement &el : s.elements()) {
                    if (el.item() && retired.contains(el.item())) return true;
                }
                return false;
            };
            records_->pool<Note::LayoutData>().for_each_live([&](const EngravingItem &, Note::LayoutData &data) {
                if (data.has_shape_ && has_retired_ref(data.shape_)) data.clear_shape();
            });
            records_->pool<Chord::LayoutData>().for_each_live([&](const EngravingItem &, Chord::LayoutData &data) {
                if (data.has_shape_ && has_retired_ref(data.shape_)) data.clear_shape();
            });
        }
    }
    // Note borrowers must be detached while the display notes are still alive.
    for (auto *spanner : shared_spanners) {
        if (auto *parent = spanner->ownership_parent_item(); parent && parent->is_note()) parent->remove(spanner);
    }
    {
        BoolGuard guard(clearing_, true);
        engrave::base::delete_all(shared_spanners);
        engrave::base::delete_all(shared_tuplets);
    }
}

void LayoutDataStore::discard_score_output() {
    // Clear every cached shape and mask before any layout-owned item or shared spanner is freed.
    records_->for_each_live([](const EngravingItem &, ItemLayoutData &data) {
        data.clear_shape();
        data.clear_mask();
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
        // Systems unlink their borrowers while pages and source owners are alive.
        engrave::base::delete_all(output_.systems);
        output_.systems.clear();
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
