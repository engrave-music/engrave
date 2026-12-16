module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.render;
import engrave.score.editing;

/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

using namespace engrave::score;

namespace engrave::score {

Segment *ChordRest::segment() const noexcept {
    const ObjectId p = parent_id();
    if (p.type() == ElementType::SEGMENT) {
        return resolve_dom_handle(score_, DomHandle<Segment>{p.id});
    }
    if (is_chord()) {
        EngravingObject *e = ownership_parent();
        for (; e && !e->is_segment(); e = e->ownership_parent()) {}
        return to_segment(e);
    }
    return nullptr;
}

const loia::Vec<ChordRest::JianpuDurationLineData> &ChordRest::jianpu_duration_lines() const {
    static const loia::Vec<JianpuDurationLineData> empty;
    return has_layout_data() ? ldata()->jianpu_duration_lines.read() : empty;
}

ChordRest::ChordRest(const ElementType &type, DummyParentOr<Segment> parent) : DurationElement(type, parent) {
    staff_move_ = 0;
    beam_mode_ = BeamMode::AUTO;
    is_small_ = false;
    cross_measure_ = CrossMeasure::UNKNOWN;
}

ChordRest::ChordRest(const ChordRest &cr, bool link) : ChordRest(cr.type(), cr, link) {}

ChordRest::ChordRest(ElementType type, const ChordRest &cr, bool link) : DurationElement(type, cr, link) {
    duration_type_ = cr.duration_type_;
    staff_move_ = cr.staff_move_;

    beam_mode_ = cr.beam_mode_;
    is_small_ = cr.is_small_;
    cross_measure_ = cr.cross_measure_;

    if (is_tx_snapshot_active()) {
        beam_ = cr.beam_;
        lyrics_ = cr.lyrics_;
        el_ = cr.el_;
        cross_measure_t_dur_ = cr.cross_measure_t_dur_;
        stored_staff_move_ = cr.stored_staff_move_;
        return;
    }

    for (Lyrics *l : cr.lyrics()) { // make deep copy
        Lyrics *nl = Factory::copy_lyrics(score(), *l);
        if (link) {
            nl->link_to(l);
        }
        nl->set_ownership_parent(this);
        nl->set_track(track());
        LOIA_DEBUG_ASSERT(!nl->dom_id().is_null());
        lyrics_.push_back(EngravingObject::dom_handle(nl));
    }
}

void ChordRest::unlink_tracked_impl() {
    before_write();
    DurationElement::unlink_tracked_impl();
    for (Lyrics *l : lyrics()) {
        if (l) l->unlink_tracked();
    }
}

void ChordRest::add_el(EngravingItem *e) {
    before_write();
    LOIA_DEBUG_ASSERT(e && !e->dom_id().is_null());
    el_.push_back(EngravingObject::dom_handle(e));
    source_child_added(*this, e);
}

bool ChordRest::remove_el(EngravingItem *e) {
    before_write();
    if (!e || e->dom_id().is_null() || !engrave::base::remove(el_, EngravingObject::dom_handle(e))) {
        return false;
    }
    source_child_removed(*this, e);
    return true;
}

void ChordRest::delete_all_els() {
    before_write();
    loia::Vec<ItemId> owned = loia::move(el_);
    el_.clear();
    for (ItemId id : owned) {
        delete resolve(id);
    }
}

void ChordRest::delete_all_lyrics() {
    before_write();
    loia::Vec<LyricsId> owned = loia::move(lyrics_);
    lyrics_.clear();
    for (LyricsId lid : owned) {
        delete resolve(lid);
    }
}

loia::Vec<Lyrics *> ChordRest::take_lyrics() {
    before_write();
    loia::Vec<Lyrics *> taken = lyrics().to_vec();
    lyrics_.clear();
    return taken;
}

ChordRest::~ChordRest() {
    Beam *authored = resolve(beam_);
    detach_rendered_beam();
    delete_all_lyrics();
    delete_all_els();

    if (authored) {
        authored->remove_element_id(dom_handle<ChordRest>());
        if (authored->empty() && score() && Score::is_alive(score())) {
            source_child_removed(*score(), authored);
            if (!authored->generated() && !authored->is_layout_owned() && score()->master_score() &&
                Score::is_alive(score()->master_score()) && score()->master_score()->mutation_session()) {
                auto *master = score()->master_score();
                master->mutation_session()->retire_source(*authored);
            }
        }
    }
    beam_ = {};
}

void ChordRest::detach_rendered_beam(rendering::score::LayoutDataStore &store) const {
    const auto *ld = store.find(*this);
    if (!ld) return;
    if (const Beam *beam = ld->rendered_beam.value_or(static_cast<const Beam *>(authored_beam()))) {
        auto *beam_ld = store.mut_data(*beam);
        if (!beam_ld->members) {
            loia::remove_cvref_t<decltype(*beam_ld->members)> resolved;
            resolved.reserve(beam->element_ids().size());
            for (ChordRestId id : beam->element_ids()) {
                if (ChordRest *cr = resolve(id)) {
                    resolved.push_back(cr);
                }
            }
            beam_ld->members = loia::move(resolved);
        }
        engrave::base::remove(*beam_ld->members, this);
        store.mut_data(*this)->rendered_beam = nullptr;
        clear_beamlet(store);
    }
}

void ChordRest::detach_rendered_beam() {
    if (!has_layout_data()) return;
    detach_rendered_beam(ensure_layout_store());
}

const Beam *ChordRest::beam() const {
    if (measure() && measure()->stemless(staff_idx())) return nullptr;
    const Beam *authored = resolve(beam_);
    return is_layout_data_current() ? ldata()->rendered_beam.value_or(authored) : authored;
}

double ChordRest::up_pos() const { return is_chord() ? to_chord(this)->up_pos_impl() : to_rest(this)->up_pos_impl(); }

double ChordRest::down_pos() const { return is_chord() ? to_chord(this)->down_pos_impl() : to_rest(this)->down_pos_impl(); }

double ChordRest::right_edge() const { return is_chord() ? to_chord(this)->right_edge_impl() : to_rest(this)->right_edge_impl(); }

double ChordRest::intrinsic_mag() const { return is_chord() ? to_chord(this)->intrinsic_mag_impl() : to_rest(this)->intrinsic_mag_impl(); }

void ChordRest::set_beam(Beam *b) {
    before_write();
    beam_ = EngravingObject::dom_handle(b);
}

void ChordRest::set_beamlet(loia::Optional<BeamletRef> ref, rendering::score::LayoutDataStore &store) const {
    const bool has_ref = ref && ref->beam;
    if (has_ref || store.find(*this)) store.mut_data(*this)->beamlet = has_ref ? ref : loia::nullopt;
}

void ChordRest::set_beamlet(loia::Optional<BeamletRef> ref) {
    const bool has_ref = ref && ref->beam;
    if (has_ref || has_layout_data()) set_beamlet(ref, ensure_layout_store());
}

const BeamSegment *ChordRest::beamlet() const {
    if (!is_layout_data_current()) return nullptr;
    const auto &ref = ldata()->beamlet;
    if (!ref || !ref->beam || !ref->beam->is_layout_data_current()) return nullptr;
    const auto &segments = ref->beam->beam_segments();
    return ref->index < segments.size() ? &segments[ref->index] : nullptr;
}

void ChordRest::set_duration_type(DurationType t) {
    before_write();
    if (is_rest()) record_rhythm_write(*this);
    duration_type_.set_type(t);
    cross_measure_ = CrossMeasure::UNKNOWN;
}

void ChordRest::set_duration_type(const Fraction &ticks) {
    before_write();
    if (is_rest()) record_rhythm_write(*this);
    duration_type_.set_val(ticks.ticks());
    cross_measure_ = CrossMeasure::UNKNOWN;
}

void ChordRest::set_duration_type(TDuration v) {
    before_write();
    if (is_rest()) record_rhythm_write(*this);
    duration_type_ = v;
    cross_measure_ = CrossMeasure::UNKNOWN;
}

void ChordRest::add_impl(EngravingItem *e) {
    before_write();
    e->set_ownership_parent(this);
    e->set_track(track());
    switch (e->type()) {
        case ElementType::ARTICULATION: // for backward compatibility
            LOGD("ChordRest::add: unknown element %s", e->type_name());
            break;
        case ElementType::LYRICS: {
            Lyrics *l = to_lyrics(e);
            LOIA_DEBUG_ASSERT(!l->dom_id().is_null());
            lyrics_.push_back(EngravingObject::dom_handle(l));
            source_child_added(*this, e);
            e->added();
            break;
        }
        default: EngravingItem::add_impl(e); break;
    }
}

void ChordRest::remove_impl(EngravingItem *e) {
    before_write();
    switch (e->type()) {
        case ElementType::LYRICS: {
            Lyrics *l = to_lyrics(e);
            l->remove_from_score();
            auto i = loia::find(lyrics_.begin(), lyrics_.end(), EngravingObject::dom_handle(l));
            if (i != lyrics_.end()) {
                lyrics_.erase(i);
                source_child_removed(*this, e);
                e->removed();
            } else {
                LOGD("ChordRest::remove: %s %p not found", e->type_name(), e);
            }
        } break;
        default: EngravingItem::remove_impl(e);
    }
}

///   Remove ChordRest from beam, delete beam if empty.
///   \param beamed - if the chordrest is beamed (will get
///                   a (new) beam)

void ChordRest::remove_delete_beam(bool /*beamed*/) {
    before_write();
    clear_beamlet();
    if (Beam *b = resolve(beam_)) {
        b->remove(this);
        if (b->empty()) score()->remove_element_tracked(b);
    }
    // Beam membership may be stale between edits. Stems/hooks are display
    // children and are rebuilt by layout, never by a semantic edit.
    trigger_layout();
}

void ChordRest::replace_beam(Beam *new_beam) {
    before_write();
    if (resolve(beam_) == new_beam) {
        return;
    }
    remove_delete_beam(true);
    new_beam->add(this);
}

Slur *ChordRest::slur(const ChordRest *second_chord_rest) const {
    if (second_chord_rest == nullptr) {
        ChordRestNavigateOptions options;
        options.disable_over_repeats = true;
        second_chord_rest = Navigation::next_chord_rest(this, options);
    }
    int current_tick = tick().ticks();
    Slur *result = nullptr;
    for (auto it : score_->spanner_map().find_overlapping(current_tick, current_tick + 1)) {
        Spanner *spanner = it.value;
        if (!spanner->is_slur()) {
            continue;
        }
        Slur *slur = to_slur(spanner);
        if (slur->start_element() == this && slur->end_element() == second_chord_rest) {
            if (slur->slur_direction() == DirectionV::AUTO) {
                return slur;
            }
            result = slur;
        }
    }
    return result;
}

void ChordRest::change_property_impl(Pid id, const PropertyValue &new_value, PropertyFlags ps) {
    before_write();
    if (id == Pid::BEAM_MODE) {
        if (is_chord() && duration_type_.hooks() == 0) {
            const StaffType *tab = staff_type();
            if (!tab || !tab->is_tab_staff() || !tab->gen_durations()) {
                return;
            }
        }
        BeamMode new_beam_mode = new_value.value<BeamMode>();
        if ((new_beam_mode == BeamMode::BEGIN16 && duration_type_.hooks() < 2) ||
            (new_beam_mode == BeamMode::BEGIN32 && duration_type_.hooks() < 3)) {
            return;
        }
    }

    EngravingItem::change_property_impl(id, new_value, ps);
}

void ChordRest::local_spatium_changed_impl(double old_value, double new_value) {
    DurationElement::local_spatium_changed_impl(old_value, new_value);
    for (EngravingItem *e : lyrics()) {
        e->local_spatium_changed(old_value, new_value);
    }
    for (EngravingItem *e : el()) {
        e->local_spatium_changed(old_value, new_value);
    }
}

PropertyValue ChordRest::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::SMALL: return PropertyValue::from_value(is_small());
        case Pid::BEAM_MODE: return beam_mode();
        case Pid::STAFF_MOVE: return authored_staff_move();
        case Pid::DURATION_TYPE_WITH_DOTS: return actual_duration_type().type_with_dots();
        default: return DurationElement::get_property_impl(property_id);
    }
}

bool ChordRest::set_property_impl(Pid property_id, const PropertyValue &v) {
    before_write();
    switch (property_id) {
        case Pid::SMALL: set_small(v.to_bool()); break;
        case Pid::BEAM_MODE: set_beam_mode(v.value<BeamMode>()); break;
        case Pid::STAFF_MOVE: set_staff_move(v.to_int()); break;
        case Pid::VISIBLE:
            set_visible(v.to_bool());
            measure()->check_multi_voices(staff_idx());
            break;
        case Pid::DURATION_TYPE_WITH_DOTS: set_duration_type(v.value<DurationTypeWithDots>()); break;
        default: return DurationElement::set_property_impl(property_id, v);
    }
    trigger_layout();
    return true;
}

PropertyValue ChordRest::property_default_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::SMALL: return false;
        case Pid::BEAM_MODE: return BeamMode::AUTO;
        case Pid::STAFF_MOVE: return 0;
        default: return DurationElement::property_default_impl(property_id);
    }
    // Prevent unreachable code warning
    // triggerLayout();
}

bool ChordRest::is_grace() const { return is_chord() && to_chord(this)->is_grace(); }

bool ChordRest::is_grace_before() const {
    return is_chord() && (to_chord(this)->note_type() &
                          (NoteType::ACCIACCATURA | NoteType::APPOGGIATURA | NoteType::GRACE4 | NoteType::GRACE16 | NoteType::GRACE32));
}

bool ChordRest::is_grace_after() const {
    return is_chord() && (to_chord(this)->note_type() & (NoteType::GRACE8_AFTER | NoteType::GRACE16_AFTER | NoteType::GRACE32_AFTER));
}

//   hasBreathMark - determine if chordrest has breath-mark
Breath *ChordRest::has_breath_mark() const {
    Segment *s = measure()->find_segment(SegmentType::BREATH, end_tick());
    return s ? to_breath(s->element(track())) : nullptr;
}

//    returns first segment at tick CR->tick + CR->actualTicks
//    of given types

Segment *ChordRest::next_segment_after_cr(SegmentType types) const {
    Fraction end = tick() + actual_ticks();
    for (Segment *s = segment()->next1_mm(types); s; s = s->next1_mm(types)) {
        if (s->tick() >= end) {
            return s;
        }
    }
    return nullptr;
}

void ChordRest::set_track_impl(track_idx_t val) {
    before_write();
    EngravingItem::set_track_impl(val);
    process_siblings([val](EngravingItem *e) { e->set_track(val); });
}

void ChordRest::set_score_impl(Score *s) {
    Score *old_score = this->score();
    Score *resolver = old_score ? old_score : s;
    Beam *b = resolve_dom_handle(resolver, beam_);
    Tuplet *t = tuplet();
    EngravingItem::set_score_impl(s);
    if (b) {
        b->set_score(s);
    }
    for (LyricsId lid : lyrics_) {
        if (Lyrics *l = resolve_dom_handle(resolver, lid)) {
            l->set_score(s);
        }
    }
    if (t) {
        t->set_score(s);
    }
    for (ItemId id : el_) {
        if (EngravingItem *e = resolve_dom_handle(resolver, id)) {
            e->set_score(s);
        }
    }
}

void ChordRest::process_siblings(loia::FnRef<void(EngravingItem *)> func) {
    if (Beam *b = resolve(beam_)) {
        func(b);
    }
    for (Lyrics *l : lyrics()) {
        if (l) func(l);
    }
    if (Tuplet *t = tuplet()) {
        func(t);
    }
    for (EngravingItem *e : el()) {
        if (e) func(e);
    }
}

void ChordRest::scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const {
    const bool source_only = LayoutReadBarrier::active();
    const Beam *view = source_only ? authored_beam() : beam();
    if (view) {
        const ChordRest *first = nullptr;
        if (source_only) {
            const auto members = view->elements();
            if (!members.empty()) first = members.front();
        } else {
            const auto members = view->rendered_elements();
            if (!members.empty()) first = members.front();
        }
        if (first == this) {
            view->scan_elements(func);
        }
    }
    for (Lyrics *l : lyrics()) {
        if (l) l->scan_elements(func);
    }
    const DurationElement *de = this;
    while (Tuplet *t = de->tuplet()) {
        const auto els = t->elements();
        if (els.empty() || els.front() != de) {
            break;
        }
        t->scan_elements(func);
        de = t;
    }
}

bool ChordRest::is_melisma_end() const { return ldata()->melisma_end; }

void ChordRest::set_melisma_end(bool v, rendering::score::LayoutDataStore &store) const {
    store.mut_data(*this)->melisma_end = v;
    // TODO: don't take "false" at face value
    // check to see if some other melisma ends here,
    // in which case we can leave this set to true
    // for now, rely on the fact that we'll generate the value correctly on layout
}

void ChordRest::set_melisma_end(bool v) { set_melisma_end(v, ensure_layout_store()); }

Lyrics *ChordRest::lyrics(int verse) const {
    for (Lyrics *l : lyrics()) {
        if (l && l->verse() == verse) {
            return l;
        }
    }
    return 0;
}

Lyrics *ChordRest::lyrics(int verse, PlacementV p) const {
    for (Lyrics *l : lyrics()) {
        if (l && l->placement() == p && l->verse() == verse) {
            return l;
        }
    }
    return 0;
}

//    return last verse number (starting from 0)
//    return -1 if there are no lyrics;

int ChordRest::last_verse(PlacementV p) const {
    int last_verse = -1;

    for (Lyrics *l : lyrics()) {
        if (l && l->placement() == p && l->verse() > last_verse) {
            last_verse = l->verse();
        }
    }

    return last_verse;
}

//    - this is normally called after cloning a chord to tie a note over the barline
//    - there is no special undo handling; the assumption is that undo will simply remove the cloned chord
//    - two note tremolos are converted into simple notes
//    - single note tremolos are optionally retained

void ChordRest::remove_markings(bool keep_tremolo) {
    before_write();
    if (is_chord()) {
        to_chord(this)->remove_markings_impl(keep_tremolo);
    }
    delete_all_els();
    delete_all_lyrics();
}

bool ChordRest::is_before_impl(const EngravingItem *o) const {
    if (!o || this == o) {
        return false;
    }

    const ChordRest *other_cr = nullptr;
    if (o->is_chord_rest()) {
        other_cr = to_chord_rest(o);
    } else if (o->is_note()) {
        other_cr = to_note(o)->chord();
    }

    if (!other_cr) {
        return EngravingItem::is_before_impl(o);
    }

    Fraction this_tick = tick();
    Fraction other_tick = other_cr->tick();
    if (this_tick != other_tick) {
        return this_tick < other_tick;
    }

    bool this_is_grace_before = is_grace_before();
    bool other_is_grace_before = other_cr->is_grace_before();
    if (this_is_grace_before != other_is_grace_before) {
        return this_is_grace_before;
    } else if (this_is_grace_before) {
        return to_chord(this)->grace_index() < to_chord(other_cr)->grace_index();
    }

    bool this_is_grace_after = is_grace_after();
    bool other_is_grace_after = other_cr->is_grace_after();
    if (this_is_grace_after != other_is_grace_after) {
        return !this_is_grace_after;
    } else if (this_is_grace_after) {
        return to_chord(this)->grace_index() > to_chord(other_cr)->grace_index();
    }

    return false;
}

bool ChordRest::is_below_cross_beam(const BeamBase *beam_base) const { return staff_move() >= beam_base->cross_staff_idx(); }

void ChordRest::check_staff_move_validity(rendering::score::LayoutDataStore &store) const {
    if (!staff()) {
        return;
    }
    const int candidate_move = staff_move_ ? staff_move_ : stored_staff_move_;
    const staff_idx_t idx = staff_idx() + candidate_move;
    const Staff *base_staff = staff();
    const StaffType *base_staff_type = base_staff->staff_type_for_element(this);
    const Staff *target_staff = score()->staff(idx);
    const StaffType *target_staff_type = target_staff ? target_staff->staff_type_for_element(this) : nullptr;
    // check that destination staff makes sense
    const TrackRange track_range = part()->track_range();
    staff_idx_t min_staff = track2staff(track_range.start_track);
    staff_idx_t max_staff = track2staff(track_range.end_track);
    bool is_destination_valid = target_staff && target_staff->visible() && idx >= min_staff && idx < max_staff &&
                                target_staff_type->group() == base_staff_type->group() &&
                                target_staff->is_linked() == base_staff->is_linked();
    if (!is_destination_valid) {
        LOGD("staffMove out of scope %zu + %d min %zu max %zu", staff_idx(), candidate_move, min_staff, max_staff);
        auto *ld = store.mut_data(*this);
        ld->effective_staff_move = 0;
        ld->has_effective_staff_move = true;
    } else if (candidate_move != staff_move_) {
        auto *ld = store.mut_data(*this);
        ld->effective_staff_move = static_cast<loia::i16>(candidate_move);
        ld->has_effective_staff_move = true;
    } else if (store.find(*this)) {
        auto *ld = store.mut_data(*this);
        ld->effective_staff_move = 0;
        ld->has_effective_staff_move = false;
    }
}

void ChordRest::check_staff_move_validity() {
    if (!staff()) {
        return;
    }
    if (score() && score()->is_layout_locked()) {
        check_staff_move_validity(ensure_layout_store());
        return;
    }
    const int candidate_move = staff_move_ ? staff_move_ : stored_staff_move_;
    const staff_idx_t idx = staff_idx() + candidate_move;
    const Staff *base_staff = staff();
    const StaffType *base_staff_type = base_staff->staff_type_for_element(this);
    const Staff *target_staff = score()->staff(idx);
    const StaffType *target_staff_type = target_staff ? target_staff->staff_type_for_element(this) : nullptr;
    // check that destination staff makes sense
    const TrackRange track_range = part()->track_range();
    staff_idx_t min_staff = track2staff(track_range.start_track);
    staff_idx_t max_staff = track2staff(track_range.end_track);
    bool is_destination_valid = target_staff && target_staff->visible() && idx >= min_staff && idx < max_staff &&
                                target_staff_type->group() == base_staff_type->group() &&
                                target_staff->is_linked() == base_staff->is_linked();
    if (!is_destination_valid) {
        LOGD("staffMove out of scope %zu + %d min %zu max %zu", staff_idx(), staff_move_, min_staff, max_staff);
        // If destination staff is invalid, reset to base staff
        if (staff_move_) {
            // Remember the intended staff move, so it can be re-applied if
            // destination staff becomes valid (e.g. unihidden)
            stored_staff_move_ = staff_move_;
        }
        set_staff_move(0);
    } else if (!staff_move_ && stored_staff_move_) {
        set_staff_move(stored_staff_move_);
        stored_staff_move_ = 0;
    }

    if (is_destination_valid) {
        // Move valid, clear stored move
        stored_staff_move_ = 0;
    }
}

bool ChordRest::has_following_jump_item() const {
    const Segment *seg = segment();
    const Measure *measure = seg ? seg->measure() : nullptr;
    if (!measure) {
        return false;
    }

    if (end_tick() != measure->end_tick()) {
        return false;
    }

    loia::Vec<const Measure *> following_repeat_measures = find_following_repeat_measures(measure, false);

    return !following_repeat_measures.empty();
}

bool ChordRest::has_preceding_jump_item() const {
    const Segment *seg = segment();
    const Measure *measure = seg->measure();

    if (tick() != measure->tick()) {
        return false;
    }

    loia::Vec<const Measure *> preceding_repeat_measures = find_previous_repeat_measures(measure);

    return !preceding_repeat_measures.empty();
}
} // namespace engrave::score
