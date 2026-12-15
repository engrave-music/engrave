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

module engrave.engraving.types.units;

import loia;
import muse.global;

namespace engrave::score {
loia::String Fraction::to_string() const { return engrave::base::text_ops::arg("%1/%2", numerator_, denominator_); }

Fraction Fraction::from_string(loia::StrView str, bool *ok) {
    const auto i = str.find('/');
    if (!i) {
        return Fraction(engrave::base::text_ops::to_int(str, ok), 1);
    }

    int numerator = engrave::base::text_ops::to_int(engrave::base::text_ops::left(str, *i), ok);
    if (ok && !*ok) {
        return Fraction();
    }

    int denominator = engrave::base::text_ops::to_int(engrave::base::text_ops::mid(str, *i + 1), ok);
    if (ok && !*ok) {
        return Fraction();
    }

    return Fraction(numerator, denominator);
}
} // namespace engrave::score
