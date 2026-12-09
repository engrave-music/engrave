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
#include "importmidi_tuplet.h"

#include <loia/algo.h>
#include <loia/btree.h>
#include <loia/flat_set.h>
#include <loia/hash_map.h>
#include <loia/math.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "engraving/dom/sig.h"
#include "global/types/text_ops.h"
#include "importmidi_chord.h"
#include "importmidi_inner.h"
#include "importmidi_operations.h"
#include "importmidi_quant.h"
#include "importmidi_timeline.h"
#include "importmidi_tuplet_detect.h"
#include "importmidi_tuplet_filter.h"
#include "importmidi_tuplet_voice.h"
#include "log.h"

namespace mu::iex::midi { namespace MidiTuplet {
const loia::FlatMap<int, TupletLimits> &tuplets_limits() {
    static const loia::FlatMap<int, TupletLimits> values = [] {
        const loia::Pair<int, TupletLimits> entries[] = {
            {2, {{2, 3}, 1, 2, 2, 2}}, {3, {{3, 2}, 1, 3, 3, 2}}, {4, {{4, 3}, 3, 4, 3, 3}},
            {5, {{5, 4}, 3, 4, 4, 4}}, {7, {{7, 8}, 4, 6, 5, 6}}, {9, {{9, 8}, 6, 7, 7, 8}},
        };
        return loia::FlatMap<int, TupletLimits>::from_span(entries);
    }();
    return values;
}

const TupletLimits &tuplet_limits(int tuplet_number) {
    auto it = tuplets_limits().find(tuplet_number);

    LOIA_DEBUG_ASSERT(it != tuplets_limits().end());

    return it->second;
}

const TupletInfo &tuplet_from_id(int id, const loia::Vec<TupletInfo> &tuplets) {
    auto it = loia::find_if(tuplets.begin(), tuplets.end(), [=](const TupletInfo &t) { return t.id == id; });

    LOIA_DEBUG_ASSERT(it != tuplets.end());

    return *it;
}

TupletInfo &tuplet_from_id(int id, loia::Vec<TupletInfo> &tuplets) {
    return const_cast<TupletInfo &>(tuplet_from_id(id, const_cast<const loia::Vec<TupletInfo> &>(tuplets)));
}

bool has_non_trivial_chord(const ReducedFraction &chord_on_time, const loia::Vec<MidiNote> &notes, const ReducedFraction &tuplet_on_time,
                           const ReducedFraction &tuplet_len) {
    if (chord_on_time == tuplet_on_time) {
        for (const auto &note : notes) {
            if (note.off_time - chord_on_time < tuplet_len) {
                return true;
            }
        }
    } else {
        if (chord_on_time > tuplet_on_time && chord_on_time < tuplet_on_time + tuplet_len) {
            return true;
        }
        if (chord_on_time >= tuplet_on_time + tuplet_len) {
            return false;
        }

        LOIA_DEBUG_ASSERT(chord_on_time < tuplet_on_time);

        for (const auto &note : notes) {
            if (note.off_time < tuplet_on_time + tuplet_len) {
                return true;
            }
        }
    }
    return false;
}

bool is_tuplet_useless(int voice, const ReducedFraction &on_time, const ReducedFraction &len, const ReducedFraction &max_chord_length,
                       const MidiTimeline<MidiChord> &chords) {
    bool have_intersection_with_chord = false;
    const auto found_chords = MChord::find_chords_for_time_range(voice, on_time, on_time + len, chords, max_chord_length);
    for (const MidiEventId chord_id : found_chords) {
        // ok, tuplet contains at least one chord
        // check now does it have notes with len < tuplet.len
        if (has_non_trivial_chord(chords.tick(chord_id), chords.event(chord_id).notes, on_time, len)) {
            have_intersection_with_chord = true;
            break;
        }
    }

    return !have_intersection_with_chord;
}

MidiEventId remove_tuplet(MidiEventId tuplet_id, MidiTimeline<TupletData> &tuplets, const ReducedFraction &max_chord_length,
                          MidiTimeline<MidiChord> &chords) {
    // remove references to this tuplet in chords and notes
    const auto &tuplet_tick = tuplets.tick(tuplet_id);
    const auto &tuplet = tuplets.event(tuplet_id);
    MidiEventId chord_id = chords.lower_bound(tuplet.on_time + tuplet.len);
    if (chord_id != chords.first()) {
        chord_id = chords.prev(chord_id);
        while (chord_id && chords.tick(chord_id) + max_chord_length > tuplet_tick) {
            MidiChord &c = chords.event(chord_id);
            if (c.is_in_tuplet && c.tuplet == tuplet_id) {
                c.is_in_tuplet = false;
            }
            for (auto &note : c.notes) {
                if (note.is_in_tuplet && note.tuplet == tuplet_id) {
                    note.is_in_tuplet = false;
                }
            }
            chord_id = chords.prev(chord_id);
        }
    }

    return tuplets.erase(tuplet_id);
}

MidiEventId remove_tuplet_if_empty(MidiEventId tuplet_id, MidiTimeline<TupletData> &tuplets, const ReducedFraction &max_chord_length,
                                   MidiTimeline<MidiChord> &chords) {
    MidiEventId result_id = tuplet_id;
    const auto &tuplet = tuplets.event(tuplet_id);

    if (is_tuplet_useless(tuplet.voice, tuplet.on_time, tuplet.len, max_chord_length, chords)) {
        result_id = remove_tuplet(tuplet_id, tuplets, max_chord_length, chords);
    }

    return result_id;
}

// tuplets with no chords are removed
// tuplets with single chord with chord.onTime = tuplet.onTime
//    and chord.len = tuplet.len are removed as well

// better to call this function after quantization

void remove_empty_tuplets(MTrack &track) {
    auto &tuplets = track.tuplets;
    if (tuplets.empty()) {
        return;
    }
    auto &chords = track.chords;
    const ReducedFraction max_chord_length = MChord::find_max_chord_length(chords);

    for (MidiEventId tuplet_id = tuplets.first(); tuplet_id;) {
        const MidiEventId next_id = tuplets.next(tuplet_id);
        remove_tuplet_if_empty(tuplet_id, tuplets, max_chord_length, chords);
        tuplet_id = next_id;
    }
}

int average_pitch(const loia::BTreeMap<ReducedFraction, MidiEventId> &tuplet_chords, const MidiTimeline<MidiChord> &chords) {
    if (tuplet_chords.empty()) {
        return -1;
    }

    int sum_pitch = 0;
    int note_counter = 0;
    for (const auto &chord : tuplet_chords) {
        const auto &midi_notes = chords.event(chord.second).notes;
        for (const auto &midi_note : midi_notes) {
            sum_pitch += midi_note.pitch;
            ++note_counter;
        }
    }

    return static_cast<int>(loia::lround(sum_pitch * 1.0 / note_counter));
}

void sort_notes_by_pitch(MidiTimeline<MidiChord> &chords, MidiEventId start_bar_chord_id, MidiEventId end_bar_chord_id) {
    struct {
        bool operator()(const MidiNote &n1, const MidiNote &n2) const noexcept { return n1.pitch > n2.pitch; }
    } pitch_comparator;

    for (auto entry : chords.entries(start_bar_chord_id, end_bar_chord_id)) {
        auto &midi_notes = entry.event.notes;
        loia::sort(midi_notes.begin(), midi_notes.end(), pitch_comparator);
    }
}

void sort_tuplets_by_average_pitch(loia::Vec<TupletInfo> &tuplets, const MidiTimeline<MidiChord> &chords) {
    loia::sort(tuplets.begin(), tuplets.end(), [&chords](const TupletInfo &t1, const TupletInfo &t2) noexcept {
        return average_pitch(t1.chords, chords) > average_pitch(t2.chords, chords);
    });
}

loia::Pair<ReducedFraction, ReducedFraction> tuplet_interval(const TupletInfo &tuplet, const MidiTimeline<MidiChord> &chords,
                                                             const ReducedFraction &basic_quant) {
    ReducedFraction tuplet_end = tuplet.on_time + tuplet.len;

    for (const auto &chord : tuplet.chords) {
        const auto off_time = Quantize::find_max_quantized_off_time(chords.tick(chord.second), chords.event(chord.second), basic_quant);
        if (off_time > tuplet_end) {
            tuplet_end = off_time;
        }
    }

    LOIA_DEBUG_ASSERT(tuplet_end > tuplet.on_time);

    return loia::Pair{tuplet.on_time, tuplet_end};
}

loia::Vec<loia::Pair<ReducedFraction, ReducedFraction>>
find_tuplet_intervals(const loia::Vec<TupletInfo> &tuplets, const MidiTimeline<MidiChord> &chords, const ReducedFraction &basic_quant) {
    loia::Vec<loia::Pair<ReducedFraction, ReducedFraction>> tuplet_intervals;
    for (const auto &tuplet : tuplets) {
        tuplet_intervals.push_back(tuplet_interval(tuplet, chords, basic_quant));
    }

    return tuplet_intervals;
}

// find tuplets over which duration lies

loia::Vec<TupletData> find_tuplets_in_bar_for_duration(int voice, const ReducedFraction &bar_start_tick,
                                                       const ReducedFraction &duration_on_time, const ReducedFraction &duration_len,
                                                       const MidiTimeline<TupletData> &tuplet_events) {
    loia::Vec<TupletData> tuplets_data;
    if (tuplet_events.empty()) {
        return tuplets_data;
    }
    for (const auto entry : tuplet_events.entries(tuplet_events.lower_bound(bar_start_tick))) {
        if (entry.tick >= duration_on_time + duration_len) {
            break;
        }
        const auto &tuplet = entry.event;
        if (tuplet.voice == voice && duration_on_time < entry.tick + tuplet.len) {
            // if tuplet and duration intersect each other
            auto tuplet_data = tuplet;
            // convert tuplet onTime to local bar ticks
            tuplet_data.on_time -= bar_start_tick;
            tuplets_data.push_back(loia::move(tuplet_data));
        }
    }
    return tuplets_data;
}

loia::Vec<MidiEventId> find_tuplets_for_time_range(int voice, const ReducedFraction &on_time, const ReducedFraction &len,
                                                   const MidiTimeline<TupletData> &tuplet_events, bool strict_comparison) {
    LOIA_DEBUG_ASSERT(len >= ReducedFraction(0, 1));

    loia::Vec<MidiEventId> result;

    if (tuplet_events.empty()) {
        return result;
    }

    MidiEventId it = tuplet_events.upper_bound(on_time + len);
    if (it == tuplet_events.first()) {
        return result;
    }
    it = tuplet_events.prev(it);
    while (it) {
        const auto &tuplet_data = tuplet_events.event(it);
        if (tuplet_data.voice == voice) {
            const auto interval = loia::Pair{on_time, on_time + len};
            const auto tuplet_interval = loia::Pair{tuplet_data.on_time, tuplet_data.on_time + tuplet_data.len};
            if (have_intersection(interval, tuplet_interval, strict_comparison)) {
                result.push_back(it);
            }
        }
        it = tuplet_events.prev(it);
    }
    return result;
}

MidiEventId find_tuplet_containing_time(int voice, const ReducedFraction &time, const MidiTimeline<TupletData> &tuplet_events,
                                        bool strict_comparison) {
    const auto tuplets = find_tuplets_for_time_range(voice, time, ReducedFraction(0, 1), tuplet_events, strict_comparison);
    if (tuplets.empty()) {
        return {};
    }

    LOIA_DEBUG_ASSERT(tuplets.size() == 1);

    return tuplets.front();
}

loia::HashSet<MidiEventId> find_tuplet_chords(const loia::Vec<TupletInfo> &tuplets) {
    loia::HashSet<MidiEventId> tuplet_chords;
    for (const auto &tuplet_info : tuplets) {
        for (const auto &tuplet_chord : tuplet_info.chords) {
            tuplet_chords.insert(tuplet_chord.second);
        }
    }
    return tuplet_chords;
}

loia::Vec<MidiEventId> find_non_tuplet_chords(const loia::Vec<TupletInfo> &tuplets, const MidiTimeline<MidiChord> &chords,
                                              MidiEventId start_bar_chord_id, MidiEventId end_bar_chord_id) {
    const auto tuplet_chords = find_tuplet_chords(tuplets);
    loia::Vec<MidiEventId> non_tuplets;
    for (const auto entry : chords.entries(start_bar_chord_id, end_bar_chord_id)) {
        if (tuplet_chords.find(entry.id) == tuplet_chords.end()) {
            non_tuplets.push_back(entry.id);
        }
    }

    return non_tuplets;
}

// split first tuplet chord, that belong to 2 tuplets, into 2 chords

void split_tuplet_chord(const loia::Vec<TupletInfo>::iterator &last_match, MidiTimeline<MidiChord> &chords) {
    auto &chord_id = last_match->chords.begin()->second;
    MidiChord &prev_chord = chords.event(chord_id);
    const auto on_time = chords.tick(chord_id);
    MidiChord new_chord = prev_chord;
    // erase all notes except the first one
    auto beg = new_chord.notes.begin();
    new_chord.notes.erase(++beg, new_chord.notes.end());
    // erase the first note
    prev_chord.notes.erase(prev_chord.notes.begin());
    chord_id = chords.insert(on_time, loia::move(new_chord));

    LOIA_DEBUG_ASSERT(!prev_chord.notes.empty());
}

void split_first_tuplet_chords(loia::Vec<TupletInfo> &tuplets, MidiTimeline<MidiChord> &chords) {
    for (auto now = tuplets.begin(); now != tuplets.end(); ++now) {
        auto last_match = tuplets.end();
        const auto now_chord_it = now->chords.begin();
        for (auto prev = tuplets.begin(); prev != now; ++prev) {
            auto prev_chord_it = prev->chords.begin();
            if (now->first_chord_index == 0 && prev->first_chord_index == 0 && now_chord_it->second == prev_chord_it->second) {
                last_match = prev;
            }
        }
        if (last_match != tuplets.end()) {
            split_tuplet_chord(last_match, chords);
        }
    }
}

// first tuplet notes with offTime quantization error,
// that is greater for tuplet quant rather than for regular quant,
// are removed from tuplet, except that was the last note

// if noteLen <= tupletLen
//     remove notes with big offTime quant error;
//     and here is a tuning for clearer tuplet processing:
//         if tuplet has only one (first) chord -
//             we can remove all notes and erase tuplet;
//         if tuplet has multiple chords -
//             we should leave at least one note in the first chord

void minimize_off_time_error(loia::Vec<TupletInfo> &tuplets, MidiTimeline<MidiChord> &chords, loia::Vec<MidiEventId> &non_tuplets,
                             const ReducedFraction &start_bar_tick, const ReducedFraction &basic_quant) {
    for (auto it = tuplets.begin(); it != tuplets.end();) {
        TupletInfo &tuplet_info = *it;
        const auto first_chord = tuplet_info.chords.begin();
        if (first_chord == tuplet_info.chords.end() || tuplet_info.first_chord_index != 0) {
            ++it;
            continue;
        }
        const MidiEventId first_chord_id = first_chord->second;
        const auto orig_on_time = chords.tick(first_chord_id);
        auto on_time = orig_on_time;
        if (on_time < start_bar_tick) {
            on_time = start_bar_tick;
        }
        MidiChord &midi_chord = chords.event(first_chord_id);
        auto &notes = midi_chord.notes;

        loia::Vec<int> removed_indexes;
        loia::Vec<int> leaved_indexes;
        const auto tuplet_note_len = tuplet_info.len / tuplet_info.tuplet_number;

        for (int i = 0; i != notes.size(); ++i) {
            const auto &note = notes[i];
            if (note.off_time - on_time <= tuplet_info.len && note.off_time - on_time > tuplet_note_len) {
                // if note is longer than tuplet note length
                // then it's simpler to move it outside the tuplet
                // if the error is not larger than error inside tuplet
                if ((tuplet_info.chords.size() == 1 && notes.size() > (int) removed_indexes.size()) ||
                    (tuplet_info.chords.size() > 1 && notes.size() > (int) removed_indexes.size() + 1)) {
                    const auto tuplet_error = Quantize::find_off_time_tuplet_quant_error(
                        on_time, note.off_time, tuplet_info.len, tuplet_limits(tuplet_info.tuplet_number).ratio, start_bar_tick);
                    const auto regular_error = Quantize::find_off_time_quant_error(orig_on_time, note.off_time, basic_quant);

                    if (tuplet_error >= regular_error) {
                        removed_indexes.push_back(i);
                        continue;
                    }
                }
            }
            leaved_indexes.push_back(i);
        }
        if (!removed_indexes.empty()) {
            MidiChord new_tuplet_chord = midi_chord;
            new_tuplet_chord.notes.clear();
            for (int i : leaved_indexes) {
                new_tuplet_chord.notes.push_back(notes[i]);
            }

            loia::Vec<MidiNote> new_notes;
            for (int i : removed_indexes) {
                new_notes.push_back(notes[i]);
            }
            notes = new_notes;
            // force add chord to this bar, even if it has barIndex of another bar
            non_tuplets.push_back(first_chord_id);
            if (!new_tuplet_chord.notes.empty()) {
                first_chord->second = chords.insert(orig_on_time, loia::move(new_tuplet_chord));
            } else {
                tuplet_info.chords.erase(tuplet_info.chords.begin());
                if (tuplet_info.chords.empty()) {
                    it = tuplets.erase(it); // remove tuplet without chords
                    continue;
                }
            }
        }
        ++it;
    }
}

void add_chords_between_tuplet_notes(loia::Vec<TupletInfo> &tuplets, loia::Vec<MidiEventId> &non_tuplets,
                                     const MidiTimeline<MidiChord> &chords, const ReducedFraction &start_bar_tick,
                                     const ReducedFraction &basic_quant) {
    for (TupletInfo &tuplet : tuplets) {
        for (auto it = non_tuplets.begin(); it != non_tuplets.end();) {
            const MidiEventId chord_id = *it;
            const auto &on_time = chords.tick(chord_id);
            const auto &chord = chords.event(chord_id);
            const auto tuplet_interv = loia::Pair{tuplet.on_time, tuplet.on_time + tuplet.len};
            const auto chord_interv = chord_interval(chord_id, chords, basic_quant, start_bar_tick);
            if (on_time > tuplet.on_time && have_intersection(tuplet_interv, chord_interv)) {
                const auto tuplet_ratio = tuplet_limits(tuplet.tuplet_number).ratio;

                auto tuplet_error = Quantize::find_on_time_tuplet_quant_error(on_time, tuplet.len, tuplet_ratio, start_bar_tick);
                auto regular_error = Quantize::find_on_time_quant_error(on_time, chord, basic_quant);

                const auto off_time = MChord::max_note_off_time(chord.notes);
                if (off_time < tuplet.on_time + tuplet.len) {
                    tuplet_error += Quantize::find_off_time_tuplet_quant_error(on_time, off_time, tuplet.len, tuplet_ratio, start_bar_tick);
                    regular_error += Quantize::find_off_time_quant_error(on_time, off_time, basic_quant);
                }
                if (tuplet_error < regular_error) {
                    tuplet.chords.emplace(on_time, chord_id);
                    it = non_tuplets.erase(it);
                    continue;
                }
            }
            ++it;
        }
    }
}

#ifndef NDEBUG

bool do_tuplets_have_common_chords(const loia::Vec<TupletInfo> &tuplets) {
    if (tuplets.empty()) {
        return false;
    }
    loia::HashSet<MidiEventId> chords_i;
    for (const auto &tuplet : tuplets) {
        for (const auto &chord : tuplet.chords) {
            if (chords_i.find(chord.second) != chords_i.end()) {
                return true;
            }
            chords_i.insert(chord.second);
        }
    }
    return false;
}

// check - do all tuplets have references from some chords

bool check_tuplets_for_existence(const MidiTimeline<MidiChord> &chords, const MidiTimeline<TupletData> &tuplet_events) {
    // check - do all tuplets have references from some chords
    for (const auto entry : chords.entries()) {
        const MidiChord &c = entry.event;
        if (c.is_in_tuplet && !tuplet_events.is_live(c.tuplet)) {
            LOGD() << "Chords have references to non-existing tuplets";
            return false;
        }
        for (const auto &note : c.notes) {
            if (note.is_in_tuplet && !tuplet_events.is_live(note.tuplet)) {
                LOGD() << "Notes have references to non-existing tuplets";
                return false;
            }
        }
    }
    return true;
}

// check - do all tuplets have references from some chords

bool check_for_dangling_tuplets(const MidiTimeline<MidiChord> &chords, const MidiTimeline<TupletData> &tuplet_events) {
    const ReducedFraction max_chord_length = MChord::find_max_chord_length(chords);

    for (const auto entry : tuplet_events.entries()) {
        const MidiEventId tuplet_id = entry.id;
        const auto &tuplet = entry.event;
        const auto &tuplet_tick = entry.tick;
        bool has_reference = false;
        MidiEventId chord_id = chords.lower_bound(tuplet.on_time + tuplet.len);

        if (chord_id != chords.first()) {
            chord_id = chords.prev(chord_id);
            while (chord_id && chords.tick(chord_id) + max_chord_length > tuplet_tick) {
                const MidiChord &c = chords.event(chord_id);
                if (c.is_in_tuplet && c.tuplet == tuplet_id) {
                    has_reference = true;
                    break;
                }
                for (const auto &note : c.notes) {
                    if (note.is_in_tuplet && note.tuplet == tuplet_id) {
                        has_reference = true;
                        break;
                    }
                }
                if (has_reference) {
                    break;
                }
                chord_id = chords.prev(chord_id);
            }
        }

        if (!has_reference) {
            LOGD() << "Not all tuplets have references in chords - "
                      "there are dangling tuplets";
            return false;
        }
    }
    return true;
}

// check tuplet events for uniqueness

bool check_are_tuplets_unique(const MidiTimeline<TupletData> &tuplet_events) {
    loia::BTreeSet<loia::Pair<ReducedFraction, int>> referenced_tuplets; // <onTime, voice>
    for (const auto entry : tuplet_events.entries()) {
        const auto &t = entry.event;
        const auto result = referenced_tuplets.emplace(t.on_time, t.voice);

        if (!result.second) {
            LOGD() << "Not unique tuplets in tupletEvents";
            return false;
        }
    }
    return true;
}

// check is referenced tuplet count equal to tuplet event count

bool check_for_equal_tuplet_count(const MidiTimeline<MidiChord> &chords, const MidiTimeline<TupletData> &tuplet_events) {
    loia::BTreeSet<loia::Pair<ReducedFraction, int>> referenced_tuplets; // <onTime, voice>
    for (const auto entry : chords.entries()) {
        const MidiChord &c = entry.event;
        if (c.is_in_tuplet) {
            const auto &tuplet = tuplet_events.event(c.tuplet);
            referenced_tuplets.emplace(tuplet.on_time, tuplet.voice);
        }
        for (const auto &note : c.notes) {
            if (note.is_in_tuplet) {
                const auto &tuplet = tuplet_events.event(note.tuplet);
                referenced_tuplets.emplace(tuplet.on_time, tuplet.voice);
            }
        }
    }

    if (referenced_tuplets.size() < tuplet_events.size()) {
        LOGD() << "Referenced tuplets count (" << referenced_tuplets.size() << ") < tuplet events count (" << tuplet_events.size() << ")";
    }
    if (referenced_tuplets.size() > tuplet_events.size()) {
        LOGD() << "Referenced tuplets count (" << referenced_tuplets.size() << ") > tuplet events count (" << tuplet_events.size() << ")";
    }

    return tuplet_events.size() == referenced_tuplets.size();
}

bool are_all_tuplets_referenced(const MidiTimeline<MidiChord> &chords, const MidiTimeline<TupletData> &tuplet_events) {
    if (!check_are_tuplets_unique(tuplet_events)) {
        return false;
    }
    if (!check_tuplets_for_existence(chords, tuplet_events)) {
        return false;
    }
    if (!check_for_dangling_tuplets(chords, tuplet_events)) {
        return false;
    }
    if (!check_for_equal_tuplet_count(chords, tuplet_events)) {
        return false;
    }
    return true;
}

bool are_tuplet_references_valid(const MidiTimeline<MidiChord> &chords, const MidiTimeline<TupletData> &tuplet_events) {
    for (const auto entry : chords.entries()) {
        const MidiChord &c = entry.event;
        if (c.is_in_tuplet) {
            if (!tuplet_events.is_live(c.tuplet)) {
                return false;
            }
            const auto &tuplet = tuplet_events.event(c.tuplet);
            if (tuplet.on_time < ReducedFraction(0, 1) || tuplet.len < ReducedFraction(0, 1)) {
                return false;
            }
        }
        for (const auto &note : c.notes) {
            if (note.is_in_tuplet) {
                if (!tuplet_events.is_live(note.tuplet)) {
                    return false;
                }
                const auto &tuplet = tuplet_events.event(note.tuplet);
                if (tuplet.on_time < ReducedFraction(0, 1) || tuplet.len < ReducedFraction(0, 1)) {
                    return false;
                }
            }
        }
    }
    return true;
}

bool are_tuplet_non_tuplet_chords_distinct(const loia::Vec<TupletInfo> &tuplets, const loia::Vec<MidiEventId> &non_tuplets) {
    loia::HashSet<MidiEventId> chords;
    for (const TupletInfo &tuplet : tuplets) {
        for (const auto &chord : tuplet.chords) {
            chords.insert(chord.second);
        }
    }
    for (const MidiEventId non_tuplet : non_tuplets) {
        const auto it = chords.find(non_tuplet);
        if (it != chords.end()) {
            return false;
        }
    }
    return true;
}

bool is_tuplet_range_ok(const ReducedFraction &chord_on_time, const MidiChord &c, const MidiTimeline<MidiTuplet::TupletData> &tuplets) {
    const auto found_tuplets = find_tuplets_for_time_range(c.voice, chord_on_time, ReducedFraction(0, 1), tuplets, false);
    if (c.is_in_tuplet && found_tuplets.empty()) {
        LOGD() << "Tuplet chord is actually outside tuplets, "
                  "bar number (from 1):"
               << (c.bar_index + 1);
        return false;
    }
    if (!c.is_in_tuplet && !found_tuplets.empty()) {
        // chord can touch the tuplet at the end and doesn't belong to it
        for (const MidiEventId t_id : found_tuplets) {
            const auto &t = tuplets.event(t_id);
            if (chord_on_time != t.on_time + t.len) {
                LOGD() << "Non-tuplet chord is actually inside tuplet, "
                          "bar number (from 1):"
                       << (c.bar_index + 1);
                return false;
            }
        }
    }
    for (const auto &note : c.notes) {
        const auto found_tuplets1 = find_tuplets_for_time_range(c.voice, note.off_time, ReducedFraction(0, 1), tuplets, false);
        if (note.is_in_tuplet && found_tuplets1.empty()) {
            LOGD() << "Tuplet note off time is actually outside tuplets, "
                      "bar number (from 1):"
                   << (c.bar_index + 1);
            return false;
        }
        if (!note.is_in_tuplet && !found_tuplets1.empty()) {
            // note off time can touch the tuplet
            // at the beg/end and doesn't belong to it
            for (const MidiEventId t_id : found_tuplets1) {
                const auto &t = tuplets.event(t_id);
                if (note.off_time != t.on_time && note.off_time != t.on_time + t.len) {
                    LOGD() << "Non-tuplet note off time is actually inside tuplet, "
                              "bar number (from 1):"
                           << (c.bar_index + 1);
                    return false;
                }
            }
        }
    }
    return true;
}

// should be called after quantization

bool are_tuplet_ranges_ok(const MidiTimeline<MidiChord> &chords, const MidiTimeline<TupletData> &tuplets) {
    for (const auto entry : chords.entries()) {
        if (!is_tuplet_range_ok(entry.tick, entry.event, tuplets)) {
            return false;
        }
    }
    return true;
}

bool are_all_tuplets_different(const MidiTimeline<TupletData> &tuplets) {
    loia::BTreeSet<loia::Pair<ReducedFraction, int>> tuplets_set; // <on time, voice>
    for (const auto entry : tuplets.entries()) {
        const auto result = tuplets_set.emplace(entry.tick, entry.event.voice);
        const bool is_already_in_set = !result.second;
        if (is_already_in_set) {
            return false;
        }
    }
    return true;
}

#endif

void add_tuplet_events(MidiTimeline<TupletData> &tuplet_events, MidiTimeline<MidiChord> &chords, const loia::Vec<TupletInfo> &tuplets,
                       const loia::Vec<TiedTuplet> &back_tied_tuplets) {
    for (loia::usize i = 0; i != tuplets.size(); ++i) {
        const auto &tuplet_info = tuplets[i];
        TupletData tuplet_data = {
            chords.event(tuplet_info.chords.begin()->second).voice, tuplet_info.on_time, tuplet_info.len, tuplet_info.tuplet_number, {}};

        const MidiEventId tuplet_id = tuplet_events.insert(tuplet_data.on_time, loia::move(tuplet_data));
        for (const auto &chord : tuplet_info.chords) {
            MidiChord &midi_chord = chords.event(chord.second);
            midi_chord.tuplet = tuplet_id;

            LOIA_DEBUG_ASSERT(!midi_chord.is_in_tuplet);

            midi_chord.is_in_tuplet = true;
        }

        for (const TiedTuplet &tied_tuplet : back_tied_tuplets) {
            if (tied_tuplet.tuplet_id == tuplet_info.id) {
                MidiChord &midi_chord = chords.event(tied_tuplet.chord);

#ifndef NDEBUG
                loia::String message = "Tied tuplet and tied chord have different voices, "
                                       "tuplet voice = ";
                message += muse::text_ops::number(tied_tuplet.voice) + ", chord voice = ";
                message += muse::text_ops::number(midi_chord.voice) + ", bar number (from 1) = ";
                message += muse::text_ops::number(midi_chord.bar_index + 1);
                LOIA_DEBUG_ASSERT(tied_tuplet.voice == midi_chord.voice);
#endif

                for (int j : tied_tuplet.tied_note_indexes) {
                    midi_chord.notes[j].tuplet = tuplet_id;
                    midi_chord.notes[j].is_in_tuplet = true;
                }
                break;
            }
        }

        for (const auto &chord : tuplet_info.chords) {
            MidiChord &midi_chord = chords.event(chord.second);
            for (auto &note : midi_chord.notes) {
                if (note.off_time <= tuplet_info.on_time + tuplet_info.len) {
                    LOIA_DEBUG_ASSERT(!note.is_in_tuplet);

                    note.tuplet = tuplet_id;
                    note.is_in_tuplet = true;
                }
            }
        }
    }
}

void mark_staccato_tuplet_notes(loia::Vec<TupletInfo> &tuplets, MidiTimeline<MidiChord> &chords) {
    for (auto &tuplet : tuplets) {
        for (const auto &staccato : tuplet.staccato_chords) {
            const auto it = tuplet.chords.find(staccato.first);
            if (it != tuplet.chords.end()) {
                MidiChord &midi_chord = chords.event(it->second);
                midi_chord.notes[staccato.second].staccato = true;
            }
        }
        tuplet.staccato_chords.clear();
    }
}

// if notes with staccato were in tuplets previously - remove staccato

void clean_staccato_of_non_tuplets(loia::Vec<MidiEventId> &non_tuplets, MidiTimeline<MidiChord> &chords) {
    for (const MidiEventId non_tuplet : non_tuplets) {
        for (auto &note : chords.event(non_tuplet).notes) {
            if (note.staccato) {
                note.staccato = false;
            }
        }
    }
}

// chord on time shouldn't go before previous chord on time or after next chord on time
// this function finds such on time value between previous and next chords

ReducedFraction find_on_time_between_chords(MidiEventId target_chord_id, const MidiTimeline<MidiChord> &chords,
                                            const ReducedFraction &basic_quant, const ReducedFraction &bar_start) {
    ReducedFraction on_time(-1, 1);
    auto quant = basic_quant;

    const auto &target_tick = chords.tick(target_chord_id);
    const int target_voice = chords.event(target_chord_id).voice;
    MidiEventId chord_id;

    for (const auto entry : chords.entries_at(target_tick)) {
        if (entry.event.voice == target_voice) {
            chord_id = entry.id;
            break;
        }
    }

    LOIA_DEBUG_ASSERT(chord_id.valid());

    if (chords.tick(chord_id) < bar_start) {
        return bar_start;
    }

    // chords with equal voices here can have equal on time values
    // so skip such chords
    const int voice = chords.event(chord_id).voice;
    while (true) {
        on_time = Quantize::find_min_quantized_on_time(chords.tick(chord_id), chords.event(chord_id), quant);
        bool changed = false;

        if (chord_id != chords.first()) {
            MidiEventId it = chords.prev(chord_id);
            while (it) {
                if (chords.tick(it) < target_tick && chords.event(it).voice == voice) {
                    const auto prev_chord_on_time = Quantize::find_min_quantized_on_time(chords.tick(it), chords.event(it), quant);
                    if (on_time < prev_chord_on_time) {
                        LOIA_DEBUG_ASSERT(quant >= MChord::min_allowed_duration() * 2);

                        quant /= 2;
                        changed = true;
                    }
                    break;
                }
                if (chords.tick(it) < target_tick - basic_quant * 2) {
                    break;
                }
                it = chords.prev(it);
            }
        }

        if (!changed) {
            for (const auto entry : chords.entries(chords.next(chord_id))) {
                if (entry.tick >= target_tick + basic_quant * 2) {
                    break;
                }
                if (entry.tick == target_tick || entry.event.voice != voice) {
                    continue;
                }
                const auto next_chord_on_time = Quantize::find_min_quantized_on_time(entry.tick, entry.event, quant);
                if (on_time > next_chord_on_time) {
                    LOIA_DEBUG_ASSERT(quant >= MChord::min_allowed_duration() * 2);

                    quant /= 2;
                    changed = true;
                }
                break;
            }
        }

        if (!changed) {
            break;
        }
    }

    LOIA_DEBUG_ASSERT(on_time != ReducedFraction(-1, 1));

    return on_time;
}

ReducedFraction find_prev_bar_start(const ReducedFraction &bar_start, const ReducedFraction &bar_len) {
    auto prev_bar_start = bar_start - bar_len;
    if (prev_bar_start < ReducedFraction(0, 1)) {
        prev_bar_start = ReducedFraction(0, 1);
    }
    return prev_bar_start;
}

void set_bar_indexes_of_next_bar_chords(loia::Vec<TupletInfo> &tuplets, loia::Vec<MidiEventId> &non_tuplets,
                                        MidiTimeline<MidiChord> &chords, int bar_index) {
    for (auto &tuplet : tuplets) {
        for (const auto &chord : tuplet.chords) {
            if (chords.event(chord.second).bar_index > bar_index) {
                chords.event(chord.second).bar_index = bar_index;
            }
        }
    }
    for (const MidiEventId chord_id : non_tuplets) {
        if (chords.event(chord_id).bar_index > bar_index) {
            chords.event(chord_id).bar_index = bar_index;
        }
    }
}

// indexes of each new bar should be -1 except possibly chords at the end of prev bar

void find_tuplets(MidiEventId start_bar_chord_id, MidiEventId end_bar_chord_id, MidiTimeline<MidiChord> &chords,
                  const ReducedFraction &basic_quant, MidiTimeline<TupletData> &tuplet_events, const engraving::TimeSigMap *sigmap,
                  int bar_index) {
    if (chords.empty() || start_bar_chord_id == end_bar_chord_id) {
        return;
    }

    const auto &opers = midi_import_operations.data()->track_opers;
    const int current_track = midi_import_operations.current_track();
    if (!opers.search_tuplets.value(current_track)) {
        return;
    }

    const int start_bar_idx = chords.event(start_bar_chord_id).bar_index;
    const auto start_bar_tick = ReducedFraction::from_ticks(sigmap->bar2tick(start_bar_idx, 0));
    const auto end_bar_tick = ReducedFraction::from_ticks(sigmap->bar2tick(start_bar_idx + 1, 0));

    const auto bar_fraction = ReducedFraction(sigmap->timesig(start_bar_tick.ticks()).timesig());
    loia::Vec<TupletInfo> tuplets =
        detect_tuplets(start_bar_chord_id, end_bar_chord_id, start_bar_tick, bar_fraction, chords, basic_quant, bar_index);
    if (tuplets.empty()) {
        return;
    }

    filter_tuplets(tuplets, chords, basic_quant);
    // later notes will be sorted and their indexes become invalid
    // so assign staccato information to notes now
    if (opers.simplify_durations.value(current_track)) {
        mark_staccato_tuplet_notes(tuplets, chords);
    }

    auto non_tuplets = find_non_tuplet_chords(tuplets, chords, start_bar_chord_id, end_bar_chord_id);
    add_chords_between_tuplet_notes(tuplets, non_tuplets, chords, start_bar_tick, basic_quant);
    sort_notes_by_pitch(chords, start_bar_chord_id, end_bar_chord_id);
    sort_tuplets_by_average_pitch(tuplets, chords);

    if (tuplet_voice_limit() > 1) {
        split_first_tuplet_chords(tuplets, chords);
        minimize_off_time_error(tuplets, chords, non_tuplets, start_bar_tick, basic_quant);
    }

    if (opers.simplify_durations.value(current_track)) {
        clean_staccato_of_non_tuplets(non_tuplets, chords);
    }
#ifndef NDEBUG
    LOIA_DEBUG_ASSERT(!do_tuplets_have_common_chords(tuplets));
#endif
    const auto prev_bar_start = find_prev_bar_start(start_bar_tick, end_bar_tick - start_bar_tick);
    auto back_tied_tuplets =
        find_back_tied_tuplets(chords, tuplets, prev_bar_start, start_bar_tick, basic_quant, chords.event(start_bar_chord_id).bar_index);
    // backTiedTuplets can be changed here (incompatible are removed)
    assign_voices(tuplets, non_tuplets, back_tied_tuplets, chords, basic_quant, start_bar_tick, bar_index);
#ifndef NDEBUG
    LOIA_DEBUG_ASSERT(are_tuplet_non_tuplet_chords_distinct(tuplets, non_tuplets));
#endif
    add_tuplet_events(tuplet_events, chords, tuplets, back_tied_tuplets);
    set_bar_indexes_of_next_bar_chords(tuplets, non_tuplets, chords, bar_index);
}

void set_all_tuplet_off_times(MidiTimeline<TupletData> &tuplet_events, MidiTimeline<MidiChord> &chords,
                              const engraving::TimeSigMap *sigmap) {
    for (auto entry : chords.entries()) {
        MidiChord &chord = entry.event;
        for (MidiNote &note : chord.notes) {
            if (note.is_in_tuplet) {
                continue;
            }
            const auto bar_end = ReducedFraction::from_ticks(sigmap->bar2tick(chord.bar_index + 1, 0));
            if (note.off_time > bar_end) {
                const MidiEventId tuplet_id = find_tuplet_containing_time(chord.voice, note.off_time, tuplet_events, true);
                if (tuplet_id) {
                    note.is_in_tuplet = true;
                    note.tuplet = tuplet_id;
                }
            }
        }
    }
}

void find_all_tuplets(MidiTimeline<TupletData> &tuplets, MidiTimeline<MidiChord> &chords, const engraving::TimeSigMap *sigmap,
                      const ReducedFraction &basic_quant) {
    if (chords.empty()) {
        return;
    }
#ifndef NDEBUG
    LOIA_DEBUG_ASSERT(MChord::are_notes_long_enough(chords));
    LOIA_DEBUG_ASSERT(MChord::are_bar_indexes_set(chords));
    LOIA_DEBUG_ASSERT(MChord::are_bar_indexes_successive(chords));
#endif
    {
        MidiEventId start_bar_id = chords.first();
        for (MidiEventId end_bar_id = chords.next(start_bar_id); end_bar_id; end_bar_id = chords.next(end_bar_id)) {
            LOIA_DEBUG_ASSERT(chords.event(end_bar_id).bar_index >= chords.event(start_bar_id).bar_index);

            const int current_bar_index = chords.event(start_bar_id).bar_index;
            if (chords.event(end_bar_id).bar_index > current_bar_index) {
                const loia::usize old_tuplet_count = tuplets.size();
                find_tuplets(start_bar_id, end_bar_id, chords, basic_quant, tuplets, sigmap, current_bar_index);

                LOIA_DEBUG_ASSERT(tuplets.size() >= old_tuplet_count);

                if (tuplets.size() > old_tuplet_count) { // new tuplets were found
                                                         // chords at the end of the current bar
                                                         // may have changed bar index - from next bar to the current bar
                                                         // because they were included in tuplets
#ifndef NDEBUG
                    bool next_bar_found = false;
#endif
                    const auto end_bar_tick = ReducedFraction::from_ticks(sigmap->bar2tick(current_bar_index + 1, 0));
                    for (MidiEventId it = end_bar_id; it && chords.tick(it) < end_bar_tick; it = chords.next(it)) {
                        if (chords.event(it).bar_index == current_bar_index) {
#ifndef NDEBUG
                            LOIA_DEBUG_ASSERT(!next_bar_found);
#endif
                            LOIA_DEBUG_ASSERT(end_bar_id.valid());

                            end_bar_id = chords.next(end_bar_id);
                        }
#ifndef NDEBUG
                        if (chords.event(it).bar_index > current_bar_index) {
                            next_bar_found = true;
                        }
#endif
                    }
                }

                start_bar_id = end_bar_id;
                if (!end_bar_id) {
                    break;
                }
            }
        }
        // handle the last bar containing chords
        if (start_bar_id) {
            find_tuplets(start_bar_id, MidiEventId{}, chords, basic_quant, tuplets, sigmap, chords.event(start_bar_id).bar_index);
        }
    }
    // check if there are not detected off times inside tuplets
    set_all_tuplet_off_times(tuplets, chords, sigmap);
#ifndef NDEBUG
    LOIA_DEBUG_ASSERT(are_all_tuplets_referenced(chords, tuplets));
    LOIA_DEBUG_ASSERT(MChord::are_notes_long_enough(chords));
    LOIA_DEBUG_ASSERT(are_all_tuplets_different(tuplets));
#endif
}
}} // namespace mu::iex::midi::MidiTuplet
