module;
#include "engrave/base/macros/global.h"

module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.render;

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

using namespace engrave::base::draw;
using namespace engrave::score;

namespace engrave::score {
bool SlurTieSegmentData::autoplace_enabled(const EngravingItem &owner) const {
    return owner.score() && owner.style().style_b(Sid::AUTOPLACE_ENABLED) && autoplace;
}

PointF SlurTieSegmentData::page_pos() const {
    PointF p = effective_pos();
    if (system) {
        p.rx() += system->page_x();
        const staff_idx_t idx = v_staff_idx();
        if (idx != engrave::base::nidx && idx < system->staves().size()) {
            p.ry() += system->staff_ypage(idx);
        }
    }
    return p;
}

SlurTie::LayoutData::~LayoutData() noexcept {
    if (!slur_segments.empty() && item_) {
        const auto *owner = static_cast<const Spanner *>(item_);
        for (SlurTieSegmentData &seg : slur_segments) {
            if (seg.system) {
                seg.system->remove_spanner_refs(owner);
                seg.system = nullptr;
            }
        }
    }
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

const loia::Vec<SlurTieSegmentData> &SlurTie::slur_segments() const {
    static const loia::Vec<SlurTieSegmentData> empty;
    return is_layout_data_current() ? ldata()->slur_segments : empty;
}

SlurTieSegmentData *SlurTie::front_slur_segment() {
    if (!is_layout_data_current()) return nullptr;
    auto &segs = mutldata()->slur_segments;
    return segs.empty() ? nullptr : &segs.front();
}

const SlurTieSegmentData *SlurTie::front_slur_segment() const {
    const auto &segs = slur_segments();
    return segs.empty() ? nullptr : &segs.front();
}

SlurTieSegmentData *SlurTie::back_slur_segment() {
    if (!is_layout_data_current()) return nullptr;
    auto &segs = mutldata()->slur_segments;
    return segs.empty() ? nullptr : &segs.back();
}

const SlurTieSegmentData *SlurTie::back_slur_segment() const {
    const auto &segs = slur_segments();
    return segs.empty() ? nullptr : &segs.back();
}

SlurTieSegmentData *SlurTie::slur_segment_at(loia::usize n) {
    if (!is_layout_data_current()) return nullptr;
    auto &segs = mutldata()->slur_segments;
    return n < segs.size() ? &segs[n] : nullptr;
}

const SlurTieSegmentData *SlurTie::slur_segment_at(loia::usize n) const {
    const auto &segs = slur_segments();
    return n < segs.size() ? &segs[n] : nullptr;
}

void SlurTie::move_segment_to_system(loia::u32 seg_idx, System *s, rendering::score::LayoutDataStore &store) const {
    auto &segs = store.mut_data(*this)->slur_segments;
    IF_ASSERT_FAILED(seg_idx < segs.size()) { return; }
    SlurTieSegmentData &seg = segs[seg_idx];
    if (s) {
        seg.authored_ordinal = seg_idx;
        seg.track = track();
        apply_slur_tie_segment_overrides(*this, {AuthoredChildRole::SPANNER_SEGMENT, seg_idx}, seg);
    }
    if (seg.system == s) {
        return;
    }
    if (seg.system) {
        seg.system->remove_segment_ref(this, seg_idx);
    }
    seg.system = s;
    if (s) {
        s->add_segment_ref(this, seg_idx);
    }
}

void SlurTie::move_segment_to_system(loia::u32 seg_idx, System *s) { move_segment_to_system(seg_idx, s, ensure_layout_store()); }

loia::u32 SlurTie::get_next_layout_system_segment(System *system, rendering::score::LayoutDataStore &store) const {
    auto &segs = store.mut_data(*this)->slur_segments;
    loia::u32 found = loia::max_value<loia::u32>();
    loia::u32 detached = loia::max_value<loia::u32>();
    for (loia::u32 i = 0; i < static_cast<loia::u32>(segs.size()); ++i) {
        if (segs[i].system == system) {
            found = i;
            break;
        }
        if (detached == loia::max_value<loia::u32>() && !segs[i].system) {
            detached = i;
        }
    }
    if (found == loia::max_value<loia::u32>()) {
        found = detached;
    }
    if (found == loia::max_value<loia::u32>()) {
        found = static_cast<loia::u32>(segs.size());
        segs.emplace_back();
    }
    move_segment_to_system(found, system, store);
    return found;
}

loia::u32 SlurTie::get_next_layout_system_segment(System *system) { return get_next_layout_system_segment(system, ensure_layout_store()); }

void SlurTie::erase_slur_segments(rendering::score::LayoutDataStore &store) const {
    if (!store.find(*this)) return;
    auto &segs = store.mut_data(*this)->slur_segments;
    for (loia::u32 i = 0; i < static_cast<loia::u32>(segs.size()); ++i) {
        if (segs[i].system) {
            segs[i].system->remove_segment_ref(this, i);
            segs[i].system = nullptr;
        }
    }
    segs.clear();
}

void SlurTie::erase_slur_segments() {
    if (!has_layout_data()) return;
    erase_slur_segments(ensure_layout_store());
}

void SlurTie::erase_detached_slur_segments() {
    if (!has_layout_data()) return;
    auto &segs = mutldata()->slur_segments;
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
}

PropertyValue SlurTie::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::SLUR_STYLE_TYPE: return style_type();
        case Pid::SLUR_DIRECTION: return PropertyValue::from_value<DirectionV>(slur_direction());
        case Pid::MASK_SLURTIE: return mask_slur_tie();
        default: return Spanner::get_property_impl(property_id);
    }
}

bool SlurTie::set_property_impl(Pid property_id, const PropertyValue &v) {
    before_write();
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

void SlurTie::fixup_segments(unsigned nsegs, rendering::score::LayoutDataStore &store) const {
    auto &segs = store.mut_data(*this)->slur_segments;
    while (segs.size() > nsegs) {
        const loia::u32 idx = static_cast<loia::u32>(segs.size() - 1);
        if (segs.back().system) {
            segs.back().system->remove_segment_ref(this, idx);
            segs.back().system = nullptr;
        }
        segs.pop_back();
    }
    while (segs.size() < nsegs) {
        segs.emplace_back();
    }
    for (loia::u32 i = 0; i < static_cast<loia::u32>(segs.size()); ++i) {
        segs[i].authored_ordinal = i;
        segs[i].track = track();
        apply_slur_tie_segment_overrides(*this, {AuthoredChildRole::SPANNER_SEGMENT, i}, segs[i]);
    }
}

void SlurTie::fixup_segments(unsigned nsegs) { fixup_segments(nsegs, ensure_layout_store()); }

double SlurTie::scaling_factor() const {
    if (is_slur()) {
        return static_cast<const Slur *>(this)->scaling_factor_impl();
    }
    return static_cast<const Tie *>(this)->scaling_factor_impl();
}

double SlurTie::end_width() const { return style().style_absolute(is_slur() ? Sid::SLUR_END_WIDTH : Sid::TIE_END_WIDTH); }

double SlurTie::mid_width() const { return style().style_absolute(is_slur() ? Sid::SLUR_MID_WIDTH : Sid::TIE_MID_WIDTH); }

double SlurTie::dotted_width() const { return style().style_absolute(is_slur() ? Sid::SLUR_DOTTED_WIDTH : Sid::TIE_DOTTED_WIDTH); }

void SlurTie::reset_impl() {
    before_write();
    EngravingItem::reset_impl();
    reset_property_linked(Pid::SLUR_DIRECTION);
    reset_property_linked(Pid::SLUR_STYLE_TYPE);
    reset_property_linked(Pid::MASK_SLURTIE);
}
} // namespace engrave::score
