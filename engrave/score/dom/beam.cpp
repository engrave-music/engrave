module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

module engrave.score.dom:impl_beam;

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
import :beam;
import :text;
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

using namespace engrave::base;
using namespace engrave::score;

namespace engrave::score {
static const ElementStyle beam_style = ElementStyle::of(StyledProperty{Sid::BEAM_NO_SLOPE, Pid::BEAM_NO_SLOPE});

//---------------------------------------------------------
//   Beam
//---------------------------------------------------------

Beam::Beam(Score *parent) : BeamBase(ElementType::BEAM, parent->dummy()) {
    init_element_style(&::engrave::score::beam_style);
    reset_property(Pid::BEAM_CROSS_STAFF_MOVE);
}

System *Beam::system() const {
    const auto members = rendered_elements();
    if (members.empty()) {
        return nullptr;
    }
    Measure *measure = members.front()->measure();
    return measure ? measure->system() : nullptr;
}

EngravingItem *Beam::layout_parent_impl() const { return system(); }

staff_idx_t Beam::v_staff_idx_impl() const { return ldata()->visual_staff_idx.value_or(staff_idx()); }

Staff *Beam::visual_staff() const { return has_staff() && !score()->staves().empty() ? score()->staff(v_staff_idx()) : nullptr; }

double Beam::visual_spatium() const {
    const Staff *staff = visual_staff();
    return staff ? staff->spatium(this) : style().spatium();
}

//---------------------------------------------------------
//   Beam
//---------------------------------------------------------

Beam::Beam(const Beam &b) : BeamBase(b) {
    if (is_checkpoint_copy_active()) {
        authored_overrides = b.authored_overrides;
        elements_ = b.elements_;
        is_grace_ = b.is_grace_;
        cross_ = b.cross_;
        full_cross_ = b.full_cross_;
        grow_left_ = b.grow_left_;
        grow_right_ = b.grow_right_;
        beam_dist_ = b.beam_dist_;
        beam_spacing_ = b.beam_spacing_;
        beam_width_ = b.beam_width_;
        is_beside_tab_staff_ = b.is_beside_tab_staff_;
        tab_ = nullptr;
        min_cr_move_ = b.min_cr_move_;
        max_cr_move_ = b.max_cr_move_;
        cross_beam_pos_ = b.cross_beam_pos_;
        no_slope_ = b.no_slope_;
        slope_ = b.slope_;
        note_positions_ = b.note_positions_;
        trem_anchors_ = b.trem_anchors_;
        return;
    }

    clone_authored_overrides(authored_overrides, b.authored_overrides, *master_score()->eid_register());
    elements_ = b.elements_;
    grow_left_ = b.grow_left_;
    grow_right_ = b.grow_right_;
    beam_dist_ = b.beam_dist_;
    min_cr_move_ = b.min_cr_move_;
    max_cr_move_ = b.max_cr_move_;
    is_grace_ = b.is_grace_;
    cross_ = b.cross_;
    full_cross_ = b.full_cross_;
    slope_ = b.slope_;
}

//---------------------------------------------------------
//   Beam
//---------------------------------------------------------

Beam::~Beam() {
    if (score()) {
        if (auto *store = score()->layout_data_store()) store->retire_beam_borrowers(*this);
    }
    const BeamId self_id = dom_handle<Beam>();
    for (ChordRestId cr_id : elements_) {
        if (ChordRest *cr = resolve(cr_id)) {
            if (cr->authored_beam_id() == self_id) cr->set_beam(nullptr);
        }
    }
}

loia::SmallVec<ChordRest *, 8> Beam::elements() const {
    loia::SmallVec<ChordRest *, 8> result;
    result.reserve(elements_.size());
    for (ChordRestId id : elements_) {
        if (ChordRest *cr = resolve(id)) {
            result.push_back(cr);
        }
    }
    return result;
}

void Beam::remove_element_id(ChordRestId id) { engrave::base::remove(elements_, id); }

bool Beam::empty() const {
    for (ChordRestId id : elements_) {
        if (resolve(id)) {
            return false;
        }
    }
    return true;
}

bool Beam::contains(const ChordRest *cr) const {
    if (!cr || cr->dom_id().is_null()) {
        return false;
    }
    const ChordRestId id{cr->dom_id()};
    return loia::find(elements_.begin(), elements_.end(), id) != elements_.end();
}

loia::SmallVec<ChordRest *, 8> Beam::rendered_elements() const {
    if (has_layout_data() && ldata()->members) {
        const auto &members = *ldata()->members;
        loia::SmallVec<ChordRest *, 8> result;
        result.reserve(members.size());
        for (ChordRest *cr : members) {
            result.push_back(cr);
        }
        return result;
    }
    return elements();
}

loia::Vec<ChordRest *> &Beam::rendered_elements() {
    auto *data = mutldata();
    if (!data->members) {
        loia::Vec<ChordRest *> resolved;
        resolved.reserve(elements_.size());
        for (ChordRestId id : elements_) {
            if (ChordRest *cr = resolve(id)) {
                resolved.push_back(cr);
            }
        }
        data->members = loia::move(resolved);
    }
    return *data->members;
}

void Beam::add_rendered(ChordRest *cr) {
    auto &members = rendered_elements();
    if (!engrave::base::contains(members, cr)) {
        const auto at = loia::upper_bound(members.begin(), members.end(), cr,
                                          [](const auto *left, const auto *right) noexcept { return left->tick() < right->tick(); });
        members.insert(at, cr);
    }
    cr->mutldata()->rendered_beam = this;
}

void Beam::remove_rendered(ChordRest *cr) {
    engrave::base::remove(rendered_elements(), cr);
    cr->mutldata()->rendered_beam = nullptr;
    cr->clear_beamlet();
}

//---------------------------------------------------------
//   add
//---------------------------------------------------------

void Beam::add_impl(EngravingItem *e) {
    if (e->is_chord_rest()) {
        add_chord_rest(to_chord_rest(e));
        e->added();
    }
}

//---------------------------------------------------------
//   remove
//---------------------------------------------------------

void Beam::remove_impl(EngravingItem *e) {
    if (e->is_chord_rest()) {
        remove_chord_rest(to_chord_rest(e));
        e->removed();
    }
}

//---------------------------------------------------------
//   addChordRest
//---------------------------------------------------------

void Beam::add_chord_rest(ChordRest *a) {
    LOIA_DEBUG_ASSERT(a && !a->dom_id().is_null());
    source_child_added(*score(), this);
    a->set_beam(this);
    const ChordRestId a_id{a->dom_id()};
    if (!engrave::base::contains(elements_, a_id)) {
        //
        // insert element in same order as it appears
        // in the score
        //
        if (a->segment() && !elements_.empty()) {
            for (loia::usize i = 0; i < elements_.size(); ++i) {
                ChordRest *el = resolve(elements_[i]);
                Segment *s = el ? el->segment() : nullptr;
                if (s && ((s->tick() > a->segment()->tick()) ||
                          ((s->tick() == a->segment()->tick()) && (a->segment()->next(SegmentType::CHORD_REST) == s)))) {
                    elements_.insert(elements_.begin() + i, a_id);
                    return;
                }
            }
        }
        elements_.push_back(a_id);
    }
}

//---------------------------------------------------------
//   removeChordRest
//---------------------------------------------------------

void Beam::remove_chord_rest(ChordRest *a) {
    if (has_layout_data()) remove_rendered(a);
    const ChordRestId a_id = EngravingObject::dom_handle(a);
    if (!engrave::base::remove(elements_, a_id)) {
        LOGD("Beam::remove(): cannot find ChordRest");
    }
    a->set_beam(nullptr);
    if (elements_.empty()) source_child_removed(*score(), this);
}

const Chord *Beam::find_chord_with_custom_stem_direction() const {
    for (const ChordRest *rest : rendered_elements()) {
        if (!rest->is_chord()) {
            continue;
        }

        const Chord *chord = to_chord(rest);
        if (chord->stem_direction() != DirectionV::AUTO) {
            return chord;
        }
    }

    return nullptr;
}

const BeamSegment *Beam::top_level_segment_for_element(const ChordRest *element) const {
    const loia::Vec<BeamSegment> &segments = beam_segments();
    loia::usize segments_size = segments.size();

    IF_ASSERT_FAILED(segments_size > 0) { return nullptr; }

    const BeamSegment *cur_segment = &segments[0];
    if (segments_size == 1) {
        return cur_segment;
    }

    for (const BeamSegment &segment : segments) {
        if (segment.level <= cur_segment->level) {
            continue;
        }
        Fraction element_tick = element->tick();
        if (segment.start_tick <= element_tick && segment.end_tick >= element_tick) {
            cur_segment = &segment;
        }
    }

    return cur_segment;
}

//---------------------------------------------------------
//   move
//---------------------------------------------------------

void Beam::move_impl(const PointF &offset) {
    EngravingItem::move_impl(offset);
    for (BeamSegment &bs : beam_segments()) {
        bs.line.translate(offset);
    }
}

void Beam::calc_beam_breaks(const ChordRest *cr, const ChordRest *prev_cr, int level, bool &is_broken16, bool &is_broken32) const {
    BeamMode beam_mode = cr->beam_mode();
    if (cr->is_rest() && (beam_mode == BeamMode::MID || beam_mode == BeamMode::BEGIN16 || beam_mode == BeamMode::BEGIN32)) {
        // when a rest has beamMode MID we can just ignore it entirely and allow any beams to continue through
        switch (beam_mode) {
            case BeamMode::MID: is_broken16 = is_broken32 = false; break;
            case BeamMode::BEGIN16:
                is_broken16 = level > 0;
                is_broken32 = false;
                break;
            case BeamMode::BEGIN32:
                is_broken16 = false;
                is_broken32 = level > 1;
                break;
            default:
                // should be unreachable
                LOIA_DEBUG_ASSERT(false);
        }
        return;
    }
    // get default beam mode -- based on time signature preferences
    const Groups &group = cr->staff()->group(cr->measure()->tick());
    BeamMode default_beam_mode = group.base_beam_mode(cr, prev_cr);

    bool is_manually_broken16 = level >= 1 && beam_mode == BeamMode::BEGIN16;
    bool is_manually_broken32 = level >= 2 && beam_mode == BeamMode::BEGIN32;
    bool is_default_broken16 = beam_mode == BeamMode::AUTO && level >= 1 && default_beam_mode == BeamMode::BEGIN16;
    bool is_default_broken32 = beam_mode == BeamMode::AUTO && level >= 2 && default_beam_mode == BeamMode::BEGIN32;

    is_broken16 = is_manually_broken16 || is_default_broken16;
    is_broken32 = is_manually_broken32 || is_default_broken32;

    // deal with beam-embedded triplets by breaking beams as if they are their underlying durations
    // note that we use max(hooks, 1) here because otherwise we'd end up breaking the main (level 0) beam for
    // tuplets that take up non-beamed amounts of space (eg. 16th note quintuplets)
    // a tuplet's total duration needn't be a single note value, so truncate it
    if (level > 0 && prev_cr && cr->beam_mode() == BeamMode::AUTO) {
        if (cr->tuplet() && cr->tuplet() != prev_cr->tuplet()) {
            // this cr starts a tuplet
            int beams = loia::max(TDuration(cr->tuplet()->ticks(), /*truncate*/ true).hooks(), 1);
            if (beams <= level) {
                is_broken16 = level == 1;
                is_broken32 = level >= 2;
            }
        } else if (prev_cr->tuplet() && prev_cr->tuplet() != cr->tuplet()) {
            // this is a non-tuplet cr that is first after a tuplet
            int beams = loia::max(TDuration(prev_cr->tuplet()->ticks(), /*truncate*/ true).hooks(), 1);
            if (beams <= level) {
                is_broken16 = level == 1;
                is_broken32 = level >= 2;
            }
        }
    }
}

//---------------------------------------------------------
//   spatiumChanged
//---------------------------------------------------------

void Beam::spatium_changed_impl(double, double) {}

bool Beam::can_continue_across_measure(const ChordRest *prev, const ChordRest *next) {
    const auto mode = next->beam_mode();
    const auto prev_mode = prev->beam_mode();
    const auto *measure = prev->measure();
    return (mode == BeamMode::MID || mode == BeamMode::END || mode == BeamMode::BEGIN16 || mode == BeamMode::BEGIN32) &&
           prev_mode != BeamMode::END && prev_mode != BeamMode::NONE && prev_mode != BeamMode::INVALID && !measure->line_break() &&
           !measure->page_break() && !measure->section_break() && measure->next() == next->measure() &&
           measure->end_tick() == next->measure()->tick() && !(prev->is_chord() && prev->duration_type().type() <= DurationType::V_QUARTER);
}

loia::Vec<ChordRest *> compute_beam_group(ChordRest &member) {
    auto *anchor = &member;
    loia::Vec<ChordRest *> result;
    ChordRest *pending = nullptr;
    loia::Vec<ChordRest *> group;
    bool found = false;
    const auto finish = [&] {
        const auto at = loia::find(group.begin(), group.end(), anchor);
        if (at != group.end()) {
            result = group;
            found = true;
        }
        group.clear();
    };
    const auto consume = [&](ChordRest *cr, BeamMode mode, bool grace) {
        const auto step = beam_group_step(pending, !group.empty(), cr, mode, grace);
        if (step.finish_before) finish();
        if (step.first) group.push_back(step.first);
        if (step.append) group.push_back(cr);
        if (step.finish_after) finish();
        pending = step.pending;
    };
    if (anchor->is_grace()) {
        auto *main = to_chord(anchor->ownership_parent());
        for (const auto &notes : loia::Array{main->grace_notes_before(), main->grace_notes_after()}) {
            if (loia::find(notes.begin(), notes.end(), anchor) == notes.end()) continue;
            for (auto *cr : notes) consume(cr, Groups::grace_beam_mode(cr), true);
            finish();
        }
    } else if (anchor->segment()) {
        ChordRest *previous_measure_last = nullptr;
        for (auto *measure = anchor->score()->first_measure(); measure && !found; measure = measure->next_measure()) {
            const ChordRest *prev = nullptr;
            bool first = true;
            for (auto *segment = measure->first(SegmentType::CHORD_REST); segment; segment = segment->next(SegmentType::CHORD_REST)) {
                auto *cr = to_chord_rest(segment->element(anchor->track()));
                if (!cr) continue;
                if (first && (!previous_measure_last || !Beam::can_continue_across_measure(previous_measure_last, cr))) {
                    finish();
                    pending = nullptr;
                }
                first = false;
                consume(cr, Groups::actual_beam_mode(cr, prev), false);
                prev = cr;
                previous_measure_last = cr;
            }
            if (first) {
                finish();
                pending = nullptr;
                previous_measure_last = nullptr;
            }
        }
        finish();
    }
    return result;
}

// A system boundary can split a group only between member measures.
loia::usize beam_fragment_bound(loia::Span<ChordRest *const> members) {
    loia::usize count = 0;
    const Measure *last = nullptr;
    for (auto *member : members) {
        if (member->measure() != last && member->ticks().is_not_zero()) {
            ++count;
            last = member->measure();
        }
    }
    return count;
}

loia::Vec<ChordRest *> Beam::source_elements() const {
    loia::Vec<ChordRest *> members;
    const auto append = [&](ChordRest *cr) {
        if (!engrave::base::contains(members, cr)) members.push_back(cr);
    };
    for (ChordRest *anchor : elements()) {
        const auto group = compute_beam_group(*anchor);
        if (group.empty()) {
            append(anchor);
            continue;
        }
        const auto first = loia::find_if(group.begin(), group.end(), [](const auto *cr) { return cr->authored_beam(); });
        auto *owner = first == group.end() ? nullptr : (*first)->authored_beam();
        // Leading members belong to the first anchor; subsequent members
        // stay with the latest anchor, so authored ownership never overlaps.
        for (auto *cr : group) {
            if (cr->authored_beam()) owner = cr->authored_beam();
            if (owner == this) append(cr);
        }
    }
    return members;
}

loia::Pair<int, int> Beam::source_staff_move_bounds() const {
    loia::Optional<loia::Pair<int, int>> bounds;
    for (const auto *member : source_elements()) {
        if (!member->is_chord()) continue;
        const int move = member->staff_move();
        if (!bounds)
            bounds = {move, move};
        else {
            bounds->first = loia::min(bounds->first, move);
            bounds->second = loia::max(bounds->second, move);
        }
    }
    return bounds.value_or(loia::Pair{0, 0});
}

void Beam::set_direction_impl(DirectionV d) {
    const auto [min_move, max_move] = source_staff_move_bounds();
    if (direction() == d || min_move != max_move) {
        return;
    }

    do_set_direction(d);

    const auto members = source_elements();
    for (ChordRest *e : members) {
        if (e->is_chord()) {
            to_chord(e)->change_property(Pid::STEM_DIRECTION, d);
        }
    }
}

void Beam::set_as_feathered(const bool slower) {
    if (slower) {
        change_property(Pid::GROW_LEFT, 1.0);
        change_property(Pid::GROW_RIGHT, 0.0);
    } else {
        change_property(Pid::GROW_LEFT, 0.0);
        change_property(Pid::GROW_RIGHT, 1.0);
    }
}

//---------------------------------------------------------
//   reset
//---------------------------------------------------------

void Beam::reset_impl() {
    if (!real_is_equal(grow_left(), 1.0)) {
        change_property(Pid::GROW_LEFT, 1.0);
    }
    if (!real_is_equal(grow_right(), 1.0)) {
        change_property(Pid::GROW_RIGHT, 1.0);
    }
    if (has_manual_beam_position()) {
        change_property(Pid::BEAM_POS, PropertyValue::from_value(beam_pos()));
        change_property(Pid::USER_MODIFIED, false);
    }
    change_property(Pid::STEM_DIRECTION, DirectionV::AUTO);
    reset_property_linked(Pid::BEAM_NO_SLOPE);
    reset_property_linked(Pid::BEAM_CROSS_STAFF_MOVE);
    change_property(Pid::GENERATED, true);
}

//---------------------------------------------------------
//   triggerLayout
//---------------------------------------------------------

void Beam::trigger_layout_impl() const {
    if (const auto els = elements(); !els.empty()) {
        els.front()->trigger_layout();
        els.back()->trigger_layout();
    }
}

//---------------------------------------------------------
//   beamPos
//---------------------------------------------------------

PairF Beam::beam_pos() const {
    const AuthoredOverrideEntry *last = nullptr;
    for (const auto &entry : authored_overrides.entries) {
        if (entry.child.role == AuthoredChildRole::BEAM_FRAGMENT && entry.child.direction == direction_idx() && entry.pid == Pid::BEAM_POS)
            if (!last || last->child.ordinal < entry.child.ordinal) last = &entry;
    }
    return last ? last->value.value<PairF>() : PairF(0.0, 0.0);
}

//---------------------------------------------------------
//   setBeamPos
//---------------------------------------------------------

void Beam::set_beam_pos(const PairF &bp) {
    loia::u32 ordinal = 0;
    bool found = false;
    for (const auto &entry : authored_overrides.entries) {
        if (entry.child.role == AuthoredChildRole::BEAM_FRAGMENT && entry.child.direction == direction_idx() &&
            entry.pid == Pid::BEAM_POS) {
            ordinal = found ? loia::max(ordinal, entry.child.ordinal) : entry.child.ordinal;
            found = true;
        }
    }
    const PairF value = no_slope() ? PairF((bp.first + bp.second) * 0.5, (bp.first + bp.second) * 0.5) : bp;
    authored_overrides.set({{AuthoredChildRole::BEAM_FRAGMENT, ordinal, static_cast<loia::u8>(direction_idx())},
                            Pid::BEAM_POS,
                            PropertyValue::from_value(value),
                            PropertyFlags::NOSTYLE});
}

void Beam::set_no_slope(bool b) {
    no_slope_ = b;
    if (b && has_manual_beam_position()) set_beam_pos(beam_pos());
}

void Beam::compute_and_set_slope() {
    double x_diff = end_anchor_.x() - start_anchor_.x();
    double y_diff = end_anchor_.y() - start_anchor_.y();
    if (loia::abs(x_diff) < 0.5 * visual_spatium()) {
        // Temporary safeguard: a beam this short is invalid, and exists only as a temporary state,
        // so don't try to compute the slope as it will be wrong. Needs a better solution in future.
        set_slope(0.0);
    } else {
        set_slope(y_diff / x_diff);
    }
}

//---------------------------------------------------------
//   getProperty
//---------------------------------------------------------

PropertyValue Beam::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::GROW_LEFT: return grow_left();
        case Pid::GROW_RIGHT: return grow_right();
        case Pid::BEAM_POS: return PropertyValue::from_value(beam_pos());
        case Pid::BEAM_NO_SLOPE: return no_slope();
        case Pid::POSITION_LINKED_TO_MASTER:
        case Pid::APPEARANCE_LINKED_TO_MASTER:
            for (ChordRest *chord_rest : elements()) {
                bool linked = chord_rest->get_property(property_id).to_bool();
                if (!linked) {
                    return false;
                }
            }
            return true;
        default: return BeamBase::get_property_impl(property_id);
    }
}

//---------------------------------------------------------
//   setProperty
//---------------------------------------------------------

bool Beam::set_property_impl(Pid property_id, const PropertyValue &v) {
    if (property_id == Pid::GENERATED) return EngravingItem::set_property_impl(property_id, v);
    switch (property_id) {
        case Pid::GROW_LEFT: set_grow_left(v.to_double()); break;
        case Pid::GROW_RIGHT: set_grow_right(v.to_double()); break;
        case Pid::BEAM_POS: set_beam_pos(v.value<PairF>()); break;
        case Pid::USER_MODIFIED: set_manual_beam_position(v.to_bool()); break;
        case Pid::BEAM_NO_SLOPE: set_no_slope(v.to_bool()); break;
        case Pid::POSITION_LINKED_TO_MASTER:
        case Pid::APPEARANCE_LINKED_TO_MASTER:
            if (v.to_bool() == true) {
                for (ChordRest *chord_rest : elements()) {
                    // when re-linking, re-link all the chords
                    chord_rest->set_property(property_id, v);
                }
                reset_property(Pid::STEM_DIRECTION);
                break;
            }
        // fall through
        default:
            if (!BeamBase::set_property_impl(property_id, v)) {
                return false;
            }
            break;
    }
    trigger_layout();
    if (property_id != Pid::BEAM_POS && property_id != Pid::BEAM_NO_SLOPE && property_id != Pid::USER_MODIFIED) set_generated(false);
    return true;
}

//---------------------------------------------------------
//   propertyDefault
//---------------------------------------------------------

PropertyValue Beam::property_default_impl(Pid id) const {
    switch (id) {
        case Pid::GROW_LEFT: return 1.0;
        case Pid::GROW_RIGHT: return 1.0;
        case Pid::BEAM_POS: return PropertyValue::from_value(beam_pos());
        default: return BeamBase::property_default_impl(id);
    }
}

//---------------------------------------------------------
//   addSkyline
//    add beam shape to skyline
//---------------------------------------------------------

void Beam::add_skyline(Skyline &sk) {
    if (beam_segments().empty() || !add_to_skyline()) {
        return;
    }

    // Only add the outer segment, no need to add the inner one
    sk.add(beam_segments().front().shape());
}

//---------------------------------------------------------
//   tick
//---------------------------------------------------------

Fraction Beam::tick_impl() const {
    const auto members = is_layout_copy() ? rendered_elements() : elements();
    return (members.empty() || !members.front()->segment()) ? Fraction(0, 1) : members.front()->segment()->tick();
}

//---------------------------------------------------------
//   rtick
//---------------------------------------------------------

Fraction Beam::rtick_impl() const {
    const auto members = is_layout_copy() ? rendered_elements() : elements();
    return members.empty() ? Fraction(0, 1) : members.front()->segment()->rtick();
}

//---------------------------------------------------------
//   ticks
//    calculate the ticks of all chords and rests connected by the beam
//---------------------------------------------------------

Fraction Beam::ticks() const {
    Fraction ticks = Fraction(0, 1);
    for (ChordRest *cr : rendered_elements()) {
        ticks += cr->actual_ticks();
    }
    return ticks;
}

} // namespace engrave::score

//---------------------------------------------------------
//   containsChord
//---------------------------------------------------------
bool Beam::has_all_rests() {
    for (ChordRest *cr : rendered_elements()) {
        if (cr && cr->is_chord()) {
            return false;
        }
    }
    return true;
}

void Beam::clear_beam_segments_impl() {
    for (ChordRest *chord_rest : rendered_elements()) {
        chord_rest->clear_beamlet();
    }

    BeamBase::clear_beam_segments_impl();
}

//-------------------------------------------------------
// BEAM SEGMENT CLASS
//-------------------------------------------------------

BeamSegment::BeamSegment(EngravingItem *b) : parent_element(b) {
    DO_ASSERT(parent_element->is_type(ElementType::BEAM) || parent_element->is_type(ElementType::TREMOLO_TWOCHORD));
}

Shape BeamSegment::shape() const {
    Shape shape;
    PointF start_point = line.p1();
    PointF end_point = line.p2();
    double beam_width = parent_element->is_beam() ? item_cast<const Beam *>(parent_element)->beam_width_ :
                                                    item_cast<const TremoloTwoChord *>(parent_element)->ldata()->beam_width;
    // This is the case of right-beamlets
    if (start_point.x() > end_point.x()) {
        loia::swap(start_point, end_point);
    }
    double beam_horizontal_length = end_point.x() - start_point.x();
    // If beam is horizontal, one rectangle is enough
    if (engrave::base::real_is_equal(start_point.y(), end_point.y())) {
        RectF rect(start_point.x(), start_point.y(), beam_horizontal_length, beam_width / 2);
        rect.adjust(0.0, -beam_width / 2, 0.0, 0.0);
        shape.add(rect, parent_element);
        return shape;
    }
    // If not, break the beam shape into multiple rectangles
    double beam_height_diff = end_point.y() - start_point.y();
    const double spatium = parent_element->is_beam() ? to_beam(parent_element)->visual_spatium() : parent_element->spatium();
    int sub_boxes_count = loia::floor(beam_horizontal_length / spatium);
    sub_boxes_count = loia::max(sub_boxes_count, 1); // at least one rectangle, of course (avoid division by zero)
    double horizontal_step = beam_horizontal_length / sub_boxes_count;
    double vertical_step = beam_height_diff / sub_boxes_count;
    loia::Vec<PointF> points_on_beam_line;
    points_on_beam_line.reserve(sub_boxes_count);
    points_on_beam_line.push_back(start_point);
    for (int i = 0; i < sub_boxes_count - 1; ++i) {
        PointF next_point = points_on_beam_line.back() + PointF(horizontal_step, vertical_step);
        points_on_beam_line.push_back(next_point);
    }
    for (PointF point : points_on_beam_line) {
        RectF rect(point.x(), point.y(), horizontal_step, beam_width / 2);
        rect.adjust(0.0, -beam_width / 2, 0.0, 0.0);
        shape.add(rect, parent_element);
    }
    return shape;
}

Beam::LayoutData::~LayoutData() { engrave::base::delete_all(fragments); }
