module;
#include "engrave/base/macros/global.h"

module engrave.score.dom:impl_shape;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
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

using namespace engrave::base;
using namespace engrave::base::draw;
using namespace engrave::score;

ShapeElement::ShapeElement(const RectF &f, const EngravingItem *p, bool ignore_for_layout) noexcept
    : RectF(f), item_(p), type_(p ? p->type() : ElementType::INVALID), ignore_for_layout_(ignore_for_layout) {}

ShapeElement::ShapeElement(const RectF &f, const EngravingItem *p) noexcept
    : RectF(f), item_(p), type_(p ? p->type() : ElementType::INVALID) {}

void ShapeElement::set_item(const EngravingItem *item) noexcept {
    item_ = item;
    type_ = item ? item->type() : ElementType::INVALID;
}

bool ShapeElement::visible() const noexcept { return has_explicit_visible_ ? visible_ : (!item_ || item_->visible()); }

Shape::Shape(const loia::Vec<RectF> &rects, const EngravingItem *p) {
    type_ = Type::COMPOSITE;
    elements_.reserve(rects.size());
    for (const RectF &rect : rects) {
        elements_.emplace_back(ShapeElement(rect, p));
    }
}

//---------------------------------------------------------
//   addHorizontalSpacing
//    This methods creates "walls". They are represented by
//    rectangles of zero height, and it is assumed that rectangles
//    of zero height vertically collide with everything. Use this
//    method ONLY when you want to create space that cannot tuck
//    above/below other elements of the staff.
//---------------------------------------------------------

void Shape::add_horizontal_spacing(const EngravingItem *item, double left_edge, double right_edge) {
    constexpr double eps = 100 * loia::epsilon<double>();
    if (left_edge == right_edge) { // HACK zero-width shapes collide with everything currently.
        right_edge += eps;
    }
    add(RectF(left_edge, 0, right_edge - left_edge, 0), item);
}

//---------------------------------------------------------
//   translate
//---------------------------------------------------------

Shape &Shape::translate(const PointF &pt) {
    for (RectF &r : elements_) {
        r.translate(pt);
    }
    return *this;
}

void Shape::translate_x(double xo) {
    for (RectF &r : elements_) {
        r.set_left(r.left() + xo);
        r.set_right(r.right() + xo);
    }
}

void Shape::translate_y(double yo) {
    for (RectF &r : elements_) {
        r.set_top(r.top() + yo);
        r.set_bottom(r.bottom() + yo);
    }
}

//---------------------------------------------------------
//   translated
//---------------------------------------------------------

Shape Shape::translated(const PointF &pt) const {
    Shape s;
    s.elements_.reserve(elements_.size());
    for (const ShapeElement &r : elements_) {
        ShapeElement el = r;
        el.translate(pt);
        s.add(el);
    }
    return s;
}

Shape &Shape::scale(const SizeF &mag) {
    for (RectF &r : elements_) {
        r.scale(mag);
    }
    return *this;
}

Shape Shape::scaled(const SizeF &mag) const {
    Shape s;
    s.elements_.reserve(elements_.size());
    for (const ShapeElement &r : elements_) {
        ShapeElement el = r;
        el.scale(mag);
        s.add(el);
    }
    return s;
}

Shape &Shape::adjust(double xp1, double yp1, double xp2, double yp2) {
    for (ShapeElement &element : elements_) {
        element.adjust(xp1, yp1, xp2, yp2);
    }
    return *this;
}

Shape Shape::adjusted(double xp1, double yp1, double xp2, double yp2) const {
    Shape s;
    s.elements_.reserve(elements_.size());
    for (const ShapeElement &element : elements_) {
        s.add(element.adjusted(xp1, yp1, xp2, yp2));
    }

    return s;
}

Shape &Shape::pad(double p) {
    for (ShapeElement &el : elements_) {
        el.pad(p);
    }
    return *this;
}

Shape Shape::padded(double p) const {
    Shape s;
    s.elements_.reserve(elements_.size());
    for (const ShapeElement &el : elements_) {
        s.add(el.padded(p));
    }
    return s;
}

engrave::score::Shape &engrave::score::Shape::transform(const engrave::base::draw::Transform &t) {
    for (ShapeElement &el : elements_) {
        static_cast<RectF &>(el) = t.map(el);
    }

    return *this;
}

Shape Shape::transformed(const engrave::base::draw::Transform &t) {
    Shape s(*this);
    return s.transform(t);
}

RectF Shape::bbox() const {
    if (elements_.empty()) return {};
    if (elements_.size() == 1) return elements_.front();
    RectF result;
    for (const ShapeElement &element : elements_) result.unite(element);
    return result;
}

loia::Optional<ShapeElement> Shape::find_if(loia::FnRef<bool(const ShapeElement &)> func) const {
    auto it = loia::find_if(elements_.begin(), elements_.end(), func);
    if (it == elements_.end()) {
        return loia::nullopt;
    }
    return *it;
}

loia::Optional<ShapeElement> Shape::find_first(ElementType type) const {
    if (type == ElementType::INVALID) {
        return loia::nullopt;
    }
    for (const ShapeElement &i : elements_) {
        if (i.type() == type) {
            return i;
        }
    }

    return loia::nullopt;
}

loia::Optional<ShapeElement> Shape::get_first() const {
    if (elements_.empty()) {
        return loia::nullopt;
    }
    return elements_[0];
}

//-------------------------------------------------------------------
//   minVerticalDistance
//    a is located below this shape.
//    Calculates the minimum distance between two shapes.
//-------------------------------------------------------------------

double Shape::min_vertical_distance(const Shape &a, double min_horizontal_clearance) const {
    if (empty() || a.empty()) {
        return 0.0;
    }

    double dist = loia::lowest_value<double>(); // min real
    for (const RectF &r2 : a.elements_) {
        if (r2.height() <= 0.0) {
            continue;
        }
        double bx1 = r2.left();
        double bx2 = r2.right();
        for (const RectF &r1 : elements_) {
            if (r1.height() <= 0.0) {
                continue;
            }
            double ax1 = r1.left();
            double ax2 = r1.right();
            if (engrave::score::intersects(ax1, ax2, bx1, bx2, min_horizontal_clearance)) {
                dist = loia::max(dist, r1.bottom() - r2.top());
            }
        }
    }
    return dist;
}

//-------------------------------------------------------------------
//   verticalClearance
//    a is located below this shape.
//    Claculates the amount of clearance between the two shapes.
//    If there is an overlap, returns a negative value corresponging
//    to the amount of overlap.
//-------------------------------------------------------------------

double Shape::vertical_clearance(const Shape &a, double min_horizontal_distance) const {
    if (empty() || a.empty()) {
        return 0.0;
    }

    double dist = loia::max_value<double>(); // max real
    for (const RectF &r2 : a.elements_) {
        if (r2.height() <= 0.0) {
            continue;
        }
        double bx1 = r2.left();
        double bx2 = r2.right();
        for (const RectF &r1 : elements_) {
            if (r1.height() <= 0.0) {
                continue;
            }
            double ax1 = r1.left();
            double ax2 = r1.right();
            if (engrave::score::intersects(ax1, ax2, bx1, bx2, min_horizontal_distance)) {
                dist = loia::min(dist, r2.top() - r1.bottom());
            }
        }
    }
    return dist;
}

//----------------------------------------------------------------
// clearsVertically()
// a is located below this shape
// returns true if, within the horizontal width of both shapes,
// all parts of this shape are above all parts of a
//----------------------------------------------------------------
bool Shape::clears_vertically(const Shape &a) const {
    for (const RectF &r1 : a.elements_) {
        for (const RectF &r2 : elements_) {
            if (engrave::score::intersects(r1.left(), r1.right(), r2.left(), r2.right())) {
                if (loia::min(r1.top(), r1.bottom()) <= loia::max(r2.top(), r2.bottom())) {
                    return false;
                }
            }
        }
    }
    return true;
}

//---------------------------------------------------------
//   left
//    compute left border
//---------------------------------------------------------

double Shape::left() const {
    double dist = loia::max_value<double>();
    for (const ShapeElement &r : elements_) {
        // TURBO-HACK: the only purpose of this is to ignore fingering for spacing the first CR segment after the header.
        if (!real_is_null(r.height()) && !r.is_type(ElementType::FINGERING) && r.left() < dist) {
            dist = r.left();
        }
    }
    return dist;
}

//---------------------------------------------------------
//   right
//    compute right border
//---------------------------------------------------------

double Shape::right() const {
    double dist = loia::lowest_value<double>();
    for (const RectF &r : elements_) {
        if (r.right() > dist) {
            dist = r.right();
        }
    }
    return dist;
}

//---------------------------------------------------------
//   top
//---------------------------------------------------------

double Shape::top() const {
    double dist = loia::max_value<double>();
    for (const RectF &r : elements_) {
        if (r.top() < dist) {
            dist = r.top();
        }
    }
    return dist;
}

//---------------------------------------------------------
//   bottom
//---------------------------------------------------------

double Shape::bottom() const {
    double dist = loia::lowest_value<double>();
    for (const RectF &r : elements_) {
        if (r.bottom() > dist) {
            dist = r.bottom();
        }
    }
    return dist;
}

double Shape::width() const {
    double left = loia::max_value<double>();
    double right = loia::lowest_value<double>();
    for (const RectF &r : elements_) {
        left = loia::min(left, r.left());
        right = loia::max(right, r.right());
    }

    return right - left;
}

double Shape::height() const {
    double top = loia::max_value<double>();
    double bottom = loia::lowest_value<double>();
    for (const RectF &r : elements_) {
        top = loia::min(top, r.top());
        bottom = loia::max(bottom, r.bottom());
    }

    return bottom - top;
}

double Shape::top_at_x(double x) const {
    double local_top = loia::max_value<double>();
    for (const ShapeElement &el : elements_) {
        if (el.left() < x && el.right() > x) {
            local_top = loia::min(local_top, el.top());
        }
    }

    return local_top != loia::max_value<double>() ? local_top : top();
}

double Shape::bottom_at_x(double x) const {
    double local_bottom = loia::lowest_value<double>();
    for (const ShapeElement &el : elements_) {
        if (el.left() < x && el.right() > x) {
            local_bottom = loia::max(local_bottom, el.bottom());
        }
    }

    return local_bottom != loia::max_value<double>() ? local_bottom : bottom();
}

double Shape::right_most_edge_at_height(double y_above, double y_below) const {
    double edge = loia::lowest_value<double>();
    for (const ShapeElement &sh : elements_) {
        if (sh.bottom() > y_above && sh.top() < y_below) {
            edge = loia::max(edge, sh.right());
        }
    }

    return edge;
}

double Shape::left_most_edge_at_height(double y_above, double y_below) const {
    double edge = loia::max_value<double>();
    for (const ShapeElement &sh : elements_) {
        if (sh.bottom() > y_above && sh.top() < y_below) {
            edge = loia::min(edge, sh.left());
        }
    }

    return edge;
}

double Shape::left_most_edge_at_top() const {
    double edge = loia::max_value<double>();
    const double shape_top = top();
    for (const ShapeElement &sh : elements_) {
        if (engrave::base::real_is_equal(sh.top(), shape_top)) {
            edge = loia::min(edge, sh.left());
        }
    }

    return edge;
}

//---------------------------------------------------------
//   topDistance
//    p is on top of shape
//    returns negative values if there is an overlap
//---------------------------------------------------------

double Shape::top_distance(const PointF &p) const {
    double dist = loia::max_value<double>();
    for (const RectF &r : elements_) {
        if (p.x() >= r.left() && p.x() < r.right()) {
            dist = loia::min(dist, r.top() - p.y());
        }
    }
    return dist;
}

//---------------------------------------------------------
//   bottomDistance
//    p is below the shape
//    returns negative values if there is an overlap
//---------------------------------------------------------

double Shape::bottom_distance(const PointF &p) const {
    double dist = loia::max_value<double>();
    for (const RectF &r : elements_) {
        if (p.x() >= r.left() && p.x() < r.right()) {
            dist = loia::min(dist, p.y() - r.bottom());
        }
    }
    return dist;
}

void Shape::set_b_box(const RectF &r, const EngravingItem *p) {
    IF_ASSERT_FAILED(type() == Type::FIXED) { return; }

    if (elements_.empty()) {
        elements_.push_back(ShapeElement(r, p));
    } else {
        elements_[0] = ShapeElement(r, p);
    }
}

void Shape::add_b_box(const RectF &r) {
    //    IF_ASSERT_FAILED(type() == Type::Fixed) {
    //        return;
    //    }

    if (elements_.empty()) {
        elements_.push_back(RectF());
    }

    elements_[0].unite(r);
}

//---------------------------------------------------------
//   add
//---------------------------------------------------------

void Shape::add(const Shape &s) {
    type_ = Type::COMPOSITE;
    elements_.append_range(s.elements_.as_span());
}

void Shape::add_translated(const Shape &other, const PointF &offset) {
    type_ = Type::COMPOSITE;
    const auto count = other.elements_.size();
    const auto required = elements_.size() + count;
    if (required > elements_.capacity()) elements_.reserve(loia::max(required, elements_.capacity() * 2));
    for (loia::usize i = 0; i < count; ++i) {
        auto element = other.elements_[i];
        element.translate(offset);
        elements_.push_back(element);
    }
}

void Shape::add(const ShapeElement &shape_el) {
    type_ = Type::COMPOSITE;
    elements_.push_back(shape_el);
}

//---------------------------------------------------------
//   remove
//---------------------------------------------------------

void Shape::remove(const RectF &r) {
    for (auto i = elements_.begin(); i != elements_.end(); ++i) {
        if (*i == r) {
            elements_.erase(i);
            return;
        }
    }

    ASSERT_X("Shape::remove: RectF not found in Shape");
}

void Shape::remove(const Shape &s) {
    for (const RectF &r : s.elements_) {
        remove(r);
    }
}

loia::Vec<RectF> Shape::to_rects() const {
    loia::Vec<RectF> rects;
    rects.reserve(elements_.size());

    for (const RectF &shape_el : elements_) {
        rects.push_back(shape_el);
    }

    return rects;
}

void Shape::remove_invisibles() {
    engrave::base::remove_if(elements_, [](ShapeElement &shape_element) {
        return (!shape_element.item() && shape_element.type() == ElementType::INVALID) || !shape_element.visible();
    });
}

void Shape::remove_types(const loia::FlatSet<ElementType> &types) {
    engrave::base::remove_if(elements_, [&types](ShapeElement &shape_element) {
        const ElementType type = shape_element.type();
        return type != ElementType::INVALID && engrave::base::contains(types, type);
    });
}

//---------------------------------------------------------
//   contains
//---------------------------------------------------------

bool Shape::contains(const PointF &p) const {
    for (const RectF &r : elements_) {
        if (r.contains(p)) {
            return true;
        }
    }
    return false;
}

//---------------------------------------------------------
//   intersects
//---------------------------------------------------------

bool Shape::intersects(const RectF &rr) const {
    for (const RectF &r : elements_) {
        if (r.intersects(rr)) {
            return true;
        }
    }
    return false;
}

//---------------------------------------------------------
//   intersects
//---------------------------------------------------------

bool Shape::intersects(const Shape &other) const {
    for (const RectF &r : other.elements_) {
        if (intersects(r)) {
            return true;
        }
    }
    return false;
}

bool Shape::intersects_translated(const PointF &offset, const Shape &other, const PointF &other_offset) const {
    for (const RectF &rect : other.elements_) {
        const RectF translated = rect.translated(other_offset);
        for (const RectF &element : elements_) {
            if (element.translated(offset).intersects(translated)) return true;
        }
    }
    return false;
}

void engrave::score::dump(const ShapeElement &se, loia::String &out) {
    const RectF *r = &se;
    out += "item: ";
    out += se.item() ? se.item()->type_name() : "no";
    out += " rect: ";
    engrave::base::dump(*r, out);
}

void engrave::score::dump(const Shape &sh, loia::String &out) {
    out += "Shape size: ";
    out += loia::format("{}", sh.size());
    out += "\n";
    for (const ShapeElement &r : sh.elements()) {
        out += "  ";
        dump(r, out);
        out += "\n";
    }
}

loia::String engrave::score::dump(const Shape &sh) {
    loia::String out;
    dump(sh, out);
    return out;
}
