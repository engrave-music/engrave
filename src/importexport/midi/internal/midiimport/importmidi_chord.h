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

#include <vector>

#include "global/btree.h"
#include "importexport/midi/internal/midishared/generalmidi.h"
#include "importmidi_fraction.h"
#include "importmidi_timeline.h"
#include "importmidi_tuplet.h"

namespace mu::engraving {
struct Tie;
struct TimeSigMap;
} // namespace mu::engraving

namespace mu::iex::midi {
struct MidiNote {
    int pitch = 0;
    int velo = 0;
    ReducedFraction off_time;
    engraving::Tie *tie = nullptr;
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
    std::vector<MidiNote> notes;
    bool is_in_tuplet = false;
    int bar_index = -1;
    // for onTime quantization
    MidiEventId tuplet;

    bool is_staccato() const {
        for (const auto &note : notes) {
            if (note.staccato) {
                return true;
            }
        }
        return false;
    }
};

struct MTrack;

namespace MChord {
bool is_grand_staff_program(GM1Program);

MidiEventId find_first_chord_in_range(const MidiTimeline<MidiChord> &chords, const ReducedFraction &start_range_tick,
                                      const ReducedFraction &end_range_tick);

MidiEventId find_first_chord_in_range(const MidiTimeline<MidiChord> &chords, const ReducedFraction &start_range_tick,
                                      const ReducedFraction &end_range_tick, MidiEventId start_chord_id, MidiEventId end_chord_id);

MidiEventId find_end_chord_in_range(const MidiTimeline<MidiChord> &chords, const ReducedFraction &end_range_tick,
                                    MidiEventId start_chord_id, MidiEventId end_chord_id);

ReducedFraction min_note_off_time(const std::vector<MidiNote> &notes);
ReducedFraction max_note_off_time(const std::vector<MidiNote> &notes);
ReducedFraction min_note_len(const ReducedFraction &on_time, const MidiChord &chord);
ReducedFraction max_note_len(const ReducedFraction &on_time, const MidiChord &chord);

const ReducedFraction &min_allowed_duration();
ReducedFraction find_min_duration(const ReducedFraction &on_time, const std::vector<MidiChord> &midi_chords, const ReducedFraction &length);
void sort_notes_by_pitch(MidiTimeline<MidiChord> &chords);
void sort_notes_by_length(MidiTimeline<MidiChord> &chords);

void collect_chords(muse::BTreeMultiMap<int, MTrack> &tracks, const ReducedFraction &human_tol_coeff,
                    const ReducedFraction &non_human_tol_coeff);

void collect_chords(MTrack &track, const ReducedFraction &human_tol_coeff, const ReducedFraction &non_human_tol_coeff);

void remove_overlapping_notes(muse::BTreeMultiMap<int, MTrack> &tracks);
void merge_chords_with_equal_on_time_and_voice(muse::BTreeMultiMap<int, MTrack> &tracks);
void split_unequal_chords(muse::BTreeMultiMap<int, MTrack> &tracks);
int chord_average_pitch(const std::vector<MidiNote> &notes, int beg, int end);
int chord_average_pitch(const std::vector<MidiNote> &notes);

ReducedFraction find_max_chord_length(const MidiTimeline<MidiChord> &chords);

std::vector<MidiEventId> find_chords_for_time_range(int voice, const ReducedFraction &on_time, const ReducedFraction &off_time,
                                                    const MidiTimeline<MidiChord> &chords, const ReducedFraction &max_chord_length);

void set_bar_indexes(MidiTimeline<MidiChord> &chords, const ReducedFraction &basic_quant, const ReducedFraction &last_tick,
                     const engraving::TimeSigMap *sigmap);

#ifndef NDEBUG

bool are_on_time_values_different(const MidiTimeline<MidiChord> &chords);
bool are_bar_indexes_successive(const MidiTimeline<MidiChord> &chords);
bool are_notes_long_enough(const MidiTimeline<MidiChord> &chords);
bool is_last_tick_valid(const ReducedFraction &last_tick, const MidiTimeline<MidiChord> &chords);
bool is_last_tick_valid(const ReducedFraction &last_tick, const muse::BTreeMultiMap<int, MTrack> &tracks);
bool are_bar_indexes_set(const MidiTimeline<MidiChord> &chords);

#endif
} // namespace MChord
} // namespace mu::iex::midi
