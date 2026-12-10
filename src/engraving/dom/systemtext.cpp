module engrave.engraving.dom:impl_systemtext;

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

using namespace mu;

namespace mu::engraving {
//---------------------------------------------------------
//   systemStyle
//---------------------------------------------------------

static const ElementStyle system_style = ElementStyle::of(StyledProperty{Sid::SYSTEM_TEXT_PLACEMENT, Pid::PLACEMENT},
                                                          StyledProperty{Sid::SYSTEM_TEXT_MIN_DISTANCE, Pid::MIN_DISTANCE});

//---------------------------------------------------------
//   SystemText
//---------------------------------------------------------

SystemText::SystemText(DummyParentOr<Segment> parent, TextStyleType tid, ElementType type)
    : StaffTextBase(type, parent, tid, ElementFlag::SYSTEM | ElementFlag::ON_STAFF) {
    init_element_style_as<SystemText>(&::mu::engraving::system_style);
    reset_property_as<SystemText>(Pid::MUSIC_SYMBOL_SIZE);
}

SystemText::SystemText(const SystemText &st) : SystemText(ElementType::SYSTEM_TEXT, st) {}

SystemText::SystemText(ElementType type, const SystemText &st) : StaffTextBase(type, st) {}

//---------------------------------------------------------
//   propertyDefault
//---------------------------------------------------------

engraving::PropertyValue SystemText::property_default_with_style(Pid id, Sid sid) const {
    switch (id) {
        case Pid::TEXT_STYLE: return TextStyleType::SYSTEM;
        default: return TextBase::property_default_with_style(id, sid);
    }
}

engraving::PropertyValue SystemText::property_default_impl(Pid id) const { return property_default_with_style(id, get_property_style(id)); }
} // namespace mu::engraving
