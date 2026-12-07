#pragma once

#include <loia/string.h>
#include <loia/types.h>
#include <loia/variant.h>
#include <loia/vec.h>

namespace engrave {

// The unit a numeric value is expressed in.  The value codec derives None, Spatium
// and Absolute from the property value type; Millimetre and Degree are vocabulary
// for the per-property units a later slice can add.
enum struct Unit {
    NONE,
    SPATIUM,  // staff spaces
    ABSOLUTE, // 1/1200 inch: the engine's DPI (a millimetre is DPMM of these)
    MILLIMETRE,
    DEGREE,
};

// The shape of a property or style value.  One per Value alternative.
enum struct ValueKind { BOOL, INT, REAL, STRING, POINT, SIZE, COLOR, FRACTION, ENUM, INT_LIST, OPAQUE };

namespace detail {

// Compare positive-denominator fractions without multiplying their terms. Each
// reciprocal reverses the order; unsigned magnitudes also cover INT64_MIN.
constexpr int compare_fraction(loia::i64 a, loia::i64 b, loia::i64 c, loia::i64 d) noexcept {
    if (a < 0 && c >= 0) return -1;
    if (a >= 0 && c < 0) return 1;
    const auto magnitude = [](loia::i64 n) noexcept {
        const auto bits = static_cast<loia::u64>(n);
        return n < 0 ? loia::u64{0} - bits : bits;
    };
    loia::u64 an = magnitude(a), ad = static_cast<loia::u64>(b);
    loia::u64 cn = magnitude(c), cd = static_cast<loia::u64>(d);
    bool reversed = a < 0;
    for (;;) {
        const auto aq = an / ad, cq = cn / cd;
        if (aq != cq) {
            const bool less = (aq < cq) != reversed;
            return less ? -1 : 1;
        }
        const auto ar = an % ad, cr = cn % cd;
        if (ar == 0 || cr == 0) {
            if (ar == cr) return 0;
            const bool less = (ar == 0) != reversed;
            return less ? -1 : 1;
        }
        an = ad;
        ad = ar;
        cn = cd;
        cd = cr;
        reversed = !reversed;
    }
}

} // namespace detail

struct Transposition {
    loia::i32 diatonic = 0;
    loia::i32 chromatic = 0;
};

// A fraction of a whole note, also used for written time signatures. The
// denominator is positive and the terms are not necessarily reduced. Ordering
// and equality compare values; inspect num and den to distinguish notation.
struct Fraction {
    loia::i64 num = 0;
    loia::i64 den = 1;

    constexpr bool operator==(const Fraction &other) const noexcept {
        if (den <= 0 || other.den <= 0) {
            return den <= 0 && other.den <= 0 && num == other.num && den == other.den;
        }
        return detail::compare_fraction(num, den, other.num, other.den) == 0;
    }

    constexpr bool operator!=(const Fraction &other) const noexcept { return !(*this == other); }

    constexpr bool operator<(const Fraction &other) const noexcept {
        // Invalid denominators are outside the API contract. Keep them safely
        // ordered by their stored terms, before valid fractions.
        if (den <= 0 || other.den <= 0) {
            if (den > 0) return false;
            if (other.den > 0) return true;
            return num != other.num ? num < other.num : den < other.den;
        }
        return detail::compare_fraction(num, den, other.num, other.den) < 0;
    }

    constexpr bool operator<=(const Fraction &other) const noexcept { return !(other < *this); }

    constexpr bool operator>(const Fraction &other) const noexcept { return other < *this; }

    constexpr bool operator>=(const Fraction &other) const noexcept { return !(*this < other); }
};

struct Point {
    double x = 0;
    double y = 0;

    bool operator==(const Point &) const = default;
};

struct Size {
    double w = 0;
    double h = 0;

    bool operator==(const Size &) const = default;
};

struct Color {
    loia::u8 r = 0;
    loia::u8 g = 0;
    loia::u8 b = 0;
    loia::u8 a = 255;

    bool operator==(const Color &) const = default;
};

// An enum value as its MSCX token: the text the engine's TConv writes for it, so
// the vocabulary is the one of a saved score and survives a sync.  A few enums
// have no token list (SYMID's set is open, Align and OrnamentInterval build theirs
// from two tokens, AccidentalRole and HookType use numbers); their tokens are still
// accepted and produced.
struct Enum {
    loia::String token;

    bool operator==(const Enum &) const = default;
};

// A value the engine keeps as an object and the API does not map: read-only.
// type is the property value type's name, e.g. "draw_path".
struct Opaque {
    loia::String type;

    bool operator==(const Opaque &) const = default;
};

// The value of one property or style.  A default-constructed Value is
// loia::Monostate: no value at all.
using Value =
    loia::Variant<loia::Monostate, bool, loia::i64, double, loia::String, Fraction, Point, Size, Color, Enum, loia::Vec<loia::i64>, Opaque>;

} // namespace engrave
