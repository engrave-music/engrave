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

#include <loia/optional.h>

#include "segment.h"
#include "textbase.h"

namespace mu::engraving {
struct Dynamic;
struct StaffText;

struct Expression final : TextBase {
private:
    M_PROPERTY(bool, snap_to_dynamics, set_snap_to_dynamics)
    DECLARE_CLASSOF(ElementType::EXPRESSION)

public:
    Expression(DummyParentOr<Segment> parent);
    Expression(const Expression &expression);

    struct LayoutData : TextBase::LayoutData {
        loia::Optional<PlacementV> voice_placement;
    };
    DECLARE_LAYOUTDATA_METHODS(Expression)

    inline PlacementV placement_impl() const {
        const auto *ld = ldata();
        return is_layout_data_current() && ld->voice_placement ? *ld->voice_placement : directed_placement();
    }

    inline Segment *segment() const { return to_segment(ownership_parent()); }

    PropertyValue property_default_impl(Pid id) const;

    double compute_dynamic_expression_distance(const Dynamic *snapped_dyn) const;

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);
    void map_properties_from_old_expressions(StaffText *staff_text);

    Dynamic *snapped_dynamic() const;

    void reset_impl();
};

inline Expression *to_expression(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_expression());
    return static_cast<Expression *>(e);
}

inline const Expression *to_expression(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_expression());
    return static_cast<const Expression *>(e);
}
} // namespace mu::engraving
