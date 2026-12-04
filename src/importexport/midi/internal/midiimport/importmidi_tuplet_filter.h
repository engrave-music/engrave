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
#ifndef IMPORTMIDI_TUPLET_FILTER_H
#define IMPORTMIDI_TUPLET_FILTER_H

#include <loia/vec.h>

#include "importmidi_timeline.h"

namespace mu::iex::midi {
struct MidiChord;
struct ReducedFraction;

namespace MidiTuplet {
struct TupletInfo;

void filter_tuplets(loia::Vec<TupletInfo> &tuplets, const MidiTimeline<MidiChord> &chords, const ReducedFraction &basic_quant);
} // namespace MidiTuplet
} // namespace mu::iex::midi

#endif // IMPORTMIDI_TUPLET_FILTER_H
