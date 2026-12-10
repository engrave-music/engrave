/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

#include <loia/btree.h>
#include <loia/fn.h>
#include <loia/limits.h>
#include <loia/vec.h>

#include "draw/types/geometry.h"
#include "shape.h"

namespace mu::engraving {
struct Segment;

//---------------------------------------------------------
//   SkylineLine
//---------------------------------------------------------

struct SkylineLine {
    inline SkylineLine(bool n) : is_north_(n) {}

    void add(const ShapeElement &r);

    inline void add(const RectF &r, EngravingItem *item) { add(ShapeElement(r, item)); }

    inline void add(const RectF &r, const EngravingItem *item, ElementType type, bool ignore_for_layout = false, bool visible = true) {
        add(ShapeElement(r, item, type, ignore_for_layout, visible));
    }

    void add(const Shape &s);

    template <typename Predicate>
    inline bool remove_if(Predicate p) {
        return shape_.remove_if(p);
    }

    SkylineLine get_filtered_copy(loia::FnRef<bool(const ShapeElement &)> filter_out) const;

    void clear();
    // TODO: avoid passing down minHorizontalClearance (in future it must be done
    // item-by-item similar to what we do for horizontal spacing)
    double min_distance(const SkylineLine &, double min_horizontal_clearance = 0.0) const;
    double min_distance_to_shape_above(const Shape &, double min_horizontal_clearance = 0.0) const;
    double min_distance_to_shape_below(const Shape &, double min_horizontal_clearance = 0.0) const;
    double vertical_clearance_above(const Shape &shape_above) const;
    double vertical_clearance_below(const Shape &shape_below) const;
    double max() const;
    bool valid() const;

    SkylineLine &translate_y(double y);

    double top(double start_x = -loia::max_value<double>(), double end_x = loia::max_value<double>());
    double bottom(double start_x = -loia::max_value<double>(), double end_x = loia::max_value<double>());

    inline bool is_north() const { return is_north_; }

    inline const loia::Vec<ShapeElement> &elements() const { return shape_.elements(); }

    inline loia::Vec<ShapeElement> &elements() { return shape_.elements(); }

private:
    double staff_lines_top_at_x(double x) const;
    double staff_lines_bottom_at_x(double x) const;

private:
    const bool is_north_;
    Shape shape_;

    struct StaffLineEdge {
        double top = 0.0;
        double bottom = 0.0;

        inline StaffLineEdge(double t, double b) : top(t), bottom(b) {}
    };

    loia::BTreeMap<double, StaffLineEdge> staff_line_edges_;

    inline bool has_valid_staff_line_edges() const { return !staff_line_edges_.empty(); }
};

//---------------------------------------------------------
//   Skyline
//---------------------------------------------------------

struct Skyline {
private:
    SkylineLine north_value;
    SkylineLine south_value;

public:
    inline Skyline() : north_value(true), south_value(false) {}

    void clear();
    void add(const Shape &s);
    void add(const ShapeElement &r);

    inline void add(const RectF &r, EngravingItem *item) { add(ShapeElement(r, item)); }

    inline void add(const RectF &r, const EngravingItem *item, ElementType type, bool ignore_for_layout = false, bool visible = true) {
        add(ShapeElement(r, item, type, ignore_for_layout, visible));
    }

    // TODO: avoid passing down minHorizontalClearance (in future it must be done
    // item-by-item similar to what we do for horizontal spacing)
    double min_distance(const Skyline &, double min_horizontal_clearance = 0.0) const;

    inline SkylineLine &north() { return north_value; }

    inline SkylineLine &south() { return south_value; }

    inline const SkylineLine &north() const { return north_value; }

    inline const SkylineLine &south() const { return south_value; }
};
} // namespace mu::engraving
