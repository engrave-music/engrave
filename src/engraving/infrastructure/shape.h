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

#include <loia/flat_set.h>
#include <loia/fn.h>
#include <loia/optional.h>
#include <loia/string.h>
#include <loia/vec.h>

#include "draw/types/geometry.h"
#include "draw/types/transform.h"
#include "engraving/types/types.h"

namespace muse::draw {
struct Transform;
} // namespace muse::draw

namespace mu::engraving {
struct EngravingItem;

//---------------------------------------------------------
//   ShapeElement
//---------------------------------------------------------

struct ShapeElement : public RectF {
public:

    inline ShapeElement(const RectF &f, const EngravingItem *p, ElementType type, bool ignore_for_layout = false,
                        bool visible = true) noexcept
        : RectF(f), item_(p), type_(type), ignore_for_layout_(ignore_for_layout), visible_(visible), has_explicit_visible_(true) {}

    ShapeElement(const RectF &f, const EngravingItem *p, bool ignore_for_layout) noexcept;

    ShapeElement(const RectF &f, const EngravingItem *p) noexcept;

    inline ShapeElement(const RectF &f) noexcept : RectF(f) {}

    inline const EngravingItem *item() const noexcept { return item_; }

    void set_item(const EngravingItem *item) noexcept;

    inline ElementType type() const noexcept { return type_; }

    bool visible() const noexcept;

    inline bool is_type(ElementType t) const noexcept { return type() == t; }

    inline bool ignore_for_layout() const noexcept { return ignore_for_layout_; }

private:
    const EngravingItem *item_ = nullptr;
    ElementType type_ = ElementType::INVALID;
    bool ignore_for_layout_ = false;
    bool visible_ = true;
    bool has_explicit_visible_ = false;
};

static_assert(sizeof(ShapeElement) == 48);

//---------------------------------------------------------
//   Shape
//---------------------------------------------------------

struct Shape {

    enum class Type : unsigned char {
        FIXED,    // fixed size, like just bbox
                  //        FixedX,     // not implemented (reserved)
                  //        FixedY,     // not implemented (reserved)
        COMPOSITE // composed of other shapes
    };

    inline Shape(Type t = Type::FIXED) : type_(t) {}

    inline Shape(const RectF &r, const EngravingItem *p = nullptr, Type t = Type::FIXED) : type_(t) { set_b_box(r, p); }

    Shape(const loia::Vec<RectF> &rects, const EngravingItem *p = nullptr);

    inline Type type() const { return type_; }

    inline bool is_composite() const { return type_ == Type::COMPOSITE; }

    inline loia::usize size() const { return elements_.size(); }

    inline bool empty() const { return elements_.empty(); }

    inline void clear() { elements_.clear(); }

    inline void clear(Type type) {
        clear();
        type_ = type;
    }

    inline bool equal(const Shape &sh) const {
        if (type_ != sh.type_) {
            return false;
        }

        switch (type_) {
            case Type::FIXED: return this->bbox() == sh.bbox();
            case Type::COMPOSITE: return this->elements_ == sh.elements_;
        }

        return true;
    }

    // Fixed
    void set_b_box(const RectF &r, const EngravingItem *p = nullptr);
    void add_b_box(const RectF &r);

    // Composite
    void add(const Shape &s);
    void add_translated(const Shape &other, const PointF &offset);
    void add(const ShapeElement &shape_el);

    inline void add(const RectF &r, const EngravingItem *p, ElementType type, bool ignore_for_layout = false, bool visible = true) {
        add(ShapeElement(r, p, type, ignore_for_layout, visible));
    }

    inline void add(const RectF &r, const EngravingItem *p, bool ignore_for_layout) { add(ShapeElement(r, p, ignore_for_layout)); }

    inline void add(const RectF &r, const EngravingItem *p) { add(ShapeElement(r, p)); }

    inline void add(const RectF &r) { add(ShapeElement(r)); }

    void remove(const RectF &);
    void remove(const Shape &);

    template <typename Predicate>
    inline bool remove_if(Predicate p) {
        return elements_.erase_if(p) > 0;
    }

    // ---

    inline const loia::Vec<ShapeElement> &elements() const { return elements_; }

    inline loia::Vec<ShapeElement> &elements() { return elements_; }

    loia::Vec<RectF> to_rects() const;

    loia::Optional<ShapeElement> find_if(loia::FnRef<bool(const ShapeElement &)> func) const;
    loia::Optional<ShapeElement> find_first(ElementType type) const;
    loia::Optional<ShapeElement> get_first() const;

    void remove_invisibles();
    void remove_types(const loia::FlatSet<ElementType> &types);

    void add_horizontal_spacing(EngravingItem *item, double left, double right);

    Shape &translate(const PointF &);
    void translate_x(double);
    void translate_y(double);
    Shape translated(const PointF &) const;
    Shape &scale(const SizeF &);
    Shape scaled(const SizeF &) const;
    Shape &adjust(double xp1, double yp1, double xp2, double yp2);
    Shape adjusted(double xp1, double yp1, double xp2, double yp2) const;
    Shape &pad(double p);
    Shape padded(double p) const;
    Shape &transform(const muse::draw::Transform &t);
    Shape transformed(const muse::draw::Transform &t);

    RectF bbox() const;
    double min_vertical_distance(const Shape &, double min_horizontal_clearance = 0.0) const;
    double vertical_clearance(const Shape &, double min_horizontal_distance = 0.0) const;
    double top_distance(const PointF &) const;
    double bottom_distance(const PointF &) const;
    double left() const;
    double right() const;
    double top() const;
    double bottom() const;
    double width() const;
    double height() const;
    double top_at_x(double x) const;
    double bottom_at_x(double x) const;
    double right_most_edge_at_height(double y_above, double y_below) const;
    double left_most_edge_at_height(double y_above, double y_below) const;
    double left_most_edge_at_top() const;

    bool contains(const PointF &) const;
    bool intersects(const RectF &rr) const;
    bool intersects(const Shape &other) const;
    bool intersects_translated(const PointF &offset, const Shape &other, const PointF &other_offset) const;
    bool clears_vertically(const Shape &a) const;

private:

    Type type_ = Type::FIXED;
    loia::Vec<ShapeElement> elements_;
};

void dump(const ShapeElement &sh, loia::String &out);
void dump(const Shape &sh, loia::String &out);
loia::String dump(const Shape &sh);

//---------------------------------------------------------
//   intersects
//---------------------------------------------------------

inline bool intersects(double a, double b, double c, double d, double min_clearance = 0.0) {
    if (a == b || c == d) {
        return false;
    }
    return (b + min_clearance > c) && (a < d + min_clearance);
}
} // namespace mu::engraving
