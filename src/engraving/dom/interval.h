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

#include <loia/array.h>
#include <loia/types.h>

namespace mu::engraving {
struct OrnamentInterval;

struct Interval {
    loia::i8 diatonic = 0;
    loia::i8 chromatic = 0;

    Interval() = default;
    Interval(int diatonic, int chromatic);
    Interval(int chromatic);

    void flip();
    void reduce();
    Interval reduced();
    bool is_zero() const;

    bool operator!=(const Interval &a) const { return diatonic != a.diatonic || chromatic != a.chromatic; }

    bool operator==(const Interval &a) const { return diatonic == a.diatonic && chromatic == a.chromatic; }

    static Interval from_ornament_interval(OrnamentInterval orn_int);

    /// An array of all supported interval sorted by size.
    ///
    /// Because intervals can be spelled differently, this array
    /// tracks all the different valid intervals. They are arranged
    /// in diatonic then chromatic order.
    static const loia::Array<Interval, 26> all_intervals;

    /// Finds the most likely diatonic interval for a semitone distance. Uses
    /// the most common diatonic intervals.
    /// @param semitones The number of semitones in the chromatic interval.
    /// Negative semitones will simply be made positive.
    /// @return The number of diatonic steps in the interval.
    static int chromatic2diatonic(int semitones);
};
} // namespace mu::engraving
