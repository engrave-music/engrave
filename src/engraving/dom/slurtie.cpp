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

#include "slurtie.h"

#include "engraving/internal/engravingconfiguration.h" // IWYU pragma: keep
#include "engraving/rendering/score/scorerenderer.h"
#include "hammeronpulloff.h"
#include "laissezvib.h"
#include "log.h"
#include "note.h"
#include "page.h"
#include "partialtie.h"
#include "score.h"
#include "slur.h"
#include "system.h"
#include "tapping.h"
#include "tie.h"

using namespace mu;
using namespace muse::draw;
using namespace mu::engraving;

namespace mu::engraving {
SlurTieSegment::SlurTieSegment(const ElementType &type, SlurTie *sp) : SpannerSegment(type, sp) { set_flag(ElementFlag::ON_STAFF, true); }

SlurTieSegment::SlurTieSegment(const SlurTieSegment &b) : SlurTieSegment(b.type(), b) {}

SlurTieSegment::SlurTieSegment(ElementType type, const SlurTieSegment &b) : SpannerSegment(type, b) {
    for (int i = 0; i < int(Grip::GRIPS); ++i) {
        ups_[i] = b.ups_[i];
        ups_[i].p = PointF();
    }
}

void SlurTieSegment::move_impl(const PointF &s) {
    EngravingItem::move_impl(s);
    for (int k = 0; k < int(Grip::GRIPS); ++k) {
        ups_[k].p += s;
    }
}

double SlurTieSegment::end_width() const {
    return is_slur_segment() ? static_cast<const SlurSegment *>(this)->end_width_impl() :
                               static_cast<const TieSegment *>(this)->end_width_impl();
}

double SlurTieSegment::mid_width() const {
    return is_slur_segment() ? static_cast<const SlurSegment *>(this)->mid_width_impl() :
                               static_cast<const TieSegment *>(this)->mid_width_impl();
}

double SlurTieSegment::dotted_width() const {
    return is_slur_segment() ? static_cast<const SlurSegment *>(this)->dotted_width_impl() :
                               static_cast<const TieSegment *>(this)->dotted_width_impl();
}

void SlurTieSegment::spatium_changed_impl(double old_value, double new_value) {
    EngravingItem::spatium_changed_impl(old_value, new_value);
    double diff = new_value / old_value;
    for (UP &u : ups_) {
        u.off *= diff;
    }
}

bool SlurTieSegment::is_user_modified_impl() const {
    return SpannerSegment::is_user_modified_impl() ||
           !(visible() && autoplace() && color() == configuration()->default_color() && offset().is_null() &&
             ups(Grip::START).off.is_null() && ups(Grip::BEZIER1).off.is_null() && ups(Grip::BEZIER2).off.is_null() &&
             ups(Grip::END).off.is_null());
}

EngravingObject *SlurTieSegment::property_delegate_impl(Pid pid) const {
    switch (pid) {
        case Pid::SLUR_STYLE_TYPE:
        case Pid::SLUR_DIRECTION:
        case Pid::MASK_SLURTIE: return slur_tie();
        default: return SpannerSegment::property_delegate_impl(pid);
    }
}

PropertyValue SlurTieSegment::get_property_impl(Pid property_id) const {
    if (EngravingObject *e = const_cast<SlurTieSegment *>(this)->property_delegate(property_id)) {
        return e->get_property(property_id);
    }

    switch (property_id) {
        case Pid::SLUR_UOFF1: return ups(Grip::START).off;
        case Pid::SLUR_UOFF2: return ups(Grip::BEZIER1).off;
        case Pid::SLUR_UOFF3: return ups(Grip::BEZIER2).off;
        case Pid::SLUR_UOFF4: return ups(Grip::END).off;
        default: return SpannerSegment::get_property_impl(property_id);
    }
}

bool SlurTieSegment::set_property_impl(Pid property_id, const PropertyValue &v) {
    if (EngravingObject *e = const_cast<SlurTieSegment *>(this)->property_delegate(property_id)) {
        return e->set_property(property_id, v);
    }

    switch (property_id) {
        case Pid::SLUR_UOFF1: ups(Grip::START).off = v.value<PointF>(); break;
        case Pid::SLUR_UOFF2: ups(Grip::BEZIER1).off = v.value<PointF>(); break;
        case Pid::SLUR_UOFF3: ups(Grip::BEZIER2).off = v.value<PointF>(); break;
        case Pid::SLUR_UOFF4: ups(Grip::END).off = v.value<PointF>(); break;
        default: return SpannerSegment::set_property_impl(property_id, v);
    }
    trigger_layout();
    return true;
}

PropertyValue SlurTieSegment::property_default_impl(Pid id) const {
    if (EngravingObject *e = const_cast<SlurTieSegment *>(this)->property_delegate(id)) {
        return e->property_default(id);
    }

    switch (id) {
        case Pid::SLUR_UOFF1:
        case Pid::SLUR_UOFF2:
        case Pid::SLUR_UOFF3:
        case Pid::SLUR_UOFF4: return PointF();
        default: return SpannerSegment::property_default_impl(id);
    }
}

void SlurTieSegment::reset_impl() {
    EngravingItem::reset_impl();
    reset_property_linked(Pid::SLUR_UOFF1);
    reset_property_linked(Pid::SLUR_UOFF2);
    reset_property_linked(Pid::SLUR_UOFF3);
    reset_property_linked(Pid::SLUR_UOFF4);
    slur_tie()->reset();
}

void SlurTieSegment::change_property_impl(Pid pid, const PropertyValue &val, PropertyFlags ps) {
    if (pid == Pid::AUTOPLACE && (val.to_bool() == true && !autoplace())) {
        // Switching autoplacement on. Save user-defined
        // placement properties to undo stack.
        notify_property_change(Pid::SLUR_UOFF1);
        notify_property_change(Pid::SLUR_UOFF2);
        notify_property_change(Pid::SLUR_UOFF3);
        notify_property_change(Pid::SLUR_UOFF4);
        // other will be saved in base classes.
    }
    SpannerSegment::change_property_impl(pid, val, ps);
}

SlurTie::SlurTie(const ElementType &type, EngravingObject *parent) : Spanner(type, parent) {
    slur_direction_ = DirectionV::AUTO;
    style_type_ = SlurStyleType::SOLID;
    mask_slur_tie_ = AutoOnOff::AUTO;
}

SlurTie::SlurTie(const SlurTie &t) : SlurTie(t.type(), t) {}

SlurTie::SlurTie(ElementType type, const SlurTie &t) : Spanner(type, t) {
    slur_direction_ = t.slur_direction_;
    style_type_ = t.style_type_;
    mask_slur_tie_ = t.mask_slur_tie_;
}

SlurTie::~SlurTie() {}

PropertyValue SlurTie::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::SLUR_STYLE_TYPE: return style_type();
        case Pid::SLUR_DIRECTION: return PropertyValue::from_value<DirectionV>(slur_direction());
        case Pid::MASK_SLURTIE: return mask_slur_tie();
        default: return Spanner::get_property_impl(property_id);
    }
}

bool SlurTie::set_property_impl(Pid property_id, const PropertyValue &v) {
    switch (property_id) {
        case Pid::SLUR_STYLE_TYPE: set_style_type(v.value<SlurStyleType>()); break;
        case Pid::SLUR_DIRECTION: set_slur_direction(v.value<DirectionV>()); break;
        case Pid::MASK_SLURTIE: set_mask_slur_tie(v.value<AutoOnOff>()); break;
        default: return Spanner::set_property_impl(property_id, v);
    }
    trigger_layout();
    return true;
}

PropertyValue SlurTie::property_default_impl(Pid id) const {
    switch (id) {
        case Pid::SLUR_STYLE_TYPE: return SlurStyleType::SOLID;
        case Pid::SLUR_DIRECTION: return PropertyValue::from_value<DirectionV>(DirectionV::AUTO);
        case Pid::MASK_SLURTIE: return AutoOnOff::AUTO;
        default: return Spanner::property_default_impl(id);
    }
}

void SlurTie::fixup_segments(unsigned nsegs) {
    Spanner::fixup_segments(nsegs, [this]() { return new_slur_tie_segment(); });
}

SlurTieSegment *SlurTie::new_slur_tie_segment() {
    switch (type()) {
        case ElementType::SLUR: return static_cast<Slur *>(this)->new_slur_tie_segment_impl();
        case ElementType::HAMMER_ON_PULL_OFF: return static_cast<HammerOnPullOff *>(this)->new_slur_tie_segment_impl();
        case ElementType::TAPPING_HALF_SLUR: return static_cast<TappingHalfSlur *>(this)->new_slur_tie_segment_impl();
        case ElementType::TIE: return static_cast<Tie *>(this)->new_slur_tie_segment_impl();
        case ElementType::LAISSEZ_VIB: return static_cast<LaissezVib *>(this)->new_slur_tie_segment_impl();
        case ElementType::PARTIAL_TIE: return static_cast<PartialTie *>(this)->new_slur_tie_segment_impl();
        default: UNREACHABLE; return nullptr;
    }
}

double SlurTie::scaling_factor() const {
    if (is_slur()) {
        return static_cast<const Slur *>(this)->scaling_factor_impl();
    }
    return static_cast<const Tie *>(this)->scaling_factor_impl();
}

void SlurTie::reset_impl() {
    EngravingItem::reset_impl();
    reset_property_linked(Pid::SLUR_DIRECTION);
    reset_property_linked(Pid::SLUR_STYLE_TYPE);
    reset_property_linked(Pid::MASK_SLURTIE);
}
} // namespace mu::engraving
