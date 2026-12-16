module;
#include "engrave/base/macros/global.h"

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

using namespace engrave::score;

namespace engrave::score {
static const ElementStyle ts_style = ElementStyle::of(StyledProperty{Sid::TIME_SIG_NORMAL_SCALE, Pid::SCALE});

//    Constructs an invalid time signature element.
//    After construction first call setTrack() then
//    call setSig().
//    Layout() is static and called in setSig().

TimeSig::TimeSig(DummyParentOr<Segment> parent)
    : EngravingItem(ElementType::TIMESIG, parent, ElementFlag::ON_STAFF | ElementFlag::PLACE_ABOVE) {
    init_element_style(&::engrave::score::ts_style);

    show_courtesy_sig_ = true;
    stretch_.set(1, 1);
    sig_.set(0, 1); // initialize to invalid
    time_sig_type_ = TimeSigType::NORMAL;
    large_parentheses_ = false;
    set_min_distance(0.5_sp); // TODO: style
}

void TimeSig::set_ownership_parent(DummyParentOr<Segment> parent) {
    before_write();
    EngravingItem::set_ownership_parent(parent);
}

double TimeSig::mag_impl() const { return time_sig_placement() == TimeSigPlacement::NORMAL && staff() ? staff()->staff_mag(this) : 1.0; }

//    custom text has to be set after setSig()

void TimeSig::set_sig(const Fraction &f, TimeSigType st) {
    before_write();
    record_timeline_write(*this);
    sig_ = f;
    time_sig_type_ = st;
    large_parentheses_ = false;
    numerator_string_.clear();
    denominator_string_.clear();
}

//    setSig() has to be called first

void TimeSig::set_numerator_string(const loia::String &a) {
    before_write();
    if (time_sig_type_ == TimeSigType::NORMAL) {
        numerator_string_ = a;
    }
}

//    setSig() has to be called first

void TimeSig::set_denominator_string(const loia::String &a) {
    before_write();
    if (time_sig_type_ == TimeSigType::NORMAL) {
        denominator_string_ = a;
    }
}

void TimeSig::set_from(const TimeSig *ts) {
    before_write();
    time_sig_type_ = ts->time_sig_type();
    numerator_string_ = ts->numerator_string_;
    denominator_string_ = ts->denominator_string_;
    record_timeline_write(*this);
    sig_ = ts->sig_;
    set_stretch(ts->stretch_);
}

loia::String TimeSig::ssig() const { return engrave::base::text_ops::arg("%1/%2", sig_.numerator(), sig_.denominator()); }

void TimeSig::set_s_sig(const loia::String &s) {
    before_write();
    loia::Vec<loia::StrView> sl = engrave::base::text_ops::split(s, '/');
    if (sl.size() == 2) {
        record_timeline_write(*this);
        sig_.set_numerator(engrave::base::text_ops::to_int(sl[0]));
        sig_.set_denominator(engrave::base::text_ops::to_int(sl[1]));
    }
}

PropertyValue TimeSig::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::SHOW_COURTESY: return show_courtesy_sig();
        case Pid::NUMERATOR_STRING: return numerator_string();
        case Pid::DENOMINATOR_STRING: return denominator_string();
        case Pid::GROUP_NODES: return groups().nodes();
        case Pid::TIMESIG: return PropertyValue::from_value(sig_);
        case Pid::TIMESIG_STRETCH: return PropertyValue::from_value(stretch());
        case Pid::TIMESIG_TYPE: return int(time_sig_type_);
        case Pid::SCALE: return scale_;
        case Pid::IS_COURTESY: return is_courtesy_value;

        default: return EngravingItem::get_property_impl(property_id);
    }
}

bool TimeSig::set_property_impl(Pid property_id, const PropertyValue &v) {
    before_write();
    switch (property_id) {
        case Pid::SYSTEM_FLAG: return false;
        case Pid::SHOW_COURTESY:
            if (generated()) {
                return false;
            }
            set_show_courtesy_sig(v.to_bool());
            break;
        case Pid::NUMERATOR_STRING: set_numerator_string(v.value<loia::String>()); break;
        case Pid::DENOMINATOR_STRING: set_denominator_string(v.value<loia::String>()); break;
        case Pid::GROUP_NODES: set_groups(v.value<GroupNodes>()); break;
        case Pid::TIMESIG: set_sig(v.value<Fraction>()); break;
        case Pid::TIMESIG_STRETCH: set_stretch(v.value<Fraction>()); break;
        case Pid::TIMESIG_TYPE: set_time_sig_type(TimeSigType(v.to_int())); break;
        case Pid::SCALE: scale_ = v.value<ScaleF>(); break;
        case Pid::IS_COURTESY: is_courtesy_value = v.to_bool(); break;
        default:
            if (!EngravingItem::set_property_impl(property_id, v)) {
                return false;
            }
            break;
    }
    trigger_layout_all(); // TODO
    set_generated(false);
    return true;
}

PropertyValue TimeSig::property_default_impl(Pid id) const {
    switch (id) {
        case Pid::SHOW_COURTESY: return true;
        case Pid::NUMERATOR_STRING: return loia::String();
        case Pid::DENOMINATOR_STRING: return loia::String();
        case Pid::TIMESIG: return PropertyValue::from_value(Fraction(4, 4));
        case Pid::TIMESIG_TYPE: return int(TimeSigType::NORMAL);
        case Pid::PLACEMENT: return PlacementV::ABOVE;
        case Pid::IS_COURTESY: return false;
        default: return EngravingItem::property_default_impl(id);
    }
}

PointF TimeSig::staff_offset_impl() const {
    const Segment *seg = segment();
    const Measure *meas = seg ? seg->measure() : nullptr;
    const Fraction ts_tick = meas ? meas->tick() : tick();
    const StaffType *st = staff()->const_staff_type(ts_tick);
    const double y_offset = st ? st->yoffset().val() * spatium() : 0.0;
    return PointF(0.0, y_offset);
}

void TimeSig::init_element_style_impl(const ElementStyle *element_stype) {
    before_write();
    EngravingObject::init_element_style_impl(element_stype);

    scale_ = property_default(Pid::SCALE).value<ScaleF>();
}

void TimeSig::style_changed_impl() {
    before_write();
    if (is_styled(Pid::SCALE)) {
        scale_ = property_default(Pid::SCALE).value<ScaleF>();
    }
    EngravingItem::style_changed_impl();
}

Sid TimeSig::get_property_style_impl(Pid id) const {
    if (id == Pid::SCALE) {
        switch (time_sig_placement()) {
            case TimeSigPlacement::NORMAL: return Sid::TIME_SIG_NORMAL_SCALE;
            case TimeSigPlacement::ABOVE_STAVES: return Sid::TIME_SIG_ABOVE_SCALE;
            case TimeSigPlacement::ACROSS_STAVES: return Sid::TIME_SIG_ACROSS_SCALE;
            default: return Sid::NOSTYLE;
        }
    }

    return EngravingItem::get_property_style_impl(id);
}

TimeSigPlacement TimeSig::time_sig_placement() const { return style().style_v(Sid::TIME_SIG_PLACEMENT).value<TimeSigPlacement>(); }

TimeSigStyle TimeSig::time_sig_style() const {
    switch (time_sig_placement()) {
        case TimeSigPlacement::NORMAL: return style().style_v(Sid::TIME_SIG_NORMAL_STYLE).value<TimeSigStyle>();
        case TimeSigPlacement::ABOVE_STAVES: return style().style_v(Sid::TIME_SIG_ABOVE_STYLE).value<TimeSigStyle>();
        case TimeSigPlacement::ACROSS_STAVES: return style().style_v(Sid::TIME_SIG_ACROSS_STYLE).value<TimeSigStyle>();
        default: return TimeSigStyle::NORMAL;
    }
}

double TimeSig::num_dist() const {
    switch (time_sig_placement()) {
        case TimeSigPlacement::NORMAL: return style().style_absolute(Sid::TIME_SIG_NORMAL_NUM_DIST);
        case TimeSigPlacement::ABOVE_STAVES: return style().style_absolute(Sid::TIME_SIG_ABOVE_NUM_DIST);
        case TimeSigPlacement::ACROSS_STAVES: return style().style_absolute(Sid::TIME_SIG_ACROSS_NUM_DIST);
        default: return 0.0;
    }
}

double TimeSig::y_pos() const {
    switch (time_sig_placement()) {
        case TimeSigPlacement::NORMAL: return style().style_absolute(Sid::TIME_SIG_NORMAL_Y);
        case TimeSigPlacement::ABOVE_STAVES:
            return (staff()->has_system_objects_below_bottom_staff() ? -1.0 : 1.0) * style().style_absolute(Sid::TIME_SIG_ABOVE_Y);
        case TimeSigPlacement::ACROSS_STAVES: return style().style_absolute(Sid::TIME_SIG_ACROSS_Y);
        default: return 0.0;
    }
}

bool TimeSig::show_on_this_staff() const {
    return time_sig_placement() == TimeSigPlacement::NORMAL || staff_idx() == 0 || staff()->is_system_object_staff();
}

bool TimeSig::is_above_staves() const { return time_sig_placement() == TimeSigPlacement::ABOVE_STAVES; }

bool TimeSig::is_across_staves() const { return time_sig_placement() == TimeSigPlacement::ACROSS_STAVES; }

//   operator==

bool TimeSig::operator==(const TimeSig &ts) const {
    return (time_sig_type() == ts.time_sig_type()) && (sig().identical(ts.sig())) && (stretch() == ts.stretch()) &&
           (groups() == ts.groups()) && (numerator_string_ == ts.numerator_string_) && (denominator_string_ == ts.denominator_string_);
}

void TimeSig::added_impl() {
    IF_ASSERT_FAILED(score()) { return; }

    score()->update_ticks_and_time_sig_map_later();
}

void TimeSig::removed_impl() {
    IF_ASSERT_FAILED(score()) { return; }

    score()->update_ticks_and_time_sig_map_later();
}
} // namespace engrave::score

bool TimeSig::system_flag_impl() const {
    return style().style_v(Sid::TIME_SIG_PLACEMENT).value<TimeSigPlacement>() != TimeSigPlacement::NORMAL;
}
