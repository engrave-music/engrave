module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

module engrave.score.dom:impl_spanner;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :infra_style;
import :infra_rhythm;
import :infra_harmony;
import :infra_staff;
import :object;
import :item_bases;
import :measure;
import :chord_note;
import :slurs;
import :lines;
import :text;
import :lyrics_harmony;
import :staff;
import :parts;
import :page_layout;
import :score;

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
Sid spanner_segment_min_distance_sid(ElementType segment_type, bool system_flag) noexcept {
    switch (segment_type) {
        case ElementType::HAIRPIN_SEGMENT: return Sid::HAIRPIN_MIN_DISTANCE;
        case ElementType::GRADUAL_TEMPO_CHANGE_SEGMENT: return Sid::TEMPO_CHANGE_MIN_DISTANCE;
        case ElementType::LET_RING_SEGMENT:
        case ElementType::HARMONIC_MARK_SEGMENT:
        case ElementType::WHAMMY_BAR_SEGMENT:
        case ElementType::RASGUEADO_SEGMENT: return Sid::LET_RING_MIN_DISTANCE;
        case ElementType::PALM_MUTE_SEGMENT:
        case ElementType::PICK_SCRAPE_SEGMENT: return Sid::PALM_MUTE_MIN_DISTANCE;
        case ElementType::OTTAVA_SEGMENT: return Sid::OTTAVA_MIN_DISTANCE;
        case ElementType::PEDAL_SEGMENT: return Sid::PEDAL_MIN_DISTANCE;
        case ElementType::VOLTA_SEGMENT: return Sid::VOLTA_MIN_DISTANCE;
        case ElementType::TRILL_SEGMENT: return Sid::TRILL_MIN_DISTANCE;
        case ElementType::VIBRATO_SEGMENT: return Sid::VIBRATO_MIN_DISTANCE;
        case ElementType::TEXTLINE_SEGMENT: return system_flag ? Sid::SYSTEM_TEXT_LINE_MIN_DISTANCE : Sid::TEXT_LINE_MIN_DISTANCE;
        default: return Sid::NOSTYLE;
    }
}

Spanner::Spanner(const ElementType &type, EngravingObject *parent, ElementFlags f) : EngravingItem(type, parent, f) {}

Spanner::Spanner(const Spanner &s) : Spanner(s.type(), s) {}

Spanner::Spanner(ElementType type, const Spanner &s) : EngravingItem(type, s) {
    if (is_tx_snapshot_active()) {
        authored_overrides = s.authored_overrides;
    } else {
        clone_authored_overrides(authored_overrides, s.authored_overrides, *master_score()->eid_register());
    }
    play_spanner_ = s.play_spanner_;
    start_element_ = s.start_element_;
    end_element_ = s.end_element_;
    tick_ = s.tick_;
    ticks_ = s.ticks_;
    track2_ = s.track2_;
}

Spanner::~Spanner() {
    if (!is_tx_snapshot_active() && dom_id() && score() && Score::is_alive(score())) {
        score()->spanner_map().retire(SpannerId{dom_id()});
    }
    auto *score_store = (score() && Score::is_alive(score())) ? score()->layout_data_store() : nullptr;
    if (score_store) score_store->retire_spanner_refs(*this);
    if (has_layout_data()) {
        erase_spanner_segments();
    }
}

double Spanner::mag_impl() const {
    if (system_flag()) {
        return 1.0;
    }
    return staff() ? staff()->staff_mag(tick()) : 1.0;
}

void Spanner::detach_all_segments() {
    before_write();
    if (is_slur_tie()) {
        if (has_layout_data()) {
            auto *st = static_cast<SlurTie *>(this);
            const loia::usize n = st->mutldata()->slur_segments.size();
            for (loia::u32 i = 0; i < static_cast<loia::u32>(n); ++i) {
                st->move_segment_to_system(i, nullptr);
            }
        }
        return;
    }
    if (is_s_line() || is_lyrics_line()) {
        if (has_layout_data()) {
            auto *line = static_cast<SLine *>(this);
            const loia::usize n = line->raw_value_line_segment_count();
            for (loia::u32 i = 0; i < static_cast<loia::u32>(n); ++i) {
                line->move_value_line_segment_to_system(i, nullptr);
            }
            if (is_guitar_bend()) {
                static_cast<GuitarBend *>(this)->detach_hold_segments();
            }
        }
    }
}

void Spanner::removed_impl() {
    auto *score_store = (score() && Score::is_alive(score())) ? score()->layout_data_store() : nullptr;
    if (score_store) score_store->retire_spanner_refs(*this);
    detach_all_segments();
}

//
//    Remove the Spanner and its segments from objects which may know about them
//
//    This method and the following are used for spanners which are contained within compound elements
//    which manage their parts themselves without using the standard management supplied by Score;
//    Example can be the LyricsLine within a Lyrics element or the FiguredBassLine within a FiguredBass
//    (not implemented yet).

void Spanner::remove_unmanaged() {
    before_write();
    if (is_lyrics_line()) {
        static_cast<LyricsLine *>(this)->remove_unmanaged_impl();
        return;
    }
    remove_unmanaged_impl();
}

void Spanner::remove_unmanaged_impl() {
    before_write();
    auto *score_store = (score() && Score::is_alive(score())) ? score()->layout_data_store() : nullptr;
    if (score_store) score_store->retire_spanner_refs(*this);
    detach_all_segments();
    score()->remove_unmanaged_spanner(this);
}

void Spanner::insert_time_unmanaged(const Fraction &from_tick, const Fraction &len) {
    before_write();
    Fraction new_tick1 = tick();
    Fraction new_tick2 = tick2();

    // check spanner start and end point
    if (len > Fraction(0, 1)) {    // adding time
        if (tick() >= from_tick) { // start after insertion point: shift start to right
            new_tick1 += len;
        }
        if (tick2() > from_tick) { // end after insertion point: shift end to right
            new_tick2 += len;
        }
    }
    if (len < Fraction(0, 1)) { // removing time
        Fraction to_tick = from_tick - len;
        if (tick() > from_tick) {   // start after beginning of removed time
            if (tick() < to_tick) { // start within removed time: bring start at removing point
                if (ownership_parent()) {
                    ownership_parent_item()->remove(this);
                    return;
                } else {
                    new_tick1 = from_tick;
                }
            } else { // start after removed time: shift start to left
                new_tick1 += len;
            }
        }
        if (tick2() > from_tick) {   // end after start of removed time
            if (tick2() < to_tick) { // end within removed time: bring end at removing point
                new_tick2 = from_tick;
            } else { // end after removed time: shift end to left
                new_tick2 += len;
            }
        }
    }

    // update properties as required
    if (new_tick2 <= new_tick1) { // if no longer any span: remove it
        if (ownership_parent()) {
            ownership_parent_item()->remove(this);
        }
    } else { // if either TICKS or TICK did change, update property
        if (new_tick2 - new_tick1 != tick2() - tick()) {
            set_property(Pid::SPANNER_TICKS, new_tick2 - new_tick1);
        }
        if (new_tick1 != tick()) {
            set_property(Pid::SPANNER_TICK, new_tick1);
        }
    }
}

static bool is_visible_cr(EngravingItem *e) {
    if (!e || !e->is_chord_rest()) {
        return true; // assume visible
    }
    ChordRest *cr = to_chord_rest(e);
    return cr->measure()->visible(cr->staff_idx());
}

bool Spanner::either_end_visible() const {
    if (is_volta()) {
        return true;
    }
    if (!score()->staff(staff_idx())->layout_show()) {
        return false;
    }
    return is_visible_cr(start_element()) || is_visible_cr(end_element());
}

void Spanner::set_score_impl(Score *s) { EngravingItem::set_score_impl(s); }

PropertyValue Spanner::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::PLAY: return play_spanner_;
        case Pid::SPANNER_TICK: return tick_;
        case Pid::SPANNER_TICKS: return ticks_;
        case Pid::SPANNER_TRACK2: return track2();
        case Pid::LOCATION_STAVES:
            return static_cast<int>(track2() / ::engrave::score::voices) - static_cast<int>(track() / ::engrave::score::voices);
        case Pid::LOCATION_VOICES:
            return static_cast<int>(track2() % ::engrave::score::voices) - static_cast<int>(track() % ::engrave::score::voices);
        case Pid::LOCATION_FRACTIONS: return ticks_;
        case Pid::LOCATION_MEASURES:
        case Pid::LOCATION_GRACE:
        case Pid::LOCATION_NOTE: return Location::get_location_property(property_id, start_element(), end_element());
        default: break;
    }
    return EngravingItem::get_property_impl(property_id);
}

void Spanner::apply_start_tick(Fraction start) {
    // Invalidate both the old and new systems.
    trigger_layout();
    set_tick(start);
    if (score() && is_in_spanner_map() && score()->spanner_map().remove_spanner(this))
        score()->add_spanner(this, /*computeStartEnd=*/false);
    trigger_layout();
}

void Spanner::apply_span(Fraction length) {
    trigger_layout();
    set_ticks(length);
    set_end_element(nullptr);
    trigger_layout();
}

bool Spanner::set_property_impl(Pid property_id, const PropertyValue &v) {
    before_write();
    switch (property_id) {
        case Pid::PLAY: set_play_spanner(v.to_bool()); break;
        case Pid::SPANNER_TICK: apply_start_tick(v.value<Fraction>()); return true;
        case Pid::SPANNER_TICKS: apply_span(v.value<Fraction>()); return true;
        case Pid::TRACK:
            set_track(v.value<track_idx_t>());
            set_start_element(0); // invalidate
            break;
        case Pid::SPANNER_TRACK2:
            set_track2(v.value<track_idx_t>());
            set_end_element(0); // invalidate
            break;
        case Pid::POSITION_LINKED_TO_MASTER:
            if (is_position_linked_to_master() == v.to_bool()) break;
            set_position_linked_to_master(v.to_bool());
            if (is_position_linked_to_master()) {
                reset_segment_overrides(PropertyGroup::POSITION);
                if (!score()->is_master()) relink_properties_to_master(PropertyGroup::POSITION);
            }
            break;
        case Pid::APPEARANCE_LINKED_TO_MASTER:
            if (is_appearance_linked_to_master() == v.to_bool()) break;
            set_appearance_linked_to_master(v.to_bool());
            if (is_appearance_linked_to_master()) {
                reset_segment_overrides(PropertyGroup::APPEARANCE);
                if (!score()->is_master()) relink_properties_to_master(PropertyGroup::APPEARANCE);
            }
            break;
        default: return EngravingItem::set_property_impl(property_id, v);
    }
    trigger_layout();
    return true;
}

PropertyValue Spanner::property_default_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::PLAY: return true;
        default: break;
    }
    return EngravingItem::property_default_impl(property_id);
}

void Spanner::compute_start_element() {
    if (is_trill()) {
        to_trill(this)->compute_start_element_impl();
        return;
    }
    compute_start_element_impl();
}

void Spanner::compute_start_element_impl() {
    EngravingItem *old_start_element = start_element();

    do_compute_start_element();

    if (old_start_element && old_start_element->is_chord() && (!is_layout_owned() || old_start_element->is_layout_owned())) {
        to_chord(old_start_element)->remove_starting_spanner(this);
    }

    EngravingItem *new_start_element = start_element();
    Chord *start_chord = new_start_element && new_start_element->is_chord() ? to_chord(new_start_element) : nullptr;
    if (start_chord && (!is_layout_owned() || start_chord->is_layout_owned())) {
        start_chord->add_starting_spanner(this);
    }
}

void Spanner::do_compute_start_element() {
    switch (anchor()) {
        case Anchor::SEGMENT: {
            Segment *start_seg = start_segment();
            if (!start_seg) {
                return;
            }
            if (system_flag()) {
                set_start_element(start_seg);
            } else {
                EngravingItem *start_el =
                    score()->source_anchors_only() ? start_seg->element(track()) : start_seg->effective_element(track());
                if (start_el) {
                    set_start_element(start_el);
                } else {
                    if (score()->source_anchors_only())
                        set_start_element(start_seg->first_element(track2staff(track())));
                    else
                        for (auto voice = track_zero_voice(track()); voice < track_zero_voice(track()) + voices; ++voice) {
                            if (auto *item = start_seg->effective_element(voice)) {
                                set_start_element(item);
                                break;
                            }
                        }
                }
            }
        } break;

        case Anchor::MEASURE: set_start_element(score()->tick2measure(tick())); break;

        case Anchor::CHORDREST: set_start_element(start_cr()); break;
        case Anchor::NOTE: break;
    }
}

void Spanner::compute_end_element() {
    EngravingItem *old_end_element = end_element();

    do_compute_end_element();

    if (old_end_element && old_end_element->is_chord() && (!is_layout_owned() || old_end_element->is_layout_owned())) {
        to_chord(old_end_element)->remove_ending_spanner(this);
    }

    EngravingItem *new_end_element = end_element();
    Chord *end_chord = new_end_element && new_end_element->is_chord() ? to_chord(new_end_element) : nullptr;
    if (end_chord && (!is_layout_owned() || end_chord->is_layout_owned())) {
        end_chord->add_ending_spanner(this);
    }
}

void Spanner::do_compute_end_element() {
    switch (type()) {
        case ElementType::HARMONIC_MARK:
        case ElementType::LET_RING:
        case ElementType::PALM_MUTE:
        case ElementType::PICK_SCRAPE:
        case ElementType::RASGUEADO:
        case ElementType::WHAMMY_BAR: static_cast<ChordTextLineBase *>(this)->do_compute_end_element_impl(); return;
        case ElementType::LYRICSLINE: static_cast<LyricsLine *>(this)->do_compute_end_element_impl(); return;
        case ElementType::PARTIAL_LYRICSLINE: static_cast<PartialLyricsLine *>(this)->do_compute_end_element_impl(); return;
        case ElementType::OTTAVA: static_cast<Ottava *>(this)->do_compute_end_element_impl(); return;
        case ElementType::TRILL: static_cast<Trill *>(this)->do_compute_end_element_impl(); return;
        default: do_compute_end_element_impl(); return;
    }
}

void Spanner::do_compute_end_element_impl() {
    switch (anchor()) {
        case Anchor::SEGMENT: {
            Segment *end_seg = end_segment();
            if (!end_seg) {
                return;
            }
            if (system_flag()) {
                set_end_element_impl(end_seg);
            } else {
                track_idx_t track_idx = effective_track2();
                EngravingItem *end_el =
                    score()->source_anchors_only() ? end_seg->element(track_idx) : end_seg->effective_element(track_idx);
                if (end_el) {
                    set_end_element_impl(end_el);
                } else {
                    if (score()->source_anchors_only())
                        set_end_element_impl(end_seg->first_element(track2staff(track_idx)));
                    else
                        for (auto voice = track_zero_voice(track_idx); voice < track_zero_voice(track_idx) + voices; ++voice) {
                            if (auto *item = end_seg->effective_element(voice)) {
                                set_end_element_impl(item);
                                break;
                            }
                        }
                }
            }
        } break;

        case Anchor::MEASURE: set_end_element_impl(score()->tick2measure(tick2() - Fraction(1, 1920))); break;

        case Anchor::NOTE: break;
        case Anchor::CHORDREST: set_end_element_impl(end_cr()); break;
    }
}

bool Spanner::can_be_cross_staff() const {
    switch (type()) {
        case ElementType::SLUR:
        case ElementType::TIE:
        case ElementType::ARPEGGIO:
        case ElementType::CHORD_BRACKET:
        case ElementType::GLISSANDO:
        case ElementType::NOTELINE: return true;
        default: return false;
    }
}

//
//    Given a Spanner and an end element, determines a start element suitable for the end
//    element of a new Spanner, so that it is 'parallel' to the old one.
//    Can be used while cloning a linked Spanner, to update the cloned spanner start and end elements
//    (Spanner(const Spanner&) copies start and end elements from the original to the copy).
//    NOTES:      Only spanners with Anchor::NOTE are currently supported.
//                Going back from end to start ensures the 'other' anchor of this is already set up
//                      (for instance, while cloning staves)

Note *Spanner::start_element_from_spanner(Spanner *sp, EngravingItem *new_end) {
    if (sp->anchor() != Anchor::NOTE) {
        return nullptr;
    }

    Note *old_start = to_note(sp->start_element());
    Note *old_end = to_note(sp->end_element());
    if (old_start == nullptr || old_end == nullptr) {
        return nullptr;
    }
    Note *new_start = nullptr;
    Score *score = new_end->score();
    // determine the track where to expect the 'parallel' start element
    track_idx_t new_track = (new_end->track() - old_end->track()) + old_start->track();
    // look in notes linked to oldStart for a note with the
    // same score as new score and appropriate track
    for (EngravingObject *new_el : old_start->link_list()) {
        if (to_note(new_el)->score() == score && to_note(new_el)->track() == new_track) {
            new_start = to_note(new_el);
            break;
        }
    }
    return new_start;
}

//
//    Given a Spanner and a start element, determines an end element suitable for the start
//    element of a new Spanner, so that it is 'parallel' to the old one.
//    Can be used while cloning a linked Spanner, to update the cloned spanner start and end elements
//    (Spanner(const Spanner&) copies start and end elements from the original to the copy).
//    NOTES:      Only spanners with Anchor::NOTE are currently supported.

Note *Spanner::end_element_from_spanner(Spanner *sp, EngravingItem *new_start) {
    if (sp->anchor() != Anchor::NOTE) {
        return nullptr;
    }

    Note *old_start = to_note(sp->start_element());
    Note *old_end = to_note(sp->end_element());
    if (old_start == nullptr || old_end == nullptr) {
        return nullptr;
    }
    Note *new_end = nullptr;
    Score *score = new_start->score();
    // determine the track where to expect the 'parallel' start element
    track_idx_t new_track = new_start->track() + (old_end->track() - old_start->track());
    // look in notes linked to oldEnd for a note with the
    // same score as new score and appropriate track
    for (EngravingObject *new_el : old_end->link_list()) {
        if (to_note(new_el)->score() == score && to_note(new_el)->track() == new_track) {
            new_end = to_note(new_el);
            break;
        }
    }
    return new_end;
}

//
//    Sets up all the variables congruent with given start and end note anchors.

void Spanner::set_note_span(Note *start_note, Note *end_note) {
    before_write();
    if (anchor() != Anchor::NOTE) {
        return;
    }

    Score *score = start_note ? start_note->score() : end_note->score();
    Note *parent = start_note ? start_note : end_note;
    Fraction tick = start_note ? start_note->tick() : end_note->tick();
    Fraction end_tick = end_note ? end_note->tick() : start_note->tick();
    track_idx_t track = start_note ? start_note->track() : end_note->track();
    track_idx_t end_track = end_note ? end_note->track() : start_note->track();

    set_score(score);
    set_ownership_parent(parent);
    set_start_element(start_note);
    set_end_element(end_note);
    set_tick(tick);
    set_tick2(end_tick);
    set_track(track);
    set_track2(end_track);
}

Chord *Spanner::start_chord() {
    if (anchor() != Anchor::CHORDREST) {
        return nullptr;
    }
    EngravingItem *se = start_element();
    if (!se) {
        se = find_start_chord();
        if (!score() || !score()->is_layout_locked() || is_layout_owned()) {
            set_start_element(se);
        }
    }

    if (se && se->is_chord()) {
        return to_chord(se);
    }

    return nullptr;
}

const Chord *Spanner::start_chord() const {
    if (anchor() != Anchor::CHORDREST) {
        return nullptr;
    }
    const EngravingItem *se = start_element();
    if (!se) {
        se = find_start_chord();
    }

    return (se && se->is_chord()) ? to_chord(se) : nullptr;
}

Chord *Spanner::end_chord() {
    if (anchor() != Anchor::CHORDREST) {
        return nullptr;
    }
    EngravingItem *ee = end_element();
    if (!ee && type() == ElementType::SLUR) {
        ee = find_end_chord();
        if (!score() || !score()->is_layout_locked() || is_layout_owned()) {
            set_end_element_impl(ee);
        }
    }

    if (ee && ee->is_chord()) {
        return to_chord(ee);
    }

    return nullptr;
}

const Chord *Spanner::end_chord() const {
    if (anchor() != Anchor::CHORDREST) {
        return nullptr;
    }
    const EngravingItem *ee = end_element();
    if (!ee && type() == ElementType::SLUR) {
        ee = find_end_chord();
    }

    return (ee && ee->is_chord()) ? to_chord(ee) : nullptr;
}

ChordRest *Spanner::start_cr() {
    LOIA_DEBUG_ASSERT(anchor() == Anchor::SEGMENT || anchor() == Anchor::CHORDREST);
    EngravingItem *se = start_element();
    if (!se || se->score() != score()) {
        // TODO: This is a bit weird and prevents this method from being const...
        se = find_start_cr();
        if (!score() || !score()->is_layout_locked() || is_layout_owned()) {
            set_start_element(se);
        }
    }
    return (se && se->is_chord_rest()) ? to_chord_rest(se) : nullptr;
}

const ChordRest *Spanner::start_cr() const {
    LOIA_DEBUG_ASSERT(anchor() == Anchor::SEGMENT || anchor() == Anchor::CHORDREST);
    const EngravingItem *se = start_element();
    if (!se || se->score() != score()) {
        se = find_start_cr();
    }
    return (se && se->is_chord_rest()) ? to_chord_rest(se) : nullptr;
}

ChordRest *Spanner::end_cr() {
    LOIA_DEBUG_ASSERT(anchor() == Anchor::SEGMENT || anchor() == Anchor::CHORDREST);
    EngravingItem *ee = end_element();
    if ((!ee || ee->score() != score())) {
        // TODO: This is a bit weird and prevents this method from being const...
        ee = find_end_cr();
        if (!score() || !score()->is_layout_locked() || is_layout_owned()) {
            set_end_element_impl(ee);
        }
    }
    return (ee && ee->is_chord_rest()) ? to_chord_rest(ee) : nullptr;
}

const ChordRest *Spanner::end_cr() const {
    LOIA_DEBUG_ASSERT(anchor() == Anchor::SEGMENT || anchor() == Anchor::CHORDREST);
    const EngravingItem *ee = end_element();
    if (!ee || ee->score() != score()) {
        ee = find_end_cr();
    }
    return (ee && ee->is_chord_rest()) ? to_chord_rest(ee) : nullptr;
}

Chord *Spanner::find_start_chord() const {
    LOIA_DEBUG_ASSERT(anchor() == Anchor::CHORDREST);
    ChordRest *cr = score_->find_cr(tick(), track());
    return cr && cr->is_chord() ? to_chord(cr) : nullptr;
}

Chord *Spanner::find_end_chord() const {
    LOIA_DEBUG_ASSERT(anchor() == Anchor::CHORDREST);
    const Segment *s = score()->tick2segment_mm(tick2(), false, SegmentType::CHORD_REST);
    ChordRest *end_cr = s ? to_chord_rest(s->element(track2())) : nullptr;
    if (end_cr && !end_cr->is_chord()) {
        end_cr = nullptr;
    }
    return to_chord(end_cr);
}

ChordRest *Spanner::find_start_cr() const {
    LOIA_DEBUG_ASSERT(anchor() == Anchor::SEGMENT || anchor() == Anchor::CHORDREST);
    if (is_layout_copy()) {
        const auto *segment = score()->find_rendered_left_segment(tick(), true);
        return segment ? to_chord_rest(segment->effective_element(track())) : nullptr;
    }
    return score_->find_cr(tick(), track());
}

ChordRest *Spanner::find_end_cr() const {
    LOIA_DEBUG_ASSERT(anchor() == Anchor::SEGMENT || anchor() == Anchor::CHORDREST);
    const Segment *s = is_layout_copy() ? score()->find_rendered_segment(tick2(), false, SegmentType::CHORD_REST, true) :
                                          score()->tick2segment(tick2(), false, SegmentType::CHORD_REST, !score()->source_anchors_only());
    const track_idx_t tr2 = effective_track2();
    ChordRest *end_cr = s ? to_chord_rest(is_layout_copy() ? s->effective_element(tr2) : s->element(tr2)) : nullptr;
    return end_cr;
}

Segment *Spanner::start_segment() const {
    LOIA_DEBUG_ASSERT(score_ != nullptr);

    // Normalization resolves real source anchors without preparing their geometry.
    const bool source_only = score_->source_anchors_only();
    bool mm_rest = !source_only && style().style_b(Sid::CREATE_MULTI_MEASURE_RESTS);
    Fraction start_tick = tick();
    track_idx_t track_idx = track();
    staff_idx_t staff_idx = track2staff(track_idx);

    Segment *start_seg = (source_only ? score_->tick2segment(start_tick, true, SegmentType::CHORD_REST, mm_rest) :
                                        score_->find_rendered_segment(start_tick, true, SegmentType::CHORD_REST, mm_rest));

    if (!start_seg || !(source_only ? start_seg->has_elements(staff_idx) : start_seg->has_effective_elements(staff_idx)) ||
        (is_voice_specific() && !(source_only ? start_seg->element(track_idx) : start_seg->effective_element(track_idx)))) {
        start_seg = (source_only ? score_->tick2segment(start_tick, true, SegmentType::TIME_TICK, mm_rest) :
                                   score_->find_rendered_segment(start_tick, true, SegmentType::TIME_TICK, mm_rest));
    }

    if (!source_only && (!start_seg || (start_seg->is_time_tick_type() && !start_seg->has_effective_elements(staff_idx))) &&
        start_tick < score_->end_tick()) {
        Measure *measure = mm_rest ? score_->tick2measure_mm(start_tick) : score_->tick2measure(start_tick);
        if (measure) {
            TimeTickAnchor *anchor = EditTimeTickAnchors::create_time_tick_anchor(measure, start_tick - measure->tick(),
                                                                                  track2staff(track_idx), !source_only, !source_only);
            IF_ASSERT_FAILED(anchor) { return nullptr; }
            if (!source_only) EditTimeTickAnchors::update_layout(measure);
            return anchor->segment();
        }
    }

    if (!start_seg) {
        start_seg =
            (source_only ? score_->tick2right_segment(start_tick, mm_rest) : score_->find_rendered_right_segment(start_tick, mm_rest));
    }

    return start_seg;
}

Segment *Spanner::end_segment() const {
    LOIA_DEBUG_ASSERT(score_ != nullptr);

    // Normalization resolves real source anchors without preparing their geometry.
    const bool source_only = score_->source_anchors_only();
    bool mm_rest = !source_only && style().style_b(Sid::CREATE_MULTI_MEASURE_RESTS);
    Fraction end_tick = tick2();
    track_idx_t track_idx = effective_track2();
    staff_idx_t staff_idx = track2staff(track_idx);

    Segment *end_seg = (source_only ? score_->tick2segment(end_tick, true, SegmentType::CHORD_REST, mm_rest) :
                                      score_->find_rendered_segment(end_tick, true, SegmentType::CHORD_REST, mm_rest));

    if (!end_seg || !(source_only ? end_seg->has_elements(staff_idx) : end_seg->has_effective_elements(staff_idx)) ||
        (is_voice_specific() && !(source_only ? end_seg->element(track_idx) : end_seg->effective_element(track_idx)))) {
        end_seg = (source_only ? score_->tick2segment(end_tick, true, SegmentType::TIME_TICK, mm_rest) :
                                 score_->find_rendered_segment(end_tick, true, SegmentType::TIME_TICK, mm_rest));
    }

    if (!source_only && (!end_seg || (end_seg->is_time_tick_type() && !end_seg->has_effective_elements(staff_idx))) &&
        !end_tick.is_zero()) {
        Measure *measure = mm_rest ? score_->tick2measure_mm(end_tick) : score_->tick2measure(end_tick);
        if (measure) {
            TimeTickAnchor *anchor = EditTimeTickAnchors::create_time_tick_anchor(measure, end_tick - measure->tick(),
                                                                                  track2staff(track_idx), !source_only, !source_only);
            if (!source_only) EditTimeTickAnchors::update_layout(measure);
            return anchor->segment();
        }
    }

    if (!end_seg) {
        end_seg = (source_only ? score_->tick2left_segment(end_tick, mm_rest) : score_->find_rendered_left_segment(end_tick, mm_rest));
    }

    return end_seg;
}

bool Spanner::element_applies_to_track_impl(const track_idx_t ref_track) const {
    if (!has_voice_assignment_properties()) {
        return ref_track == track() || ref_track == track2();
    }

    const VoiceAssignment voice_assignment = get_property(Pid::VOICE_ASSIGNMENT).value<VoiceAssignment>();

    return EngravingItem::element_applies_to_track(track(), ref_track, voice_assignment, part()) ||
           EngravingItem::element_applies_to_track(track2(), ref_track, voice_assignment, part());
}

Measure *Spanner::start_measure() const { return to_measure(start_element()); }

Measure *Spanner::end_measure() const {
    LOIA_DEBUG_ASSERT(anchor() == Spanner::Anchor::MEASURE);
    return to_measure(end_element());
}

Measure *Spanner::find_start_measure() const {
    EngravingItem *se = start_element();
    if (!se) {
        return nullptr;
    }

    return to_measure(se->find_ancestor(ElementType::MEASURE));
}

Measure *Spanner::find_end_measure() const {
    EngravingItem *ee = end_element();
    if (!ee) {
        return nullptr;
    }

    return to_measure(ee->find_ancestor(ElementType::MEASURE));
}

void Spanner::set_visible_impl(bool f) {
    before_write();
    if (is_slur_tie()) {
        if (is_layout_data_current()) {
            for (SlurTieSegmentData &ss : static_cast<SlurTie *>(this)->mutldata()->slur_segments) {
                ss.visible = f;
            }
        }
    } else if (is_s_line() || is_lyrics_line()) {
        auto *line = static_cast<SLine *>(this);
        const loia::usize n = line->value_line_segment_count();
        for (loia::usize i = 0; i < n; ++i) {
            line->value_line_segment_at(i)->visible = f;
        }
    }
    EngravingItem::set_visible_impl(f);
}

void Spanner::set_autoplace_impl(bool f) {
    before_write();
    if (is_slur_tie()) {
        if (is_layout_data_current()) {
            for (SlurTieSegmentData &ss : static_cast<SlurTie *>(this)->mutldata()->slur_segments) {
                ss.autoplace = f;
            }
        }
    } else if (is_s_line() || is_lyrics_line()) {
        auto *line = static_cast<SLine *>(this);
        const loia::usize n = line->value_line_segment_count();
        for (loia::usize i = 0; i < n; ++i) {
            line->value_line_segment_at(i)->autoplace = f;
        }
    }
    EngravingItem::set_autoplace_impl(f);
}

void Spanner::set_color_impl(const Color &col) {
    before_write();
    if (is_slur_tie()) {
        if (is_layout_data_current()) {
            for (SlurTieSegmentData &ss : static_cast<SlurTie *>(this)->mutldata()->slur_segments) {
                ss.color = col;
            }
        }
    } else if (is_s_line() || is_lyrics_line()) {
        auto *line = static_cast<SLine *>(this);
        const loia::usize n = line->value_line_segment_count();
        for (loia::usize i = 0; i < n; ++i) {
            line->value_line_segment_at(i)->color = col;
        }
    }
    EngravingItem::set_color_impl(col);
}

void Spanner::set_z_impl(int val) {
    before_write();
    if (is_slur_tie()) {
        if (is_layout_data_current()) {
            for (SlurTieSegmentData &ss : static_cast<SlurTie *>(this)->mutldata()->slur_segments) {
                ss.z = val;
            }
        }
    } else if (is_s_line() || is_lyrics_line()) {
        auto *line = static_cast<SLine *>(this);
        const loia::usize n = line->value_line_segment_count();
        for (loia::usize i = 0; i < n; ++i) {
            line->value_line_segment_at(i)->z = val;
        }
    }
    EngravingItem::set_z_impl(val);
}

void Spanner::set_start_element(EngravingItem *e) {
    before_write();
#ifndef NDEBUG
    if (anchor() == Anchor::NOTE) {
        LOIA_DEBUG_ASSERT(!e || e->is_note());
    }
    LOIA_DEBUG_ASSERT(!e || !e->dom_id().is_null());
#endif
    start_element_ = dom_handle(e);
}

void Spanner::set_end_element(EngravingItem *e) {
    before_write();
    if (is_laissez_vib()) {
        static_cast<LaissezVib *>(this)->set_end_element_impl(e);
        return;
    }
    set_end_element_impl(e);
}

void Spanner::set_end_element_impl(EngravingItem *e) {
    before_write();
#ifndef NDEBUG
    if (anchor() == Anchor::NOTE) {
        LOIA_DEBUG_ASSERT(!e || e->is_note());
    }
    LOIA_DEBUG_ASSERT(!e || !e->dom_id().is_null());
#endif
    end_element_ = dom_handle(e);
}

void Spanner::replace_endpoints(const Fraction &start, const Fraction &duration) {
    before_write();
    if (tick_ == start && ticks_ == duration) return;
    if (is_volta()) record_repeat_write(*this);
    if (tick_ != start) touch_source_subtree(*this);
    tick_ = start;
    ticks_ = duration;
    if (score() && dom_id()) score()->spanner_map().replace_endpoints(SpannerId{dom_id()});
}

void Spanner::set_tick(const Fraction &v) {
    before_write();
    replace_endpoints(v, ticks_);
}

void Spanner::set_tick2(const Fraction &f) {
    before_write();
    if (f < tick_) {
        replace_endpoints(f, tick_ - f);
    } else {
        replace_endpoints(tick_, f - tick_);
    }
}

void Spanner::set_ticks(const Fraction &f) {
    before_write();
    replace_endpoints(tick_, f.negative() ? -f : f);
}

void Spanner::set_play_spanner(bool p) {
    before_write();
    if (play_spanner_ == p) return;
    play_spanner_ = p;
    if (is_volta()) record_repeat_write(*this);
}

bool Spanner::is_voice_specific() const {
    static constexpr ElementType voice_specific_spanner_vals[] = {
        ElementType::TRILL,
        ElementType::HAIRPIN,
        ElementType::LET_RING,
    };
    static const loia::HashSet<ElementType> voice_specific_spanners = loia::HashSet<ElementType>::from_span(voice_specific_spanner_vals);

    return voice_specific_spanners.find(type()) != voice_specific_spanners.end();
}

track_idx_t Spanner::track2() const { return can_be_cross_staff() ? track2_ : track(); }

void Spanner::set_track2(track_idx_t v) {
    before_write();
    if (!can_be_cross_staff()) {
        return;
    }

    track2_ = v;
}

track_idx_t Spanner::effective_track2() const { return can_be_cross_staff() && track2_ != engrave::base::nidx ? track2_ : track(); }

void Spanner::trigger_layout_impl() {
    const Fraction t = tick();
    // Don't trigger layout until the tick is correctly set, otherwise is triggers layout of the entire score
    if (t.numerator() < 0) {
        return;
    }

    // Spanners do not have parent even when added to a score, so can't check parent here
    const track_idx_t tr2 = effective_track2();
    score()->set_layout(t, t + ticks_, staff_idx(), track2staff(tr2), this);
}

loia::usize Spanner::nsegments() const {
    if (is_slur_tie()) {
        return static_cast<const SlurTie *>(this)->slur_segments().size();
    }
    if (is_s_line() || is_lyrics_line()) {
        return static_cast<const SLine *>(this)->value_line_segment_count();
    }
    return 0;
}

void Spanner::reset_segment_overrides(PropertyGroup group) {
    before_write();
    if (score()->is_master()) return;
    const auto erased = authored_overrides.edit_entries().erase_if([group](const auto &entry) noexcept {
        const auto key = entry.child;
        return (key.role == AuthoredChildRole::SPANNER_SEGMENT || key.role == AuthoredChildRole::SEGMENT_TEXT ||
                (nested_spanner_role(key.role) && key.subordinal == 1)) &&
               property_group(entry.pid) == group;
    });
    if (erased && has_layout_data()) score()->layout_data_store()->erase(*this);
}

void Spanner::erase_spanner_segments(rendering::score::LayoutDataStore &store) const {
    if (is_slur_tie()) {
        if (!store.find(*this)) return;
        auto &segs = store.mut_data(*static_cast<const SlurTie *>(this))->slur_segments;
        for (loia::u32 i = 0; i < static_cast<loia::u32>(segs.size()); ++i) {
            if (segs[i].system) {
                segs[i].system->remove_segment_ref(this, i);
                segs[i].system = nullptr;
            }
        }
        segs.clear();
        return;
    }
    if (is_s_line() || is_lyrics_line()) {
        static_cast<const SLine *>(this)->erase_value_line_segments(store);
        if (is_guitar_bend() && store.find(*this)) {
            auto &segs = store.mut_data(*static_cast<const GuitarBend *>(this))->hold_segments;
            for (loia::u32 i = 0; i < static_cast<loia::u32>(segs.size()); ++i) {
                if (segs[i].system) {
                    segs[i].system->remove_segment_ref(this, i, ElementType::GUITAR_BEND_HOLD_SEGMENT);
                    segs[i].system = nullptr;
                }
            }
            segs.clear();
        }
    }
}

void Spanner::erase_spanner_segments() {
    if (!has_layout_data()) return;
    erase_spanner_segments(ensure_layout_store());
}

void Spanner::erase_detached_segments(rendering::score::LayoutDataStore &store) const {
    if (is_slur_tie()) {
        if (!store.find(*this)) return;
        auto &segs = store.mut_data(*static_cast<const SlurTie *>(this))->slur_segments;
        loia::u32 write = 0;
        for (loia::u32 read = 0; read < static_cast<loia::u32>(segs.size()); ++read) {
            if (!segs[read].system) {
                continue;
            }
            if (write != read) {
                segs[write] = loia::move(segs[read]);
                segs[write].authored_ordinal = write;
                segs[write].system->remap_segment_ref(this, read, write);
            }
            ++write;
        }
        segs.resize(write);
        return;
    }
    if (is_s_line() || is_lyrics_line()) {
        static_cast<const SLine *>(this)->erase_detached_value_line_segments(store);
    }
}

void Spanner::erase_detached_segments() {
    if (!has_layout_data()) return;
    erase_detached_segments(ensure_layout_store());
}
} // namespace engrave::score
