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

#include "property.h"
#include "textlinebase.h"

namespace mu::engraving {
struct OttavaE {
    int offset = 0;
    unsigned start = 0;
    unsigned end = 0;
};

enum class OttavaType : unsigned char { OTTAVA_8VA, OTTAVA_8VB, OTTAVA_15MA, OTTAVA_15MB, OTTAVA_22MA, OTTAVA_22MB };

struct OttavaDefault {
    OttavaType type = OttavaType::OTTAVA_8VA;
    int shift = 0;
    const char *name = nullptr;
};

// order is important, should be the same as OttavaType
inline constexpr OttavaDefault ottava_default[] = {
    {OttavaType::OTTAVA_8VA, 12, "8va"},    {OttavaType::OTTAVA_8VB, -12, "8vb"},  {OttavaType::OTTAVA_15MA, 24, "15ma"},
    {OttavaType::OTTAVA_15MB, -24, "15mb"}, {OttavaType::OTTAVA_22MA, 36, "22ma"}, {OttavaType::OTTAVA_22MB, -36, "22mb"},
};

struct Ottava final : TextLineBase {
private:
    DECLARE_CLASSOF(ElementType::OTTAVA)

public:
    Ottava(DummyParentOr<EngravingItem> parent);
    Ottava(const Ottava &);

    void set_ottava_type(OttavaType val);

    inline OttavaType ottava_type() const { return ottava_type_; }

    inline bool numbers_only() const { return numbers_only_; }

    void set_numbers_only(bool val);

    void set_placement(PlacementV);

    int pitch_shift() const;

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    static const char *ottava_type_name(OttavaType type);

    PointF line_pos_impl(Grip grip, System **system) const;

    void do_compute_end_element_impl();
    void change_property_impl(Pid id, const PropertyValue &, PropertyFlags ps);

private:
    friend struct PropertyDispatch;

    void update_styled_properties();
    Sid get_property_style_impl(Pid) const;

    OttavaType ottava_type_ = OttavaType::OTTAVA_8VA;
    bool numbers_only_ = false;
};

inline Ottava *to_ottava(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_ottava());
    return static_cast<Ottava *>(e);
}

inline const Ottava *to_ottava(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_ottava());
    return static_cast<const Ottava *>(e);
}
} // namespace mu::engraving
