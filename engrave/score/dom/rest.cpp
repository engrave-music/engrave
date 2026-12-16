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
Rest::Rest(DummyParentOr<Segment> parent) : Rest(ElementType::REST, parent) {}

Rest::Rest(const ElementType &type, DummyParentOr<Segment> parent) : ChordRest(type, parent) { beam_mode_ = BeamMode::NONE; }

EngravingItem *Rest::linked_clone_impl() { return Factory::copy_rest(score(), *this, true); }

Rest::Rest(DummyParentOr<Segment> parent, const TDuration &d) : Rest(ElementType::REST, parent, d) {}

Rest::Rest(const ElementType &type, DummyParentOr<Segment> parent, const TDuration &d) : ChordRest(type, parent) {
    beam_mode_ = BeamMode::NONE;
    set_duration_type(d);
    if (d.fraction().is_valid()) {
        set_ticks(d.fraction());
    }
}

Rest::Rest(const Rest &r, Rest *link_source) : Rest(ElementType::REST, r, link_source) {}

Rest::Rest(ElementType type, const Rest &r, Rest *link_source) : ChordRest(type, r, link_source != nullptr) {
    const bool link = link_source != nullptr;
    if (is_tx_snapshot_active()) {
        authored_overrides = r.authored_overrides;
        gap_ = r.gap_;
        dead_slapped_ = r.dead_slapped_;
        align_with_other_rests_ = r.align_with_other_rests_;
        return;
    }

    clone_authored_overrides(authored_overrides, r.authored_overrides, *master_score()->eid_register());
    if (link) {
        mutate_link_objects(this, link_source);
        EngravingItem::set_autoplace_impl(true);
    }
    gap_ = r.gap_;

    if (DeadSlapped *ds = r.dead_slapped()) {
        DeadSlapped *ndc = Factory::copy_dead_slapped(score(), *ds);
        Rest::add_impl(ndc);
        if (link) {
            mutate_link_objects(ndc, ds);
        }
    }
}

Rest::~Rest() {
    DeadSlapped *ds = resolve(dead_slapped_);
    dead_slapped_ = {};
    delete ds;
}

DeadSlapped *Rest::dead_slapped() const { return resolve(dead_slapped_); }

//   setOffset, overridden from EngravingItem
//    (- raster vertical position in spatium units) -> no
//    - half rests and whole rests outside the staff are
//      replaced by special symbols with ledger lines

void Rest::set_offset_impl(const PointF &o) {
    before_write();
    double spatium_value = spatium();
    int line = loia::lrint(o.y() / spatium_value);

    // Import can set the offset before the first layout. get_symbol() will
    // choose the ledger-line variant when the rest is laid out.
    LayoutData *ldata = mutldata();
    if (!ldata->sym.has_value()) {
        EngravingItem::set_offset_impl(o);
        return;
    }

    if (ldata->sym == SymId::REST_WHOLE && (line <= -2 || line >= 3)) {
        ldata->sym = SymId::REST_WHOLE_LEGER_LINE;
    } else if (ldata->sym == SymId::REST_WHOLE_LEGER_LINE && (line > -2 && line < 4)) {
        ldata->sym = SymId::REST_WHOLE;
    } else if (ldata->sym == SymId::REST_HALF && (line <= -3 || line >= 3)) {
        ldata->sym = SymId::REST_HALF_LEGER_LINE;
    } else if (ldata->sym == SymId::REST_HALF_LEGER_LINE && (line > -3 && line < 3)) {
        ldata->sym = SymId::REST_HALF;
    }

    EngravingItem::set_offset_impl(o);
}

SymId Rest::get_symbol(DurationType type, int line, int lines) const {
    switch (type) {
        case DurationType::V_LONG: return SymId::REST_LONGA;
        case DurationType::V_BREVE: return (line < 0 || line >= lines) ? SymId::REST_DOUBLE_WHOLE_LEGER_LINE : SymId::REST_DOUBLE_WHOLE;
        case DurationType::V_MEASURE:
            if (ticks() >= Fraction(2, 1)) {
                return (line < 0 || line >= lines) ? SymId::REST_DOUBLE_WHOLE_LEGER_LINE : SymId::REST_DOUBLE_WHOLE;
            }
        // fall through
        case DurationType::V_WHOLE: return (line < 0 || line >= lines) ? SymId::REST_WHOLE_LEGER_LINE : SymId::REST_WHOLE;
        case DurationType::V_HALF: return (line < 0 || line >= lines) ? SymId::REST_HALF_LEGER_LINE : SymId::REST_HALF;
        case DurationType::V_QUARTER: return SymId::REST_QUARTER;
        case DurationType::V_EIGHTH: return SymId::REST8TH;
        case DurationType::V_16TH: return SymId::REST16TH;
        case DurationType::V_32ND: return SymId::REST32ND;
        case DurationType::V_64TH: return SymId::REST64TH;
        case DurationType::V_128TH: return SymId::REST128TH;
        case DurationType::V_256TH: return SymId::REST256TH;
        case DurationType::V_512TH: return SymId::REST512TH;
        case DurationType::V_1024TH: return SymId::REST1024TH;
        default: LOGD("unknown rest type %d", int(type)); return SymId::REST_QUARTER;
    }
}

double Rest::sym_width_no_ledger_lines(const LayoutData *ldata) const {
    if (ldata->sym == SymId::REST_HALF_LEGER_LINE) {
        return sym_width(SymId::REST_HALF);
    }
    if (ldata->sym == SymId::REST_WHOLE_LEGER_LINE) {
        return sym_width(SymId::REST_WHOLE);
    }
    if (ldata->sym == SymId::REST_DOUBLE_WHOLE_LEGER_LINE) {
        return sym_width(SymId::REST_DOUBLE_WHOLE);
    }
    return sym_width(ldata->sym);
}

const NoteDotData *Rest::dot(int n) const { return n >= 0 && loia::usize(n) < dot_list().size() ? &dot_list()[n] : nullptr; }

const loia::Vec<NoteDotData> &Rest::dot_list() const {
    static const loia::Vec<NoteDotData> empty;
    return has_layout_data() ? ldata()->dots : empty;
}

int Rest::get_dotline(DurationType duration_type) {
    int dl = -1;
    switch (duration_type) {
        case DurationType::V_64TH:
        case DurationType::V_32ND: dl = -3; break;
        case DurationType::V_1024TH:
        case DurationType::V_512TH:
        case DurationType::V_256TH:
        case DurationType::V_128TH: dl = -5; break;
        case DurationType::V_MEASURE:
        case DurationType::V_WHOLE: dl = 1; break;
        default: dl = -1; break;
    }
    return dl;
}

bool Rest::is_whole_rest() const {
    TDuration dur_type = duration_type();
    return dur_type == DurationType::V_WHOLE || (dur_type == DurationType::V_MEASURE && measure() && measure()->ticks() < Fraction(2, 1));
}

bool Rest::is_breve_rest() const {
    TDuration dur_type = duration_type();
    return dur_type == DurationType::V_BREVE || (dur_type == DurationType::V_MEASURE && measure() && measure()->ticks() >= Fraction(2, 1));
}

double Rest::up_pos_impl() const { return sym_bbox(ldata()->sym()).y(); }

double Rest::down_pos_impl() const { return sym_bbox(ldata()->sym()).y() + sym_height(ldata()->sym()); }

void Rest::scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const {
    ChordRest::scan_elements_impl(func);
    for (EngravingItem *e : el()) {
        e->scan_elements(func);
    }
    if (!is_gap()) {
        func(this);
    }
    if (left_paren()) {
        func(left_paren());
    }
    if (right_paren()) {
        func(right_paren());
    }
}

void Rest::set_track_impl(track_idx_t val) {
    before_write();
    ChordRest::set_track_impl(val);
}

double Rest::mag_impl() const {
    double m = staff() ? staff()->staff_mag(this) : 1.0;
    return m * intrinsic_mag_impl();
}

//   returns the INTRINSIC mag of the rest (i.e. NOT scaled
//   by staff size)

double Rest::intrinsic_mag_impl() const {
    double m = 1.0;
    if (is_small()) {
        m *= style().style_d(Sid::SMALL_NOTE_MAG);
    }
    return m;
}

double Rest::right_edge_impl() const { return x() + width(); }

RectF Rest::number_rect() const {
    if (is_mm_rest()) {
        return to_mm_rest(this)->number_rect_impl();
    }
    if (is_measure_repeat()) {
        return to_measure_repeat(this)->number_rect_impl();
    }
    return RectF();
}

double Rest::center_x() const {
    SymId sym = ldata()->sym();
    RectF bbox = sym_bbox(sym);
    return bbox.left() + bbox.width() / 2;
}

bool Rest::accent() const { return voice() >= 2 && is_small(); }

void Rest::set_accent(bool flag) {
    before_write();
    change_property(Pid::SMALL, flag);
    if (voice() % 2 == 0) {
        if (flag) {
            double y_offset = -(ldata()->bbox().bottom());
            if (duration_type() >= DurationType::V_HALF) {
                y_offset -= staff()->spatium(tick()) * 0.5;
            }
            mutldata()->move_y(y_offset);
        }
    }
}

void Rest::add_impl(EngravingItem *e) {
    before_write();
    if (e->ownership_parent() != this) {
        e->set_ownership_parent(this);
    }
    e->set_track(track());

    switch (e->type()) {
        case ElementType::SYMBOL:
        case ElementType::IMAGE:
            add_el(e);
            e->added();
            break;
        case ElementType::DEAD_SLAPPED:
            dead_slapped_ = EngravingObject::dom_handle(to_dead_slapped(e));
            e->added();
            break;
        default: ChordRest::add_impl(e); break;
    }
}

void Rest::remove_impl(EngravingItem *e) {
    before_write();
    switch (e->type()) {
        case ElementType::DEAD_SLAPPED: dead_slapped_ = {};
        // fallthrough
        case ElementType::SYMBOL:
        case ElementType::IMAGE:
            if (!remove_el(e)) {
                LOGD("Rest::remove(): cannot find %s", e->type_name());
            } else {
                e->removed();
            }
            break;
        default: ChordRest::remove_impl(e); break;
    }
}

void Rest::local_spatium_changed_impl(double old_value, double new_value) {
    ChordRest::local_spatium_changed_impl(old_value, new_value);
    for (EngravingItem *e : el()) {
        e->local_spatium_changed(old_value, new_value);
    }
}

PropertyValue Rest::property_default_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::GAP: return false;
        case Pid::ALIGN_WITH_OTHER_RESTS: return true;
        default: return ChordRest::property_default_impl(property_id);
    }
}

void Rest::reset_property_impl(Pid id) {
    before_write();
    set_property(id, property_default(id));
    return;
}

PropertyValue Rest::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::GAP: return gap_;
        case Pid::ALIGN_WITH_OTHER_RESTS: return align_with_other_rests();
        default: return ChordRest::get_property_impl(property_id);
    }
}

bool Rest::set_property_impl(Pid property_id, const PropertyValue &v) {
    before_write();
    switch (property_id) {
        case Pid::GAP: gap_ = v.to_bool(); break;
        case Pid::VISIBLE: set_visible(v.to_bool()); break;
        case Pid::OFFSET:
            set_offset(v.value<PointF>());
            if (measure() && duration_type().type() == DurationType::V_MEASURE) {
                measure()->trigger_layout();
            }
            break;
        case Pid::ALIGN_WITH_OTHER_RESTS: set_align_with_other_rests(v.to_bool()); break;
        default: return ChordRest::set_property_impl(property_id, v);
    }
    trigger_layout();
    return true;
}

//   Rest::shouldNotBeDrawn
//    in tab staff, do not draw rests (except mmrests)
//    if rests are off OR if dur. symbols are on
//    also measures covered by MeasureRepeat show no rests

bool Rest::should_not_be_drawn() const {
    const StaffType *st = staff() ? staff()->staff_type_for_element(this) : nullptr;
    if (generated()) {
        return true;
    }

    if (st && st->is_tab_staff() && (!st->show_rests() || st->gen_durations()) && (!measure() || !measure()->is_mm_rest())) {
        return true;
    }

    if (measure() && measure()->measure_repeat_count(staff_idx())) {
        return true;
    }

    return false;
}

Sid Rest::get_property_style_impl(Pid pid) const { return ChordRest::get_property_style_impl(pid); }
} // namespace engrave::score
