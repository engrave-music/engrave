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
#ifndef IMPORTMIDI_VOICE_H
#define IMPORTMIDI_VOICE_H

#include <loia/btree.h>
#include <loia/hash_map.h>
#include <loia/types.h>

#include "importmidi_operation.h"
#include "importmidi_timeline.h"

namespace mu::engraving {
struct TimeSigMap;
} // namespace mu::engraving

namespace mu::iex::midi {
struct MTrack;
struct MidiChord;

namespace MidiTuplet {
struct TupletData;
} // namespace MidiTuplet

namespace MidiVoice {
loia::usize to_int_voice_count(MidiOperations::VoiceCount value);
int voice_limit();
bool separate_voices(loia::BTreeMultiMap<int, MTrack> &tracks, const engraving::TimeSigMap *sigmap);

bool split_chord_to_voice(MidiEventId &chord_id, const loia::HashSet<int> &notes_to_move, int new_voice, MidiTimeline<MidiChord> &chords,
                          MidiTimeline<MidiTuplet::TupletData> &tuplets,
                          loia::BTreeMultiMap<ReducedFraction, MidiEventId> &inserted_tuplets, const ReducedFraction &max_chord_length,
                          bool allow_parallel_tuplets = false);

#ifndef NDEBUG

bool are_voices_same(const MidiTimeline<MidiChord> &chords, const MidiTimeline<MidiTuplet::TupletData> &tuplets);

#endif
} // namespace MidiVoice
} // namespace mu::iex::midi

#endif // IMPORTMIDI_VOICE_H
