module engrave.score.dom:impl_marker;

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
import :text;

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
static const ElementStyle marker_style = ElementStyle::of(StyledProperty{Sid::REPEAT_LEFT_PLACEMENT, Pid::PLACEMENT},
                                                          StyledProperty{Sid::REPEAT_MIN_DISTANCE, Pid::MIN_DISTANCE});

const loia::Vec<MarkerTypeTableItem> marker_type_table = loia::Vec<MarkerTypeTableItem>::of(
    MarkerTypeTableItem{MarkerType::SEGNO, "<sym>segno</sym>", "segno", false},
    MarkerTypeTableItem{MarkerType::VARSEGNO, "<sym>segnoSerpent1</sym>", "varsegno", false},
    MarkerTypeTableItem{MarkerType::CODA, "<sym>coda</sym>", "codab", false},
    MarkerTypeTableItem{MarkerType::VARCODA, "<sym>codaSquare</sym>", "varcoda", false},
    MarkerTypeTableItem{MarkerType::CODETTA, "<sym>coda</sym><sym>coda</sym>", "codetta", false},
    MarkerTypeTableItem{MarkerType::FINE, "Fine", "fine", true}, MarkerTypeTableItem{MarkerType::TOCODA, "To Coda", "coda", true},
    MarkerTypeTableItem{MarkerType::TOCODASYM, "To <sym>coda</sym>", "coda", true},
    MarkerTypeTableItem{MarkerType::DA_CODA, "Da Coda", "coda", true},
    MarkerTypeTableItem{MarkerType::DA_DBLCODA, "Da Doppia Coda", "coda", true});

Marker::Marker(DummyParentOr<EngravingItem> parent) : Marker(parent, TextStyleType::REPEAT_LEFT) { reset_property(Pid::MUSIC_SYMBOL_SIZE); }

Marker::Marker(DummyParentOr<EngravingItem> parent, TextStyleType tid)
    : TextBase(ElementType::MARKER, parent, tid, ElementFlag::ON_STAFF | ElementFlag::SYSTEM) {
    init_element_style(&::engrave::score::marker_style);
    reset_property(Pid::MUSIC_SYMBOL_SIZE);
    marker_type_ = MarkerType::FINE;
}

void Marker::set_marker_type(MarkerType t) {
    bool change_label = get_property(Pid::LABEL) == property_default(Pid::LABEL);
    record_repeat_write(*this);
    marker_type_ = t;
    for (const MarkerTypeTableItem &p : ::engrave::score::marker_type_table) {
        if (p.type == t) {
            if (empty()) {
                set_xml_text(loia::String(p.text));
            }
            if (change_label) {
                set_label(loia::String(p.label));
            }
            TextStyleType ts = p.right_aligned ? TextStyleType::REPEAT_RIGHT : TextStyleType::REPEAT_LEFT;
            if (text_style_type() != ts) {
                init_text_style_type(ts);
            }

            break;
        }
    }
}

PropertyValue Marker::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::LABEL: return label();
        case Pid::MARKER_TYPE: return marker_type();
        case Pid::MARKER_CENTER_ON_SYMBOL: return center_on_symbol();
        default: break;
    }
    return TextBase::get_property_impl(property_id);
}

bool Marker::set_property_impl(Pid property_id, const PropertyValue &v) {
    switch (property_id) {
        case Pid::LABEL: set_label(v.value<loia::String>()); break;
        case Pid::MARKER_TYPE: set_marker_type(v.value<MarkerType>()); break;
        case Pid::MARKER_CENTER_ON_SYMBOL: set_center_on_symbol(v.to_bool()); break;
        default:
            if (!TextBase::set_property_impl(property_id, v)) {
                return false;
            }
            break;
    }
    trigger_layout();
    return true;
}

PropertyValue Marker::property_default_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::LABEL:
            for (const MarkerTypeTableItem &p : ::engrave::score::marker_type_table) {
                if (marker_type_ == p.type) {
                    return loia::String(p.label);
                }
            }
            return loia::String();
        case Pid::MARKER_TYPE: return MarkerType::FINE;
        case Pid::PLACEMENT: return PlacementV::ABOVE;
        case Pid::MARKER_CENTER_ON_SYMBOL: return true;
        case Pid::MUSIC_SYMBOL_SIZE: return 18.0;
        default: break;
    }
    return TextBase::property_default_impl(property_id);
}

loia::String Marker::symbol_string() const {
    // Returns the coda/segno symbol if present
    static constexpr loia::Array<loia::StrView, 7> repeat_symbol_names{
        "<sym>coda</sym>",          "<sym>codaSquare</sym>",    "<sym>codaJapanes</sym>",   "<sym>segno</sym>",
        "<sym>segnoSerpent1</sym>", "<sym>segnoSerpent2</sym>", "<sym>segnoJapanese</sym>",
    };

    for (const loia::StrView sym : repeat_symbol_names) {
        if (xml_text().contains(sym)) {
            return loia::String(sym);
        }
    }

    return loia::String();
}
} // namespace engrave::score
