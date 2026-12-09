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
#include "importmidi_lrhand.h"

#include <loia/btree.h>
#include <loia/limits.h>
#include <loia/math.h>
#include <loia/optional.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "importmidi_chord.h"
#include "importmidi_fraction.h"
#include "importmidi_inner.h"
#include "importmidi_operations.h"
#include "importmidi_timeline.h"

namespace mu::iex::midi { namespace LRHand {
bool need_to_split(const MidiTimeline<MidiChord> &chords, GM1Program midi_program, bool is_drum_track) {
    if (is_drum_track || !MChord::is_grand_staff_program(midi_program)) {
        return false;
    }

    const int octave = 12;
    for (const auto entry : chords.entries()) {
        const MidiChord &c = entry.event;
        int min_pitch = loia::max_value<int>();
        int max_pitch = 0;
        for (const auto &note : c.notes) {
            if (note.pitch < min_pitch) {
                min_pitch = note.pitch;
            }
            if (note.pitch > max_pitch) {
                max_pitch = note.pitch;
            }
        }
        if (max_pitch - min_pitch > octave) {
            return true;
        }
    }

    return false;
}

#ifndef NDEBUG

bool are_notes_sorted_by_pitch_in_asc_order(const loia::Vec<MidiNote> &notes) {
    for (int i = 0; i != notes.size() - 1; ++i) {
        if (notes[i].pitch > notes[i + 1].pitch) {
            return false;
        }
    }
    return true;
}

#endif

struct SplitTry {
    int penalty = 0;
    // split point - note index, such that: LOW part = [0, split point)
    // and HIGH part = [split point, size)
    // if split point = size then the chord is assigned to the left hand
    int prev_split_point = -1;
};

struct ChordSplitData {
    MidiEventId chord;
    loia::Vec<SplitTry> possible_splits; // each index corresponds to the same note index
};

int find_last_split_point(const loia::Vec<ChordSplitData> &splits) {
    int split_point = -1;
    int min_penalty = loia::max_value<int>();
    const auto &possible_splits = splits[splits.size() - 1].possible_splits;

    for (loia::usize i = 0; i != possible_splits.size(); ++i) {
        if (possible_splits[i].penalty < min_penalty) {
            min_penalty = possible_splits[i].penalty;
            split_point = static_cast<int>(i);
        }
    }

    LOIA_DEBUG_ASSERT(split_point != -1);

    return split_point;
}

// backward dynamic programming step - collect optimal voice separations

void split_chords(const loia::Vec<ChordSplitData> &splits, MidiTimeline<MidiChord> &left_hand_chords, MidiTimeline<MidiChord> &chords) {
    LOIA_DEBUG_ASSERT(splits.size() == chords.size());

    int split_point = find_last_split_point(splits);

    for (loia::usize pos = splits.size() - 1;; --pos) {
        const MidiEventId chord_id = splits[pos].chord;
        const ReducedFraction on_time = chords.tick(chord_id);
        MidiChord &old_chord = chords.event(chord_id);
        MidiChord new_chord(old_chord);

        if (split_point > 0 && split_point < old_chord.notes.size()) {
            const auto old_notes = old_chord.notes;

            old_chord.notes.clear();
            for (int i = split_point; i != old_notes.size(); ++i) {
                old_chord.notes.push_back(old_notes[i]);
            }

            new_chord.notes.clear();
            for (int i = 0; i != split_point; ++i) {
                new_chord.notes.push_back(old_notes[i]);
            }

            left_hand_chords.insert(on_time, loia::move(new_chord));
        } else if (split_point == old_chord.notes.size()) {
            left_hand_chords.insert(on_time, loia::move(new_chord));
            chords.erase(chord_id);
        }

        if (pos == 0) {
            break;
        }
        split_point = splits[pos].possible_splits[split_point].prev_split_point;
    }
}

int find_pitch_width_penalty(const loia::Vec<MidiNote> &notes, int split_point) {
    const int octave = 12;
    const int max_pitch_width = octave + 2;
    int penalty = 0;

    if (split_point > 0) {
        const int low_pitch_width = loia::abs(notes[0].pitch - notes[split_point - 1].pitch);
        if (low_pitch_width <= octave) {
            penalty += 0;
        } else if (low_pitch_width <= max_pitch_width) {
            penalty += 20;
        } else {
            penalty += 100;
        }
    }

    if (split_point < notes.size()) {
        const int high_pitch_width = loia::abs(notes[split_point].pitch - notes[notes.size() - 1].pitch);
        if (high_pitch_width <= octave) {
            penalty += 0;
        } else if (high_pitch_width <= max_pitch_width) {
            penalty += 20;
        } else {
            penalty += 100;
        }
    }

    return penalty;
}

bool is_octave(const loia::Vec<MidiNote> &notes, int beg, int end) {
    LOIA_DEBUG_ASSERT(end > 0 && beg >= 0 && end > beg);

    const int octave = 12;
    return end - beg == 2 && notes[end - 1].pitch - notes[beg].pitch == octave;
}

int find_similarity_penalty(const loia::Vec<MidiNote> &notes, const loia::Vec<MidiNote> &prev_notes, int split_point,
                            int prev_split_point) {
    int penalty = 0;
    // check for octaves and accompaniment
    if (split_point > 0 && prev_split_point > 0) {
        const bool is_low_octave = is_octave(notes, 0, split_point);
        const bool is_prev_low_octave = is_octave(prev_notes, 0, prev_split_point);

        if (is_low_octave && is_prev_low_octave) { // octaves
            penalty -= 12;
        } else if (split_point > 1 && prev_split_point > 1) { // accompaniment
            penalty -= 5;
        }
    }
    if (split_point < notes.size() && prev_split_point < prev_notes.size()) {
        const bool is_high_octave = is_octave(notes, split_point, notes.size());
        const bool is_prev_high_octave = is_octave(prev_notes, prev_split_point, prev_notes.size());

        if (is_high_octave && is_prev_high_octave) {
            penalty -= 12;
        } else if (notes.size() - split_point > 1 && prev_notes.size() - prev_split_point > 1) {
            penalty -= 5;
        }
    }
    // check for one-note melody
    if (split_point - 0 == 1 && prev_split_point - 0 == 1) {
        penalty -= 12;
    }
    if (notes.size() - split_point == 1 && prev_notes.size() - prev_split_point == 1) {
        penalty -= 12;
    }

    return penalty;
}

bool are_off_times_equal(const loia::Vec<MidiNote> &notes, int beg, int end) {
    LOIA_DEBUG_ASSERT(end > 0 && beg >= 0 && end > beg);

    bool are_equal = true;
    const ReducedFraction first_off_time = notes[beg].off_time;
    for (int i = beg + 1; i < end; ++i) {
        if (notes[i].off_time != first_off_time) {
            are_equal = false;
            break;
        }
    }
    return are_equal;
}

int find_duration_penalty(const loia::Vec<MidiNote> &notes, int split_point) {
    int penalty = 0;
    if (split_point > 0 && are_off_times_equal(notes, 0, split_point)) {
        penalty -= 10;
    }
    if (split_point < notes.size() && are_off_times_equal(notes, split_point, notes.size())) {
        penalty -= 10;
    }
    return penalty;
}

int find_note_count_penalty(const loia::Vec<MidiNote> &notes, int split_point) {
    const int left_hand_count = split_point;
    const int right_hand_count = notes.size() - split_point;
    if (right_hand_count > 0 && left_hand_count > 0 && left_hand_count < right_hand_count) {
        return 5;
    }
    if (right_hand_count == 0 && left_hand_count > 1) {
        return 10;
    }
    return 0;
}

int find_intersection_penalty(const ReducedFraction &current_on_time, int prev_pos, int prev_split_point,
                              const ReducedFraction &max_chord_len, const loia::Vec<ChordSplitData> &splits,
                              const MidiTimeline<MidiChord> &chords, bool has_low_notes, bool has_high_notes) {
    int penalty = 0;
    int pos = prev_pos;
    int split_point = prev_split_point;

    while (chords.tick(splits[pos].chord) + max_chord_len > current_on_time) {
        const MidiChord &chord = chords.event(splits[pos].chord);

        if (has_low_notes) {
            ReducedFraction max_note_off_time;
            for (int i = 0; i != split_point; ++i) {
                if (chord.notes[i].off_time > max_note_off_time) {
                    max_note_off_time = chord.notes[i].off_time;
                }
            }
            if (max_note_off_time > current_on_time) {
                penalty += 10;
            }
        }
        if (has_high_notes) {
            ReducedFraction max_note_off_time;
            for (int i = split_point; i != chord.notes.size(); ++i) {
                if (chord.notes[i].off_time > max_note_off_time) {
                    max_note_off_time = chord.notes[i].off_time;
                }
            }
            if (max_note_off_time > current_on_time) {
                penalty += 10;
            }
        }

        if (pos == 0) {
            break;
        }
        const SplitTry &split_try = splits[pos].possible_splits[split_point];
        split_point = split_try.prev_split_point;
        --pos;
    }

    return penalty;
}

loia::Vec<ChordSplitData> find_splits(MidiTimeline<MidiChord> &chords) {
    loia::Vec<ChordSplitData> splits;
    int pos = 0;
    ReducedFraction max_chord_len;

    const loia::Vec<MidiNote> *prev_notes_ptr = nullptr;
    for (const auto entry : chords.entries()) {
        const auto &on_time = entry.tick;
        const auto &notes = entry.event.notes;
#ifndef NDEBUG
        LOIA_DEBUG_ASSERT(!notes.empty());
        LOIA_DEBUG_ASSERT(are_notes_sorted_by_pitch_in_asc_order(notes));
#endif
        const auto len = MChord::max_note_off_time(notes) - on_time;
        if (len > max_chord_len) {
            max_chord_len = len;
        }

        ChordSplitData split;
        split.chord = entry.id;

        for (int split_point = 0; split_point <= notes.size(); ++split_point) {
            SplitTry split_try;
            split_try.penalty = find_pitch_width_penalty(notes, split_point) + find_duration_penalty(notes, split_point) +
                                find_note_count_penalty(notes, split_point);

            if (pos > 0) {
                int best_prev_split_point = -1;
                int min_penalty = loia::max_value<int>();
                const auto &prev_notes = *prev_notes_ptr;

                for (int prev_split_point = 0; prev_split_point <= prev_notes.size(); ++prev_split_point) {
                    const int prev_penalty = splits[pos - 1].possible_splits[prev_split_point].penalty +
                                             find_similarity_penalty(notes, prev_notes, split_point, prev_split_point) +
                                             find_intersection_penalty(on_time, pos - 1, prev_split_point, max_chord_len, splits, chords,
                                                                       split_point > 0, split_point < notes.size());

                    if (prev_penalty < min_penalty) {
                        min_penalty = prev_penalty;
                        best_prev_split_point = prev_split_point;
                    }
                }

                LOIA_DEBUG_ASSERT(best_prev_split_point != -1);

                split_try.penalty += min_penalty;
                split_try.prev_split_point = best_prev_split_point;
            }

            split.possible_splits.push_back(split_try);
        }
        splits.push_back(split);
        prev_notes_ptr = &notes;

        ++pos;
    }

    return splits;
}

// maybe todo later: if range of right-hand chords > OCTAVE
// => assign all bottom right-hand chords to another, third track

loia::Optional<MTrack> split_staff(MTrack &track) {
    auto &chords = track.chords;
    MChord::sort_notes_by_pitch(chords);
    loia::Vec<ChordSplitData> splits = find_splits(chords);

    LOIA_DEBUG_ASSERT(!splits.empty());

    MidiTimeline<MidiChord> left_hand_chords;
    split_chords(splits, left_hand_chords, chords);

    if (left_hand_chords.empty()) {
        return loia::nullopt;
    }
    MTrack left_hand_track(track);
    left_hand_track.chords = loia::move(left_hand_chords);
    left_hand_track.tuplets.clear();
    left_hand_track.update_tuplets_from_chords(track.tuplets);
    return left_hand_track;
}

void add_new_left_hand_chord(MidiTimeline<MidiChord> &left_hand_chords, const loia::Vec<MidiNote> &left_hand_notes, MidiEventId chord_id,
                             const MidiTimeline<MidiChord> &chords) {
    MidiChord left_hand_chord = chords.event(chord_id);
    left_hand_chord.notes = left_hand_notes;
    left_hand_chords.insert(chords.tick(chord_id), loia::move(left_hand_chord));
}

void split_into_left_right_hands(loia::BTreeMultiMap<int, MTrack> &tracks) {
    loia::Vec<loia::Pair<int, MTrack>> additions;
    const auto &opers = midi_import_operations.data()->track_opers;
    for (auto &[key, track] : tracks) {
        if ((!additions.empty() && additions.back().first == key) || track.mtrack->drum_track() || track.chords.empty() ||
            !opers.do_staff_split.value(track.index_of_operation)) {
            continue;
        }
        if (auto left = split_staff(track)) {
            additions.emplace_back(key, loia::move(*left));
        }
    }
    for (auto &[key, track] : additions) {
        tracks.emplace(key, loia::move(track));
    }
}
}} // namespace mu::iex::midi::LRHand
