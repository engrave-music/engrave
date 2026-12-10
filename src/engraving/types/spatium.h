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

#include "realfn.h"

namespace mu::engraving {
//---------------------------------------------------------
//   Spatium
//    - a unit of measure
//    - the distance between two note lines
//    - used for many layout items
//---------------------------------------------------------
struct Spatium {
    constexpr Spatium() noexcept = default;

    explicit constexpr Spatium(double v) noexcept : val_(v) {}

    constexpr double val() const noexcept { return val_; }

    constexpr double to_absolute(double spval) const noexcept { return val_ * spval; }

    static constexpr Spatium from_absolute(double absolute, double spval) noexcept { return Spatium(absolute / spval); }

    constexpr bool operator>(const Spatium &a) const noexcept { return val_ > a.val_; }

    constexpr bool operator<(const Spatium &a) const noexcept { return val_ < a.val_; }

    inline bool operator==(const Spatium &a) const noexcept { return muse::real_is_equal(val_, a.val_); }

    inline bool operator!=(const Spatium &a) const noexcept { return val_ != a.val_; }

    inline bool is_zero() const noexcept { return muse::real_is_null(val_); }

    constexpr Spatium &operator+=(const Spatium &a) noexcept {
        val_ += a.val_;
        return *this;
    }

    constexpr Spatium operator+(const Spatium &a) const noexcept {
        Spatium r(*this);
        r += a;
        return r;
    }

    constexpr Spatium &operator-=(const Spatium &a) noexcept {
        val_ -= a.val_;
        return *this;
    }

    constexpr Spatium operator-(const Spatium &a) const noexcept {
        Spatium r(*this);
        r -= a;
        return r;
    }

    constexpr Spatium &operator/=(double d) noexcept {
        val_ /= d;
        return *this;
    }

    constexpr double operator/(const Spatium &b) const noexcept { return val_ / b.val_; }

    constexpr Spatium operator/(double b) const noexcept {
        Spatium r(*this);
        r /= b;
        return r;
    }

    constexpr Spatium &operator*=(int d) noexcept {
        val_ *= d;
        return *this;
    }

    constexpr Spatium &operator*=(double d) noexcept {
        val_ *= d;
        return *this;
    }

    constexpr Spatium operator*(int b) const noexcept {
        Spatium r(*this);
        r *= b;
        return r;
    }

    constexpr Spatium operator*(double b) const noexcept {
        Spatium r(*this);
        r *= b;
        return r;
    }

    constexpr Spatium operator-() const noexcept { return Spatium(-val_); }

private:
    double val_ = 0.0;
};

constexpr Spatium operator""_sp(long double v) noexcept { return Spatium(static_cast<double>(v)); }

constexpr Spatium operator""_sp(unsigned long long v) noexcept { return Spatium(static_cast<double>(v)); }

constexpr Spatium operator*(int a, const Spatium &b) noexcept {
    Spatium r(b);
    r *= a;
    return r;
}

constexpr Spatium operator*(double a, const Spatium &b) noexcept {
    Spatium r(b);
    r *= a;
    return r;
}
} // namespace mu::engraving
