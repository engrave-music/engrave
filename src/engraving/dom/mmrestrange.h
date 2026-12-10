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

#include <loia/string.h>

#include "measurenumberbase.h"
#include "property.h"

namespace mu::engraving {
enum class MMRestRangeBracketType : unsigned char { BRACKETS, PARENTHESES, NONE };

struct MMRestRange : MeasureNumberBase {
private:
    DECLARE_CLASSOF(ElementType::MMREST_RANGE)

    /// Bracketing: [18-24], (18-24) or 18-24
    M_PROPERTY(MMRestRangeBracketType, bracket_type, set_bracket_type)

public:
    MMRestRange(DummyParentOr<Measure> parent);
    MMRestRange(const MMRestRange &other);

    PropertyValue get_property_impl(Pid id) const;
    bool set_property_impl(Pid id, const PropertyValue &val);

    void set_xml_text_impl(const loia::String &);
};

inline MMRestRange *to_mm_rest_range(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_mm_rest_range());
    return static_cast<MMRestRange *>(e);
}

inline const MMRestRange *to_mm_rest_range(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_mm_rest_range());
    return static_cast<const MMRestRange *>(e);
}
} // namespace mu::engraving
