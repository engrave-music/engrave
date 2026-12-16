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

module;

#include <loia/macros/assert.h>

module engrave.io.midi;

import loia;
import engrave.score.types;

namespace engrave::io::midi {
namespace {
// Round the fractional part separately. Widen before scaling so long files
// and large source divisions do not overflow a 32-bit intermediate.
int scale_ticks(loia::i64 value, loia::i64 divisor, int scale) noexcept {
    LOIA_DEBUG_ASSERT(divisor > 0);
    const auto whole = value / divisor;
    const auto remainder = value % divisor;
    const auto ticks = whole * scale + (remainder * scale + divisor / 2) / divisor;
    LOIA_DEBUG_ASSERT(ticks >= loia::min_value<int>() && ticks <= loia::max_value<int>());
    return static_cast<int>(ticks);
}
} // namespace

int to_midi_ticks(Fraction time) noexcept {
    time.reduce();
    return scale_ticks(time.numerator64(), time.denominator64(), engrave::score::Constants::division * 4);
}

Fraction to_score_ticks(int tick, int old_division, bool is_division_in_tps) {
    return from_midi_ticks(is_division_in_tps ? tick : scale_ticks(tick, old_division, engrave::score::Constants::division));
}
} // namespace engrave::io::midi
