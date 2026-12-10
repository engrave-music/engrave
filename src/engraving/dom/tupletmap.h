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

#include <loia/vec.h>

namespace mu::engraving {
struct Tuplet;

//---------------------------------------------------------
//   Tuplet2
//---------------------------------------------------------

struct Tuplet2 {
    Tuplet *o = nullptr;
    Tuplet *n = nullptr;

    inline Tuplet2(Tuplet *input_o, Tuplet *input_n) : o(input_o), n(input_n) {}
};

//---------------------------------------------------------
//   TupletMap
//---------------------------------------------------------

struct TupletMap {
    inline TupletMap() {}

    Tuplet *find_new(Tuplet *o);

    inline void add(Tuplet *input_o, Tuplet *input_n) { map_.emplace_back(input_o, input_n); }

private:
    loia::Vec<Tuplet2> map_;
};
} // namespace mu::engraving
