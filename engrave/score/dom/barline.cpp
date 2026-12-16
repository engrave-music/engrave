module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

module engrave.score.dom:impl_barline;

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
using namespace engrave::base::draw;
using namespace engrave::score;

BarLine::BarLine(DummyParentOr<Segment> parent) : EngravingItem(ElementType::BAR_LINE, parent) {}

BarLine::BarLine(const BarLine &bl) : EngravingItem(bl) {
    span_staff_ = bl.span_staff_;
    span_from_ = bl.span_from_;
    span_to_ = bl.span_to_;
    bar_line_type_ = bl.bar_line_type_;
    play_count_ = bl.play_count_;

    if (is_tx_snapshot_active()) {
        el_ = bl.el_;
        return;
    }

    for (EngravingItem *e : bl.el()) {
        add(e->clone());
    }
}

BarLine::~BarLine() {
    loia::Vec<ItemId> owned = loia::move(el_);
    el_.clear();
    for (ItemId id : owned) {
        delete resolve(id);
    }
}

void BarLine::set_ownership_parent(DummyParentOr<Segment> parent) {
    before_write();
    EngravingItem::set_ownership_parent(parent);
}

PointF BarLine::canvas_pos_impl() const {
    PointF pos = EngravingItem::canvas_pos_impl();
    if (ownership_parent()) {
        System *system = measure()->system();
        double yoff = system ? system->staff(staff_idx())->y() : 0.0;
        pos.ry() += yoff;
    }
    return pos;
}

PointF BarLine::page_pos_impl() const {
    if (segment() == 0) {
        return pos();
    }
    System *system = segment()->measure()->system();

    double yp = y();
    if (system) {
        // get first not hidden staff
        staff_idx_t start_idx = staff_idx();
        staff_idx_t end_idx = start_idx + (span_staff() ? 1 : 0);
        staff_idx_t staff_idx1 = start_idx;
        const Staff *staff1 = score()->staff(staff_idx1);
        SysStaff *sys_staff1 = system->staff(staff_idx1);

        while (staff1 && sys_staff1 && !(sys_staff1->show() && staff1->layout_show())) {
            if (++staff_idx1 >= end_idx) {
                // no visible staves spanned; just use first
                staff_idx1 = start_idx;
                break;
            }
            staff1 = score()->staff(staff_idx1);
            sys_staff1 = system->staff(staff_idx1);
        }
        yp += system->staff_ypage(staff_idx1);
    }
    return PointF(page_x(), yp);
}

static staff_idx_t prev_visible_spanned_staff(const BarLine *bl) {
    const Score *score = bl->score();
    int staff_idx = static_cast<int>(bl->staff_idx());
    Segment *segment = bl->segment();
    for (int i = staff_idx - 1; i >= 0; --i) {
        BarLine *nbl = to_bar_line(segment->effective_element(i * ::engrave::score::voices));
        if (!nbl || !nbl->span_staff()) {
            break;
        }
        const Staff *s = score->staff(i);
        if (s->part()->layout_show() && bl->measure()->visible(i)) {
            return i;
        }
    }
    return staff_idx;
}

static loia::usize next_visible_spanned_staff(const BarLine *bl) {
    const Score *score = bl->score();
    loia::usize nstaves = score->nstaves();
    loia::usize staff_idx = bl->staff_idx();
    Segment *segment = bl->segment();
    for (loia::usize i = staff_idx + 1; i < nstaves; ++i) {
        const Staff *s = score->staff(i);
        if (s->part()->layout_show()) {
            // span/show bar line if this measure is visible
            if (bl->measure()->visible(i)) {
                return i;
            }
            // or if this is an endBarLine and:
            if (segment && segment->is_end_bar_line_type()) {
                // ...this measure contains a (cutaway) courtesy clef only
                if (bl->measure()->is_cutaway_clef(i)) {
                    return i;
                }
                // ...or next measure is both visible and in the same system
                Measure *nm = bl->measure()->next_measure();
                if ((nm ? nm->visible(i) : false) && (nm ? nm->system() == bl->measure()->system() : false)) {
                    return i;
                }
            }
        }
        BarLine *nbl = to_bar_line(segment->effective_element(i * ::engrave::score::voices));
        if (!nbl || !nbl->span_staff()) {
            break;
        }
    }
    return staff_idx;
}

void BarLine::calc_y(rendering::score::LayoutDataStore &store) const {
    BarLine::LayoutData *data = store.mut_data(*this);
    const bool eff_span_staff = span_staff();
    const int eff_span_from = span_from();
    const int eff_span_to = span_to();
    double spatium_value = spatium();
    if (!ownership_parent()) {
        // for use in palette
        data->y1 = eff_span_from * spatium_value * .5;
        data->y2 = (8 - eff_span_to) * spatium_value * .5;
        return;
    }
    staff_idx_t staff_idx1 = staff_idx();
    staff_idx_t staff_idx2 = eff_span_staff ? next_visible_spanned_staff(this) : staff_idx1;

    bool span_staff = staff_idx2 != staff_idx1;

    Measure *measure = segment()->measure();
    System *system = measure->system();
    if (!system) {
        return;
    }

    Fraction tick = segment()->measure()->tick();
    const Staff *staff1 = score()->staff(staff_idx1);
    const StaffType *staff_type1 = staff1->staff_type(tick);

    bool one_line = staff_type1->lines() <= 1;

    int from = eff_span_from;
    int to = eff_span_to;

    if (one_line && eff_span_from == 0 && eff_span_to == 0) {
        from = ::engrave::score::barline_span_1_linestaff_from;
        if (!span_staff) {
            to = ::engrave::score::barline_span_1_linestaff_to;
        }
    }

    double spatium1 = staff_type1->spatium();
    double line_distance = staff_type1->line_distance().val() * spatium1;
    double offset = staff_type1->yoffset().val() * spatium1;
    double line_width = style().style_s(Sid::STAFF_LINE_WIDTH).val() * spatium1 * .5;

    double y1 = offset + from * line_distance * .5 - line_width;
    double y2 = offset + (staff_type1->lines() * 2 - 2 + to) * line_distance * .5 + line_width;

    if (span_staff) {
        // we need spatium and line distance of bottom staff
        // as it may be scalled diferently
        const Staff *staff2 = score()->staff(staff_idx2);
        const StaffType *staff_type2 = staff2 ? staff2->staff_type(tick) : staff_type1;
        double spatium2 = staff_type2->spatium();
        double line_distance2 = staff_type2->line_distance().val() * spatium2;
        double start_staff_y = system->staff(staff_idx1)->y();

        y2 = measure->staff_lines_y1(staff_idx2) - start_staff_y - to * line_distance2 * 0.5;

        // if bottom staff is single line, set span-to zeropoint to the top of the standard barline
        if (staff_type2->lines() <= 1) {
            y2 += ::engrave::score::barline_span_1_linestaff_from * line_distance2 * 0.5;
        }
    }

    // if stafftype change in next measure, check new staff positions
    Fraction tick_next = tick + measure->ticks();
    if (staff1->is_staff_type_start_from(tick_next)) {
        Measure *measure_next = measure->next_measure();
        System *system_next = measure_next ? measure_next->system() : nullptr;
        const StaffType *staff_type1_next = staff1->staff_type(tick_next);
        bool one_line_next = staff_type1_next->lines() <= 1;
        if (system_next && system_next == system && staff_type1_next != staff_type1) {
            if (one_line && !one_line_next) {
                from = eff_span_from;
                to = eff_span_to;
            }
            if (one_line_next && eff_span_from == 0 && eff_span_to == 0) {
                from = ::engrave::score::barline_span_1_linestaff_from;
                if (!span_staff) {
                    to = ::engrave::score::barline_span_1_linestaff_to;
                }
            }
            double spatium1_next = staff_type1_next->spatium();
            double line_distance_next = staff_type1_next->line_distance().val() * spatium1_next;
            double offset_next = staff_type1_next->yoffset().val() * spatium1_next;
            double line_width_next = style().style_s(Sid::STAFF_LINE_WIDTH).val() * spatium1_next * .5;

            int y1_next = offset_next + from * line_distance_next * .5 - line_width_next;

            // change barline, only if it is not initial one
            if (rtick().is_not_zero()) {
                if (y1_next < y1) {
                    y1 = y1_next;
                }

                if (!span_staff) {
                    double y2_next = offset_next + (staff_type1_next->lines() * 2 - 2 + to) * line_distance_next * .5 + line_width_next;
                    if (y2_next > y2) {
                        y2 = y2_next;
                    }
                }
            }
        }
    }

    data->y1 = y1;
    data->y2 = y2;
}

void BarLine::calc_y() { calc_y(ensure_layout_store()); }

bool BarLine::is_top() const {
    staff_idx_t idx = staff_idx();
    if (idx == 0) {
        return true;
    } else {
        return prev_visible_spanned_staff(this) == idx;
    }
}

bool BarLine::is_bottom() const {
    if (!span_staff()) {
        return true;
    }
    loia::usize idx = staff_idx();
    if (idx == score()->nstaves() - 1) {
        return true;
    } else {
        return next_visible_spanned_staff(this) == idx;
    }
}

void BarLine::set_show_tips(bool val) {
    before_write();
    if (!score()) {
        return;
    }

    score()->change_style_val(Sid::REPEAT_BAR_TIPS, val);
}

bool BarLine::show_tips() const {
    if (!score()) {
        return false;
    }

    return style().style_b(Sid::REPEAT_BAR_TIPS);
}

void BarLine::style_changed_impl() {
    if (ownership_parent() && bar_line_type() == BarLineType::END_REPEAT) {
        score()->update_play_count_text(measure());
    }
    EngravingItem::style_changed_impl();
}

void BarLine::scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const {
    func(this);
    for (EngravingItem *e : el()) {
        if (e) e->scan_elements(func);
    }
}

void BarLine::set_track_impl(track_idx_t t) {
    before_write();
    EngravingItem::set_track_impl(t);
    for (EngravingItem *e : el()) {
        if (e) e->set_track(t);
    }
}

void BarLine::add_impl(EngravingItem *e) {
    before_write();
    e->set_ownership_parent(this);
    switch (e->type()) {
        case ElementType::ARTICULATION:
        case ElementType::SYMBOL:
        case ElementType::IMAGE:
            LOIA_DEBUG_ASSERT(!e->dom_id().is_null());
            el_.push_back(EngravingObject::dom_handle(e));
            set_generated(false);
            source_child_added(*this, e);
            e->added();
            break;
        default: LOGD("BarLine::add() not impl. %s", e->type_name()); break;
    }
}

void BarLine::remove_impl(EngravingItem *e) {
    before_write();
    switch (e->type()) {
        case ElementType::ARTICULATION:
        case ElementType::SYMBOL:
        case ElementType::IMAGE:
            if (!e || e->dom_id().is_null() || !engrave::base::remove(el_, EngravingObject::dom_handle(e))) {
                LOGD("BarLine::remove(): cannot find %s", e ? e->type_name() : "null");
            } else {
                source_child_removed(*this, e);
                e->removed();
            }
            break;
        default: LOGD("BarLine::remove() not impl. %s", e->type_name()); return;
    }
}

PropertyValue BarLine::get_property_impl(Pid id) const {
    if (const EngravingObject *e = property_delegate(id)) {
        return e->get_property(id);
    }

    switch (id) {
        case Pid::BARLINE_TYPE: return PropertyValue::from_value(bar_line_type_);
        case Pid::BARLINE_SPAN: return span_staff_;
        case Pid::BARLINE_SPAN_FROM: return span_from_;
        case Pid::BARLINE_SPAN_TO: return span_to_;
        case Pid::BARLINE_SHOW_TIPS: return show_tips();
        default: break;
    }
    return EngravingItem::get_property_impl(id);
}

bool BarLine::set_property_impl(Pid id, const PropertyValue &v) {
    before_write();
    if (EngravingObject *e = property_delegate(id)) {
        return e->set_property(id, v);
    }

    switch (id) {
        case Pid::BARLINE_TYPE: set_bar_line_type(v.value<BarLineType>()); break;
        case Pid::BARLINE_SPAN: set_span_staff(v.to_bool()); break;
        case Pid::BARLINE_SPAN_FROM: set_span_from(v.to_int()); break;
        case Pid::BARLINE_SPAN_TO: set_span_to(v.to_int()); break;
        case Pid::BARLINE_SHOW_TIPS: set_show_tips(v.to_bool()); break;
        default: return EngravingItem::set_property_impl(id, v);
    }
    set_generated(false);
    trigger_layout();
    return true;
}

void BarLine::change_property_impl(Pid id, const PropertyValue &v, PropertyFlags ps) {
    before_write();
    if (EngravingObject *e = property_delegate(id)) {
        e->change_property(id, v, ps);
        return;
    }

    if (id == Pid::BARLINE_TYPE && segment() && segment()->segment_type() != SegmentType::BAR_LINE) {
        loia::ignore = score()->change_bar_line_type(this, v.value<BarLineType>(), true, true);
    } else {
        EngravingObject::change_property_impl(id, v, ps);
    }
}

EngravingObject *BarLine::property_delegate_impl(Pid pid) const {
    if (pid == Pid::REPEAT_COUNT) {
        return measure();
    } else if (pid == Pid::PLAY_COUNT_TEXT || pid == Pid::PLAY_COUNT_TEXT_SETTING) {
        return play_count_text();
    }

    return EngravingItem::property_delegate_impl(pid);
}

PlayCountText *BarLine::play_count_text() const {
    Segment *end_bar_seg = segment();
    if (!end_bar_seg) {
        return nullptr;
    }
    PlayCountText *play_count_text = to_play_count_text(end_bar_seg->find_annotation(ElementType::PLAY_COUNT_TEXT, track(), track()));

    return play_count_text;
}

PropertyValue BarLine::property_default_impl(Pid property_id) const {
    if (const EngravingObject *e = property_delegate(property_id)) {
        return e->property_default(property_id);
    }

    switch (property_id) {
        case Pid::BARLINE_TYPE:
            // Keep the XML default independent of measure position. The writer can
            // omit default-valued properties, and the reader must recover the same value.
            return PropertyValue::from_value(BarLineType::NORMAL);

        case Pid::BARLINE_SPAN: return staff() ? staff()->bar_line_span() : false;

        case Pid::BARLINE_SPAN_FROM: return staff() ? staff()->bar_line_from() : 0;

        case Pid::BARLINE_SPAN_TO: return staff() ? staff()->bar_line_to() : 0;

        case Pid::BARLINE_SHOW_TIPS: return false;

        default: break;
    }
    return EngravingItem::property_default_impl(property_id);
}
