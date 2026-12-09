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
#include "importmidi_beat.h"

#include "thirdparty/beatroot/BeatTracker.h"
#include <loia/btree.h>
#include <loia/limits.h>
#include <loia/math.h>
#include <loia/span.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "engraving/dom/mscore.h"
#include "engraving/dom/sig.h"
#include "importmidi_chord.h"
#include "importmidi_fraction.h"
#include "importmidi_inner.h"
#include "importmidi_meter.h"
#include "importmidi_operations.h"
#include "importmidi_quant.h"
#include "importmidi_tempo.h"
#include "importmidi_timeline.h"

namespace mu::iex::midi { namespace MidiBeat {
int beats_in_bar(const ReducedFraction &bar_fraction) {
    const auto beat_len = Meter::beat_length(bar_fraction);
    const auto div = bar_fraction / beat_len;
    return div.numerator() / div.denominator();
}

double find_chord_salience1(const ReducedFraction &on_time, const MidiChord &chord, double ticks_per_sec) {
    ReducedFraction duration(0, 1);
    int pitch = loia::max_value<int>();
    int velocity = 0;

    for (const MidiNote &note : chord.notes) {
        if (note.off_time - on_time > duration) {
            duration = note.off_time - on_time;
        }
        if (note.pitch < pitch) {
            pitch = note.pitch;
        }
        velocity += note.velo;
    }
    const double duration_in_seconds = duration.ticks() / ticks_per_sec;

    const double c4 = 84;
    const int pmin = 48;
    const int pmax = 72;

    if (pitch < pmin) {
        pitch = pmin;
    } else if (pitch > pmax) {
        pitch = pmax;
    }

    if (velocity <= 0) {
        velocity = 1;
    }

    return duration_in_seconds * (c4 - pitch) * loia::log(velocity);
}

double find_chord_salience2(const ReducedFraction &, const MidiChord &chord, double) {
    int velocity = 0;
    for (const MidiNote &note : chord.notes) {
        velocity += note.velo;
    }
    if (velocity <= 0) {
        velocity = 1;
    }

    return velocity;
}

::EventList prepare_chord_events(const MidiTimeline<MidiChord> &chords,
                                 double (*find_chord_salience)(const ReducedFraction &, const MidiChord &, double), double ticks_per_sec) {
    ::EventList events;
    double min_salience = loia::max_value<double>();
    for (const auto entry : chords.entries()) {
        const auto &on_time = entry.tick;
        const auto &chord = entry.event;
        ::Event e;
        e.time = on_time.ticks() / ticks_per_sec;
        e.salience = find_chord_salience(on_time, chord, ticks_per_sec);
        if (e.salience < min_salience) {
            min_salience = e.salience;
        }
        events.push_back(e);
    }
    // all saliences should be non-negative
    if (min_salience < 0) {
        for (auto &e : events) {
            e.salience -= min_salience;
        }
    }

    return events;
}

ReducedFraction find_last_chord_tick(const MidiTimeline<MidiChord> &chords) {
    ReducedFraction last_off_time(0, 1);
    for (const auto entry : chords.entries()) {
        for (const auto &note : entry.event.notes) {
            if (note.off_time > last_off_time) {
                last_off_time = note.off_time;
            }
        }
    }
    return last_off_time;
}

// first beat time can be larger than first chord onTime
// so insert additional beats at the beginning to cover all chords

void add_first_beats(loia::BTreeSet<ReducedFraction> &beat_set, const ReducedFraction &first_tick, int beats_in_bar,
                     int &added_beat_count) {
    if (beat_set.empty()) {
        return;
    }

    added_beat_count = 0;
    auto first_beat = *beat_set.begin();
    if (first_tick < first_beat) {
        if (beat_set.size() > 1) {
            auto next_it = beat_set.begin();
            ++next_it;
            const auto beat_len = *next_it - first_beat;
            do {
                first_beat -= beat_len;
                beat_set.insert(first_beat);
                ++added_beat_count;
            } while (first_beat > first_tick || added_beat_count % beats_in_bar);
        }
    }
}

// last beat time can be smaller than the last chord onTime
// so insert additional beats at the end to cover all chords

void add_last_beats(loia::BTreeSet<ReducedFraction> &beat_set, const ReducedFraction &last_tick, int beats_in_bar, int &added_beat_count) {
    if (beat_set.empty()) {
        return;
    }

    added_beat_count = 0;
    // theoretically it's possible that every chord have off time
    // at the end of the piece - so check all chords for max off time
    auto last_it = beat_set.end();
    --last_it;
    auto last_beat = *last_it;
    if (last_tick > last_beat) {
        if (beat_set.size() > 1) {
            --last_it;
            const auto beat_len = last_beat - *last_it;
            do {
                last_beat += beat_len;
                beat_set.insert(last_beat);
                ++added_beat_count;
            } while (last_beat < last_tick || added_beat_count % beats_in_bar);
        }
    }
}

MidiOperations::HumanBeatData prepare_human_beat_data(loia::Span<const double> beat_times, const MidiTimeline<MidiChord> &chords,
                                                      double ticks_per_sec, int beats_in_bar) {
    MidiOperations::HumanBeatData beat_data;
    if (chords.empty()) {
        return beat_data;
    }

    for (const auto &beat_time : beat_times) {
        beat_data.beat_set.insert(MidiTempo::time2_tick(beat_time, ticks_per_sec));
    }

    beat_data.first_chord_tick = chords.tick(chords.first());
    beat_data.last_chord_tick = find_last_chord_tick(chords);

    add_first_beats(beat_data.beat_set, beat_data.first_chord_tick, beats_in_bar, beat_data.added_first_beats);
    add_last_beats(beat_data.beat_set, beat_data.last_chord_tick, beats_in_bar, beat_data.added_last_beats);

    return beat_data;
}

double find_match_rank(const loia::BTreeSet<ReducedFraction> &beat_set, const ::EventList &events, const loia::Vec<int> &levels,
                       int beats_in_bar, double ticks_per_sec) {
    loia::BTreeMap<ReducedFraction, double> saliences;
    for (const auto &e : events) {
        saliences.emplace(MidiTempo::time2_tick(e.time, ticks_per_sec), e.salience);
    }
    loia::Vec<ReducedFraction> beats_of_bar;
    double match_frac = 0;
    int match_count = 0;
    int beat_count = 0;

    for (const auto &beat : beat_set) {
        beats_of_bar.push_back(beat);
        ++beat_count;
        if (beat_count == beats_in_bar) {
            beat_count = 0;
            int relation_count = 0;
            int relation_matches = 0;
            for (loia::usize i = 0; i != beats_of_bar.size() - 1; ++i) {
                const auto s1 = saliences.find(beats_of_bar[i]);
                for (loia::usize j = i + 1; j != beats_of_bar.size(); ++j) {
                    ++relation_count; // before s1 search check
                    if (s1 == saliences.end()) {
                        continue;
                    }
                    const auto s2 = saliences.find(beats_of_bar[j]);
                    if (s2 == saliences.end()) {
                        continue;
                    }
                    if ((s1->second < s2->second) == (levels[i] < levels[j])) {
                        ++relation_matches;
                    }
                }
            }
            if (relation_count) {
                match_frac += relation_matches * 1.0 / relation_count;
                ++match_count;
            }
            beats_of_bar.clear();
        }
    }
    if (match_count) {
        match_frac /= match_count;
    }

    return match_frac;
}

void remove_every2nd_beat(loia::BTreeSet<ReducedFraction> &beat_set) {
    if (beat_set.size() < 2) {
        return;
    }
    loia::BTreeSet<ReducedFraction> retained;
    for (auto it = beat_set.begin(); it != beat_set.end();) {
        retained.insert(*it++);
        if (it == beat_set.end()) {
            break;
        }
        ++it;
    }
    if (beat_set.size() % 2 == 0) {
        const auto last = *retained.rbegin();
        auto spacing = (*beat_set.rbegin() - last) * 2;
        if (retained.size() > 1) {
            auto rit = retained.rbegin();
            ++rit;
            spacing = last - *rit;
        }
        retained.insert(last + spacing);
    }
    beat_set.swap(retained);
}

// we can use ReducedFraction for time signature (bar fraction)
// because it reduces itself only if numerator or denominator
// is greater than some big number (see ReducedFraction class definition)

loia::Vec<ReducedFraction> find_time_signatures(const ReducedFraction &time_sig_from_midi_file) {
    loia::Vec<ReducedFraction> fractions = loia::Vec<ReducedFraction>::of(ReducedFraction(4, 4), ReducedFraction(3, 4));
    bool match = false;
    for (const ReducedFraction &f : fractions) {
        if (f.is_identical_to(time_sig_from_midi_file)) {
            match = true;
            break;
        }
    }
    if (!match) { // some special time sig in MIDI file - use only it
        fractions.clear();
        fractions.push_back(time_sig_from_midi_file);
    }
    return fractions;
}

void set_time_sig(engraving::TimeSigMap *sigmap, const ReducedFraction &time_sig) {
    sigmap->clear();
    sigmap->add(0, time_sig.fraction());
}

void find_beat_locations(const MidiTimeline<MidiChord> &all_chords, engraving::TimeSigMap *sigmap, double ticks_per_sec) {
    const loia::usize min_beat_count = 8;
    const auto bar_fractions = find_time_signatures(ReducedFraction(sigmap->timesig(0).timesig()));
    using SalienceFn = double (*)(const ReducedFraction &, const MidiChord &, double);
    const auto salience_funcs = loia::Vec<SalienceFn>::of(find_chord_salience1, find_chord_salience2);

    struct DoubleGreater {
        bool operator()(double a, double b) const noexcept { return a > b; }
    };

    // <match rank, beat data, comparator>
    loia::BTreeMap<double, MidiOperations::HumanBeatData, DoubleGreater> beat_results;

    for (const auto &func : salience_funcs) {
        const auto events = prepare_chord_events(all_chords, func, ticks_per_sec);
        const auto beat_times = BeatTracker::beatTrack(events);
        if (beat_times.size() <= min_beat_count) {
            continue;
        }

        for (const ReducedFraction &bar_fraction : bar_fractions) {
            const auto beat_len = Meter::beat_length(bar_fraction);
            const auto div = bar_fraction / beat_len;
            const int beats_in_bar = div.numerator() / div.denominator();

            const auto divs_info = loia::Vec<Meter::DivisionInfo>::of(Meter::metric_divisions_of_bar(bar_fraction));
            const auto levels = Meter::metric_levels_of_bar(bar_fraction, divs_info, beat_len);

            LOIA_DEBUG_ASSERT((int) levels.size() == beats_in_bar);

            // beat set - first case
            MidiOperations::HumanBeatData beat_data = prepare_human_beat_data(
                loia::Span<const double>(beat_times.data(), beat_times.size()), all_chords, ticks_per_sec, beats_in_bar);
            beat_data.time_sig = bar_fraction;
            const double match_rank = find_match_rank(beat_data.beat_set, events, levels, beats_in_bar, ticks_per_sec);
            beat_results.emplace(match_rank, beat_data);
        }
    }

    auto *data = midi_import_operations.data();
    if (!beat_results.empty()) {
        const MidiOperations::HumanBeatData &beat_data = beat_results.begin()->second;
        set_time_sig(sigmap, beat_data.time_sig);
        data->human_beat_data = beat_data;
        data->track_opers.measure_count2x_less.set_default_value(beat_data.measure_count2x_less);
        data->track_opers.time_sig_numerator.set_default_value(Meter::fraction_numerator_to_user_value(beat_data.time_sig.numerator()));
        data->track_opers.time_sig_denominator.set_default_value(
            Meter::fraction_denominator_to_user_value(beat_data.time_sig.denominator()));
    } else {
        const auto current_time_sig = ReducedFraction(sigmap->timesig(0).timesig());
        data->track_opers.time_sig_numerator.set_default_value(Meter::fraction_numerator_to_user_value(current_time_sig.numerator()));
        data->track_opers.time_sig_denominator.set_default_value(Meter::fraction_denominator_to_user_value(current_time_sig.denominator()));
    }
}

void scale_off_times(loia::Vec<MidiNote> &notes, const loia::BTreeSet<ReducedFraction> &beats,
                     const loia::BTreeSet<ReducedFraction>::const_iterator &on_time_beat_end_it,
                     const ReducedFraction &new_on_time_beat_start, const ReducedFraction &new_beat_len) {
    for (auto &note : notes) {
        int beat_count = 0; // beat count between note on time and off time

        LOIA_DEBUG_ASSERT(on_time_beat_end_it != beats.begin());

        auto prev_it = on_time_beat_end_it;
        --prev_it;
        auto b_start = *prev_it;
        for (auto bit = on_time_beat_end_it; bit != beats.end(); ++bit) {
            const auto &b_end = *bit;

            LOIA_DEBUG_ASSERT(b_end > b_start);

            if (note.off_time >= b_start && note.off_time < b_end) {
                const auto scale = new_beat_len / (b_end - b_start);
                auto new_off_time_in_beat = (note.off_time - b_start) * scale;
                new_off_time_in_beat = Quantize::quantize_value(new_off_time_in_beat, MChord::min_allowed_duration());
                const auto desired_beat_start = new_on_time_beat_start + new_beat_len * beat_count;
                note.off_time = desired_beat_start + new_off_time_in_beat;
                break;
            }

            b_start = b_end;
            ++beat_count;
        }
    }
}

void adjust_chords_to_beats(loia::BTreeMultiMap<int, MTrack> &tracks) {
    const auto &opers = midi_import_operations;
    loia::BTreeSet<ReducedFraction> beats = opers.data()->human_beat_data.beat_set; // copy
    if (beats.empty()) {
        return;
    }

    if (opers.data()->track_opers.is_human_performance.value()) {
        if (opers.data()->track_opers.measure_count2x_less.value()) {
            remove_every2nd_beat(beats);
        }

        LOIA_DEBUG_ASSERT(beats.size() > 1);

        const auto new_beat_len = ReducedFraction::from_ticks(engraving::Constants::division);

        for (auto track_it = tracks.begin(); track_it != tracks.end(); ++track_it) {
            auto &chords = track_it->second.chords;
            if (chords.empty()) {
                continue;
            }
            // do chord alignment according to recognized beats
            MidiTimeline<MidiChord> new_chords;
            MidiEventId chord_id = chords.first();
            auto it = beats.begin();
            auto beat_start = *it;
            auto new_beat_start = ReducedFraction(0, 1);

            for (++it; it != beats.end(); ++it) {
                const auto &beat_end = *it;

                LOIA_DEBUG_ASSERT(beat_end > beat_start);

                const auto scale = new_beat_len / (beat_end - beat_start);

                for (; chord_id && chords.tick(chord_id) < beat_end; chord_id = chords.next(chord_id)) {
                    auto new_on_time_in_beat = (chords.tick(chord_id) - beat_start) * scale;
                    // quantize to prevent ReducedFraction overflow
                    new_on_time_in_beat = Quantize::quantize_value(new_on_time_in_beat, MChord::min_allowed_duration());
                    MidiChord &chord = chords.event(chord_id);
                    scale_off_times(chord.notes, beats, it, new_beat_start, new_beat_len);
                    const auto new_on_time = new_beat_start + new_on_time_in_beat;
                    for (auto &note : chord.notes) {
                        if (note.off_time - new_on_time < MChord::min_allowed_duration()) {
                            note.off_time = new_on_time + MChord::min_allowed_duration();
                        }
                    }
                    new_chords.insert(new_on_time, chord);
                }

                if (!chord_id) {
                    break;
                }

                beat_start = beat_end;
                new_beat_start += new_beat_len;
            }

            loia::swap(chords, new_chords);
#ifndef NDEBUG
            LOIA_DEBUG_ASSERT(MChord::are_notes_long_enough(chords));
#endif
        }
    }
}

void update_first_last_beats(MidiOperations::HumanBeatData &beat_data, const ReducedFraction &time_sig) {
    for (int i = 0; i != beat_data.added_first_beats; ++i) {
        LOIA_DEBUG_ASSERT(!beat_data.beat_set.empty());

        beat_data.beat_set.erase(beat_data.beat_set.begin());
    }
    for (int i = 0; i != beat_data.added_last_beats; ++i) {
        LOIA_DEBUG_ASSERT(!beat_data.beat_set.empty());

        auto last_it = beat_data.beat_set.end();
        --last_it;
        beat_data.beat_set.erase(last_it);
    }

    const int beats_in_bar = MidiBeat::beats_in_bar(time_sig);

    MidiBeat::add_first_beats(beat_data.beat_set, beat_data.first_chord_tick, beats_in_bar, beat_data.added_first_beats);
    MidiBeat::add_last_beats(beat_data.beat_set, beat_data.last_chord_tick, beats_in_bar, beat_data.added_last_beats);
}

void set_time_signature(engraving::TimeSigMap *sigmap) {
    auto *data = midi_import_operations.data();
    const loia::BTreeSet<ReducedFraction> &beats = data->human_beat_data.beat_set;
    if (beats.empty()) {
        return; // don't set time sig for non-human performed MIDI files
    }
    const auto time_sig =
        Meter::user_time_sig_to_fraction(data->track_opers.time_sig_numerator.value(), data->track_opers.time_sig_denominator.value());
    set_time_sig(sigmap, time_sig);
    update_first_last_beats(data->human_beat_data, time_sig);
}
}} // namespace mu::iex::midi::MidiBeat
