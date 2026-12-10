module engrave.engraving.dom:impl_measurenumber;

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
//   measureNumberStyle
//---------------------------------------------------------

static const ElementStyle measure_number_style = ElementStyle::of(StyledProperty{Sid::MEASURE_NUMBER_V_PLACEMENT, Pid::PLACEMENT},
                                                                  StyledProperty{Sid::MEASURE_NUMBER_MIN_DISTANCE, Pid::MIN_DISTANCE},
                                                                  StyledProperty{Sid::MEASURE_NUMBER_TEXT_STYLE, Pid::TEXT_STYLE});

//---------------------------------------------------------
//   MeasureNumber
//---------------------------------------------------------

MeasureNumber::MeasureNumber(DummyParentOr<Measure> parent, TextStyleType tid)
    : MeasureNumberBase(ElementType::MEASURE_NUMBER, parent, tid) {
    init_element_style(&::mu::engraving::measure_number_style);
}

//---------------------------------------------------------
//   MeasureNumber
//     Copy constructor
//---------------------------------------------------------

MeasureNumber::MeasureNumber(const MeasureNumber &other) : MeasureNumberBase(other) {
    if (!is_checkpoint_copy_active()) {
        init_element_style(&::mu::engraving::measure_number_style);
    }
}

bool MeasureNumber::is_system_object_below_bottom_staff_impl() const {
    return style().style_v(Sid::MEASURE_NUMBER_PLACEMENT_MODE).value<MeasureNumberPlacement>() == MeasureNumberPlacement::BELOW_SYSTEM ||
           EngravingItem::is_system_object_below_bottom_staff_impl();
}
} // namespace mu::engraving
