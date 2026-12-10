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

#pragma once

#include "measurenumberbase.h"

namespace mu::engraving {
//---------------------------------------------------------
//   MeasureNumber
//---------------------------------------------------------

struct MeasureNumber : MeasureNumberBase {
private:
    DECLARE_CLASSOF(ElementType::MEASURE_NUMBER)

public:
    MeasureNumber(DummyParentOr<Measure> parent, TextStyleType tid = TextStyleType::MEASURE_NUMBER);
    MeasureNumber(const MeasureNumber &other);

    bool is_system_object_below_bottom_staff_impl() const;
};

inline MeasureNumber *to_measure_number(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_measure_number());
    return static_cast<MeasureNumber *>(e);
}

inline const MeasureNumber *to_measure_number(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_measure_number());
    return static_cast<const MeasureNumber *>(e);
}
} // namespace mu::engraving
