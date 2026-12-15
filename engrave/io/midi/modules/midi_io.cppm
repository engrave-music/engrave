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

export namespace mu::iex::midi {
//! Reads a complete SMF 0/1 or karaoke file. A failed conversion may leave the score partially populated.
engraving::Err import_midi_from_buffer(engraving::MasterScore *score, loia::StrView bytes);

struct ExportMidi {
    inline explicit ExportMidi(engraving::Score *s, const muse::mpe::ArticulationProfilesRepository *profiles = nullptr)
        : score_(s), profiles_(profiles) {}

    bool write(loia::StrView name, bool midi_expand_repeats, bool export_rp_ns);
    bool write(MidiIODevice *device, bool midi_expand_repeats, bool export_rp_ns);

private:
    MidiFile midi_file_;
    engraving::Score *score_ = nullptr;
    const muse::mpe::ArticulationProfilesRepository *profiles_ = nullptr;
};
} // namespace mu::iex::midi
