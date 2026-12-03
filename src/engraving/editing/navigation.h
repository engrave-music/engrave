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

#include "../types/types.h"

namespace mu::engraving {
struct ChordRest;
struct Lyrics;
struct Segment;

struct ChordRestNavigateOptions {
    bool skip_grace = false;
    bool skip_measure_repeat_rests = true;
    bool disable_over_repeats = false;
};

struct Navigation {
    static ChordRest *next_chord_rest(const ChordRest *cr, const ChordRestNavigateOptions &options = {});
    static ChordRest *prev_chord_rest(const ChordRest *cr, const ChordRestNavigateOptions &options = {});
    static Lyrics *last_lyrics_in_measure(const Segment *seg, const staff_idx_t staff_idx, const int no, const PlacementV &placement);
    static Lyrics *prev_lyrics(const Lyrics *lyrics);
    static Lyrics *next_lyrics(const Lyrics *lyrics);
};
} // namespace mu::engraving
