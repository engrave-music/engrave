// SPDX-License-Identifier: GPL-3.0-only
// MuseScore-Studio-CLA-applies
// Copyright (C) 2021 MuseScore Limited and others
export module engrave.iex.midi:io;

import loia;
import muse.global;
import muse.mpe;
import engrave.engraving.types;
import engrave.engraving.dom;
import :file;

export namespace engrave::io::midi {
//! Reads a complete SMF 0/1 or karaoke file. A failed conversion may leave the score partially populated.
engrave::score::Err import_midi_from_buffer(engrave::score::MasterScore *score, loia::StrView bytes);

struct ExportMidi {
    inline explicit ExportMidi(engrave::score::Score *s, const engrave::base::mpe::ArticulationProfilesRepository *profiles = nullptr)
        : score_(s), profiles_(profiles) {}

    bool write(loia::StrView name, bool midi_expand_repeats, bool export_rp_ns);
    bool write(MidiIODevice *device, bool midi_expand_repeats, bool export_rp_ns);

private:
    MidiFile midi_file_;
    engrave::score::Score *score_ = nullptr;
    const engrave::base::mpe::ArticulationProfilesRepository *profiles_ = nullptr;
};
} // namespace engrave::io::midi
