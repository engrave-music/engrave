// SPDX-License-Identifier: GPL-3.0-only
// MuseScore-Studio-CLA-applies
// Copyright (C) 2021 MuseScore Limited and others
export module engrave.iex.midi:fraction;

import loia;
import engrave.engraving.types;

namespace engrave::io::midi {
export struct ReducedFraction {
    ReducedFraction();
    ReducedFraction(int z, int n);
    explicit ReducedFraction(const engrave::score::Fraction &);

    inline engrave::score::Fraction fraction() const { return engrave::score::Fraction(numerator_, denominator_); }

    inline int numerator() const { return numerator_; }

    inline int denominator() const { return denominator_; }

    static ReducedFraction from_ticks(int ticks);
    ReducedFraction reduced() const;

    inline ReducedFraction abs_value() const { return ReducedFraction(loia::abs(numerator_), loia::abs(denominator_)); }

    inline double to_double() const { return numerator_ * 1.0 / denominator_; }

    int ticks() const;
    void reduce();

    inline bool is_identical_to(const ReducedFraction &f) const { return f.numerator_ == numerator_ && f.denominator_ == denominator_; }

    ReducedFraction &operator+=(const ReducedFraction &);
    ReducedFraction &operator-=(const ReducedFraction &);
    ReducedFraction &operator*=(const ReducedFraction &);
    ReducedFraction &operator*=(int);
    ReducedFraction &operator/=(const ReducedFraction &);
    ReducedFraction &operator/=(int);

    inline ReducedFraction operator+(const ReducedFraction &v) const { return ReducedFraction(*this) += v; }

    inline ReducedFraction operator-(const ReducedFraction &v) const { return ReducedFraction(*this) -= v; }

    inline ReducedFraction operator*(const ReducedFraction &v) const { return ReducedFraction(*this) *= v; }

    inline ReducedFraction operator*(int v) const { return ReducedFraction(*this) *= v; }

    inline ReducedFraction operator/(const ReducedFraction &v) const { return ReducedFraction(*this) /= v; }

    inline ReducedFraction operator/(int v) const { return ReducedFraction(*this) /= v; }

    bool operator==(const ReducedFraction &) const noexcept;
    loia::StrongOrdering operator<=>(const ReducedFraction &) const noexcept;

private:
    void prevent_overflow();

    int numerator_;
    int denominator_;
};

ReducedFraction to_muse_score_ticks(int tick, int old_division, bool is_division_in_tps);
} // namespace engrave::io::midi
