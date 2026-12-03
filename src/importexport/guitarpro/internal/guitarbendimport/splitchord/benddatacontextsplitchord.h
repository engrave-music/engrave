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

#include <loia/btree.h>

#include "../guitarbendimporttypes.h"
#include <engraving/types/types.h>

namespace mu::iex::guitarpro {
struct BendDataContextSplitChord {
    loia::BTreeMap<mu::engraving::track_idx_t, loia::BTreeMap<int, BendChordData>> bend_data_by_end_tick;
    loia::BTreeMap<mu::engraving::track_idx_t, loia::BTreeMap<int, std::vector<mu::engraving::Fraction>>> bend_chord_durations;
    loia::BTreeMap<mu::engraving::track_idx_t, loia::BTreeSet<mu::engraving::Fraction>> reduntant_chord_ticks;
    loia::BTreeMap<mu::engraving::track_idx_t, loia::BTreeSet<mu::engraving::Fraction>> chord_ticks_for_tie_back;
};
} // namespace mu::iex::guitarpro
