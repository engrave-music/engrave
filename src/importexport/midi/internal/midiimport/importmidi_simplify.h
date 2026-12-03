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
#ifndef IMPORTMIDI_SIMPLIFY_H
#define IMPORTMIDI_SIMPLIFY_H

#include <loia/btree.h>

namespace mu::engraving {
struct TimeSigMap;
} // namespace mu::engraving

namespace mu::iex::midi {
struct MTrack;

namespace Simplify {
void simplify_durations_for_drums(loia::BTreeMultiMap<int, MTrack> &tracks, const engraving::TimeSigMap *sigmap);
void simplify_durations_not_drums(loia::BTreeMultiMap<int, MTrack> &tracks, const engraving::TimeSigMap *sigmap);
} // namespace Simplify
} // namespace mu::iex::midi

#endif // IMPORTMIDI_SIMPLIFY_H
