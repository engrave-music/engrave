module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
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

/**
 \file
 Implementation of classes Clef (partial) and ClefList (complete).
*/

using namespace engrave::score;

namespace engrave::score {
// table must be in sync with enum ClefType in types.h
const ClefInfo ClefInfo::clef_table[] = {
    //                     line pOff|-lines for sharps---||---lines for flats--   |  symbol                | valid in staff group
    {ClefType::G, 2, 45, {0, 3, -1, 2, 5, 1, 4, 4, 1, 5, 2, 6, 3, 7}, SymId::G_CLEF, StaffGroup::STANDARD},
    {ClefType::G15_MB, 2, 31, {0, 3, -1, 2, 5, 1, 4, 4, 1, 5, 2, 6, 3, 7}, SymId::G_CLEF15MB, StaffGroup::STANDARD},
    {ClefType::G8_VB, 2, 38, {0, 3, -1, 2, 5, 1, 4, 4, 1, 5, 2, 6, 3, 7}, SymId::G_CLEF8VB, StaffGroup::STANDARD},
    {ClefType::G8_VA, 2, 52, {0, 3, -1, 2, 5, 1, 4, 4, 1, 5, 2, 6, 3, 7}, SymId::G_CLEF8VA, StaffGroup::STANDARD},
    {ClefType::G15_MA, 2, 59, {0, 3, -1, 2, 5, 1, 4, 4, 1, 5, 2, 6, 3, 7}, SymId::G_CLEF15MA, StaffGroup::STANDARD},
    {ClefType::G8_VB_O, 2, 38, {0, 3, -1, 2, 5, 1, 4, 4, 1, 5, 2, 6, 3, 7}, SymId::G_CLEF8VB_OLD, StaffGroup::STANDARD},
    {ClefType::G8_VB_P, 2, 45, {0, 3, -1, 2, 5, 1, 4, 4, 1, 5, 2, 6, 3, 7}, SymId::G_CLEF8VB_PARENS, StaffGroup::STANDARD},
    {ClefType::G_1, 1, 47, {2, 5, 1, 4, 7, 3, 6, 6, 3, 7, 4, 8, 5, 9}, SymId::G_CLEF, StaffGroup::STANDARD},

    {ClefType::C1, 1, 43, {5, 1, 4, 0, 3, -1, 2, 2, 6, 3, 7, 4, 8, 5}, SymId::C_CLEF, StaffGroup::STANDARD},
    {ClefType::C2, 2, 41, {3, 6, 2, 5, 1, 4, 0, 0, 4, 1, 5, 2, 6, 3}, SymId::C_CLEF, StaffGroup::STANDARD},
    {ClefType::C3, 3, 39, {1, 4, 0, 3, 6, 2, 5, 5, 2, 6, 3, 7, 4, 8}, SymId::C_CLEF, StaffGroup::STANDARD},
    {ClefType::C4, 4, 37, {6, 2, 5, 1, 4, 0, 3, 3, 0, 4, 1, 5, 2, 6}, SymId::C_CLEF, StaffGroup::STANDARD},
    {ClefType::C5, 5, 35, {4, 0, 3, -1, 2, 5, 1, 1, 5, 2, 6, 3, 7, 4}, SymId::C_CLEF, StaffGroup::STANDARD},
    {ClefType::C_19C, 2, 45, {0, 3, -1, 2, 5, 1, 4, 4, 1, 5, 2, 6, 3, 7}, SymId::C_CLEF_SQUARE, StaffGroup::STANDARD},
    {ClefType::C1_F18C, 1, 43, {5, 1, 4, 0, 3, -1, 2, 2, 6, 3, 7, 4, 8, 5}, SymId::C_CLEF_FRENCH, StaffGroup::STANDARD},
    {ClefType::C3_F18C, 3, 39, {1, 4, 0, 3, 6, 2, 5, 5, 2, 6, 3, 7, 4, 8}, SymId::C_CLEF_FRENCH, StaffGroup::STANDARD},
    {ClefType::C4_F18C, 4, 37, {6, 2, 5, 1, 4, 0, 3, 3, 0, 4, 1, 5, 2, 6}, SymId::C_CLEF_FRENCH, StaffGroup::STANDARD},
    {ClefType::C1_F20C, 1, 43, {5, 1, 4, 0, 3, -1, 2, 2, 6, 3, 7, 4, 8, 5}, SymId::C_CLEF_FRENCH20_C, StaffGroup::STANDARD},
    {ClefType::C3_F20C, 3, 39, {1, 4, 0, 3, 6, 2, 5, 5, 2, 6, 3, 7, 4, 8}, SymId::C_CLEF_FRENCH20_C, StaffGroup::STANDARD},
    {ClefType::C4_F20C, 4, 37, {6, 2, 5, 1, 4, 0, 3, 3, 0, 4, 1, 5, 2, 6}, SymId::C_CLEF_FRENCH20_C, StaffGroup::STANDARD},

    {ClefType::F, 4, 33, {2, 5, 1, 4, 7, 3, 6, 6, 3, 7, 4, 8, 5, 9}, SymId::F_CLEF, StaffGroup::STANDARD},
    {ClefType::F15_MB, 4, 19, {2, 5, 1, 4, 7, 3, 6, 6, 3, 7, 4, 8, 5, 9}, SymId::F_CLEF15MB, StaffGroup::STANDARD},
    {ClefType::F8_VB, 4, 26, {2, 5, 1, 4, 7, 3, 6, 6, 3, 7, 4, 8, 5, 9}, SymId::F_CLEF8VB, StaffGroup::STANDARD},
    {ClefType::F_8VA, 4, 40, {2, 5, 1, 4, 7, 3, 6, 6, 3, 7, 4, 8, 5, 9}, SymId::F_CLEF8VA, StaffGroup::STANDARD},
    {ClefType::F_15MA, 4, 47, {2, 5, 1, 4, 7, 3, 6, 6, 3, 7, 4, 8, 5, 9}, SymId::F_CLEF15MA, StaffGroup::STANDARD},
    {ClefType::F_B, 3, 35, {4, 0, 3, -1, 2, 5, 1, 1, 5, 2, 6, 3, 7, 4}, SymId::F_CLEF, StaffGroup::STANDARD},
    {ClefType::F_C, 5, 31, {0, 3, -1, 2, 5, 1, 4, 4, 1, 5, 2, 6, 3, 7}, SymId::F_CLEF, StaffGroup::STANDARD},
    {ClefType::F_F18C, 4, 33, {2, 5, 1, 4, 7, 3, 6, 6, 3, 7, 4, 8, 5, 9}, SymId::F_CLEF_FRENCH, StaffGroup::STANDARD},
    {ClefType::F_19C, 4, 33, {2, 5, 1, 4, 7, 3, 6, 6, 3, 7, 4, 8, 5, 9}, SymId::F_CLEF19TH_CENTURY, StaffGroup::STANDARD},

    {ClefType::PERC, 2, 45, {0, 3, -1, 2, 5, 1, 4, 4, 1, 5, 2, 6, 3, 7}, SymId::UNPITCHED_PERCUSSION_CLEF1, StaffGroup::PERCUSSION},
    {ClefType::PERC2, 2, 45, {0, 3, -1, 2, 5, 1, 4, 4, 1, 5, 2, 6, 3, 7}, SymId::UNPITCHED_PERCUSSION_CLEF2, StaffGroup::PERCUSSION},

    {ClefType::TAB, 5, 45, {0, 3, -1, 2, 5, 1, 4, 4, 1, 5, 2, 6, 3, 7}, SymId::SIX_STRING_TAB_CLEF, StaffGroup::TAB},
    {ClefType::TAB4, 5, 45, {0, 3, -1, 2, 5, 1, 4, 4, 1, 5, 2, 6, 3, 7}, SymId::FOUR_STRING_TAB_CLEF, StaffGroup::TAB},
    {ClefType::TAB_SERIF, 5, 45, {0, 3, -1, 2, 5, 1, 4, 4, 1, 5, 2, 6, 3, 7}, SymId::SIX_STRING_TAB_CLEF_SERIF, StaffGroup::TAB},
    {ClefType::TAB4_SERIF, 5, 45, {0, 3, -1, 2, 5, 1, 4, 4, 1, 5, 2, 6, 3, 7}, SymId::FOUR_STRING_TAB_CLEF_SERIF, StaffGroup::TAB},

    {ClefType::C4_8VB, 4, 30, {6, 2, 5, 1, 4, 0, 3, 3, 0, 4, 1, 5, 2, 6}, SymId::C_CLEF8VB, StaffGroup::STANDARD},
    {ClefType::G8_VB_C, 2, 38, {0, 3, -1, 2, 5, 1, 4, 4, 1, 5, 2, 6, 3, 7}, SymId::G_CLEF8VB_C_CLEF, StaffGroup::STANDARD},
};

Clef::Clef(DummyParentOr<Segment> parent) : EngravingItem(ElementType::CLEF, parent, ElementFlag::ON_STAFF) {
    clef_to_barline_position_ = ClefToBarlinePosition::AUTO;
}

double Clef::mag_impl() const {
    double mag = staff() ? staff()->staff_mag(this) : 1.0;
    if (is_small()) {
        mag *= style().style_d(Sid::SMALL_CLEF_MAG);
    }
    return mag;
}

bool Clef::is_small() const {
    const bool authored_small =
        is_small_ || (ownership_parent() && ownership_parent()->is_segment() && segment()->is_just_type(SegmentType::CLEF));
    if (LayoutReadBarrier::active() || !is_layout_data_current()) return authored_small;
    return ldata()->effective_small.value_or(authored_small);
}

void Clef::set_small(bool val) {
    before_write();
    is_small_ = val;
}

void Clef::set_clef_type(ClefType i) {
    before_write();
    record_timeline_write(*this);
    if (concert_pitch()) {
        clef_types_.concert_clef = i;
        if (clef_types_.transposing_clef == ClefType::INVALID) {
            clef_types_.transposing_clef = i;
        }
    } else {
        clef_types_.transposing_clef = i;
        if (clef_types_.concert_clef == ClefType::INVALID) {
            clef_types_.concert_clef = i;
        }
    }
}

void Clef::set_concert_clef(ClefType val) {
    before_write();
    record_timeline_write(*this);
    clef_types_.concert_clef = val;
}

void Clef::set_transposing_clef(ClefType val) {
    before_write();
    record_timeline_write(*this);
    clef_types_.transposing_clef = val;
}

ClefType Clef::clef_type() const {
    if (concert_pitch()) {
        return clef_types_.concert_clef;
    } else {
        return clef_types_.transposing_clef;
    }
}

ClefType Clef::display_clef_type(bool *compatible) const {
    if (compatible) *compatible = true;
    ClefType type = clef_type();
    const Segment *seg = ownership_parent() && ownership_parent()->is_segment() ? segment() : nullptr;
    const Staff *stave = staff();
    if (!seg || !stave) return type;
    const bool end_of_measure = seg->rtick() == seg->measure()->ticks();
    const Fraction time = end_of_measure && !is_trailer() ? tick() : seg->measure()->tick();
    const StaffType *staff_type = stave->staff_type(time);
    StaffGroup group = staff_type->group();
    if (group != StaffGroup::TAB) {
        group = origin_part()->instrument(tick())->use_drumset() ? StaffGroup::PERCUSSION : StaffGroup::STANDARD;
    }
    if (ClefInfo::staff_group(type) != group) {
        const bool hide = staff_type->is_tab_staff() ? style().style_b(Sid::HIDE_TAB_CLEF_AFTER_FIRST) : !style().style_b(Sid::GEN_CLEF);
        if (time > Fraction(0, 1) && (!generated() || hide)) {
            if (compatible) *compatible = false;
        } else {
            // The initial staff clef is assumed to be compatible with its staff group.
            const ClefTypeList initial = stave->clef_type(Fraction(0, 1));
            type = concert_pitch() ? initial.concert_clef : initial.transposing_clef;
        }
    }
    return type;
}

void Clef::spatium_changed_impl(double old_value, double new_value) { EngravingItem::spatium_changed_impl(old_value, new_value); }

//    try to locate the 'other clef' of a courtesy / main pair

Clef *Clef::other_clef() {
    // if not in a clef-segment-measure hierarchy, do nothing
    if (!ownership_parent() || !ownership_parent()->is_segment()) {
        return nullptr;
    }
    Segment *segm = to_segment(ownership_parent());
    if (!segm->ownership_parent() || !segm->ownership_parent()->is_measure()) {
        return 0;
    }
    Measure *meas = to_measure(segm->ownership_parent());
    Measure *other_meas = nullptr;
    Segment *other_segm = nullptr;
    Fraction segm_tick = segm->tick();
    SegmentType type = SegmentType::CLEF;
    if (segm_tick == meas->tick() && segm->segment_type() == SegmentType::HEADER_CLEF) { // if clef segm is measure-initial
        other_meas = meas->prev_measure();                                               // look for a previous measure
    } else if (segm_tick == meas->tick() + meas->ticks()) {                              // if clef segm is measure-final
        other_meas = meas->next_measure();                                               // look for a next measure
        type = SegmentType::HEADER_CLEF;
    }
    if (!other_meas) {
        return nullptr;
    }
    // look for a clef segment in the 'other' measure at the same tick of this clef segment
    other_segm = other_meas->find_segment(type, segm_tick);
    if (!other_segm) {
        return nullptr;
    }
    // if any 'other' segment found, look for a clef in the same track as this
    return to_clef(other_segm->element(track()));
}

PropertyValue Clef::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::CLEF_TYPE_CONCERT: return clef_types_.concert_clef;
        case Pid::CLEF_TYPE_TRANSPOSING: return clef_types_.transposing_clef;
        case Pid::SHOW_COURTESY: return show_courtesy();
        case Pid::SMALL:
            return is_small_ || (ownership_parent() && ownership_parent()->is_segment() && segment()->is_just_type(SegmentType::CLEF));
        case Pid::CLEF_TO_BARLINE_POS: return clef_to_barline_position_;
        case Pid::IS_COURTESY: return is_courtesy_;
        default: return EngravingItem::get_property_impl(property_id);
    }
}

bool Clef::set_property_impl(Pid property_id, const PropertyValue &v) {
    before_write();
    switch (property_id) {
        case Pid::CLEF_TYPE_CONCERT: set_concert_clef(v.value<ClefType>()); break;
        case Pid::CLEF_TYPE_TRANSPOSING: set_transposing_clef(v.value<ClefType>()); break;
        case Pid::SHOW_COURTESY: show_courtesy_ = v.to_bool(); break;
        case Pid::SMALL: return false;
        case Pid::CLEF_TO_BARLINE_POS: {
            const auto new_clef_to_bl_pos = v.value<ClefToBarlinePosition>();

            if (new_clef_to_bl_pos != clef_to_barline_position_ && !is_header()) {
                change_clef_to_barline_pos(new_clef_to_bl_pos);
            }
            break;
        }
        case Pid::IS_COURTESY: is_courtesy_ = v.to_bool(); break;
        default: return EngravingItem::set_property_impl(property_id, v);
    }
    trigger_layout();
    return true;
}

void Clef::change_clef_to_barline_pos(ClefToBarlinePosition new_pos) {
    before_write();
    clef_to_barline_position_ = new_pos;

    if (!ownership_parent()) {
        return;
    }

    Segment *seg = segment();

    staff_idx_t n_staves = score()->nstaves();
    for (staff_idx_t staff_index = 0; staff_index < n_staves; ++staff_index) {
        Clef *clef = to_clef(seg->element(staff_index * ::engrave::score::voices));
        if (clef) {
            clef->clef_to_barline_position_ = new_pos;
        }
    }
}

void Clef::change_property_impl(Pid id, const PropertyValue &v, PropertyFlags ps) {
    before_write();
    if (id == Pid::SHOW_COURTESY) {
        if (v.to_bool() != show_courtesy_) {
            mutate_property(this, id, v, ps);
            Clef *paired_clef = other_clef();
            if (paired_clef) {
                mutate_property(paired_clef, id, v, ps);
            }
            if (!segment()->is_header_clef_type()) {
                set_generated(false);
            }
        }
    } else {
        EngravingObject::change_property_impl(id, v, ps);
    }
}

bool Clef::is_header() const {
    const Segment *seg = segment();
    return seg && seg->is_header_clef_type();
}

bool Clef::is_mid_measure_clef() const { return segment() && segment()->rtick().is_not_zero(); }

void Clef::manage_exclusion_from_parts_impl(bool exclude) {
    if (exclude) {
        EngravingItem::manage_exclusion_from_parts_impl(exclude);
    } else {
        Measure *measure = find_measure();
        // change_clef finds the destination through the measure at the anchor's tick. A clef closing a
        // measure shares its tick with the following measure, so that measure anchors it; the last measure has
        // no successor, and there only the segment keeps the clef from being moved one measure back. Every
        // other clef anchors itself: a non-clef anchor at a measure start means "before this element" and
        // lands on whatever clef already closes the previous measure.
        EngravingItem *anchor = this;
        if (measure && rtick() == measure->ticks()) {
            anchor = measure->next();
            if (!anchor) {
                anchor = segment();
            }
        }
        EditClef::change_clef(score(), staff(), anchor, clef_type(), false, this);
    }
}

PropertyValue Clef::property_default_impl(Pid id) const {
    switch (id) {
        case Pid::CLEF_TYPE_CONCERT: return ClefType::INVALID;
        case Pid::CLEF_TYPE_TRANSPOSING: return ClefType::INVALID;
        case Pid::SHOW_COURTESY: return true;
        case Pid::SMALL: return false;
        case Pid::CLEF_TO_BARLINE_POS: return ClefToBarlinePosition::AUTO;
        case Pid::IS_COURTESY: return false;
        default: return EngravingItem::property_default_impl(id);
    }
}

void Clef::clear() {
    LayoutData *ldata = mutldata();
    ldata->clear_bbox();
    ldata->sym_id = SymId::NO_SYM;
}
} // namespace engrave::score
