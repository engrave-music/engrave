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
#include "importmidi_chord.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

#include "engraving/dom/sig.h"
#include "global/btree.h"
#include "global/containers.h"
#include "global/flatset.h"
#include "importmidi_chord.h"
#include "importmidi_inner.h"
#include "importmidi_operations.h"
#include "importmidi_quant.h"
#include "importmidi_timeline.h"
#include "log.h"

namespace mu::iex::midi { namespace MChord {
bool is_grand_staff_program(GM1Program program) {
    static constexpr std::array grand_staff_programs = {
        GM1Program::ACOUSTIC_GRAND_PIANO,
        GM1Program::BRIGHT_ACOUSTIC_PIANO,
        GM1Program::ELECTRIC_GRAND_PIANO,
        GM1Program::HONKY_TONK_PIANO,
        GM1Program::ELECTRIC_PIANO1,
        GM1Program::ELECTRIC_PIANO2,
        GM1Program::HARPSICHORD,
        GM1Program::CLAVI,

        GM1Program::CELESTA,
        GM1Program::MUSIC_BOX,
        GM1Program::VIBRAPHONE,
        GM1Program::MARIMBA,
        GM1Program::XYLOPHONE,
        GM1Program::DULCIMER,

        GM1Program::DRAWBAR_ORGAN,
        GM1Program::PERCUSSIVE_ORGAN,
        GM1Program::ROCK_ORGAN,
        GM1Program::CHURCH_ORGAN,
        GM1Program::REED_ORGAN,
        GM1Program::ACCORDION,
        GM1Program::TANGO_ACCORDION,

        GM1Program::ORCHESTRAL_HARP,

        GM1Program::SYNTH_STRINGS1,
        GM1Program::SYNTH_STRINGS2,
        GM1Program::SYNTH_VOICE,

        GM1Program::SYNTH_BRASS1,
        GM1Program::SYNTH_BRASS2,

        GM1Program::LEAD1_SQUARE,
        GM1Program::LEAD2_SAWTOOTH,
        GM1Program::LEAD3_CALLIOPE,
        GM1Program::LEAD4_CHIFF,
        GM1Program::LEAD5_CHARANG,
        GM1Program::LEAD6_VOICE,
        GM1Program::LEAD7_FIFTHS,
        GM1Program::LEAD8_BASS_AND_LEAD,

        GM1Program::PAD1_NEW_AGE,
        GM1Program::PAD2_WARM,
        GM1Program::PAD3_POLYSYNTH,
        GM1Program::PAD4_CHOIR,
        GM1Program::PAD5_BOWED,
        GM1Program::PAD6_METALLIC,
        GM1Program::PAD7_HALO,
        GM1Program::PAD8_SWEEP,

        GM1Program::F_X1_RAIN,
        GM1Program::F_X2_SOUNDTRACK,
        GM1Program::F_X3_CRYSTAL,
        GM1Program::F_X4_ATMOSPHERE,
        GM1Program::F_X5_BRIGHTNESS,
        GM1Program::F_X6_GOBLINS,
        GM1Program::F_X7_ECHOES,
        GM1Program::F_X8_SCI_FI,
    };

    return muse::contains(grand_staff_programs, program);
}

MidiEventId find_first_chord_in_range(const MidiTimeline<MidiChord> &chords, const ReducedFraction &start_range_tick,
                                      const ReducedFraction &end_range_tick) {
    MidiEventId id = chords.lower_bound(start_range_tick);
    if (id && chords.tick(id) >= end_range_tick) {
        id = {};
    }
    return id;
}

MidiEventId find_first_chord_in_range(const MidiTimeline<MidiChord> &chords, const ReducedFraction &start_range_tick,
                                      const ReducedFraction &end_range_tick, MidiEventId start_chord_id, MidiEventId end_chord_id) {
    MidiEventId id = start_chord_id;
    for (; id != end_chord_id; id = chords.next(id)) {
        if (chords.tick(id) >= start_range_tick) {
            if (chords.tick(id) >= end_range_tick) {
                id = end_chord_id;
            }
            break;
        }
    }
    return id;
}

MidiEventId find_end_chord_in_range(const MidiTimeline<MidiChord> &chords, const ReducedFraction &end_range_tick,
                                    MidiEventId start_chord_id, MidiEventId end_chord_id) {
    MidiEventId id = start_chord_id;
    for (; id != end_chord_id; id = chords.next(id)) {
        if (chords.tick(id) >= end_range_tick) {
            break;
        }
    }
    return id;
}

const ReducedFraction &min_allowed_duration() {
    const static auto min_duration = ReducedFraction::from_ticks(engraving::Constants::division) / 32;
    return min_duration;
}

ReducedFraction min_note_off_time(const std::vector<MidiNote> &notes) {
    if (notes.empty()) {
        return {0, 1};
    }
    auto it = notes.begin();
    ReducedFraction min_off_time = it->off_time;
    for (++it; it != notes.end(); ++it) {
        if (it->off_time < min_off_time) {
            min_off_time = it->off_time;
        }
    }
    return min_off_time;
}

ReducedFraction max_note_off_time(const std::vector<MidiNote> &notes) {
    ReducedFraction max_off_time(0, 1);
    for (const auto &note : notes) {
        if (note.off_time > max_off_time) {
            max_off_time = note.off_time;
        }
    }
    return max_off_time;
}

ReducedFraction min_note_len(const ReducedFraction &on_time, const MidiChord &chord) {
    const auto min_off_time = min_note_off_time(chord.notes);
    return min_off_time - on_time;
}

ReducedFraction max_note_len(const ReducedFraction &on_time, const MidiChord &chord) {
    const auto max_off_time = max_note_off_time(chord.notes);
    return max_off_time - on_time;
}

void remove_overlapping_notes(std::vector<MidiNote> &notes) {
    for (size_t i = 0; i < notes.size(); ++i) {
        for (size_t j = i + 1; j < notes.size();) {
            if (notes[j].pitch == notes[i].pitch) {
                // overlapping notes found
                if (notes[j].off_time > notes[i].off_time) { // set max len before erase
                    notes[i].off_time = notes[j].off_time;
                }
                notes.erase(notes.begin() + static_cast<std::ptrdiff_t>(j));
                LOGD() << "MIDI import: removeOverlappingNotes: note was removed";
                continue;
            }
            ++j;
        }
    }
}

// remove overlapping notes with the same pitch

void remove_overlapping_notes(muse::BTreeMultiMap<int, MTrack> &tracks) {
    for (auto &track : tracks) {
        auto &chords = track.second.chords;
        const auto &tuplets = track.second.tuplets;
        if (chords.empty()) {
            continue;
        }
#ifndef NDEBUG
        assert(MidiTuplet::are_tuplet_ranges_ok(chords, tuplets));
#endif
        for (MidiEventId i1 = chords.first(); i1;) {
            const auto &on_time1 = chords.tick(i1);
            auto &chord1 = chords.event(i1);
            remove_overlapping_notes(chord1.notes);

            for (auto note1_it = chord1.notes.begin(); note1_it != chord1.notes.end();) {
                auto &note1 = *note1_it;

                bool overlap_found = false;
                for (MidiEventId i2 = chords.next(i1); i2 && !overlap_found; i2 = chords.next(i2)) {
                    const auto &on_time2 = chords.tick(i2);
                    if (on_time2 >= note1.off_time) {
                        break;
                    }
                    auto &chord2 = chords.event(i2);
                    if (chord1.voice != chord2.voice) {
                        continue;
                    }
                    for (auto &note2 : chord2.notes) {
                        if (note2.pitch != note1.pitch) {
                            continue;
                        }
                        // overlapping notes found
                        note1.off_time = on_time2;
                        if (!note1.is_in_tuplet && chord2.is_in_tuplet) {
                            if (note1.off_time > tuplets.event(chord2.tuplet).on_time) {
                                note1.is_in_tuplet = true;
                                note1.tuplet = chord2.tuplet;
                            }
                        } else if (note1.is_in_tuplet && !chord2.is_in_tuplet) {
                            note1.is_in_tuplet = false;
                        }

                        overlap_found = true;
                        break;
                    }
                }
                if (note1.off_time - on_time1 < MChord::min_allowed_duration()) {
                    note1_it = chord1.notes.erase(note1_it);
                    LOGD("MIDI import: removeOverlappingNotes: note was removed");
                    continue;
                }
                ++note1_it;
            }
            if (chord1.notes.empty()) {
                i1 = chords.erase(i1);
                continue;
            }
            i1 = chords.next(i1);
        }

        MidiTuplet::remove_empty_tuplets(track.second);
#ifndef NDEBUG
        assert(MidiTuplet::are_tuplet_ranges_ok(chords, track.second.tuplets));
#endif
    }
}

#ifndef NDEBUG

// check for equal on time values with the same voice that is invalid
bool are_on_time_values_different(const MidiTimeline<MidiChord> &chords) {
    muse::BTreeMap<ReducedFraction, int> on_time_voices;
    for (MidiEventId id = chords.first(); id; id = chords.next(id)) {
        const auto &on_time = chords.tick(id);
        const int voice = chords.event(id).voice;
        const auto it = on_time_voices.find(on_time);
        if (it == on_time_voices.end()) {
            on_time_voices.insert({on_time, voice});
        } else if (voice == it->second) {
            return false;
        }
    }
    return true;
}

bool are_notes_long_enough(const MidiTimeline<MidiChord> &chords) {
    for (MidiEventId id = chords.first(); id; id = chords.next(id)) {
        if (min_note_len(chords.tick(id), chords.event(id)) < min_allowed_duration()) {
            return false;
        }
    }
    return true;
}

bool are_bar_indexes_successive(const MidiTimeline<MidiChord> &chords) {
    int bar_index = 0;
    for (MidiEventId id = chords.first(); id; id = chords.next(id)) {
        const MidiChord &c = chords.event(id);
        if (c.bar_index < 0) {
            return false;
        }
        if (c.bar_index < bar_index) {
            return false;
        }
        bar_index = c.bar_index;
    }
    return true;
}

bool is_last_tick_valid(const ReducedFraction &last_tick, const MidiTimeline<MidiChord> &chords) {
    for (MidiEventId id = chords.first(); id; id = chords.next(id)) {
        if (max_note_off_time(chords.event(id).notes) > last_tick) {
            return false;
        }
    }
    return true;
}

bool is_last_tick_valid(const ReducedFraction &last_tick, const muse::BTreeMultiMap<int, MTrack> &tracks) {
    for (const auto &track : tracks) {
        if (!(is_last_tick_valid(last_tick, track.second.chords))) {
            return false;
        }
    }
    return true;
}

bool are_bar_indexes_set(const MidiTimeline<MidiChord> &chords) {
    for (MidiEventId id = chords.first(); id; id = chords.next(id)) {
        if (chords.event(id).bar_index == -1) {
            return false;
        }
    }
    return true;
}

#endif

void set_to_negative(ReducedFraction &v1, ReducedFraction &v2, ReducedFraction &v3) {
    v1 = ReducedFraction(-1, 1);
    v2 = ReducedFraction(-1, 1);
    v3 = ReducedFraction(-1, 1);
}

bool has_notes_with_equal_pitch(const MidiChord &chord1, const MidiChord &chord2) {
    muse::FlatSet<int> notes1;
    for (const auto &note : chord1.notes) {
        notes1.insert(note.pitch);
    }
    for (const auto &note : chord2.notes) {
        if (notes1.find(note.pitch) != notes1.end()) {
            return true;
        }
    }
    return false;
}

void collect_chords(muse::BTreeMultiMap<int, MTrack> &tracks, const ReducedFraction &human_tol_coeff,
                    const ReducedFraction &non_human_tol_coeff) {
    for (auto &track : tracks) {
        collect_chords(track.second, human_tol_coeff, non_human_tol_coeff);
    }
}

// based on quickthresh algorithm
//
// http://www.cycling74.com/docs/max5/refpages/max-ref/quickthresh.html
// (link date 9 July 2013)
//
// here are default values for audio, in milliseconds
// for midi there will be another values, in ticks

// all notes received in the left inlet within this time period are collected into a chord
// threshTime = 40 ms

// if there are any incoming values within this amount of time
// at the end of the base thresh time,
// the threshold is extended to allow more notes to be added to the chord
// fudgeTime = 10 ms

// this is an extension value of the base thresh time, which is used if notes arrive
// in the object's inlet in the "fudge" time zone
// threshExtTime = 20 ms

//     chord                             |<--fudge time-->|
// ------x-------------------------------|----------------|---------------------|------
//       |<-----------------thresh time------------------>|<--thresh ext time-->|
//
void collect_chords(MTrack &track, const ReducedFraction &human_tol_coeff, const ReducedFraction &non_human_tol_coeff) {
    auto &chords = track.chords;
    if (chords.empty()) {
        return;
    }
#ifndef NDEBUG
    assert(are_notes_long_enough(chords));
#endif

    const auto &opers = midi_import_operations.data()->track_opers;
    const auto min_allowed_dur = min_allowed_duration();

    const auto thresh_time =
        (opers.is_human_performance.value()) ? min_allowed_dur * human_tol_coeff : min_allowed_dur * non_human_tol_coeff;
    const auto fudge_time = thresh_time / 4;
    const auto thresh_ext_time = thresh_time / 2;

    ReducedFraction current_chord_start;
    ReducedFraction cur_thresh_time;
    // if note onTime goes after max chord offTime
    // then this is not a chord but arpeggio
    ReducedFraction max_off_time;

    set_to_negative(current_chord_start, cur_thresh_time, max_off_time); // invalidate

    for (MidiEventId it = chords.first(); it;) {
        const MidiChord &cur_chord = chords.event(it);
        if (cur_chord.is_in_tuplet) {
            set_to_negative(current_chord_start, cur_thresh_time, max_off_time);
            it = chords.next(it);
            continue;
        }

        const auto &cur_on_time = chords.tick(it);
        const auto max_note_off_time = MChord::max_note_off_time(cur_chord.notes);
        if (cur_on_time < current_chord_start + cur_thresh_time) {
            // this branch should not be executed when it == chords.first()
            assert(it != chords.first());

            if (cur_on_time <= max_off_time - min_allowed_dur) {
                // add current note to the previous chord
                const MidiEventId chord_add_to = chords.prev(it);
                MidiChord &prev_chord = chords.event(chord_add_to);
                if (cur_chord.voice != prev_chord.voice) {
                    set_to_negative(current_chord_start, cur_thresh_time, max_off_time);
                    it = chords.next(it);
                    continue;
                }

                if (!has_notes_with_equal_pitch(prev_chord, cur_chord)) {
                    for (const auto &note : cur_chord.notes) {
                        prev_chord.notes.push_back(note);
                    }
                    if (max_note_off_time > max_off_time) {
                        max_off_time = max_note_off_time;
                    }
                }
                if (cur_on_time >= current_chord_start + cur_thresh_time - fudge_time && cur_thresh_time == thresh_time) {
                    cur_thresh_time += thresh_ext_time;
                }

                it = chords.erase(it);
                continue;
            }
        }

        current_chord_start = cur_on_time;
        max_off_time = max_note_off_time;
        cur_thresh_time = thresh_time;
        it = chords.next(it);
    }
#ifndef NDEBUG
    assert(are_on_time_values_different(chords));
#endif
}

void sort_notes_by_pitch(MidiTimeline<MidiChord> &chords) {
    struct {
        bool operator()(const MidiNote &note1, const MidiNote &note2) { return note1.pitch < note2.pitch; }
    } pitch_sort;

    for (MidiEventId id = chords.first(); id; id = chords.next(id)) {
        // in each chord sort notes by pitches
        auto &notes = chords.event(id).notes;
        std::sort(notes.begin(), notes.end(), pitch_sort);
    }
}

void sort_notes_by_length(MidiTimeline<MidiChord> &chords) {
    struct {
        bool operator()(const MidiNote &note1, const MidiNote &note2) { return note1.off_time < note2.off_time; }
    } len_sort;

    for (MidiEventId id = chords.first(); id; id = chords.next(id)) {
        // in each chord sort notes by lengths
        auto &notes = chords.event(id).notes;
        std::sort(notes.begin(), notes.end(), len_sort);
    }
}

// find notes of each chord that have different durations
// and separate them into different chords
// so all notes inside every chord will have equal lengths

void split_unequal_chords(muse::BTreeMultiMap<int, MTrack> &tracks) {
    for (auto &track : tracks) {
        std::vector<std::pair<ReducedFraction, MidiChord>> new_chord_events;
        auto &chords = track.second.chords;
        if (chords.empty()) {
            continue;
        }
        sort_notes_by_length(chords);
        for (MidiEventId id = chords.first(); id; id = chords.next(id)) {
            auto &chord = chords.event(id);
            const auto &on_time = chords.tick(id);
            auto &notes = chord.notes;
            ReducedFraction off_time;
            for (auto it = notes.begin(); it != notes.end();) {
                if (it == notes.begin()) {
                    off_time = it->off_time;
                } else {
                    ReducedFraction new_off_time = it->off_time;
                    if (new_off_time != off_time) {
                        MidiChord new_chord(chord);
                        new_chord.notes.clear();
                        for (int j = it - notes.begin(); j > 0; --j) {
                            new_chord.notes.push_back(notes[j - 1]);
                        }
                        new_chord_events.push_back({on_time, std::move(new_chord)});
                        it = notes.erase(notes.begin(), it);
                        continue;
                    }
                }
                ++it;
            }
        }
        for (auto &event : new_chord_events) {
            chords.insert(event.first, std::move(event.second));
        }
    }
}

ReducedFraction find_min_duration(const ReducedFraction &on_time, const std::vector<MidiChord> &midi_chords,
                                  const ReducedFraction &length) {
    ReducedFraction len = length;
    for (const auto &chord : midi_chords) {
        for (const auto &note : chord.notes) {
            if ((note.off_time - on_time < len) && (note.off_time - on_time != ReducedFraction(0, 1))) {
                len = note.off_time - on_time;
            }
        }
    }
    return len;
}

void merge_chords_with_equal_on_time_and_voice(muse::BTreeMultiMap<int, MTrack> &tracks) {
    for (auto &track : tracks) {
        auto &chords = track.second.chords;
        if (chords.empty()) {
            continue;
        }
        // the key is pair<onTime, voice>
        muse::BTreeMap<std::pair<ReducedFraction, int>, MidiEventId> on_times;

        for (MidiEventId it = chords.first(); it;) {
            const auto &on_time = chords.tick(it);
            const int voice = chords.event(it).voice;
            auto fit = on_times.find({on_time, voice});
            if (fit == on_times.end()) {
                on_times.insert({{on_time, voice}, it});
            } else {
                auto &old_notes = chords.event(fit->second).notes;
                auto &new_notes = chords.event(it).notes;
                old_notes.insert(old_notes.end(), new_notes.begin(), new_notes.end());
                it = chords.erase(it);
                continue;
            }
            it = chords.next(it);
        }
    }
}

int chord_average_pitch(const std::vector<MidiNote> &notes, int beg, int end) {
    assert(!notes.empty());
    assert(end > 0 && beg >= 0 && end > beg);

    int sum = 0;
    for (int i = beg; i != end; ++i) {
        sum += notes[i].pitch;
    }
    return static_cast<int>(std::lround(sum * 1.0 / (end - beg)));
}

int chord_average_pitch(const std::vector<MidiNote> &notes) {
    assert(!notes.empty());

    return chord_average_pitch(notes, 0, notes.size());
}

// it's an optimization function: we can don't check chords
// with (on time + max chord len) < given time moment
// because chord cannot be longer than found max length

ReducedFraction find_max_chord_length(const MidiTimeline<MidiChord> &chords) {
    ReducedFraction max_chord_length;

    for (MidiEventId id = chords.first(); id; id = chords.next(id)) {
        const auto off_time = max_note_off_time(chords.event(id).notes);
        if (off_time - chords.tick(id) > max_chord_length) {
            max_chord_length = off_time - chords.tick(id);
        }
    }
    return max_chord_length;
}

std::vector<MidiEventId> find_chords_for_time_range(int voice, const ReducedFraction &on_time, const ReducedFraction &off_time,
                                                    const MidiTimeline<MidiChord> &chords, const ReducedFraction &max_chord_length) {
    std::vector<MidiEventId> result;

    if (chords.empty()) {
        return result;
    }

    MidiEventId it = chords.lower_bound(off_time);
    if (it == chords.first()) {
        return result;
    }
    it = chords.prev(it);

    while (it && chords.tick(it) + max_chord_length > on_time) {
        const MidiChord &chord = chords.event(it);
        if (chord.voice == voice) {
            const auto chord_interval = std::make_pair(chords.tick(it), max_note_off_time(chord.notes));
            const auto duration_interval = std::make_pair(on_time, off_time);

            if (MidiTuplet::have_intersection(chord_interval, duration_interval)) {
                result.push_back(it);
            }
        }
        it = chords.prev(it);
    }

    return result;
}

void set_bar_indexes(MidiTimeline<MidiChord> &chords, const ReducedFraction &basic_quant, const ReducedFraction &last_tick,
                     const engraving::TimeSigMap *sigmap) {
    if (chords.empty()) {
        return;
    }
    MidiEventId it = chords.first();
    for (int bar_index = 0;; ++bar_index) { // iterate over all measures by indexes
        const auto end_bar_tick = ReducedFraction::from_ticks(sigmap->bar2tick(bar_index + 1, 0));
        if (end_bar_tick <= chords.tick(it)) {
            continue;
        }
        for (; it; it = chords.next(it)) {
            const auto &tick = chords.tick(it);
            MidiChord &chord = chords.event(it);
            const auto on_time = Quantize::find_quantized_chord_on_time(tick, chord, basic_quant);
#ifndef NDEBUG
            const auto bar_start = ReducedFraction::from_ticks(sigmap->bar2tick(bar_index, 0));
            assert(!(tick >= bar_start && on_time < bar_start));
#endif
            if (on_time < end_bar_tick) {
                chord.bar_index = bar_index;
                continue;
            }
            break;
        }
        if (!it || end_bar_tick > last_tick) {
            break;
        }
    }
#ifndef NDEBUG
    assert(are_bar_indexes_set(chords));
    assert(are_bar_indexes_successive(chords));
#endif
}
}} // namespace mu::iex::midi::MChord
