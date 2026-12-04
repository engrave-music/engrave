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
#ifndef IMPORTMIDI_LYRICS_H
#define IMPORTMIDI_LYRICS_H

#include <vector>

#include <loia/string.h>

namespace mu::iex::midi {
struct MidiFile;
struct MTrack;

namespace MidiLyrics {
void extract_lyrics_to_midi_data(const MidiFile *mf);
void set_lyrics_to_score(std::vector<MTrack> &tracks);
std::vector<loia::String> make_lyrics_list_for_ui();
} // namespace MidiLyrics
} // namespace mu::iex::midi

#endif // IMPORTMIDI_LYRICS_H
