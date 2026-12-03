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

#ifndef EXPORTMIDI_H
#define EXPORTMIDI_H

#include <loia/str_view.h>

#include "../midishared/midifile.h"

namespace muse::mpe {
struct ArticulationProfilesRepository;
} // namespace muse::mpe

namespace mu::engraving {
struct Score;
} // namespace mu::engraving

namespace mu::iex::midi {
struct ExportMidi {
    explicit ExportMidi(engraving::Score *s, const muse::mpe::ArticulationProfilesRepository *profiles = nullptr)
        : score_(s), profiles_(profiles) {}

    bool write(loia::StrView name, bool midi_expand_repeats, bool export_rp_ns);
    bool write(MidiIODevice *device, bool midi_expand_repeats, bool export_rp_ns);

private:
    MidiFile midi_file_;
    engraving::Score *score_ = nullptr;
    const muse::mpe::ArticulationProfilesRepository *profiles_ = nullptr;
};
} // namespace mu::iex::midi
#endif // EXPORTMIDI_H
