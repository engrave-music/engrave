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

#include <memory>

#include "../types/types.h"
#include "types/ret.h"
#include "xmlreader.h"

namespace mu::engraving {
struct Score;
struct EngravingItem;

struct Accidental;
struct ChordRest;
struct Harmony;
struct Segment;
struct Spanner;
struct StaffTypeChange;
struct Symbol;
struct Text;
struct Tuplet;

struct Chord;
struct TremoloSingleChord;
struct TremoloTwoChord;
} // namespace mu::engraving

namespace mu::engraving::compat {
struct TremoloCompat;
} // namespace mu::engraving::compat

namespace mu::engraving::rw {
struct ReadInOutData;
struct Reader;

} // namespace mu::engraving::rw
