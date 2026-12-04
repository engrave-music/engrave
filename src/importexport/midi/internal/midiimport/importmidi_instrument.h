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

#include <loia/string.h>
#include <loia/vec.h>

#include "internal/midishared/generalmidi.h"

namespace mu::engraving {
struct Score;
} // namespace mu::engraving

namespace mu::iex::midi {
struct MTrack;

namespace MidiInstr {
loia::String instrument_name(GM1Program, bool is_drum_track);
loia::String ms_instr_name(int track_index);
loia::String concatenate_with_comma(const loia::String &left, const loia::String &right);
bool is_grand_staff(const MTrack &t1, const MTrack &t2);
void set_grand_staff_program(loia::Vec<MTrack> &tracks);
void find_instruments_for_all_tracks(const loia::Vec<MTrack> &tracks, bool force_reload = false);
void create_instruments(engraving::Score *score, loia::Vec<MTrack> &tracks);

extern void instrument_templates_changed();
} // namespace MidiInstr
} // namespace mu::iex::midi
