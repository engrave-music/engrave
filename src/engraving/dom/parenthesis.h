/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2024 MuseScore Limited and others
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
#include "draw/types/color.h"
#include "draw/types/painterpath.h"
#include "engravingitem.h"
#include "segment.h"

namespace mu::engraving {
struct ParenthesisData {
    muse::draw::PainterPath path;
    Shape shape;
    PointF pos;
    PointF offset;
    Color color;
    track_idx_t track = muse::nidx;
    int z = 0;
    DirectionH direction = DirectionH::LEFT;
    double start_y = 0.0;
    double height = 0.0;
    double mid_point_thickness = 0.0;
    double end_point_thickness = 0.1;
    double shoulder_width = 0.0;
    double mag = 1.0;
    double intrinsic_mag = 1.0;
    SymId sym_id = SymId::NO_SYM;
    double sym_scale = 1.0;
    bool visible = true;
    bool autoplace = true;
    bool generated = false;

    inline PointF effective_pos() const noexcept { return pos + offset; }

    inline RectF bbox() const { return shape.bbox(); }

    inline double width() const { return shape.bbox().width(); }

    inline bool add_to_skyline() const noexcept { return visible && autoplace; }
};

struct Parenthesis : EngravingItem {
    DECLARE_CLASSOF(ElementType::PARENTHESIS)

private:
    M_PROPERTY2(DirectionH, direction, set_direction, DirectionH::LEFT)

public:
    static constexpr double parenthesis_end_width = 0.1;

    Parenthesis(DummyParentOr<EngravingItem> parent);
    Parenthesis(const Parenthesis &p);

    inline Segment *segment() const {
        return ownership_parent() && ownership_parent()->is_segment() ? to_segment(ownership_parent()) : nullptr;
    }

    PropertyValue get_property_impl(Pid) const;
    bool set_property_impl(Pid, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    bool follow_parent_cur_color() const;
    void set_follow_parent_color(bool val);

    Color cur_color_impl() const;

    struct LayoutData : public EngravingItem::LayoutData {
        ld_field<muse::draw::PainterPath> path = "[Parenthesis] path";
        ld_field<double> start_y = {"[Parenthesis] startY", 0.0};
        ld_field<double> height = {"[Parenthesis] height", 0.0};
        ld_field<double> mid_point_thickness = {"[Parenthesis] midPointThickness", 0.0};
        ld_field<double> end_point_thickness = {"[Parenthesis] endPointThickness", ::mu::engraving::Parenthesis::parenthesis_end_width};
        ld_field<double> shoulder_width = {"[Parenthesis] endPointThickness", 0.0};
        ld_field<double> intrinsic_mag = {"[Parenthesis] intrinsicMag", 1.0}; // Mag separate from staff scale
        ld_field<SymId> sym_id = {"[Parenthesis] symId", SymId::NO_SYM};
        ld_field<double> sym_scale = {"[Parenthesis] symScale", 1.0};
    };

    DECLARE_LAYOUTDATA_METHODS(Parenthesis);

private:
    bool follow_parent_color_ = false;
};

inline Parenthesis *to_parenthesis(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_parenthesis());
    return static_cast<Parenthesis *>(e);
}

inline const Parenthesis *to_parenthesis(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_parenthesis());
    return static_cast<const Parenthesis *>(e);
}
} // namespace mu::engraving
