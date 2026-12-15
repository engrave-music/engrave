// SPDX-License-Identifier: GPL-3.0-only
module engrave.io.guitarpro:utils;

import loia;
import engrave.base;
import engrave.score.types;
import engrave.score.dom;
import engrave.io.mscx;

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

namespace engrave::io::guitarpro::utils {
int harmonic_overtone(engrave::score::Note *note, float harmonic_value, int harmonic_type);
loia::Vec<int> standard_tuning_for(int midi_program, int strings_count);
bool is_standard_tuning(int midi_program, const loia::Vec<int> &tuning);
engrave::score::Chord *get_located_chord(engrave::score::Score *score, engrave::score::Fraction tick_fr, engrave::score::track_idx_t track);
void create_ghost_note_paren_groups(engrave::score::Chord *ch);
void add_play_count_texts(engrave::score::Score *score);
} // namespace engrave::io::guitarpro::utils
