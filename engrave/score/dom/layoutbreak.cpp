module engrave.score.dom:impl_layoutbreak;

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

using namespace engrave::score;

namespace engrave::score {
//---------------------------------------------------------
//   sectionBreakStyle
//---------------------------------------------------------

static const ElementStyle section_break_style = ElementStyle::of(StyledProperty{Sid::SECTION_PAUSE, Pid::PAUSE});

//---------------------------------------------------------
//   LayoutBreak
//---------------------------------------------------------

LayoutBreak::LayoutBreak(DummyParentOr<MeasureBase> parent) : EngravingItem(ElementType::LAYOUT_BREAK, parent, ElementFlag::SYSTEM) {
    pause_ = 0.;
    start_with_long_names_ = false;
    start_with_measure_one_ = false;
    first_system_indentation_ = false;
    show_courtesy_ = false;
    layout_break_type_ = LayoutBreakType::PAGE;

    init_element_style(&::engrave::score::section_break_style);

    reset_property(Pid::PAUSE);
    reset_property(Pid::START_WITH_LONG_NAMES);
    reset_property(Pid::START_WITH_MEASURE_ONE);
    reset_property(Pid::FIRST_SYSTEM_INDENTATION);
    reset_property(Pid::SHOW_COURTESY);
}

LayoutBreak::LayoutBreak(const LayoutBreak &lb) : EngravingItem(lb) {
    layout_break_type_ = lb.layout_break_type_;
    pause_ = lb.pause_;
    start_with_long_names_ = lb.start_with_long_names_;
    start_with_measure_one_ = lb.start_with_measure_one_;
    first_system_indentation_ = lb.first_system_indentation_;
    show_courtesy_ = lb.show_courtesy_;
}

void LayoutBreak::set_ownership_parent(DummyParentOr<MeasureBase> parent) {
    before_write();
    EngravingItem::set_ownership_parent(parent);
}

void LayoutBreak::set_layout_break_type(LayoutBreakType val) {
    before_write();
    if (layout_break_type_ == val) return;
    note_change(this);
    const bool section_changed = is_section_break() || val == LayoutBreakType::SECTION;
    auto *parent = measure();
    const bool attached = parent && engrave::base::contains(parent->el(), static_cast<EngravingItem *>(this));
    if (attached) {
        loia::Vec<EngravingItem *> displaced;
        for (auto *item : parent->el()) {
            if (item == this || !item->is_layout_break()) continue;
            if (!breaks_coexist(to_layout_break(item)->layout_break_type(), val)) displaced.push_back(item);
        }
        // Excerpts may have independent appearance edits on linked siblings.
        for (auto *item : displaced) score()->remove_element_linked(item, false);
    }
    layout_break_type_ = val;
    if (attached) parent->sync_break_flags(section_changed);
}

//---------------------------------------------------------
//   getProperty
//---------------------------------------------------------

PropertyValue LayoutBreak::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::LAYOUT_BREAK: return layout_break_type_;
        case Pid::PAUSE: return pause_;
        case Pid::START_WITH_LONG_NAMES: return start_with_long_names_;
        case Pid::START_WITH_MEASURE_ONE: return start_with_measure_one_;
        case Pid::FIRST_SYSTEM_INDENTATION: return first_system_indentation_;
        case Pid::SHOW_COURTESY: return show_courtesy_;
        default: return EngravingItem::get_property_impl(property_id);
    }
}

//---------------------------------------------------------
//   setProperty
//---------------------------------------------------------

bool LayoutBreak::set_property_impl(Pid property_id, const PropertyValue &v) {
    before_write();
    switch (property_id) {
        case Pid::LAYOUT_BREAK: set_layout_break_type(v.value<LayoutBreakType>()); break;
        case Pid::PAUSE: set_pause(v.to_double()); break;
        case Pid::START_WITH_LONG_NAMES: set_start_with_long_names(v.to_bool()); break;
        case Pid::START_WITH_MEASURE_ONE: set_start_with_measure_one(v.to_bool()); break;
        case Pid::FIRST_SYSTEM_INDENTATION: set_first_system_indentation(v.to_bool()); break;
        case Pid::SHOW_COURTESY: set_show_courtesy(v.to_bool()); break;
        default:
            if (!EngravingItem::set_property_impl(property_id, v)) {
                return false;
            }
            break;
    }

    if (property_id == Pid::START_WITH_MEASURE_ONE) {
        trigger_layout_to_end();
    } else {
        trigger_layout();
        if (ownership_parent() && measure()->next()) {
            measure()->next()->trigger_layout();
        }
    }

    set_generated(false);
    return true;
}

//---------------------------------------------------------
//   propertyDefault
//---------------------------------------------------------

PropertyValue LayoutBreak::property_default_impl(Pid id) const {
    switch (id) {
        case Pid::LAYOUT_BREAK: return PropertyValue(); // LAYOUT_BREAK_LINE;
        case Pid::PAUSE: return style().style_d(Sid::SECTION_PAUSE);
        case Pid::START_WITH_LONG_NAMES: return true;
        case Pid::START_WITH_MEASURE_ONE: return true;
        case Pid::FIRST_SYSTEM_INDENTATION: return true;
        case Pid::SHOW_COURTESY: return false;
        default: return EngravingItem::property_default_impl(id);
    }
}
} // namespace engrave::score
