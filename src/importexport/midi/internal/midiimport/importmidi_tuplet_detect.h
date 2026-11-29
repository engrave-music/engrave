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
#ifndef IMPORTMIDI_TUPLET_DETECT_H
#define IMPORTMIDI_TUPLET_DETECT_H

#include <vector>

#include "importmidi_timeline.h"

namespace mu::iex::midi {
struct ReducedFraction;
struct MidiChord;

namespace MidiTuplet {
struct TupletInfo;

std::vector<TupletInfo> detect_tuplets(MidiEventId start_bar_chord_id, MidiEventId end_bar_chord_id, const ReducedFraction &start_bar_tick,
                                       const ReducedFraction &bar_fraction, MidiTimeline<MidiChord> &chords,
                                       const ReducedFraction &basic_quant, int bar_index);
} // namespace MidiTuplet
} // namespace mu::iex::midi

#endif // IMPORTMIDI_TUPLET_DETECT_H
