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

export module engrave.engraving.types.units;

import loia;
import loia.compare;
import muse.global;

export namespace engrave::score {
struct BeatsPerMinute // beats per minute
{
    double val = 0.0;
    BeatsPerMinute() = default;

    constexpr BeatsPerMinute(double v) : val(v) {}

    inline bool operator==(const BeatsPerMinute &other) const { return engrave::base::real_is_equal(val, other.val); }

    inline bool operator>(const BeatsPerMinute &other) const { return val > other.val; }

    inline BeatsPerMinute operator*(const BeatsPerMinute &v) const { return BeatsPerMinute(val * v.val); }

    inline BeatsPerMinute operator/(const BeatsPerMinute &v) const { return BeatsPerMinute(val / v.val); }

    inline BeatsPerMinute operator*(const double &v) const { return BeatsPerMinute(val * v); }

    inline BeatsPerMinute operator/(const double &v) const { return BeatsPerMinute(val / v); }
};

struct BeatsPerSecond // beats per second
{
    double val = 0.0;
    BeatsPerSecond() = default;

    constexpr BeatsPerSecond(double v) : val(v) {}

    inline bool operator==(const BeatsPerSecond &other) const { return engrave::base::real_is_equal(val, other.val); }

    inline bool operator>(const BeatsPerSecond &other) const { return val > other.val; }

    inline BeatsPerSecond operator*(const BeatsPerSecond &v) const { return BeatsPerSecond(val * v.val); }

    inline BeatsPerSecond operator/(const BeatsPerSecond &v) const { return BeatsPerSecond(val / v.val); }

    inline BeatsPerSecond operator*(const double &v) const { return BeatsPerSecond(val * v); }

    inline BeatsPerSecond operator/(const double &v) const { return BeatsPerSecond(val / v); }

    inline BeatsPerMinute to_bpm() const { return BeatsPerMinute(val * 60.0); }

    static inline BeatsPerSecond from_bpm(const BeatsPerMinute &bmp) { return BeatsPerSecond(bmp.val / 60.0); }
};

struct Constants {
    static constexpr int msc_version = 500;
    static constexpr const char *msc_version_str = "5.00";

    // History:
    //    1.3   added staff->_barLineSpan
    //    1.4   (Version 0.9)
    //    1.5   save xoff/yoff in mm instead of pixel
    //    1.6   save harmony base/root as tpc value
    //    1.7   invert semantic of page fill limit
    //    1.8   slur id, slur anchor in Note
    //    1.9   image size stored in mm instead of pixel (Versions 0.9.2 -0.9.3)
    //    1.10  TextLine properties changed (Version 0.9.4)
    //    1.11  Instrument name in part saved as TextC (Version 0.9.5)
    //    1.12  use durationType, remove tickLen
    //    1.13  Clefs: userOffset is not (mis)used for vertical layout position
    //    1.14  save user modified beam position as spatium value (Versions 0.9.6 - 1.3)

    //    1.15  save timesig inline; Lyrics "endTick" replaced by "ticks"
    //    1.16  spanners (hairpin, trill etc.) are now inline and have no ticks anymore
    //    1.17  new <Score> toplevel structure to support linked parts (excerpts)
    //    1.18  save lyrics as subtype to chord/rest to allow them associated with
    //          grace notes
    //    1.19  replace text style numbers by text style names; box margins are now
    //          used
    //    1.20  instrument names are saved as html again
    //    1.21  no cleflist anymore
    //    1.22  timesig changed
    //    1.23  measure property for actual length
    //    1.24  default image size is spatium dependent
    //      -   symbol numbers in TextLine() replaced by symbol names
    //          TextStyle: frameWidth, paddingWidth are now in Spatium units (instead of mm)

    //    2.00  (Version 2.0)
    //    2.01  save SlurSegment position relative to staff
    //    2.02  save instrumentId, note slashes
    //    2.03  save Box topGap, bottomGap in spatium units
    //    2.04  added hideSystemBarLine flag to Staff
    //    2.05  breath segment changed to use tick of following chord rather than preceding chord
    //    2.06  Glissando moved from final chord to start note (Version 2.0.x)
    //
    //    2.07  irregular, breakMMrest, more style options, system divider, bass string for tab (3.0)

    //    3.00  (Version 3.0 alpha)
    //    3.01  -
    //    3.02  Engraving improvements for 3.6

    //    4.00 (Version 4.0)
    //       - The style is stored in a separate file (inside mscz)
    //       - The ChordList is stored in a separate file (inside mscz)

    //    4.10 (Version 4.1)
    //       - New "Expression" item
    //       - A bunch of new options for dynamics
    //       - Clefs carry a "header" tag in the file (istead of trying to guess it from context)
    //       - New "Ornament" item with new properties and options
    //       - New "Capo" item

    //    4.20 (Version 4.2)
    //       - By default, frames are not cloned to parts
    //       - Corrections to key signature and transposition (#18998)
    //       - New inside/outside style for ties

    //    4.40 (Version 4.4)
    //       - New property for cross-staff beam positioning
    //       - Copyrights and page numbers now have styles of their own (separate from header/footer)
    //
    //    4.50 (Version 4.5)
    //       - New property to set mergeMatchingRests at score level, with staff level changed to AutoOnOff from bool
    //       - New mmRest options and offset property
    //       - New EID implementation

    //    4.60 (Version 4.6)
    //       - New link system which uses EIDs

    constexpr static int division = 480;

    constexpr static BeatsPerSecond default_tempo = 2.0; // default tempo is equal 120 bpm
    constexpr static BeatsPerSecond min_tempo = 5.0 / 60.0;
    constexpr static BeatsPerSecond max_tempo = 999.0 / 60.0;
    constexpr static int tempo_precision = 6;
};

//! NOTE: AutomationPoint values are normalized [0, 1] - Tempo has no such native unit,
//! so it's normalized as a fraction of the score's own max valid tempo
constexpr engrave::base::real_t normalize_tempo(const BeatsPerSecond &bps) {
    return engrave::base::real_t::make(bps.val / Constants::max_tempo.val);
}

constexpr BeatsPerSecond denormalize_tempo(const engrave::base::real_t normalized) {
    return BeatsPerSecond(normalized.raw() * Constants::max_tempo.val);
}

inline constexpr engrave::base::real_t default_normalized_tempo = normalize_tempo(Constants::default_tempo);
inline constexpr engrave::base::real_t min_normalized_tempo = normalize_tempo(Constants::min_tempo);
inline constexpr engrave::base::real_t max_normalized_tempo = normalize_tempo(Constants::max_tempo);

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

    inline bool operator==(const Spatium &a) const noexcept { return engrave::base::real_is_equal(val_, a.val_); }

    inline bool operator!=(const Spatium &a) const noexcept { return val_ != a.val_; }

    inline bool is_zero() const noexcept { return engrave::base::real_is_null(val_); }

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

    constexpr bool operator==(const Fraction &val) const noexcept { return numerator_ * val.denominator_ == val.numerator_ * denominator_; }

    constexpr loia::StrongOrdering operator<=>(const Fraction &val) const noexcept {
        return (numerator_ * val.denominator_) <=> (val.numerator_ * denominator_);
    }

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

    loia::String to_string() const;

    static Fraction from_string(loia::StrView str, bool *ok = nullptr);

    constexpr double to_double() const noexcept { return static_cast<double>(numerator_) / static_cast<double>(denominator_); }
};

constexpr Fraction operator*(const Fraction &f, int v) noexcept { return Fraction(f) *= v; }

constexpr Fraction operator*(int v, const Fraction &f) noexcept { return Fraction(f) *= v; }

//---------------------------------------------------------
//   PitchValue
//    used in class Bend, SquareCanvas
//
//    - time is 0 - 60 for 0-100% of the chord duration the
//      bend is attached to
//    - pitch is 100 for one semitone
//---------------------------------------------------------

struct PitchValue {
    static constexpr int max_time = 60;
    static constexpr int pitch_for_semitone = 100;
    int time = 0;
    int pitch = 0;
    bool vibrato = false;
    PitchValue() = default;

    inline PitchValue(int a, int b, bool c = false) : time(a), pitch(b), vibrato(c) {}

    inline bool operator==(const PitchValue &pv) const noexcept { return pv.time == time && pv.pitch == pitch && pv.vibrato == vibrato; }
};

using PitchValues = loia::Vec<PitchValue>;

struct GroupNode {
    int pos = 0;    // tick position, division 32nd
    int action = 0; // bits: cccc bbbb aaaa
    // cc - 1/64  bb - 1/32  aa - 1/16
    // bit pattern xxxx:
    // 1 - start new beam
    // 2 - start new 1/32 subbeam
    // 3 - start new 1/64 subbeam

    inline bool operator==(const GroupNode &g) const noexcept { return g.pos == pos && g.action == action; }
};

using GroupNodes = loia::Vec<GroupNode>;
} // namespace engrave::score
