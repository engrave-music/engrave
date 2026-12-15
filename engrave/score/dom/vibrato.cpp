module engrave.engraving.dom:impl_vibrato;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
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
import :lines;
import :text;
import :staff;
import :page_layout;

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

using namespace mu;
using namespace mu::engraving;

namespace mu::engraving {
static const ElementStyle vibrato_style = ElementStyle::of(StyledProperty{Sid::VIBRATO_PLACEMENT, Pid::PLACEMENT});

Vibrato::LayoutData::~LayoutData() noexcept {
    if (!segments.empty() && item_) {
        Spanner *owner = const_cast<Spanner *>(static_cast<const Spanner *>(item_));
        for (SymbolLineSegmentData &seg : segments) {
            if (seg.system) {
                seg.system->remove_spanner_refs(owner);
                seg.system = nullptr;
            }
        }
    }
}

const loia::Vec<SymbolLineSegmentData> &Vibrato::vibrato_segments() const {
    static const loia::Vec<SymbolLineSegmentData> empty;
    return is_layout_data_current() ? ldata()->segments : empty;
}

SymbolLineSegmentData *Vibrato::vibrato_segment_at(loia::usize idx) {
    if (!is_layout_data_current()) return nullptr;
    auto &segs = mutldata()->segments;
    return idx < segs.size() ? &segs[idx] : nullptr;
}

const SymbolLineSegmentData *Vibrato::vibrato_segment_at(loia::usize idx) const {
    const auto &segs = vibrato_segments();
    return idx < segs.size() ? &segs[idx] : nullptr;
}

Vibrato::Vibrato(DummyParentOr<EngravingItem> parent) : SLine(ElementType::VIBRATO, parent) {
    init_element_style(&::mu::engraving::vibrato_style);
    vibrato_type_ = VibratoType::GUITAR_VIBRATO;
}

Vibrato::~Vibrato() {}

PointF Vibrato::line_pos_impl(Grip grip, System **system) const { return Trill::trill_line_pos(this, grip, system); }

//---------------------------------------------------------
//   getProperty
//---------------------------------------------------------

PropertyValue Vibrato::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::VIBRATO_TYPE: return int(vibrato_type());
        default: break;
    }
    return SLine::get_property_impl(property_id);
}

//---------------------------------------------------------
//   setProperty
//---------------------------------------------------------

bool Vibrato::set_property_impl(Pid property_id, const PropertyValue &val) {
    switch (property_id) {
        case Pid::VIBRATO_TYPE: set_vibrato_type(VibratoType(val.to_int())); break;
        case Pid::COLOR:
            set_color(val.value<Color>());
            set_line_color(val.value<Color>());
            break;
        default: return SLine::set_property_impl(property_id, val);
    }
    trigger_layout();
    return true;
}

//---------------------------------------------------------
//   propertyDefault
//---------------------------------------------------------

PropertyValue Vibrato::property_default_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::VIBRATO_TYPE: return static_cast<int>(VibratoType::GUITAR_VIBRATO);
        case Pid::PLACEMENT: return style().style_v(Sid::VIBRATO_PLACEMENT);
        default: return SLine::property_default_impl(property_id);
    }
}

} // namespace mu::engraving
