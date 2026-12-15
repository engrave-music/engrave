// SPDX-License-Identifier: GPL-3.0-only
// MuseScore-Studio-CLA-applies
// Copyright (C) 2021 MuseScore Limited and others
export module engrave.iex.midi:chord;

import loia;
import engrave.engraving.dom;
import :fraction;
import :timeline;

export namespace engrave::io::midi {
struct MidiNote {
    int pitch = 0;
    int velo = 0;
    ReducedFraction off_time;
    engrave::score::Tie *tie = nullptr;
    bool staccato = false;
    bool is_in_tuplet = false;
    // for offTime quantization
    MidiEventId tuplet;
    // for notation simplification - final quant value
    ReducedFraction off_time_quant = ReducedFraction(-1, 1); // invalid by default
    // to assign lyrics
    ReducedFraction orig_on_time;
};

struct MidiChord {
    int voice = 0;
    loia::Vec<MidiNote> notes;
    bool is_in_tuplet = false;
    int bar_index = -1;
    // for onTime quantization
    MidiEventId tuplet;

    inline bool is_staccato() const {
        for (const auto &note : notes) {
            if (note.staccato) {
                return true;
            }
        }
        return false;
    }
};
} // namespace engrave::io::midi
