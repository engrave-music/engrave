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
#include "spanner.h"

#include <loia/hash_map.h>

#include "anchors.h"
#include "chord.h"
#include "chordrest.h"
#include "chordtextlinebase.h"
#include "guitarbend.h"
#include "laissezvib.h"
#include "line.h"
#include "location.h"
#include "log.h"
#include "lyrics.h"
#include "masterscore.h"
#include "measure.h"
#include "note.h"
#include "ottava.h"
#include "part.h"
#include "rendering/score/layoutdatastore.h"
#include "score.h"
#include "segment.h"
#include "slurtie.h"
#include "staff.h"
#include "system.h"
#include "trill.h"

using namespace mu;
using namespace mu::engraving;

namespace mu::engraving {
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

SpannerSegment::SpannerSegment(const ElementType &type, Spanner *sp, ElementFlags f) : EngravingItem(type, sp, f) {
    set_spanner_segment_type(SpannerSegmentType::SINGLE);
}

SpannerSegment::SpannerSegment(const SpannerSegment &s) : SpannerSegment(s.type(), s) {}

SpannerSegment::SpannerSegment(ElementType type, const SpannerSegment &s) : EngravingItem(type, s) {
    spanner_segment_type_ = s.spanner_segment_type_;
    p2_ = s.p2_;
    offset2_ = s.offset2_;
}

SpannerSegment::~SpannerSegment() {
    // A system only places a segment, so it holds a plain back-reference to it: take
    // that reference with us, rather than relying on every deletion site to do it.
    move_to_system(nullptr);
}

void SpannerSegment::set_spanner(Spanner *val) { set_ownership_parent(val); }

void SpannerSegment::set_ownership_parent(Spanner *spanner) { EngravingItem::set_ownership_parent(spanner); }

EngravingItem *SpannerSegment::layout_parent_impl() const { return system_; }

double SpannerSegment::mag_impl() const {
    if (spanner()->system_flag()) {
        return 1.0;
    }
    return staff() ? staff()->staff_mag(spanner()->tick()) : 1.0;
}

Fraction SpannerSegment::tick_impl() const {
    const Spanner *sp = spanner();
    return sp ? sp->tick() : Fraction(0, 1);
}

void SpannerSegment::move_to_system(System *s) {
    if (s) {
        auto *owner = spanner();
        EngravingItem::set_visible_impl(owner->visible());
        EngravingItem::set_color_impl(owner->get_property(Pid::COLOR).value<Color>());
        EngravingItem::set_z_impl(owner->z());
        EngravingItem::set_autoplace_impl(owner->autoplace());
        set_track(owner->track());
        set_system_flag(owner->system_flag());
        apply_authored_overrides(*this);
    }
    if (system_ == s) {
        return;
    }
    if (system_) {
        system_->remove(this);
    }
    system_ = s;
    if (s) {
        s->add(this);
    }
}

void SpannerSegment::spatium_changed_impl(double ov, double nv) {
    EngravingItem::spatium_changed_impl(ov, nv);
    if (offset_is_spatium_dependent()) {
        offset2_ *= (nv / ov);
    }
}

EngravingObject *SpannerSegment::property_delegate_impl(Pid pid) const {
    switch (pid) {
        case Pid::PLAY:
        case Pid::EXCLUDE_FROM_OTHER_PARTS:
        case Pid::SPANNER_TICK:
        case Pid::SPANNER_TICKS:
        case Pid::SPANNER_TRACK2: return spanner();
        default: break;
    }

    return nullptr;
}

engraving::PropertyValue SpannerSegment::get_property_impl(Pid pid) const {
    if (EngravingObject *e = const_cast<SpannerSegment *>(this)->property_delegate(pid)) {
        return e->get_property(pid);
    }
    switch (pid) {
        case Pid::OFFSET2: return offset2_;
        default: return EngravingItem::get_property_impl(pid);
    }
}

bool SpannerSegment::set_property_impl(Pid pid, const PropertyValue &v) {
    if (EngravingObject *e = property_delegate(pid)) {
        return e->set_property(pid, v);
    }
    switch (pid) {
        case Pid::OFFSET2:
            offset2_ = v.value<PointF>();
            trigger_layout();
            break;
        default: return EngravingItem::set_property_impl(pid, v);
    }
    return true;
}

PropertyValue SpannerSegment::property_default_impl(Pid pid) const {
    if (EngravingObject *e = const_cast<SpannerSegment *>(this)->property_delegate(pid)) {
        return e->property_default(pid);
    }
    switch (pid) {
        case Pid::OFFSET2: return PointF();
        default: return EngravingItem::property_default_impl(pid);
    }
}

PointF SpannerSegment::default_pos_impl() const { return spanner() ? spanner()->default_pos() : PointF(); }

Sid SpannerSegment::get_property_style_impl(Pid pid) const {
    if (EngravingObject *e = const_cast<SpannerSegment *>(this)->property_delegate(pid)) {
        return e->get_property_style(pid);
    }
    return EngravingItem::get_property_style_impl(pid);
}

void SpannerSegment::reset_property_impl(Pid pid) {
    if (EngravingObject *e = property_delegate(pid)) {
        return e->reset_property(pid);
    }
    return EngravingItem::reset_property_impl(pid);
}

void SpannerSegment::style_changed_impl() { spanner()->style_changed(); }

void SpannerSegment::reset_impl() {
    change_property(Pid::OFFSET2, PointF());
    EngravingItem::reset_impl();
    spanner()->reset();
}

void SpannerSegment::change_property_impl(Pid pid, const PropertyValue &val, PropertyFlags ps) {
    if (pid == Pid::AUTOPLACE && (val.to_bool() == true && !autoplace())) {
        // Switching autoplacement on. Save user-defined
        // placement properties to undo stack.
        notify_property_change(Pid::OFFSET2);
        // other will be saved in EngravingItem::undoChangeProperty
    }
    EngravingItem::change_property_impl(pid, val, ps);
}

void SpannerSegment::set_visible_impl(bool f) {
    if (Spanner *sp = spanner()) {
        sp->set_visible(f);
    }
    EngravingItem::set_visible_impl(f);
}

void SpannerSegment::set_color_impl(const Color &col) {
    if (Spanner *sp = spanner()) {
        sp->set_color(col);
    }
    EngravingItem::set_color_impl(col);
}

void SpannerSegment::set_z_impl(int val) {
    if (Spanner *sp = spanner()) {
        sp->set_z(val);
    }
    EngravingItem::set_z_impl(val);
}

void SpannerSegment::trigger_layout_impl() const {
    if (Spanner *sp = spanner()) {
        sp->trigger_layout();
    }
}

SmallLinkList SpannerSegment::link_list_for_property_propagation_impl() const { return {const_cast<SpannerSegment *>(this)}; }

bool SpannerSegment::is_property_linked_to_master_impl(Pid id) const {
    bool linked_for_spanner_segment = EngravingItem::is_property_linked_to_master_impl(id);
    if (!linked_for_spanner_segment) {
        return false;
    }

    // The property is linked for the spanner segment, but may be unlinked for the spanner, in which case we consider it unlinked
    return spanner()->is_property_linked_to_master(id);
}

bool SpannerSegment::is_user_modified_impl() const {
    bool modified = !autoplace() || !visible() ||
                    (property_flags(Pid::MIN_DISTANCE) == PropertyFlags::UNSTYLED ||
                     get_property(Pid::MIN_DISTANCE) != property_default(Pid::MIN_DISTANCE)) ||
                    (!offset().is_null() || !user_off2().is_null());

    return modified;
}

Spanner::Spanner(const ElementType &type, EngravingObject *parent, ElementFlags f) : EngravingItem(type, parent, f) {}

Spanner::Spanner(const Spanner &s) : Spanner(s.type(), s) {}

Spanner::Spanner(ElementType type, const Spanner &s) : EngravingItem(type, s) {
    clone_authored_overrides(authored_overrides, s.authored_overrides, *master_score()->eid_register());
    play_spanner_ = s.play_spanner_;
    start_element_ = s.start_element_;
    end_element_ = s.end_element_;
    tick_ = s.tick_;
    ticks_ = s.ticks_;
    track2_ = s.track2_;
}

Spanner::~Spanner() { erase_spanner_segments(); }

double Spanner::mag_impl() const {
    if (system_flag()) {
        return 1.0;
    }
    return staff() ? staff()->staff_mag(tick()) : 1.0;
}

void Spanner::add_impl(EngravingItem *e) {
    SpannerSegment *ls = to_spanner_segment(e);
    ls->set_spanner(this);
    ls->set_track(track());
    //      ls->setAutoplace(autoplace());
    ls->EngravingItem::set_z_impl(z());
    ls->EngravingItem::set_visible_impl(visible());
    mutldata()->segments.push_back(ls);
    e->added();
}

void Spanner::remove_impl(EngravingItem *e) {
    SpannerSegment *ss = to_spanner_segment(e);
    if (ss->system()) {
        ss->system()->remove(ss);
    }
    if (has_layout_data()) muse::remove(mutldata()->segments, ss);
}

void Spanner::detach_all_segments() {
    if (is_slur_tie()) {
        if (has_layout_data()) {
            auto *st = static_cast<SlurTie *>(this);
            const size_t n = st->mutldata()->slur_segments.size();
            for (uint32_t i = 0; i < static_cast<uint32_t>(n); ++i) {
                st->move_segment_to_system(i, nullptr);
            }
        }
        return;
    }
    if (has_value_line_segments()) {
        if (has_layout_data()) {
            auto *line = static_cast<SLine *>(this);
            const size_t n = line->value_line_segment_count();
            for (uint32_t i = 0; i < static_cast<uint32_t>(n); ++i) {
                line->move_value_line_segment_to_system(i, nullptr);
            }
            if (is_guitar_bend()) {
                static_cast<GuitarBend *>(this)->detach_hold_segments();
            }
        }
        return;
    }
    if (!has_layout_data()) return;
    for (SpannerSegment *seg : ldata()->segments) {
        if (seg->system()) {
            seg->move_to_system(nullptr);
        }
    }
}

void Spanner::removed_impl() { detach_all_segments(); }

//
//    Remove the Spanner and its segments from objects which may know about them
//
//    This method and the following are used for spanners which are contained within compound elements
//    which manage their parts themselves without using the standard management supplied by Score;
//    Example can be the LyricsLine within a Lyrics element or the FiguredBassLine within a FiguredBass
//    (not implemented yet).

void Spanner::remove_unmanaged() {
    if (is_lyrics_line()) {
        static_cast<LyricsLine *>(this)->remove_unmanaged_impl();
        return;
    }
    remove_unmanaged_impl();
}

void Spanner::remove_unmanaged_impl() {
    detach_all_segments();
    score()->remove_unmanaged_spanner(this);
}

void Spanner::insert_time_unmanaged(const Fraction &from_tick, const Fraction &len) {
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

void Spanner::set_score_impl(Score *s) {
    EngravingItem::set_score_impl(s);
    for (SpannerSegment *seg : ldata()->segments) {
        seg->set_score(s);
    }
}

PropertyValue Spanner::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::PLAY: return play_spanner_;
        case Pid::SPANNER_TICK: return tick_;
        case Pid::SPANNER_TICKS: return ticks_;
        case Pid::SPANNER_TRACK2: return track2();
        case Pid::LOCATION_STAVES: return (track2() / ::mu::engraving::voices) - (track() / ::mu::engraving::voices);
        case Pid::LOCATION_VOICES: return (track2() % ::mu::engraving::voices) - (track() / ::mu::engraving::voices);
        case Pid::LOCATION_FRACTIONS: return ticks_;
        case Pid::LOCATION_MEASURES:
        case Pid::LOCATION_GRACE:
        case Pid::LOCATION_NOTE: return Location::get_location_property(property_id, start_element(), end_element());
        default: break;
    }
    return EngravingItem::get_property_impl(property_id);
}

bool Spanner::set_property_impl(Pid property_id, const PropertyValue &v) {
    switch (property_id) {
        case Pid::PLAY: set_play_spanner(v.to_bool()); break;
        case Pid::SPANNER_TICK:
            trigger_layout(); // spanner may have moved to another system
            set_tick(v.value<Fraction>());
            if (score() && is_in_spanner_map() && score()->spanner_map().remove_spanner(this)) {
                score()->add_spanner(this, /*computeStartEnd =*/false);
            }
            break;
        case Pid::SPANNER_TICKS:
            trigger_layout(); // spanner may now span for a smaller number of systems
            set_ticks(v.value<Fraction>());
            set_end_element(0); // invalidate
            break;
        case Pid::TRACK:
            set_track(v.value<track_idx_t>());
            set_start_element(0); // invalidate
            break;
        case Pid::SPANNER_TRACK2:
            set_track2(v.value<track_idx_t>());
            set_end_element(0); // invalidate
            break;
        case Pid::POSITION_LINKED_TO_MASTER:
            set_position_linked_to_master(v.to_bool());
            if (is_position_linked_to_master()) {
                reset_segment_overrides(PropertyGroup::POSITION);
                relink_properties_to_master(PropertyGroup::POSITION);
            }
            break;
        case Pid::APPEARANCE_LINKED_TO_MASTER:
            set_appearance_linked_to_master(v.to_bool());
            if (is_appearance_linked_to_master()) {
                reset_segment_overrides(PropertyGroup::APPEARANCE);
                relink_properties_to_master(PropertyGroup::APPEARANCE);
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
    EngravingItem *old_start_element = start_element_;

    do_compute_start_element();

    if (old_start_element && old_start_element->is_chord()) {
        to_chord(old_start_element)->remove_starting_spanner(this);
    }

    Chord *start_chord = start_element_ && start_element_->is_chord() ? to_chord(start_element_) : nullptr;
    if (start_chord) {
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
                start_element_ = start_segment();
            } else {
                EngravingItem *start_el =
                    score()->normalize_state.running ? start_seg->element(track()) : start_seg->effective_element(track());
                if (start_el) {
                    start_element_ = start_el;
                } else {
                    if (score()->normalize_state.running)
                        start_element_ = start_seg->first_element(track2staff(track()));
                    else
                        for (auto voice = track_zero_voice(track()); voice < track_zero_voice(track()) + voices; ++voice) {
                            if (auto *item = start_seg->effective_element(voice)) {
                                start_element_ = item;
                                break;
                            }
                        }
                }
            }
        } break;

        case Anchor::MEASURE: start_element_ = score()->tick2measure(tick()); break;

        case Anchor::CHORDREST: start_element_ = start_cr(); break;
        case Anchor::NOTE: break;
    }
}

void Spanner::compute_end_element() {
    EngravingItem *old_end_element = end_element_;

    do_compute_end_element();

    if (old_end_element && old_end_element->is_chord()) {
        to_chord(old_end_element)->remove_ending_spanner(this);
    }

    Chord *end_chord = end_element_ && end_element_->is_chord() ? to_chord(end_element_) : nullptr;
    if (end_chord) {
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
                end_element_ = end_seg;
            } else {
                track_idx_t track_idx = effective_track2();
                EngravingItem *end_el =
                    score()->normalize_state.running ? end_seg->element(track_idx) : end_seg->effective_element(track_idx);
                if (end_el) {
                    end_element_ = end_el;
                } else {
                    if (score()->normalize_state.running)
                        end_element_ = end_seg->first_element(track2staff(track_idx));
                    else
                        for (auto voice = track_zero_voice(track_idx); voice < track_zero_voice(track_idx) + voices; ++voice) {
                            if (auto *item = end_seg->effective_element(voice)) {
                                end_element_ = item;
                                break;
                            }
                        }
                }
            }
        } break;

        case Anchor::MEASURE: end_element_ = score()->tick2measure(tick2() - Fraction(1, 1920)); break;

        case Anchor::NOTE: break;
        case Anchor::CHORDREST: end_element_ = end_cr(); break;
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
    if (!start_element_) {
        start_element_ = find_start_chord();
    }

    if (start_element_ && start_element_->is_chord()) {
        return to_chord(start_element_);
    }

    return nullptr;
}

Chord *Spanner::end_chord() {
    if (anchor() != Anchor::CHORDREST) {
        return nullptr;
    }
    if (!end_element_ && type() == ElementType::SLUR) {
        end_element_ = find_end_chord();
    }

    if (end_element_ && end_element_->is_chord()) {
        return to_chord(end_element_);
    }

    return nullptr;
}

ChordRest *Spanner::start_cr() {
    assert(anchor() == Anchor::SEGMENT || anchor() == Anchor::CHORDREST);
    if (!start_element_ || start_element_->score() != score()) {
        // TODO: This is a bit weird and prevents this method from being const...
        start_element_ = find_start_cr();
    }
    return (start_element_ && start_element_->is_chord_rest()) ? to_chord_rest(start_element_) : nullptr;
}

ChordRest *Spanner::end_cr() {
    assert(anchor() == Anchor::SEGMENT || anchor() == Anchor::CHORDREST);
    if ((!end_element_ || end_element_->score() != score())) {
        // TODO: This is a bit weird and prevents this method from being const...
        end_element_ = find_end_cr();
    }
    return (end_element_ && end_element_->is_chord_rest()) ? to_chord_rest(end_element_) : nullptr;
}

Chord *Spanner::find_start_chord() const {
    assert(anchor() == Anchor::CHORDREST);
    ChordRest *cr = score()->find_cr(tick(), track());
    return cr && cr->is_chord() ? to_chord(cr) : nullptr;
}

Chord *Spanner::find_end_chord() const {
    assert(anchor() == Anchor::CHORDREST);
    Segment *s = score()->tick2segment_mm(tick2(), false, SegmentType::CHORD_REST);
    ChordRest *end_cr = s ? to_chord_rest(s->element(track2())) : nullptr;
    if (end_cr && !end_cr->is_chord()) {
        end_cr = nullptr;
    }
    return to_chord(end_cr);
}

ChordRest *Spanner::find_start_cr() const {
    assert(anchor() == Anchor::SEGMENT || anchor() == Anchor::CHORDREST);
    if (is_layout_copy()) {
        auto *segment = score()->find_rendered_left_segment(tick(), true);
        return segment ? to_chord_rest(segment->effective_element(track())) : nullptr;
    }
    return score()->find_cr(tick(), track());
}

ChordRest *Spanner::find_end_cr() const {
    assert(anchor() == Anchor::SEGMENT || anchor() == Anchor::CHORDREST);
    Segment *s = is_layout_copy() ? score()->find_rendered_segment(tick2(), false, SegmentType::CHORD_REST, true) :
                                    score()->tick2segment(tick2(), false, SegmentType::CHORD_REST, !score()->normalize_state.running);
    const track_idx_t tr2 = effective_track2();
    ChordRest *end_cr = s ? to_chord_rest(is_layout_copy() ? s->effective_element(tr2) : s->element(tr2)) : nullptr;
    return end_cr;
}

Segment *Spanner::start_segment() const {
    assert(score() != nullptr);

    // Normalization resolves real source anchors without preparing their geometry.
    const bool source_only = score()->normalize_state.running;
    bool mm_rest = !source_only && style().style_b(Sid::CREATE_MULTI_MEASURE_RESTS);
    Fraction start_tick = tick();
    track_idx_t track_idx = track();
    staff_idx_t staff_idx = track2staff(track_idx);

    Segment *start_seg = (source_only ? score()->tick2segment(start_tick, true, SegmentType::CHORD_REST, mm_rest) :
                                        score()->find_rendered_segment(start_tick, true, SegmentType::CHORD_REST, mm_rest));

    if (!start_seg || !(source_only ? start_seg->has_elements(staff_idx) : start_seg->has_effective_elements(staff_idx)) ||
        (is_voice_specific() && !(source_only ? start_seg->element(track_idx) : start_seg->effective_element(track_idx)))) {
        start_seg = (source_only ? score()->tick2segment(start_tick, true, SegmentType::TIME_TICK, mm_rest) :
                                   score()->find_rendered_segment(start_tick, true, SegmentType::TIME_TICK, mm_rest));
    }

    if (!source_only && (!start_seg || (start_seg->is_time_tick_type() && !start_seg->has_effective_elements(staff_idx))) &&
        start_tick < score()->end_tick()) {
        Measure *measure = mm_rest ? score()->tick2measure_mm(start_tick) : score()->tick2measure(start_tick);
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
            (source_only ? score()->tick2right_segment(start_tick, mm_rest) : score()->find_rendered_right_segment(start_tick, mm_rest));
    }

    return start_seg;
}

Segment *Spanner::end_segment() const {
    assert(score() != nullptr);

    // Normalization resolves real source anchors without preparing their geometry.
    const bool source_only = score()->normalize_state.running;
    bool mm_rest = !source_only && style().style_b(Sid::CREATE_MULTI_MEASURE_RESTS);
    Fraction end_tick = tick2();
    track_idx_t track_idx = effective_track2();
    staff_idx_t staff_idx = track2staff(track_idx);

    Segment *end_seg = (source_only ? score()->tick2segment(end_tick, true, SegmentType::CHORD_REST, mm_rest) :
                                      score()->find_rendered_segment(end_tick, true, SegmentType::CHORD_REST, mm_rest));

    if (!end_seg || !(source_only ? end_seg->has_elements(staff_idx) : end_seg->has_effective_elements(staff_idx)) ||
        (is_voice_specific() && !(source_only ? end_seg->element(track_idx) : end_seg->effective_element(track_idx)))) {
        end_seg = (source_only ? score()->tick2segment(end_tick, true, SegmentType::TIME_TICK, mm_rest) :
                                 score()->find_rendered_segment(end_tick, true, SegmentType::TIME_TICK, mm_rest));
    }

    if (!source_only && (!end_seg || (end_seg->is_time_tick_type() && !end_seg->has_effective_elements(staff_idx))) &&
        !end_tick.is_zero()) {
        Measure *measure = mm_rest ? score()->tick2measure_mm(end_tick) : score()->tick2measure(end_tick);
        if (measure) {
            TimeTickAnchor *anchor = EditTimeTickAnchors::create_time_tick_anchor(measure, end_tick - measure->tick(),
                                                                                  track2staff(track_idx), !source_only, !source_only);
            if (!source_only) EditTimeTickAnchors::update_layout(measure);
            return anchor->segment();
        }
    }

    if (!end_seg) {
        end_seg = (source_only ? score()->tick2left_segment(end_tick, mm_rest) : score()->find_rendered_left_segment(end_tick, mm_rest));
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

Measure *Spanner::start_measure() const { return to_measure(start_element_); }

Measure *Spanner::end_measure() const {
    assert(anchor() == Spanner::Anchor::MEASURE);
    return to_measure(end_element_);
}

Measure *Spanner::find_start_measure() const {
    if (!start_element_) {
        return nullptr;
    }

    return to_measure(start_element_->find_ancestor(ElementType::MEASURE));
}

Measure *Spanner::find_end_measure() const {
    if (!end_element_) {
        return nullptr;
    }

    return to_measure(end_element_->find_ancestor(ElementType::MEASURE));
}

void Spanner::set_visible_impl(bool f) {
    if (is_slur_tie()) {
        if (is_layout_data_current()) {
            for (SlurTieSegmentData &ss : static_cast<SlurTie *>(this)->mutldata()->slur_segments) {
                ss.visible = f;
            }
        }
    } else {
        for (SpannerSegment *ss : spanner_segments()) {
            ss->EngravingItem::set_visible_impl(f);
        }
    }
    EngravingItem::set_visible_impl(f);
}

void Spanner::set_autoplace_impl(bool f) {
    if (is_slur_tie()) {
        if (is_layout_data_current()) {
            for (SlurTieSegmentData &ss : static_cast<SlurTie *>(this)->mutldata()->slur_segments) {
                ss.autoplace = f;
            }
        }
    } else {
        for (SpannerSegment *ss : spanner_segments()) {
            ss->EngravingItem::set_autoplace_impl(f);
        }
    }
    EngravingItem::set_autoplace_impl(f);
}

void Spanner::set_color_impl(const Color &col) {
    if (is_slur_tie()) {
        if (is_layout_data_current()) {
            for (SlurTieSegmentData &ss : static_cast<SlurTie *>(this)->mutldata()->slur_segments) {
                ss.color = col;
            }
        }
    } else {
        for (SpannerSegment *ss : spanner_segments()) {
            ss->EngravingItem::set_color_impl(col);
        }
    }
    EngravingItem::set_color_impl(col);
}

void Spanner::set_z_impl(int val) {
    if (is_slur_tie()) {
        if (is_layout_data_current()) {
            for (SlurTieSegmentData &ss : static_cast<SlurTie *>(this)->mutldata()->slur_segments) {
                ss.z = val;
            }
        }
    } else {
        for (SpannerSegment *ss : spanner_segments()) {
            ss->EngravingItem::set_z_impl(val);
        }
    }
    EngravingItem::set_z_impl(val);
}

void Spanner::set_start_element(EngravingItem *e) {
#ifndef NDEBUG
    if (anchor() == Anchor::NOTE) {
        assert(!e || e->is_note());
    }
#endif
    start_element_ = e;
}

void Spanner::set_end_element(EngravingItem *e) {
    if (is_laissez_vib()) {
        static_cast<LaissezVib *>(this)->set_end_element_impl(e);
        return;
    }
    set_end_element_impl(e);
}

void Spanner::set_end_element_impl(EngravingItem *e) {
#ifndef NDEBUG
    if (anchor() == Anchor::NOTE) {
        assert(!e || e->is_note());
    }
#endif
    end_element_ = e;
}

void Spanner::set_tick(const Fraction &v) {
    if (tick_ == v) {
        return;
    }

    touch_source_subtree(*this);
    tick_ = v;

    Score *score = this->score();

    if (score && is_in_spanner_map()) {
        score->spanner_map().set_dirty();
    }
}

void Spanner::set_tick2(const Fraction &f) {
    Fraction ticks = f - tick_;
    IF_ASSERT_FAILED(f >= tick_) {
        ticks = tick_ - f;
        tick_ = f;
    }
    set_ticks(ticks);
}

void Spanner::set_ticks(const Fraction &f) {
    if (ticks_ == f) {
        return;
    }

    IF_ASSERT_FAILED(f.positive()) { ticks_ = -f; }
    else {
        ticks_ = f;
    }

    Score *score = this->score();

    if (score && is_in_spanner_map()) {
        score->spanner_map().set_dirty();
    }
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

track_idx_t Spanner::track2() const { return can_be_cross_staff() ? track2_ : track_; }

void Spanner::set_track2(track_idx_t v) {
    if (!can_be_cross_staff()) {
        return;
    }

    track2_ = v;
}

track_idx_t Spanner::effective_track2() const { return can_be_cross_staff() && track2_ != muse::nidx ? track2_ : track_; }

void Spanner::trigger_layout_impl() const {
    // Don't trigger layout until the tick is correctly set, otherwise is triggers layout of the entire score
    if (tick_.numerator() < 0) {
        return;
    }

    // Spanners do not have parent even when added to a score, so can't check parent here
    const track_idx_t tr2 = effective_track2();
    score()->set_layout(tick_, tick_ + ticks_, staff_idx(), track2staff(tr2), this);
}

const loia::Vec<SpannerSegment *> &Spanner::spanner_segments() const {
    static const loia::Vec<SpannerSegment *> empty;
    return is_layout_data_current() ? ldata()->segments : empty;
}

size_t Spanner::nsegments() const {
    if (is_slur_tie()) {
        return static_cast<const SlurTie *>(this)->slur_segments().size();
    }
    if (has_value_line_segments()) {
        return static_cast<const SLine *>(this)->value_line_segment_count();
    }
    return spanner_segments().size();
}

void Spanner::reset_segment_overrides(PropertyGroup group) {
    if (score()->is_master()) return;
    const auto erased = authored_overrides.entries.erase_if([group](const auto &entry) noexcept {
        const auto key = entry.child;
        return (key.role == AuthoredChildRole::SPANNER_SEGMENT || key.role == AuthoredChildRole::SEGMENT_TEXT ||
                (nested_spanner_role(key.role) && key.subordinal == 1)) &&
               property_group(entry.pid) == group;
    });
    if (erased && has_layout_data()) score()->layout_data_store()->erase(*this);
}

void Spanner::fixup_segments(unsigned int target_number, loia::FnRef<SpannerSegment *()> create_segment) {
    auto &segments = mutldata()->segments;
    if (segments.size() > target_number) {
        while (segments.size() > target_number) {
            auto *segment = segments.back();
            if (auto *store = score()->layout_data_store()) store->retire_spanner_borrowers(*segment);
            segments.pop_back();
            segment->move_to_system(nullptr);
            delete segment;
        }
    }
    while (segments.size() < target_number) add(create_segment());
    for (size_t i = 0; i < segments.size(); ++i)
        set_layout_child_key(*segments[i], {AuthoredChildRole::SPANNER_SEGMENT, static_cast<uint32_t>(i)});
}

bool Spanner::is_user_modified_impl() const {
    if (nested_spanner_role(authored_child.role)) {
        const auto *table = authored_override_table(authored_override_owner(*this));
        return table && std::ranges::any_of(table->entries, [&](const auto &entry) { return entry.child.role == authored_child.role; });
    }
    return !authored_overrides.entries.empty();
}

Spanner::LayoutData::~LayoutData() {
    if (!segments.empty()) {
        for (auto *segment : segments) {
            if (auto *store = segment->score()->layout_data_store()) store->retire_spanner_borrowers(*segment);
            segment->move_to_system(nullptr);
        }
        muse::delete_all(segments);
    }
}

void Spanner::erase_spanner_segments() {
    if (is_slur_tie()) {
        static_cast<SlurTie *>(this)->erase_slur_segments();
        return;
    }
    if (has_value_line_segments()) {
        static_cast<SLine *>(this)->erase_value_line_segments();
        if (is_guitar_bend()) {
            static_cast<GuitarBend *>(this)->erase_hold_segments();
        }
        return;
    }
    if (!has_layout_data()) return;
    auto &segments = mutldata()->segments;
    for (auto *segment : segments) {
        if (auto *store = score()->layout_data_store()) store->retire_spanner_borrowers(*segment);
        segment->move_to_system(nullptr);
    }
    muse::delete_all(segments);
    segments.clear();
}

void Spanner::erase_detached_segments() {
    if (is_slur_tie()) {
        static_cast<SlurTie *>(this)->erase_detached_slur_segments();
        return;
    }
    if (has_value_line_segments()) {
        static_cast<SLine *>(this)->erase_detached_value_line_segments();
        return;
    }
    if (!has_layout_data()) return;
    auto &segments = mutldata()->segments;
    for (size_t i = 0; i < segments.size();) {
        auto *segment = segments[i];
        if (segment->system()) {
            ++i;
            continue;
        }
        if (auto *store = score()->layout_data_store()) store->retire_spanner_borrowers(*segment);
        segments.erase(segments.begin() + i);
        delete segment;
    }
}

bool SpannerSegment::collect_for_drawing_impl() const {
    return EngravingItem::collect_for_drawing_impl() && (spanner()->either_end_visible() || system_flag());
}
} // namespace mu::engraving
