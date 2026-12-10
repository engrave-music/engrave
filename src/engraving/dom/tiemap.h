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

#include "elementmap.h"

namespace mu::engraving {
struct Tie;

//---------------------------------------------------------
//   TieMap
//---------------------------------------------------------

struct TieMap : ElementMap {
public:
    inline TieMap() {}

    inline Tie *find_new(Tie *o) const { return (Tie *) (ElementMap::find_new((EngravingItem *) o)); }

    inline void add(Tie *input_o, Tie *n) { ElementMap::add((EngravingItem *) input_o, (EngravingItem *) n); }
};
} // namespace mu::engraving
