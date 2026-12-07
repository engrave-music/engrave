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

#include <loia/algo.h>
#include <loia/limits.h>
#include <loia/math.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>

#include "constants.h"
#include "global/types/text_ops.h"

// everything contained in .h file for performance reasons

namespace mu::engraving {
struct Fraction {
private:
    // ensure 64 bit to avoid overflows in comparisons
    loia::i64 numerator_ = 0;
    loia::i64 denominator_ = 1;

public:
    // no implicit conversion from int to Fraction:
    constexpr Fraction() noexcept = default;

    constexpr Fraction(int z, int n) noexcept
        : numerator_{n < 0 ? -static_cast<loia::i64>(z) : static_cast<loia::i64>(z)},
          denominator_{n < 0 ? -static_cast<loia::i64>(n) : static_cast<loia::i64>(n)} {}

    constexpr int numerator() const noexcept { return static_cast<int>(numerator_); }

    constexpr int denominator() const noexcept { return static_cast<int>(denominator_); }

    // Arithmetic can leave unreduced terms wider than the int inputs.
    constexpr loia::i64 numerator64() const noexcept { return numerator_; }

    constexpr loia::i64 denominator64() const noexcept { return denominator_; }

    /// Use this when you need to initialize a Fraction to an arbitrary high value
    static constexpr Fraction max() noexcept { return Fraction(loia::max_value<int>(), 1); }

    constexpr void set_numerator(int v) noexcept { numerator_ = v; }

    constexpr void set_denominator(int v) noexcept {
        if (v < 0) {
            numerator_ = -numerator_;
            denominator_ = -static_cast<loia::i64>(v);
        } else {
            denominator_ = v;
        }
    }

    constexpr void set(int z, int n) noexcept {
        if (n < 0) {
            numerator_ = -static_cast<loia::i64>(z);
            denominator_ = -static_cast<loia::i64>(n);
        } else {
            numerator_ = z;
            denominator_ = n;
        }
    }

    constexpr bool is_zero() const noexcept { return numerator_ == 0; }

    constexpr bool is_not_zero() const noexcept { return numerator_ != 0; }

    constexpr bool negative() const noexcept { return numerator_ < 0; }

    constexpr bool positive() const noexcept { return numerator_ >= 0; }

    constexpr bool is_valid() const noexcept { return denominator_ != 0; }

    // check if two fractions are identical (numerator & denominator)
    // == operator checks for equal value:
    constexpr bool identical(const Fraction &v) const noexcept { return (numerator_ == v.numerator_) && (denominator_ == v.denominator_); }

    constexpr Fraction abs_value() const noexcept {
        return Fraction(static_cast<int>(loia::abs(numerator_)), static_cast<int>(denominator_));
    }

    constexpr Fraction inverse() const noexcept { return Fraction(static_cast<int>(denominator_), static_cast<int>(numerator_)); }

    // reduction

    constexpr void reduce() noexcept {
        const loia::i64 g = loia::gcd(numerator_, denominator_);
        if (g) {
            numerator_ /= g;
            denominator_ /= g;
        }
    }

    constexpr Fraction reduced() const noexcept {
        const loia::i64 g = loia::gcd(numerator_, denominator_);
        if (g) {
            return Fraction(static_cast<int>(numerator_ / g), static_cast<int>(denominator_ / g));
        }
        return Fraction(numerator_, denominator_);
    }

    // comparison

    constexpr bool operator<(const Fraction &val) const noexcept { return numerator_ * val.denominator_ < val.numerator_ * denominator_; }

    constexpr bool operator<=(const Fraction &val) const noexcept { return numerator_ * val.denominator_ <= val.numerator_ * denominator_; }

    constexpr bool operator>=(const Fraction &val) const noexcept { return numerator_ * val.denominator_ >= val.numerator_ * denominator_; }

    constexpr bool operator>(const Fraction &val) const noexcept { return numerator_ * val.denominator_ > val.numerator_ * denominator_; }

    constexpr bool operator==(const Fraction &val) const noexcept { return numerator_ * val.denominator_ == val.numerator_ * denominator_; }

    constexpr bool operator!=(const Fraction &val) const noexcept { return numerator_ * val.denominator_ != val.numerator_ * denominator_; }

    // arithmetic

    constexpr Fraction &operator+=(const Fraction &val) noexcept {
        if (denominator_ == val.denominator_) {
            // Common enough use case to be handled separately for efficiency
            numerator_ += val.numerator_;
        } else {
            const loia::i64 g = loia::gcd(denominator_, val.denominator_);
            if (g) {
                const loia::i64 m1 = val.denominator_ / g; // This saves one division over straight lcm
                numerator_ = numerator_ * m1 + val.numerator_ * (denominator_ / g);
                denominator_ = m1 * denominator_;
            }
        }
        return *this;
    }

    constexpr Fraction &operator-=(const Fraction &val) noexcept {
        if (denominator_ == val.denominator_) {
            // Common enough use case to be handled separately for efficiency
            numerator_ -= val.numerator_;
        } else {
            const loia::i64 g = loia::gcd(denominator_, val.denominator_);
            if (g) {
                const loia::i64 m1 = val.denominator_ / g; // This saves one division over straight lcm
                numerator_ = numerator_ * m1 - val.numerator_ * (denominator_ / g);
                denominator_ = m1 * denominator_;
            }
        }
        return *this;
    }

    constexpr Fraction &operator*=(const Fraction &val) noexcept {
        numerator_ *= val.numerator_;
        denominator_ *= val.denominator_;
        if (val.denominator_ > 1 || val.denominator_ < -1) {
            // We should be free to fully reduce here
            reduce();
        }
        return *this;
    }

    constexpr Fraction &operator*=(int val) noexcept {
        numerator_ *= val;
        return *this;
    }

    constexpr Fraction &operator/=(const Fraction &val) noexcept {
        const int sign = (val.numerator_ >= 0 ? 1 : -1);
        numerator_ *= (sign * val.denominator_);
        denominator_ *= (sign * val.numerator_);
        if (val.numerator_ != sign) {
            reduce();
        }
        return *this;
    }

    constexpr Fraction &operator/=(int val) noexcept {
        denominator_ *= val;
        if (denominator_ < 0) {
            denominator_ = -denominator_;
            numerator_ = -numerator_;
        }
        reduce();
        return *this;
    }

    constexpr Fraction operator+(const Fraction &v) const noexcept { return Fraction(*this) += v; }

    constexpr Fraction operator-(const Fraction &v) const noexcept { return Fraction(*this) -= v; }

    constexpr Fraction operator-() const noexcept { return Fraction(static_cast<int>(-numerator_), static_cast<int>(denominator_)); }

    constexpr Fraction operator*(const Fraction &v) const noexcept { return Fraction(*this) *= v; }

    constexpr Fraction operator/(const Fraction &v) const noexcept { return Fraction(*this) /= v; }

    constexpr Fraction operator/(int v) const noexcept { return Fraction(*this) /= v; }

    // conversion
    constexpr int ticks() const noexcept {
        if (numerator_ == -1 && denominator_ == 1) { // HACK
            return -1;
        }

        // Constants::division     - ticks per quarter note
        // Constants::division * 4 - ticks per whole note
        // result: rounded (Constants::division * 4 * numerator_ * 1.0 / denominator_) value
        const int sgn = (numerator_ < 0) ? -1 : 1;
        const auto result = sgn * (static_cast<loia::i64>(sgn * numerator_) * Constants::division * 4 + (denominator_ / 2)) / denominator_;
        return static_cast<int>(result);
    }

    static constexpr Fraction from_ticks(int ticks) noexcept {
        if (ticks == -1) {
            return Fraction(-1, 1); // HACK
        }
        return Fraction(ticks, Constants::division * 4).reduced();
    }

    // A very small fraction, corresponds to 1 MIDI tick
    static constexpr Fraction eps() noexcept { return Fraction(1, Constants::division * 4); }

    loia::String to_string() const { return muse::text_ops::arg("%1/%2", numerator_, denominator_); }

    static Fraction from_string(loia::StrView str, bool *ok = nullptr) {
        const auto i = str.find('/');
        if (!i) {
            return Fraction(muse::text_ops::to_int(str, ok), 1);
        }

        int numerator = muse::text_ops::to_int(muse::text_ops::left(str, *i), ok);
        if (ok && !*ok) {
            return Fraction();
        }

        int denominator = muse::text_ops::to_int(muse::text_ops::mid(str, *i + 1), ok);
        if (ok && !*ok) {
            return Fraction();
        }

        return Fraction(numerator, denominator);
    }

    constexpr double to_double() const noexcept { return static_cast<double>(numerator_) / static_cast<double>(denominator_); }
};

constexpr Fraction operator*(const Fraction &f, int v) noexcept { return Fraction(f) *= v; }

constexpr Fraction operator*(int v, const Fraction &f) noexcept { return Fraction(f) *= v; }
} // namespace mu::engraving
