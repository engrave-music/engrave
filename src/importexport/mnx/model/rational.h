// SPDX-License-Identifier: GPL-3.0-only
// Exact rational numbers for MNX durations and rhythmic positions.
#pragma once

#include <loia/algo.h>
#include <loia/types.h>

#include "mnx_model.h"

namespace mu::iex::mnxio::model {

// A reduced fraction with a positive denominator. build_index rejects documents whose
// durations or positions are not bounded (|terms| < 2^31), so one operation on two values
// from an accepted document cannot overflow 64 bits.
struct Rational {
    static constexpr loia::i64 bound = loia::i64{1} << 31;

    loia::i64 numerator = 0;
    loia::i64 denominator = 1;

    constexpr Rational() = default;

    // `den` must not be zero.
    constexpr Rational(loia::i64 num, loia::i64 den = 1) : numerator(num), denominator(den) {
        if (denominator < 0) {
            numerator = -numerator;
            denominator = -denominator;
        }
        const loia::i64 divisor = loia::gcd(numerator, denominator);
        if (divisor > 1) {
            numerator /= divisor;
            denominator /= divisor;
        }
    }

    // An MNX fraction; its denominator must not be zero (build_index checks).
    constexpr explicit Rational(const Fraction &value) : Rational(value.numerator, value.denominator) {}

    constexpr Rational operator+(const Rational &rhs) const {
        return {numerator * rhs.denominator + rhs.numerator * denominator, denominator * rhs.denominator};
    }

    constexpr Rational operator-(const Rational &rhs) const {
        return {numerator * rhs.denominator - rhs.numerator * denominator, denominator * rhs.denominator};
    }

    constexpr Rational operator*(const Rational &rhs) const { return {numerator * rhs.numerator, denominator * rhs.denominator}; }

    // `rhs` must not be zero.
    constexpr Rational operator/(const Rational &rhs) const { return {numerator * rhs.denominator, denominator * rhs.numerator}; }

    constexpr Rational &operator+=(const Rational &rhs) { return *this = *this + rhs; }

    constexpr Rational &operator-=(const Rational &rhs) { return *this = *this - rhs; }

    constexpr bool operator==(const Rational &) const noexcept = default;
    constexpr bool operator!=(const Rational &) const noexcept = default;

    constexpr bool operator<(const Rational &rhs) const noexcept { return numerator * rhs.denominator < rhs.numerator * denominator; }

    constexpr bool operator<=(const Rational &rhs) const noexcept { return !(rhs < *this); }

    constexpr bool operator>(const Rational &rhs) const noexcept { return rhs < *this; }

    constexpr bool operator>=(const Rational &rhs) const noexcept { return !(*this < rhs); }

    constexpr double to_double() const { return double(numerator) / double(denominator); }

    constexpr bool is_bounded() const { return numerator > -bound && numerator < bound && denominator < bound; }
};

} // namespace mu::iex::mnxio::model
