module engrave.engraving.dom:impl_sticking;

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
import :slurs;
import :notation;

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
//   stickingStyle
//---------------------------------------------------------

static const ElementStyle sticking_style = ElementStyle::of(StyledProperty{Sid::STICKING_PLACEMENT, Pid::PLACEMENT},
                                                            StyledProperty{Sid::STICKING_MIN_DISTANCE, Pid::MIN_DISTANCE});

//---------------------------------------------------------
//   Sticking
//---------------------------------------------------------

Sticking::Sticking(DummyParentOr<Segment> parent)
    : TextBase(ElementType::STICKING, parent, TextStyleType::STICKING, ElementFlag::ON_STAFF) {
    init_element_style(&::mu::engraving::sticking_style);
}

//---------------------------------------------------------
//   propertyDefault
//---------------------------------------------------------

engraving::PropertyValue Sticking::property_default_impl(Pid id) const {
    switch (id) {
        case Pid::TEXT_STYLE: return TextStyleType::STICKING;
        default: return TextBase::property_default_impl(id);
    }
}
} // namespace mu::engraving
