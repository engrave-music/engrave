// SPDX-License-Identifier: GPL-3.0-only
module;

#include <loia/macros/assert.h>

#include "muse/macros/global.h"

export module muse.draw:types;

import loia;
import muse.global;

// === color ===
/*
  * SPDX-License-Identifier: GPL-3.0-only
  * MuseScore-CLA-applies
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

export namespace muse::draw {
using Color = muse::Color;
} // namespace muse::draw

// === drawtypes ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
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

export namespace muse::draw {
enum class CompositionMode { SOURCE_OVER, HARD_LIGHT, SOURCE_IN };

enum class PolygonMode { ODD_EVEN, WINDING, CONVEX, POLYLINE };

enum class PenStyle { // pen style
    NO_PEN,
    SOLID_LINE,
    DASH_LINE,
    DOT_LINE,
    DASH_DOT_LINE,
    DASH_DOT_DOT_LINE,
    CUSTOM_DASH_LINE
};

enum class PenCapStyle { // line endcap style
    FLAT_CAP = 0x00,
    SQUARE_CAP = 0x10,
    ROUND_CAP = 0x20
};

enum class PenJoinStyle { // line join style
    MITER_JOIN = 0x00,
    BEVEL_JOIN = 0x40,
    ROUND_JOIN = 0x80
};

enum class BrushStyle { // brush style
    NO_BRUSH,
    SOLID_PATTERN,
    DENSE1_PATTERN,
    DENSE2_PATTERN,
    DENSE3_PATTERN,
    DENSE4_PATTERN,
    DENSE5_PATTERN,
    DENSE6_PATTERN,
    DENSE7_PATTERN,
    HOR_PATTERN,
    VER_PATTERN,
    CROSS_PATTERN,
    B_DIAG_PATTERN,
    F_DIAG_PATTERN,
    DIAG_CROSS_PATTERN,
    LINEAR_GRADIENT_PATTERN,
    RADIAL_GRADIENT_PATTERN,
    CONICAL_GRADIENT_PATTERN,
    TEXTURE_PATTERN = 24
};

enum class FillRule { ODD_EVEN_FILL, WINDING_FILL };

enum AlignmentFlag {
    ALIGN_LEFT = 0x0001,
    ALIGN_LEADING = ALIGN_LEFT,
    ALIGN_RIGHT = 0x0002,
    ALIGN_TRAILING = ALIGN_RIGHT,
    ALIGN_H_CENTER = 0x0004,
    ALIGN_JUSTIFY = 0x0008,
    ALIGN_ABSOLUTE = 0x0010,
    ALIGN_HORIZONTAL_MASK = ALIGN_LEFT | ALIGN_RIGHT | ALIGN_H_CENTER | ALIGN_JUSTIFY | ALIGN_ABSOLUTE,

    ALIGN_TOP = 0x0020,
    ALIGN_BOTTOM = 0x0040,
    ALIGN_V_CENTER = 0x0080,
    ALIGN_BASELINE = 0x0100,
    // Baseline alignment is for layout only. Text drawing interprets the same
    // bit as TEXT_SINGLE_LINE when alignment and text flags are combined.
    ALIGN_VERTICAL_MASK = ALIGN_TOP | ALIGN_BOTTOM | ALIGN_V_CENTER | ALIGN_BASELINE,

    ALIGN_CENTER = ALIGN_V_CENTER | ALIGN_H_CENTER
};

DECLARE_FLAGS(Alignment, AlignmentFlag)
DECLARE_OPERATORS_FOR_FLAGS(Alignment)

enum TextFlag {
    TEXT_SINGLE_LINE = 0x0100,
    TEXT_DONT_CLIP = 0x0200,
    TEXT_EXPAND_TABS = 0x0400,
    TEXT_SHOW_MNEMONIC = 0x0800,
    TEXT_WORD_WRAP = 0x1000,
    TEXT_WRAP_ANYWHERE = 0x2000,
    TEXT_DONT_PRINT = 0x4000,
    TEXT_INCLUDE_TRAILING_SPACES = 0x08000000,
    TEXT_HIDE_MNEMONIC = 0x8000,
    TEXT_JUSTIFICATION_FORCED = 0x10000,
    TEXT_FORCE_LEFT_TO_RIGHT = 0x20000,
    TEXT_FORCE_RIGHT_TO_LEFT = 0x40000,
    // Ensures that the longest variant is always used when computing the
    // size of a multi-variant string.
    TEXT_LONGEST_VARIANT = 0x80000
};

DECLARE_FLAGS(TextFlags, TextFlag)
DECLARE_OPERATORS_FOR_FLAGS(TextFlags)
} // namespace muse::draw

// === geometry ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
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

export namespace muse {
template <typename T>
inline bool geometry_is_equal(T a1, T a2) noexcept {
    if constexpr (loia::is_same_v<T, double>) {
        return real_is_equal(a1, a2);
    } else {
        return a1 == a2;
    }
}

// ====================================
// Point
// ====================================
template <typename T>
struct PointX {
    inline PointX() noexcept = default;

    inline PointX(T x, T y) noexcept : x_(x), y_(y) {}

    inline bool is_null() const noexcept { return x_.is_zero() && y_.is_zero(); }

    inline void set_x(T x) noexcept { x_ = x; }

    inline void set_y(T y) noexcept { y_ = y; }

    inline void set_xy(T x, T y) noexcept {
        x_ = x;
        y_ = y;
    }

    inline T x() const noexcept { return x_; }

    inline T y() const noexcept { return y_; }

    //! NOTE I don't like this methods, but now it a lot of using
    inline NumberT<T> &rx() noexcept { return x_; }

    inline NumberT<T> &ry() noexcept { return y_; }

    inline bool operator==(const PointX<T> &p) const noexcept { return p.x_ == x_ && p.y_ == y_; }

    inline PointX<T> operator-() const noexcept { return PointX<T>(-x_, -y_); }

    inline PointX<T> operator-(const PointX<T> &p) const noexcept { return PointX<T>(x_ - p.x_, y_ - p.y_); }

    inline PointX<T> operator+(const PointX<T> &p) const noexcept { return PointX<T>(x_ + p.x_, y_ + p.y_); }

    inline PointX<T> &operator+=(const PointX<T> &p) noexcept {
        x_ += p.x_;
        y_ += p.y_;
        return *this;
    }

    inline PointX<T> &operator-=(const PointX<T> &p) noexcept {
        x_ -= p.x_;
        y_ -= p.y_;
        return *this;
    }

    inline PointX<T> &operator*=(T c) noexcept {
        x_ *= c;
        y_ *= c;
        return *this;
    }

    inline PointX<T> &operator/=(T divisor) noexcept {
        x_ /= divisor;
        y_ /= divisor;
        return *this;
    }

    inline T manhattan_length() const noexcept { return loia::abs(x_.raw()) + loia::abs(y_.raw()); }

    static inline double dot_product(const PointX<T> &p1, const PointX<T> &p2) noexcept { return p1.x_ * p2.x_ + p1.y_ * p2.y_; }

    inline void normalize() noexcept {
        // Need some extra precision if the length is very small.
        double len = double(x_) * double(x_) + double(y_) * double(y_);
        if (real_is_null(len - 1.0f) || real_is_null(len)) {
            return;
        }

        len = loia::sqrt(len);

        x_ /= len;
        y_ /= len;
    }

    inline PointX<T> normalized() const noexcept {
        PointX<T> copy = *this;
        copy.normalize();
        return copy;
    }


private:
    // Keep the two-coordinate layout used by Painter::draw_lines() when it
    // treats consecutive point pairs as line segments.
    NumberT<T> x_;
    NumberT<T> y_;
};

namespace detail {
template <typename T>
inline void append_dump_number(loia::String &out, T val) {
    if constexpr (loia::is_integral_v<T>) {
        char buf[loia::kMaxIntChars]{};
        if (const auto written = loia::to_chars(loia::Span<char>(buf), val)) {
            out.append(written->data(), written->size());
        }
    } else {
        char buf[32]{};
        if (const auto written = loia::to_chars(loia::Span<char>(buf), static_cast<double>(val), loia::FloatFormat::General, 6)) {
            out.append(written->data(), written->size());
        }
    }
}
} // namespace detail

template <typename T>
inline void dump(const PointX<T> &p, loia::String &out) {
    out += "{x: ";
    detail::append_dump_number(out, p.x());
    out += ", y: ";
    detail::append_dump_number(out, p.y());
    out += "}";
}

template <typename T>
inline loia::String dump(const PointX<T> &p) {
    loia::String out;
    dump(p, out);
    return out;
}

template <typename T>
inline PointX<T> operator*(const PointX<T> &p, T c) noexcept {
    return PointX<T>(p.x() * c, p.y() * c);
}

template <typename T>
inline PointX<T> operator*(T c, const PointX<T> &p) noexcept {
    return PointX<T>(p.x() * c, p.y() * c);
}

template <typename T>
inline PointX<T> operator/(const PointX<T> &p, T c) noexcept {
    return PointX<T>(p.x() / c, p.y() / c);
}

using PointF = PointX<double>;
using Point = PointX<int>;

// ====================================
// PairF
// ====================================
using PairF = loia::Pair<double, double>;

// ====================================
// Line
// ====================================
template <typename T>
struct LineX {
    inline LineX() noexcept = default;

    inline LineX(const PointX<T> &p1, const PointX<T> &p2) noexcept : p1_(p1), p2_(p2) {}

    inline LineX(T x1, T y1, T x2, T y2) noexcept : p1_(PointX<T>(x1, y1)), p2_(PointX<T>(x2, y2)) {}

    inline bool is_null() const noexcept { return p1_.is_null() && p2_.is_null(); }

    inline const PointX<T> &p1() const noexcept { return p1_; }

    inline const PointX<T> &p2() const noexcept { return p2_; }

    inline double x1() const noexcept { return p1_.x(); }

    inline double y1() const noexcept { return p1_.y(); }

    inline double x2() const noexcept { return p2_.x(); }

    inline double y2() const noexcept { return p2_.y(); }

    inline void set_p1(const PointX<T> &p) noexcept { p1_ = p; }

    inline void set_p2(const PointX<T> &p) noexcept { p2_ = p; }

    inline void set_line(T a_x1, T a_y1, T a_x2, T a_y2) noexcept {
        p1_ = PointX<T>(a_x1, a_y1);
        p2_ = PointX<T>(a_x2, a_y2);
    }

    inline bool operator==(const LineX<T> &l) const noexcept { return p1_ == l.p1_ && p2_ == l.p2_; }

    inline PointX<T> point_at(T t) const noexcept {
        return PointX<T>(p1_.x() + (p2_.x() - p1_.x()) * t, p1_.y() + (p2_.y() - p1_.y()) * t);
    }

    inline void translate(const PointX<T> &point) noexcept {
        p1_ += point;
        p2_ += point;
    }

    inline LineX<T> translated(const PointX<T> &p) const noexcept { return LineX<T>(p1_ + p, p2_ + p); }


private:
    PointX<T> p1_;
    PointX<T> p2_;
};

using LineF = LineX<double>;
using Line = LineX<int>;

// ====================================
// Size
// ====================================
template <typename T>
struct SizeX {
    inline SizeX() noexcept = default;

    inline SizeX(T w, T h) noexcept : w_(w), h_(h) {}

    inline bool is_null() const noexcept { return w_.is_zero() && h_.is_zero(); }

    inline T width() const noexcept { return w_; }

    inline T height() const noexcept { return h_; }

    inline void set_width(T w) noexcept { w_ = w; }

    inline void set_height(T h) noexcept { h_ = h; }

    inline bool operator==(const SizeX<T> &s) const noexcept { return s.w_ == w_ && s.h_ == h_; }

    inline SizeX<T> transposed() const noexcept { return SizeX<T>(h_, w_); }


private:
    NumberT<T> w_;
    NumberT<T> h_;
};

template <typename T>
inline SizeX<T> operator*(const SizeX<T> &s, double c) noexcept {
    return SizeX<T>(s.width() * c, s.height() * c);
}

template <typename T>
inline SizeX<T> operator*(double c, const SizeX<T> &s) noexcept {
    return SizeX<T>(s.width() * c, s.height() * c);
}

template <typename T>
inline SizeX<T> operator/(const SizeX<T> &s, T c) noexcept {
    LOIA_DEBUG_ASSERT(!geometry_is_equal(c, T()));
    return SizeX<T>(s.width() / c, s.height() / c);
}

using Size = SizeX<int>;
using SizeF = SizeX<double>;

struct ScaleF : SizeX<double> {
    ScaleF() noexcept = default;

    inline ScaleF(double w, double h) noexcept : SizeX<double>(w, h) {}
};

// ====================================
// Rect
// ====================================
template <typename T>
struct RectX {
    inline RectX() noexcept = default;

    inline RectX(T x, T y, T w, T h) noexcept : x_(x), y_(y), w_(w), h_(h) {}

    inline RectX(const PointX<T> &top_left, const PointX<T> &bottom_right) noexcept
        : x_(top_left.x()), y_(top_left.y()), w_(bottom_right.x() - top_left.x()), h_(bottom_right.y() - top_left.y()) {}

    inline RectX(const PointX<T> &atop_left, const SizeX<T> &asize) noexcept
        : x_(atop_left.x()), y_(atop_left.y()), w_(asize.width()), h_(asize.height()) {}

    inline bool is_null() const noexcept { return w_.is_zero() && h_.is_zero(); }

    inline bool is_empty() const noexcept { return w_ <= T() || h_ <= T(); }

    inline bool is_valid() const noexcept { return w_ > T() && h_ > T(); }

    inline T x() const noexcept { return x_; }

    inline T y() const noexcept { return y_; }

    inline T width() const noexcept { return w_; }

    inline T height() const noexcept { return h_; }

    inline SizeX<T> size() const noexcept { return SizeX<T>(w_, h_); }

    inline T left() const noexcept { return x_; }

    inline T top() const noexcept { return y_; }

    inline T right() const noexcept { return x_ + w_; }

    inline T bottom() const noexcept { return y_ + h_; }

    inline PointX<T> top_left() const noexcept { return PointX<T>(x_, y_); }

    inline PointX<T> bottom_right() const noexcept { return PointX<T>(x_ + w_, y_ + h_); }

    inline PointX<T> top_right() const noexcept { return PointX<T>(x_ + w_, y_); }

    inline PointX<T> bottom_left() const noexcept { return PointX<T>(x_, y_ + h_); }

    inline PointX<T> center() const noexcept { return PointX<T>(x_ + w_ / NumberT<T>::cast(2), y_ + h_ / NumberT<T>::cast(2)); }

    inline void set_coords(T xp1, T yp1, T xp2, T yp2) noexcept {
        x_ = xp1;
        y_ = yp1;
        w_ = xp2 - xp1;
        h_ = yp2 - yp1;
    }

    inline void set_rect(double ax, double ay, double aaw, double aah) noexcept {
        x_ = ax;
        y_ = ay;
        w_ = aaw;
        h_ = aah;
    }

    inline void set_height(T h) noexcept { h_ = h; }

    inline void set_width(T w) noexcept { w_ = w; }

    inline void set_size(const SizeX<T> &s) noexcept {
        w_ = s.width();
        h_ = s.height();
    }

    inline void set_left(T pos) noexcept {
        T diff = pos - x_;
        x_ += diff;
        w_ -= diff;
    }

    inline void set_right(T pos) noexcept { w_ = pos - x_; }

    inline void set_top(T pos) noexcept {
        T diff = pos - y_;
        y_ += diff;
        h_ -= diff;
    }

    inline void set_bottom(T pos) noexcept { h_ = pos - y_; }

    inline void set_x(T x) noexcept { x_ = x; }

    inline void set_y(T y) noexcept { y_ = y; }

    inline void set_top_left(const PointX<T> &p) noexcept {
        set_left(p.x());
        set_top(p.y());
    }

    inline void set_top_right(const PointX<T> &p) noexcept {
        set_right(p.x());
        set_top(p.y());
    }

    inline void set_bottom_left(const PointX<T> &p) noexcept {
        set_left(p.x());
        set_bottom(p.y());
    }

    inline void set_bottom_right(const PointX<T> &p) noexcept {
        set_right(p.x());
        set_bottom(p.y());
    }

    inline bool operator==(const RectX<T> &r) const noexcept { return r.x_ == x_ && r.y_ == y_ && r.w_ == w_ && r.h_ == h_; }

    inline void move_to(double ax, double ay) noexcept {
        x_ = ax;
        y_ = ay;
    }

    inline void move_to(const PointX<T> &p) noexcept {
        x_ = p.x();
        y_ = p.y();
    }

    inline void move_center(const PointX<T> &p) noexcept {
        x_ = p.x() - w_ / NumberT<T>::cast(2);
        y_ = p.y() - h_ / NumberT<T>::cast(2);
    }

    inline void move_top(double pos) noexcept { y_ = pos; }

    inline void translate(T dx, T dy) noexcept {
        x_ += dx;
        y_ += dy;
    }

    inline void translate(const PointX<T> &p) noexcept {
        x_ += p.x();
        y_ += p.y();
    }

    inline RectX<T> translated(T dx, T dy) const noexcept { return RectX<T>(x_ + dx, y_ + dy, w_, h_); }

    inline RectX<T> translated(const PointX<T> &p) const noexcept { return RectX<T>(x_ + p.x(), y_ + p.y(), w_, h_); }

    inline void adjust(double xp1, double yp1, double xp2, double yp2) noexcept {
        x_ += xp1;
        y_ += yp1;
        w_ += xp2 - xp1;
        h_ += yp2 - yp1;
    }

    inline RectX<T> adjusted(T xp1, T yp1, T xp2, T yp2) const noexcept {
        return RectX<T>(x_ + xp1, y_ + yp1, w_ + xp2 - xp1, h_ + yp2 - yp1);
    }

    inline void pad(double p) noexcept { adjust(-p, -p, p, p); }

    inline RectX<T> padded(double p) const noexcept { return adjusted(-p, -p, p, p); }

    inline RectX<T> &scale(const SizeX<T> &mag) noexcept {
        x_ *= mag.width();
        y_ *= mag.height();
        w_ *= mag.width();
        h_ *= mag.height();
        return *this;
    }

    inline RectX<T> scaled(const SizeX<T> &mag) const noexcept {
        return RectX<T>(x_ * mag.width(), y_ * mag.height(), w_ * mag.width(), h_ * mag.height());
    }

    bool contains(const PointX<T> &p) const noexcept;
    bool contains(const RectX<T> &r) const noexcept;

    T distance_to(const PointX<T> &p) const noexcept;

    bool intersects(const RectX<T> &r) const noexcept;

    RectX<T> united(const RectX<T> &r) const noexcept;

    inline RectX<T> &unite(const RectX<T> &r) noexcept {
        *this = united(r);
        return *this;
    }

    RectX<T> intersected(const RectX<T> &r) const noexcept;

    inline RectX<T> &intersect(const RectX<T> &r) noexcept {
        *this = intersected(r);
        return *this;
    }

    //! NOTE I don't like this operators, but now it a lot of using
    inline RectX<T> operator|(const RectX<T> &r) const noexcept { return united(r); }

    inline RectX<T> operator&(const RectX<T> &r) const noexcept { return intersected(r); }

    inline RectX<T> &operator|=(const RectX<T> &r) noexcept { return unite(r); }

    inline RectX<T> &operator&=(const RectX<T> &r) noexcept { return intersect(r); }

    RectX<T> normalized() const noexcept;


private:
    NumberT<T> x_;
    NumberT<T> y_;
    NumberT<T> w_;
    NumberT<T> h_;
};

template <typename T>
inline void dump(const RectX<T> &r, loia::String &out) {
    out += "{x: ";
    detail::append_dump_number(out, r.x());
    out += ", y: ";
    detail::append_dump_number(out, r.y());
    out += ", w: ";
    detail::append_dump_number(out, r.width());
    out += ", h: ";
    detail::append_dump_number(out, r.height());
    out += "}";
}

template <typename T>
inline loia::String dump(const RectX<T> &r) {
    loia::String out;
    dump(r, out);
    return out;
}

using RectF = RectX<double>;

struct Rect : RectX<int> {
    inline Rect() noexcept : RectX<int>() {}

    inline Rect(int x, int y, int w, int h) noexcept : RectX<int>(x, y, w, h) {}

    inline RectF to_rect_f() const noexcept { return RectF(x(), y(), width(), height()); }
};

// ====================================
// Polygon
// ====================================
template <typename T>
struct PolygonX : loia::Vec<PointX<T>> {
    using Base = loia::Vec<PointX<T>>;

    inline PolygonX() noexcept = default;

    inline PolygonX(const Base &v) : Base(v) {}

    inline PolygonX(loia::usize size) : Base(size) {}

    inline PolygonX<T> &operator<<(const PointX<T> &p) {
        this->push_back(p);
        return *this;
    }

    inline void translate(const PointX<T> &offset) noexcept {
        if (offset.is_null()) {
            return;
        }
        PointX<T> *p = this->data();
        loia::usize i = this->size();
        while (i--) {
            *p += offset;
            ++p;
        }
    }

    inline PolygonX<T> translated(T x, T y) const { return translated(PointX<T>(x, y)); }

    inline PolygonX<T> translated(const PointX<T> &offset) const {
        PolygonX<T> copy(*this);
        copy.translate(offset);
        return copy;
    }

    RectX<T> bounding_rect() const noexcept {
        const PointX<T> *pd = this->data();
        const PointX<T> *pe = pd + this->size();
        if (pd == pe) {
            return RectX<T>(0, 0, 0, 0);
        }
        T minx, maxx, miny, maxy;
        minx = maxx = pd->x();
        miny = maxy = pd->y();
        ++pd;
        while (pd != pe) {
            if (pd->x() < minx) {
                minx = pd->x();
            } else if (pd->x() > maxx) {
                maxx = pd->x();
            }
            if (pd->y() < miny) {
                miny = pd->y();
            } else if (pd->y() > maxy) {
                maxy = pd->y();
            }
            ++pd;
        }
        return RectX<T>(minx, miny, maxx - minx, maxy - miny);
    }
};

using PolygonF = PolygonX<double>;
using Polygon = PolygonX<int>;

// Implementation ==========================================
template <typename T>
RectX<T> RectX<T>::united(const RectX<T> &r) const noexcept {
    if (is_null()) {
        return r;
    }

    if (r.is_null()) {
        return *this;
    }

    T left = x_;
    T right = x_;
    if (w_.is_negative()) {
        left += w_;
    } else {
        right += w_;
    }
    if (r.w_.is_negative()) {
        left = loia::min(left, r.x_.raw() + r.w_.raw());
        right = loia::max(right, r.x_.raw());
    } else {
        left = loia::min(left, r.x_.raw());
        right = loia::max(right, r.x_.raw() + r.w_.raw());
    }

    double top = y_;
    double bottom = y_;
    if (h_.is_negative()) {
        top += h_;
    } else {
        bottom += h_;
    }
    if (r.h_.is_negative()) {
        top = loia::min(top, r.y_.raw() + r.h_.raw());
        bottom = loia::max(bottom, r.y_.raw());
    } else {
        top = loia::min(top, r.y_.raw());
        bottom = loia::max(bottom, r.y_.raw() + r.h_.raw());
    }
    return RectX<T>(left, top, right - left, bottom - top);
}

template <typename T>
RectX<T> RectX<T>::intersected(const RectX<T> &r) const noexcept {
    NumberT<T> l1 = x_;
    NumberT<T> r1 = x_;
    if (w_.is_negative()) {
        l1 += w_;
    } else {
        r1 += w_;
    }
    if (l1 == r1) { // null rect
        return RectX<T>();
    }
    NumberT<T> l2 = r.x_;
    NumberT<T> r2 = r.x_;
    if (r.w_.is_negative()) {
        l2 += r.w_;
    } else {
        r2 += r.w_;
    }
    if (l2 == r2) { // null rect
        return RectX<T>();
    }
    if (l1 >= r2 || l2 >= r1) {
        return RectX<T>();
    }
    NumberT<T> t1 = y_;
    NumberT<T> b1 = y_;
    if (h_.is_negative()) {
        t1 += h_;
    } else {
        b1 += h_;
    }
    if (t1 == b1) { // null rect
        return RectX<T>();
    }
    NumberT<T> t2 = r.y_;
    NumberT<T> b2 = r.y_;
    if (r.h_.is_negative()) {
        t2 += r.h_;
    } else {
        b2 += r.h_;
    }
    if (t2 == b2) { // null rect
        return RectX<T>();
    }
    if (t1 >= b2 || t2 >= b1) {
        return RectX<T>();
    }
    RectX<T> tmp;
    tmp.x_ = loia::max(l1, l2);
    tmp.y_ = loia::max(t1, t2);
    tmp.w_ = loia::min(r1, r2) - tmp.x_;
    tmp.h_ = loia::min(b1, b2) - tmp.y_;
    return tmp;
}

template <typename T>
bool RectX<T>::intersects(const RectX<T> &r) const noexcept {
    NumberT<T> l1 = x_;
    NumberT<T> r1 = x_;
    if (w_.is_negative()) {
        l1 += w_;
    } else {
        r1 += w_;
    }
    if (l1 == r1) { // null rect
        return false;
    }
    NumberT<T> l2 = r.x_;
    NumberT<T> r2 = r.x_;
    if (r.w_.is_negative()) {
        l2 += r.w_;
    } else {
        r2 += r.w_;
    }
    if (l2 == r2) { // null rect
        return false;
    }
    if (l1 >= r2 || l2 >= r1) {
        return false;
    }
    NumberT<T> t1 = y_;
    NumberT<T> b1 = y_;
    if (h_.is_negative()) {
        t1 += h_;
    } else {
        b1 += h_;
    }
    if (t1 == b1) { // null rect
        return false;
    }
    NumberT<T> t2 = r.y_;
    NumberT<T> b2 = r.y_;
    if (r.h_.is_negative()) {
        t2 += r.h_;
    } else {
        b2 += r.h_;
    }
    if (t2 == b2) { // null rect
        return false;
    }
    if (t1 >= b2 || t2 >= b1) {
        return false;
    }
    return true;
}

template <typename T>
bool RectX<T>::contains(const PointX<T> &p) const noexcept {
    NumberT<T> l = x_;
    NumberT<T> r = x_;
    if (w_.is_negative()) {
        l += w_;
    } else {
        r += w_;
    }
    if (l == r) { // null rect
        return false;
    }
    if (p.x() < l || p.x() > r) {
        return false;
    }
    NumberT<T> t = y_;
    NumberT<T> b = y_;
    if (h_.is_negative()) {
        t += h_;
    } else {
        b += h_;
    }
    if (t == b) { // null rect
        return false;
    }
    if (p.y() < t || p.y() > b) {
        return false;
    }
    return true;
}

template <typename T>
bool RectX<T>::contains(const RectX<T> &r) const noexcept {
    NumberT<T> l1 = x_;
    NumberT<T> r1 = x_;
    if (w_.is_negative()) {
        l1 += w_;
    } else {
        r1 += w_;
    }
    if (l1 == r1) { // null rect
        return false;
    }
    NumberT<T> l2 = r.x_;
    NumberT<T> r2 = r.x_;
    if (r.w_.is_negative()) {
        l2 += r.w_;
    } else {
        r2 += r.w_;
    }
    if (l2 == r2) { // null rect
        return false;
    }
    if (l2 < l1 || r2 > r1) {
        return false;
    }
    NumberT<T> t1 = y_;
    NumberT<T> b1 = y_;
    if (h_.is_negative()) {
        t1 += h_;
    } else {
        b1 += h_;
    }
    if (t1 == b1) { // null rect
        return false;
    }
    NumberT<T> t2 = r.y_;
    NumberT<T> b2 = r.y_;
    if (r.h_.is_negative()) {
        t2 += r.h_;
    } else {
        b2 += r.h_;
    }
    if (t2 == b2) { // null rect
        return false;
    }
    if (t2 < t1 || b2 > b1) {
        return false;
    }
    return true;
}

template <typename T>
T RectX<T>::distance_to(const PointX<T> &p) const noexcept {
    NumberT<T> dx =
        loia::max(loia::max(static_cast<double>(bottom_left().x() - p.x()), 0.0), static_cast<double>(p.x() - bottom_right().x()));
    NumberT<T> dy = loia::max(loia::max(static_cast<double>(bottom_left().y() - p.y()), 0.0), static_cast<double>(p.y() - top_left().y()));
    return static_cast<T>(loia::sqrt((dx * dx + dy * dy).raw()));
}

template <typename T>
RectX<T> RectX<T>::normalized() const noexcept {
    RectX<T> r = *this;
    if (r.w_.is_negative()) {
        r.x_ += r.w_;
        r.w_ = -r.w_;
    }
    if (r.h_.is_negative()) {
        r.y_ += r.h_;
        r.h_ = -r.h_;
    }
    return r;
}
} // namespace muse

export template <typename T>
inline muse::logger::Stream &operator<<(muse::logger::Stream &s, const muse::RectX<T> &r) {
    s << muse::dump(r);
    return s;
}

export template <typename T>
inline muse::logger::Stream &operator<<(muse::logger::Stream &s, const muse::PointX<T> &p) {
    s << muse::dump(p);
    return s;
}

// === bezier ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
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

export namespace muse::draw {
struct Bezier {
    Bezier() = default;
    Bezier(double x1, double y1, double x2, double y2, double x3, double y3, double x4, double y4);

    static Bezier from_points(const PointF &p1, const PointF &p2, const PointF &p3, const PointF &p4);
    static void coefficients(double t, double &a, double &b, double &c, double &d);
    Bezier bezier_on_interval(double t0, double t1) const;

    inline PointF pt1() const { return PointF(x1_, y1_); }

    inline PointF pt2() const { return PointF(x2_, y2_); }

    inline PointF pt3() const { return PointF(x3_, y3_); }

    inline PointF pt4() const { return PointF(x4_, y4_); }

    PointF point_at(double t) const;

private:
    void parameter_split_left(double t, Bezier *left);

    friend struct PainterPath;

    double x1_, y1_, x2_, y2_, x3_, y3_, x4_, y4_;
};
} // namespace muse::draw

// === matrix ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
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

export namespace muse::draw {
struct Matrix {
    inline Matrix() noexcept {}

    inline Matrix(double m11, double m12, double m21, double m22, double dx, double dy) noexcept
        : m11_(m11), m12_(m12), m21_(m21), m22_(m22), dx_(dx), dy_(dy) {}

    inline Matrix inverted(bool *invertible) const noexcept {
        double dtr = determinant();
        if (muse::real_is_null(dtr)) {
            if (invertible) {
                *invertible = false;
            }
            return Matrix();
        } else {
            if (invertible) {
                *invertible = true;
            }
            double dinv = 1.0 / dtr;
            return Matrix((m22_ * dinv), (-m12_ * dinv), (-m21_ * dinv), (m11_ * dinv), ((m21_ * dy_ - m22_ * dx_) * dinv),
                          ((m12_ * dx_ - m11_ * dy_) * dinv));
        }
    }

    inline double determinant() const noexcept { return m11_ * m22_ - m12_ * m21_; }

    inline double m11() const noexcept { return m11_; }

    inline double m12() const noexcept { return m12_; }

    inline double m21() const noexcept { return m21_; }

    inline double m22() const noexcept { return m22_; }

    inline double dx() const noexcept { return dx_; }

    inline double dy() const noexcept { return dy_; }

    inline bool operator==(const Matrix &other) const noexcept {
        return real_is_equal(m11_, other.m11_) && real_is_equal(m12_, other.m12_) && real_is_equal(m21_, other.m21_) &&
               real_is_equal(m22_, other.m22_) && real_is_equal(dx_, other.dx_) && real_is_equal(dy_, other.dy_);
    }

private:
    friend struct Transform;

    double m11_ = 1;
    double m12_ = 0;
    double m21_ = 0;
    double m22_ = 1;

    double dx_ = 0;
    double dy_ = 0;
};
} // namespace muse::draw

// === transform ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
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

export namespace muse::draw {
struct PainterPath;

struct Transform {

    enum class TransformationType { NONE = 0x00, TRANSLATE = 0x01, SCALE = 0x02, ROTATE = 0x04, SHEAR = 0x08, PROJECT = 0x10 };

    Transform() noexcept = default;

    Transform(double h11, double h12, double h21, double h22, double dx, double dy) noexcept;

    Transform operator*(const Transform &m) const noexcept;
    Transform &operator*=(const Transform &o) noexcept;
    Transform &operator*=(double num) noexcept;
    Transform &operator/=(double div) noexcept;

    inline bool operator==(const Transform &other) const noexcept {
        return affine_ == other.affine_ && real_is_equal(m13_, other.m13_) && real_is_equal(m23_, other.m23_) &&
               real_is_equal(m33_, other.m33_);
    }

    inline double m11() const noexcept { return affine_.m11_; }

    inline double m12() const noexcept { return affine_.m12_; }

    inline double m13() const noexcept { return m13_; }

    inline double m21() const noexcept { return affine_.m21_; }

    inline double m22() const noexcept { return affine_.m22_; }

    inline double m23() const noexcept { return m23_; }

    inline double m31() const noexcept { return affine_.dx_; }

    inline double m32() const noexcept { return affine_.dy_; }

    inline double m33() const noexcept { return m33_; }

    inline double dx() const noexcept { return affine_.dx_; }

    inline double dy() const noexcept { return affine_.dy_; }

    PointF map(const PointF &p) const noexcept;
    LineF map(const LineF &l) const noexcept;
    RectF map(const RectF &rect) const;
    PainterPath map(const PainterPath &path) const;

    inline const Matrix &to_affine() const noexcept { return affine_; }

    void set_matrix(double m11, double m12, double m13, double m21, double m22, double m23, double m31, double m32, double m33) noexcept;

    void reset() noexcept;

    Transform &rotate(double a) noexcept;
    Transform &rotate_radians(double a) noexcept;
    Transform &translate(double dx, double dy) noexcept;
    Transform &scale(double sx, double sy) noexcept;
    Transform &shear(double sh, double sv) noexcept;
    Transform inverted() const noexcept;


private:

    Transform(double h11, double h12, double h13, double h21, double h22, double h23, double h31, double h32, double h33) noexcept;

    inline double determinant() const noexcept {
        return affine_.m11_ * (m33_ * affine_.m22_ - affine_.dy_ * m23_) - affine_.m21_ * (m33_ * affine_.m12_ - affine_.dy_ * m13_) +
               affine_.dx_ * (m23_ * affine_.m12_ - affine_.m22_ * m13_);
    }

    Transform adjoint() const noexcept;

    Transform::TransformationType type() const noexcept;

    inline Transform::TransformationType inline_type() const noexcept {
        if (dirty_ == TransformationType::NONE) {
            return type_;
        }
        return type();
    }

    void map_element(double &nx, double &ny, TransformationType t) const noexcept;

    Matrix affine_{1.0, 0.0, 0.0, 1.0, 0.0, 0.0};
    double m13_ = 0.0;
    double m23_ = 0.0;
    double m33_ = 1.0;

    mutable TransformationType type_ = TransformationType::NONE;
    mutable TransformationType dirty_ = TransformationType::NONE;
};

inline Transform &Transform::operator*=(double num) noexcept {
    if (real_is_equal(num, 1.)) {
        return *this;
    }
    affine_.m11_ *= num;
    affine_.m12_ *= num;
    m13_ *= num;
    affine_.m21_ *= num;
    affine_.m22_ *= num;
    m23_ *= num;
    affine_.dx_ *= num;
    affine_.dy_ *= num;
    m33_ *= num;
    if (dirty_ < TransformationType::SCALE) {
        dirty_ = TransformationType::SCALE;
    }
    return *this;
}

inline Transform &Transform::operator/=(double div) noexcept {
    if (real_is_null(div)) {
        return *this;
    }
    div = 1.0 / div;
    return operator*=(div);
}

inline PointF operator*(const PointF &p, const Transform &m) noexcept { return m.map(p); }

inline Transform operator/(const Transform &a, double n) noexcept {
    Transform t(a);
    t /= n;
    return t;
}
} // namespace muse::draw

// === brush ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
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

export namespace muse::draw {
struct LinearGradient {
    struct ColorStop {
        double position = 0.0;
        Color color = Color::black;

        inline bool operator==(const ColorStop &o) const noexcept { return real_is_equal(position, o.position) && color == o.color; }
    };

    LinearGradient() = default;

    inline LinearGradient(const PointF &start, const PointF &final_stop) : start_(start), final_stop_(final_stop) {}

    inline const PointF &start() const { return start_; }

    inline void set_start(const PointF &start) { start_ = start; }

    inline const PointF &final_stop() const { return final_stop_; }

    inline void set_final_stop(const PointF &final_stop) { final_stop_ = final_stop; }

    inline void set_color_at(double position, const Color &color) {
        for (ColorStop &stop : color_stops_) {
            if (real_is_equal(stop.position, position)) {
                stop.color = color;
                return;
            }
        }

        auto it = loia::lower_bound(color_stops_.begin(), color_stops_.end(), position,
                                    [](const ColorStop &stop, double pos) noexcept { return stop.position < pos; });
        color_stops_.insert(it, ColorStop{position, color});
    }

    inline const loia::Vec<ColorStop> &color_stops() const { return color_stops_; }

    inline bool operator==(const LinearGradient &o) const noexcept {
        return start_ == o.start_ && final_stop_ == o.final_stop_ && color_stops_ == o.color_stops_;
    }

private:
    PointF start_;
    PointF final_stop_;
    loia::Vec<ColorStop> color_stops_;
};

struct Brush {
    inline Brush() {}

    inline Brush(BrushStyle style) : style_(style) {}

    inline Brush(const Color &color) : color_(color) {}

    inline Brush(const LinearGradient &gradient) : style_(BrushStyle::LINEAR_GRADIENT_PATTERN), linear_gradient_(gradient) {}

    inline bool operator==(const Brush &o) const {
        if (style_ != o.style_) {
            return false;
        }

        if (style_ == BrushStyle::LINEAR_GRADIENT_PATTERN) {
            return linear_gradient_ == o.linear_gradient_;
        }

        return color_ == o.color_;
    }

    inline BrushStyle style() const { return style_; }

    inline void set_style(BrushStyle style) { style_ = style; }

    inline const Color &color() const { return color_; }

    inline void set_color(const Color &color) { color_ = color; }

    inline const LinearGradient &linear_gradient() const { return linear_gradient_; }

    inline void set_linear_gradient(const LinearGradient &gradient) {
        style_ = BrushStyle::LINEAR_GRADIENT_PATTERN;
        linear_gradient_ = gradient;
    }


private:
    Color color_ = Color::black;
    BrushStyle style_ = BrushStyle::SOLID_PATTERN;
    LinearGradient linear_gradient_;
};
} // namespace muse::draw

// === pen ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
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

export namespace muse::draw {
struct Pen {

    inline Pen(PenStyle style) : style_(style) {}

    inline Pen(const Color &color = Color::black, double width = 1, PenStyle s = PenStyle::SOLID_LINE,
               PenCapStyle c = PenCapStyle::SQUARE_CAP, PenJoinStyle j = PenJoinStyle::BEVEL_JOIN)
        : color_(color), width_(width), style_(s), cap_style_(c), join_style_(j) {}

    inline bool operator==(const Pen &o) const noexcept {
        return color_ == o.color_ && real_is_equal(width_, o.width_) && style_ == o.style_ && cap_style_ == o.cap_style_ &&
               join_style_ == o.join_style_ && real_is_equal(miter_limit_, o.miter_limit_) && real_is_equal(dash_pattern_, o.dash_pattern_);
    }

    inline PenStyle style() const { return style_; }

    inline void set_style(PenStyle style) {
        if (style_ == style) {
            return;
        }
        style_ = style;
        dash_pattern_.clear();
    }

    inline loia::Vec<double> dash_pattern() const {
        switch (style_) {
            case PenStyle::DASH_LINE: return loia::Vec<double>::of(4.0, 2.0);
            case PenStyle::DOT_LINE: return loia::Vec<double>::of(1.0, 2.0);
            case PenStyle::DASH_DOT_LINE: return loia::Vec<double>::of(4.0, 2.0, 1.0, 2.0);
            case PenStyle::DASH_DOT_DOT_LINE: return loia::Vec<double>::of(4.0, 2.0, 1.0, 2.0, 1.0, 2.0);
            case PenStyle::CUSTOM_DASH_LINE: return dash_pattern_;
            default: return {};
        }
    }

    inline void set_dash_pattern(loia::Span<const double> pattern) {
        if (pattern.empty()) {
            return;
        }
        dash_pattern_.assign(pattern);
        style_ = PenStyle::CUSTOM_DASH_LINE;
        if ((dash_pattern_.size() % 2) == 1) {
            dash_pattern_.push_back(1);
        }
    }

    template <loia::usize N>
    void set_dash_pattern(const double (&pattern)[N]) {
        set_dash_pattern(loia::Span<const double>(pattern, N));
    }

    inline double width_f() const { return width_; }

    inline void set_width_f(double width) { width_ = width; }

    inline Color color() const { return color_; }

    inline void set_color(const Color &color) { color_ = color; }

    inline PenCapStyle cap_style() const { return cap_style_; }

    inline void set_cap_style(PenCapStyle pcs) { cap_style_ = pcs; }

    inline PenJoinStyle join_style() const { return join_style_; }

    inline void set_join_style(PenJoinStyle pcs) { join_style_ = pcs; }

    inline double miter_limit() const { return miter_limit_; }

    inline void set_miter_limit(double limit) { miter_limit_ = limit; }


private:

    Color color_ = Color::black;
    double width_ = 1.0;
    PenStyle style_ = PenStyle::SOLID_LINE;
    PenCapStyle cap_style_ = PenCapStyle::SQUARE_CAP;
    PenJoinStyle join_style_ = PenJoinStyle::BEVEL_JOIN;
    double miter_limit_ = 2.0;
    loia::Vec<double> dash_pattern_;
};
} // namespace muse::draw

// === pixmap ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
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

export namespace muse::draw {
struct Pixmap {

    Pixmap() = default;

    inline Pixmap(Size size) : size_(size) {}

    inline Pixmap(loia::Vec<loia::u8> data, Size size) : size_(size), data_(loia::move(data)) { key_ = do_key(data_.data(), data_.size()); }

    inline Pixmap(int w, int h) : size_(Size(w, h)) {}

    inline int width() const { return size_.width(); }

    inline int height() const { return size_.height(); }

    inline Size size() const { return size_; }

    inline const loia::Vec<loia::u8> &data() const { return data_; }

    inline bool is_null() const { return data_.empty(); }

    inline unsigned int key() const { return key_; }

    inline bool operator==(const Pixmap &o) const { return size_ == o.size_ && key_ == o.key_ && data_ == o.data_; }


private:

    inline unsigned int do_key(const loia::u8 *p, loia::usize len) const {
        unsigned int h = 0;
        for (loia::usize i = 0; i < len; ++i) {
            h = 31 * h + p[i];
        }
        return h;
    }

    Size size_;
    loia::Vec<loia::u8> data_; //! usually png
    unsigned int key_ = 0;
};
} // namespace muse::draw

// === painterpath ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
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

export namespace muse::draw {
struct PainterPath {
    enum class ElementType { MOVE_TO_ELEMENT, LINE_TO_ELEMENT, CURVE_TO_ELEMENT, CURVE_TO_DATA_ELEMENT };

    enum class FillRule { ODD_EVEN_FILL, WINDING_FILL };

    struct Element {
        double x = 0.0;
        double y = 0.0;
        ElementType type = ElementType::MOVE_TO_ELEMENT;

        inline Element() {}

        inline Element(double x, double y, ElementType type) : x(x), y(y), type(type) {}

        inline bool is_move_to() const { return type == ElementType::MOVE_TO_ELEMENT; }

        inline bool is_line_to() const { return type == ElementType::LINE_TO_ELEMENT; }

        inline bool is_curve_to() const { return type == ElementType::CURVE_TO_ELEMENT; }

        inline operator PointF() const { return PointF(x, y); }

        inline bool operator==(const Element &e) const noexcept { return real_is_equal(x, e.x) && real_is_equal(y, e.y) && type == e.type; }
    };

    PainterPath() = default;

    inline bool operator==(const PainterPath &other) const noexcept { return other.elements_ == elements_; }

    void move_to(const PointF &p);

    inline void move_to(double x, double y) { move_to(PointF(x, y)); }

    void line_to(const PointF &p);

    inline void line_to(double x, double y) { line_to(PointF(x, y)); }

    void cubic_to(const PointF &ctrl_pt1, const PointF &ctrl_pt2, const PointF &end_pt);

    inline void cubic_to(double ctrl_pt1x, double ctrl_pt1y, double ctrl_pt2x, double ctrl_pt2y, double end_ptx, double end_pty) {
        cubic_to(PointF(ctrl_pt1x, ctrl_pt1y), PointF(ctrl_pt2x, ctrl_pt2y), PointF(end_ptx, end_pty));
    }

    void translate(const PointF &offset);
    void translate(double dx, double dy);

    RectF bounding_rect() const;

    bool is_empty() const;
    loia::usize element_count() const;
    PainterPath::Element element_at(loia::usize i) const;
    void add_rect(const RectF &r);

    inline void add_rect(double x, double y, double w, double h) { add_rect(RectF(x, y, w, h)); }

    void add_ellipse(const RectF &bounding_rect);

    void add_rounded_rect(const RectF &rect, double x_radius, double y_radius);

    void arc_move_to(const RectF &rect, double angle);

    inline void arc_move_to(double x, double y, double w, double h, double angle) { arc_move_to(RectF(x, y, w, h), angle); }

    void arc_to(const RectF &rect, double start_angle, double sweep_length);

    inline void arc_to(double x, double y, double w, double h, double start_angle, double arc_length) {
        arc_to(RectF(x, y, w, h), start_angle, arc_length);
    }

    void close_subpath();

    PainterPath::FillRule fill_rule() const;
    void set_fill_rule(PainterPath::FillRule fill_rule);


private:

    void ensure_data();

    RectF compute_bounding_rect() const;

    inline void maybe_move_to() {
        if (require_move_to_) {
            Element e = elements_.back();
            e.type = ElementType::MOVE_TO_ELEMENT;
            elements_.push_back(e);
            require_move_to_ = false;
        }
    }

    inline bool is_closed() const {
        const PainterPath::Element &first = elements_[c_start_];
        const PainterPath::Element &last = elements_.back();
        return first.x == last.x && first.y == last.y;
    }

    static inline bool is_valid_coord(double c) { return loia::is_finite(c) && loia::fabs(c) < 1e128; }

    static bool has_valid_coords(const PointF &p);
    static bool has_valid_coords(const RectF &r);

    static RectF painterpath_bezier_extrema(const Bezier &b);

    void set_dirty();

    int c_start_ = 0;
    bool require_move_to_ = false;
    bool convex_ = false;
    FillRule fill_rule_ = FillRule::ODD_EVEN_FILL;

    loia::Vec<Element> elements_;

    friend struct Transform;
};

inline void dump(const PainterPath &p, loia::String &out) {
    out += "bbox: ";
    muse::dump(p.bounding_rect(), out);
    out += "\nfillRule: ";
    muse::detail::append_dump_number(out, int(p.fill_rule()));
    out += "\nelements: ";
    muse::detail::append_dump_number(out, p.element_count());
    out += "\n";
    for (loia::usize i = 0; i < p.element_count(); ++i) {
        PainterPath::Element e = p.element_at(i);
        out += " type: ";
        muse::detail::append_dump_number(out, int(e.type));
        out += ", x: ";
        muse::detail::append_dump_number(out, e.x);
        out += ", y: ";
        muse::detail::append_dump_number(out, e.y);
        out += "\n";
    }
}

inline loia::String dump(const PainterPath &p) {
    loia::String out;
    muse::draw::dump(p, out);
    return out;
}
} // namespace muse::draw

// === font ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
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

export namespace muse::draw {
struct Font {
    struct FontFamily {
        FontFamily() = default;

        inline FontFamily(const loia::String &id) : id_(text_ops::to_lower(id)) {}

        inline FontFamily(const char *id) : id_(id ? text_ops::to_lower(loia::StrView(id)) : loia::String{}) {}

        inline FontFamily(loia::StrView id) : id_(text_ops::to_lower(id)) {}

        inline bool valid() const { return !id_.empty(); }

        inline const loia::String &id() const { return id_; }

        inline bool operator==(const FontFamily &o) const noexcept { return id_ == o.id_; }

        inline bool operator<(const FontFamily &o) const noexcept { return id_ < o.id_; }

    private:
        loia::String id_;
    };

    enum class Type { UNDEFINED = 0, UNKNOWN, ICON, TEXT, MUSIC_SYMBOL_TEXT, MUSIC_SYMBOL, TABLATURE, HARMONY };

    Font() = default;
    Font(const FontFamily &family, Type type);

    enum class Style {
        //Undefined   = -1,
        NORMAL = 0,
        BOLD = 1 << 0,
        ITALIC = 1 << 1,
        UNDERLINE = 1 << 2,
        STRIKE = 1 << 3
    };

    enum class Hinting { PREFER_DEFAULT_HINTING = 0, PREFER_NO_HINTING = 1, PREFER_VERTICAL_HINTING = 2, PREFER_FULL_HINTING = 3 };

    enum Weight {
        THIN = 0,         // 100
        EXTRA_LIGHT = 12, // 200
        LIGHT = 25,       // 300
        NORMAL = 50,      // 400
        MEDIUM = 57,      // 500
        DEMI_BOLD = 63,   // 600
        BOLD = 75,        // 700
        EXTRA_BOLD = 81,  // 800
        BLACK = 87        // 900
    };

    void set_family(const FontFamily &family, Type type);
    const FontFamily &family() const;
    Type type() const;

    double point_size_f() const;
    void set_point_size_f(double s);

    int pixel_size() const;
    void set_pixel_size(int s);

    Weight weight() const;
    void set_weight(Weight w);

    bool bold() const;
    void set_bold(bool arg);
    bool italic() const;
    void set_italic(bool arg);
    bool underline() const;
    void set_underline(bool arg);
    bool strike() const;
    void set_strike(bool arg);

    Hinting hinting() const;
    void set_hinting(Hinting hinting);

    bool operator==(const Font &other) const;

private:

    FontFamily family_;
    Type type_ = Type::UNDEFINED;
    double point_size_f_ = -1.0;
    int pixel_size_ = -1;
    Weight weight_ = Weight::NORMAL;
    muse::Flags<Style> style_{Style::NORMAL};
    Hinting hinting_ = Hinting::PREFER_DEFAULT_HINTING;
};
} // namespace muse::draw

// === fontstypes ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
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

export namespace muse::draw {
using glyph_idx_t = loia::u32;

inline constexpr double dpi_f = 5.0;
inline constexpr double dpi = 72.0 * ::muse::draw::dpi_f;

struct FontDataKey {
    FontDataKey() = default;

    inline FontDataKey(const Font::FontFamily &fa) : family_(fa), bold_(false), italic_(false) {}

    inline FontDataKey(const Font::FontFamily &fa, bool bo, bool it) : family_(fa), bold_(bo), italic_(it) {}

    inline bool valid() const { return family_.valid(); }

    inline const Font::FontFamily &family() const { return family_; }

    inline bool bold() const { return bold_; }

    inline bool italic() const { return italic_; }

    inline bool operator==(const FontDataKey &o) const noexcept { return bold_ == o.bold_ && italic_ == o.italic_ && family_ == o.family_; }

    inline bool operator<(const FontDataKey &o) const noexcept {
        if (bold_ != o.bold_) {
            return bold_ < o.bold_;
        }

        if (italic_ != o.italic_) {
            return italic_ < o.italic_;
        }

        return family_ < o.family_;
    }

private:
    Font::FontFamily family_;
    bool bold_ = false;
    bool italic_ = false;
};

struct FontDataKeyHash {
    using is_avalanching = void;

    inline loia::usize operator()(const FontDataKey &key) const noexcept {
        const loia::usize h = key.family().id().hash();
        const loia::usize flags = (key.bold() ? 1u : 0u) | (key.italic() ? 2u : 0u);
        return loia::Hash<loia::usize>{}(h ^ (flags * 0x9e3779b97f4a7c15ULL));
    }
};

inline FontDataKey data_key_for_font(const Font &f) { return FontDataKey(f.family(), f.bold(), f.italic()); }

struct FontData {
    FontDataKey key;
    // Borrowed immutable resource; the font registry must outlive its faces.
    loia::Span<const loia::u8> data;

    inline bool valid() const { return key.valid() && !data.empty(); }
};

struct FaceKey {
    FontDataKey data_key;
    Font::Type type = Font::Type::UNDEFINED;
    int pixel_size = 0;

    FaceKey() = default;

    inline FaceKey(const FontDataKey &dk, Font::Type t, int ps) : data_key(dk), type(t), pixel_size(ps) {}

    inline bool operator==(const FaceKey &o) const noexcept {
        return type == o.type && data_key == o.data_key && pixel_size == o.pixel_size;
    }

    inline bool operator<(const FaceKey &o) const noexcept {
        if (type != o.type) {
            return type < o.type;
        } else if (data_key != o.data_key) {
            return data_key < o.data_key;
        } else {
            return pixel_size < o.pixel_size;
        }
    }
};

struct FaceKeyHash {
    inline loia::usize operator()(const FaceKey &key) const noexcept {
        loia::usize h = FontDataKeyHash{}(key.data_key);
        h ^= loia::Hash<int>{}(static_cast<int>(key.type)) + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
        h ^= loia::Hash<int>{}(key.pixel_size) + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
        return h;
    }
};

inline int pixel_size_for_font(const Font &f) {
    if (f.pixel_size() > 0) {
        return f.pixel_size();
    } else {
        return f.point_size_f() * ::muse::draw::dpi / 72.0;
    }
}

inline FaceKey face_key_for_font(const Font &f) { return FaceKey(data_key_for_font(f), f.type(), pixel_size_for_font(f)); }
} // namespace muse::draw

// === draw_effects ===
// SPDX-License-Identifier: GPL-3.0-only

export namespace muse::draw {

struct OnMissingFont {
    struct Request {
        loia::StrView family;
        Font::Type type = Font::Type::UNDEFINED;
        bool bold = false;
        bool italic = false;
    };

    using Reply = loia::Optional<FontData>;

    static inline Reply default_handle(const Request &) noexcept { return loia::nullopt; }
};

static_assert(loia::EffectTag<OnMissingFont>);

} // namespace muse::draw
