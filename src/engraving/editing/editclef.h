/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

#include "../dom/clef.h"
#include "engraving/editing/cmd.h"

namespace mu::engraving {
void apply_change_clef_type(Clef *, ClefType cl, ClefType tc);

struct ChordRest;
struct EngravingItem;
struct Score;
struct Staff;

struct EditClef {

    static void undo_change_clef(Score *score, Staff *ostaff, EngravingItem *e, ClefType ct, bool for_instrument_change = false,
                                 Clef *clef_to_relink = nullptr);
};
} // namespace mu::engraving
