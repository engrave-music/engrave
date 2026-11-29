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
#include "importmidi_quant.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <vector>

#include "engraving/dom/mscore.h"
#include "engraving/dom/sig.h"
#include "global/btree.h"
#include "global/hashmap.h"
#include "importmidi_beat.h"
#include "importmidi_chord.h"
#include "importmidi_fraction.h"
#include "importmidi_inner.h"
#include "importmidi_meter.h"
#include "importmidi_operations.h"
#include "importmidi_tempo.h"
#include "importmidi_timeline.h"
#include "importmidi_tuplet.h"
#include "importmidi_voice.h"
#include "log.h"

using namespace mu::engraving;

namespace mu::iex::midi { namespace Quantize {
ReducedFraction quant_value_to_fraction(MidiOperations::QuantValue quant_value) {
    const auto division = ReducedFraction::from_ticks(Constants::division);
    ReducedFraction fraction;

    switch (quant_value) {
        case MidiOperations::QuantValue::Q_4: fraction = division; break;
        case MidiOperations::QuantValue::Q_8: fraction = division / 2; break;
        case MidiOperations::QuantValue::Q_16: fraction = division / 4; break;
        case MidiOperations::QuantValue::Q_32: fraction = division / 8; break;
        case MidiOperations::QuantValue::Q_64: fraction = division / 16; break;
        case MidiOperations::QuantValue::Q_128: fraction = division / 32; break;
        case MidiOperations::QuantValue::Q_256: fraction = division / 64; break;
        case MidiOperations::QuantValue::Q_512: fraction = division / 128; break;
        case MidiOperations::QuantValue::Q_1024: fraction = division / 256; break;
        default: assert(false); break;
    }

    return fraction;
}

MidiOperations::QuantValue fraction_to_quant_value(const ReducedFraction &fraction) {
    const auto division = ReducedFraction::from_ticks(Constants::division);
    MidiOperations::QuantValue quant_value = MidiOperations::QuantValue::Q_4;

    if (fraction == division) {
        quant_value = MidiOperations::QuantValue::Q_4;
    } else if (fraction == division / 2) {
        quant_value = MidiOperations::QuantValue::Q_8;
    } else if (fraction == division / 4) {
        quant_value = MidiOperations::QuantValue::Q_16;
    } else if (fraction == division / 8) {
        quant_value = MidiOperations::QuantValue::Q_32;
    } else if (fraction == division / 16) {
        quant_value = MidiOperations::QuantValue::Q_64;
    } else if (fraction == division / 32) {
        quant_value = MidiOperations::QuantValue::Q_128;
    } else if (fraction == division / 64) {
        quant_value = MidiOperations::QuantValue::Q_256;
    } else if (fraction == division / 128) {
        quant_value = MidiOperations::QuantValue::Q_512;
    } else if (fraction == division / 256) {
        quant_value = MidiOperations::QuantValue::Q_1024;
    } else {
        LOGD("Unknown quant fraction %d/%d in division %d/%d.", fraction.numerator(), fraction.denominator(), division.numerator(),
             division.denominator());
        quant_value = MidiOperations::QuantValue::Q_INVALID;
    }

    return quant_value;
}

MidiOperations::QuantValue default_quant_value_from_preferences() {
    // The engine has no MIDI import preferences: the upstream default, a 16th.
    int ticks = Constants::division / 4;
    const auto fraction = ReducedFraction::from_ticks(ticks);
    MidiOperations::QuantValue quant_value = fraction_to_quant_value(fraction);
    if (quant_value == MidiOperations::QuantValue::Q_INVALID) {
        LOGD("Unknown shortestNote value %d in preferences, defaulting to 16th.", ticks);
        quant_value = MidiOperations::QuantValue::Q_16;
    }
    return quant_value;
}

ReducedFraction shortest_quantized_note_in_range(const MidiTimeline<MidiChord> &chords, MidiEventId beg, MidiEventId end) {
    const auto division = ReducedFraction::from_ticks(Constants::division);
    auto min_duration = division;
    for (MidiEventId it = beg; it != end; it = chords.next(it)) {
        const auto &on_time = chords.tick(it);
        for (const auto &note : chords.event(it).notes) {
            if (note.off_time - on_time < min_duration) {
                min_duration = note.off_time - on_time;
            }
        }
    }
    const auto min_allowed_duration = MChord::min_allowed_duration();
    auto shortest = division;
    for (; shortest > min_allowed_duration; shortest /= 2) {
        if (shortest <= min_duration) {
            break;
        }
    }
    return shortest;
}

ReducedFraction reduce_quant_if_dotted_note(const ReducedFraction &note_len, const ReducedFraction &raster) {
    auto new_raster = raster;
    const auto div = note_len / raster;
    const double ratio = div.to_double();
    if (ratio > 1.45 && ratio < 1.55) { // 1.5: dotted note that is larger than quantization value
        new_raster /= 2;                // reduce quantization error for dotted notes
    }
    return new_raster;
}

ReducedFraction quantize_value(const ReducedFraction &value, const ReducedFraction &quant) {
    const auto value_reduced = value.reduced();
    const auto raster_reduced = quant.reduced();
    int val_num = value_reduced.numerator() * raster_reduced.denominator();
    const int rast_num = raster_reduced.numerator() * value_reduced.denominator();
    const int common_den = value_reduced.denominator() * raster_reduced.denominator();
    val_num = ((val_num + rast_num / 2) / rast_num) * rast_num;
    return ReducedFraction(val_num, common_den).reduced();
}

ReducedFraction quant_for_len(const ReducedFraction &note_len, const ReducedFraction &basic_quant) {
    auto quant = basic_quant;
    while (quant > note_len && quant >= MChord::min_allowed_duration() * 2) {
        quant /= 2;
    }

    if (quant >= MChord::min_allowed_duration() * 2) {
        quant = reduce_quant_if_dotted_note(note_len, quant);
    }

    return quant;
}

ReducedFraction quant_for_tuplet(const ReducedFraction &tuplet_len, const ReducedFraction &tuplet_ratio) {
    const auto quant = tuplet_len / tuplet_ratio.numerator();

    assert(quant >= MChord::min_allowed_duration());

    if (quant >= MChord::min_allowed_duration() * 2) {
        return quant / 2;
    }

    return quant;
}

ReducedFraction find_min_quant(const ReducedFraction &on_time, const MidiChord &chord, const ReducedFraction &basic_quant) {
    ReducedFraction min_quant(-1, 1);
    for (const auto &note : chord.notes) {
        const auto quant = quant_for_len(note.off_time - on_time, basic_quant);
        if (min_quant == ReducedFraction(-1, 1) || quant < min_quant) {
            min_quant = quant;
        }
    }
    return min_quant;
}

ReducedFraction find_quantized_tuplet_chord_on_time(const ReducedFraction &on_time, const ReducedFraction &tuplet_len,
                                                    const ReducedFraction &tuplet_ratio, const ReducedFraction &range_start) {
    if (on_time <= range_start) {
        return range_start;
    }
    const auto quant = quant_for_tuplet(tuplet_len, tuplet_ratio);
    return range_start + quantize_value(on_time - range_start, quant);
}

ReducedFraction find_quantized_chord_on_time(const ReducedFraction &on_time, const MidiChord &chord, const ReducedFraction &basic_quant) {
    const ReducedFraction quant = find_min_quant(on_time, chord, basic_quant);
    return quantize_value(on_time, quant);
}

std::pair<ReducedFraction, ReducedFraction>
find_quantized_tuplet_note_off_time(const ReducedFraction &on_time, const ReducedFraction &off_time, const ReducedFraction &tuplet_len,
                                    const ReducedFraction &tuplet_ratio, const ReducedFraction &range_start) {
    if (off_time <= range_start) {
        return {range_start, tuplet_len};
    }

    ReducedFraction q_off_time;
    auto quant = quant_for_tuplet(tuplet_len, tuplet_ratio);

    while (true) {
        q_off_time = range_start + quantize_value(off_time - range_start, quant);
        if (q_off_time <= on_time) {
            if (quant >= MChord::min_allowed_duration() * 2) {
                quant /= 2;
                continue;
            }
            q_off_time = on_time + quant;
        }
        break;
    }
    return {q_off_time, quant};
}

std::pair<ReducedFraction, ReducedFraction> find_quantized_note_off_time(const ReducedFraction &on_time, const ReducedFraction &off_time,
                                                                         const ReducedFraction &basic_quant) {
    ReducedFraction q_off_time;
    auto quant = quant_for_len(off_time - on_time, basic_quant);

    while (true) {
        q_off_time = quantize_value(off_time, quant);
        if (q_off_time <= on_time) {
            if (quant >= MChord::min_allowed_duration() * 2) {
                quant /= 2;
                continue;
            }
            q_off_time = on_time + quant;
        }
        break;
    }
    return {q_off_time, quant};
}

ReducedFraction find_min_quantized_on_time(const ReducedFraction &on_time, const MidiChord &chord, const ReducedFraction &basic_quant) {
    ReducedFraction min_on_time(-1, 1);
    for (const auto &note : chord.notes) {
        const auto quant = quant_for_len(note.off_time - on_time, basic_quant);
        const auto q_on_time = quantize_value(on_time, quant);
        if (min_on_time == ReducedFraction(-1, 1) || q_on_time < min_on_time) {
            min_on_time = q_on_time;
        }
    }
    return min_on_time;
}

ReducedFraction find_max_quantized_tuplet_off_time(const ReducedFraction &on_time, const MidiChord &chord,
                                                   const ReducedFraction &tuplet_len, const ReducedFraction &tuplet_ratio,
                                                   const ReducedFraction &range_start) {
    ReducedFraction max_off_time(0, 1);
    for (const auto &note : chord.notes) {
        if (note.off_time <= range_start) {
            continue;
        }
        const auto off_time = find_quantized_tuplet_note_off_time(on_time, note.off_time, tuplet_len, tuplet_ratio, range_start).first;
        if (off_time > max_off_time) {
            max_off_time = off_time;
        }
    }
    return max_off_time;
}

ReducedFraction find_max_quantized_off_time(const ReducedFraction &on_time, const MidiChord &chord, const ReducedFraction &basic_quant) {
    ReducedFraction max_off_time(0, 1);
    for (const auto &note : chord.notes) {
        const auto off_time = find_quantized_note_off_time(on_time, note.off_time, basic_quant).first;
        if (off_time > max_off_time) {
            max_off_time = off_time;
        }
    }
    return max_off_time;
}

ReducedFraction find_on_time_tuplet_quant_error(const ReducedFraction &on_time, const ReducedFraction &tuplet_len,
                                                const ReducedFraction &tuplet_ratio, const ReducedFraction &range_start) {
    const auto q_on_time = find_quantized_tuplet_chord_on_time(on_time, tuplet_len, tuplet_ratio, range_start);
    return (on_time - q_on_time).abs_value();
}

ReducedFraction find_on_time_quant_error(const ReducedFraction &on_time, const MidiChord &chord, const ReducedFraction &basic_quant) {
    const auto q_on_time = find_quantized_chord_on_time(on_time, chord, basic_quant);
    return (on_time - q_on_time).abs_value();
}

ReducedFraction find_off_time_tuplet_quant_error(const ReducedFraction &on_time, const ReducedFraction &off_time,
                                                 const ReducedFraction &tuplet_len, const ReducedFraction &tuplet_ratio,
                                                 const ReducedFraction &range_start) {
    const auto q_off_time = find_quantized_tuplet_note_off_time(on_time, off_time, tuplet_len, tuplet_ratio, range_start).first;
    return (off_time - q_off_time).abs_value();
}

ReducedFraction find_off_time_quant_error(const ReducedFraction &on_time, const ReducedFraction &off_time,
                                          const ReducedFraction &basic_quant) {
    const auto q_off_time = find_quantized_note_off_time(on_time, off_time, basic_quant).first;
    return (off_time - q_off_time).abs_value();
}

ReducedFraction find_quant_for_range(const MidiTimeline<MidiChord> &chords, MidiEventId beg, MidiEventId end,
                                     const ReducedFraction &basic_quant) {
    const auto shortest_len = shortest_quantized_note_in_range(chords, beg, end);
    return quant_for_len(shortest_len, basic_quant);
}

//--------------------------------------------------------------------------------------------

bool is_human_performance(const MidiTimeline<MidiChord> &chords, const TimeSigMap *sigmap) {
    if (chords.empty()) {
        return false;
    }

    const auto basic_quant = ReducedFraction::from_ticks(Constants::division) / 4; // 1/16
    int matches = 0;
    int count = 0;

    muse::BTreeSet<ReducedFraction> used_on_times;

    for (MidiEventId id = chords.first(); id; id = chords.next(id)) {
        const auto &chord_tick = chords.tick(id);
        const auto &chord = chords.event(id);
        const auto quant = std::min(basic_quant, quant_for_len(MChord::max_note_len(chord_tick, chord), basic_quant));
        const auto on_time = quantize_value(chord_tick, quant);
        int bar_index, beat, tick;
        sigmap->tick_values(on_time.ticks(), &bar_index, &beat, &tick);

        const auto bar_start = ReducedFraction::from_ticks(sigmap->bar2tick(bar_index, 0));
        const auto bar_fraction = ReducedFraction(sigmap->timesig(bar_start.ticks()).timesig());
        const auto beat_len = Meter::beat_length(bar_fraction);

        if (((on_time - bar_start) / beat_len).reduced().denominator() == 1 && used_on_times.find(on_time) == used_on_times.end()) {
            used_on_times.insert(on_time);
            ++count;
            const auto diff = (on_time - chord_tick).abs_value();
            if (diff < MChord::min_allowed_duration()) {
                ++matches;
            }
        }
    }

    const double tol_value = 0.6;
    const double matched = matches * 1.0 / count;

    return matched < tol_value;
}

muse::BTreeMultiMap<int, MTrack> get_track_with_all_chords(const muse::BTreeMultiMap<int, MTrack> &tracks) {
    muse::BTreeMultiMap<int, MTrack> single_track{{0, MTrack()}};
    auto &all_chords = single_track.begin()->second.chords;
    for (const auto &track : tracks) {
        const MTrack &t = track.second;
        for (MidiEventId id = t.chords.first(); id; id = t.chords.next(id)) {
            all_chords.insert(t.chords.tick(id), t.chords.event(id));
        }
    }
    return single_track;
}

void set_if_human_performance(const muse::BTreeMultiMap<int, MTrack> &tracks, TimeSigMap *sigmap) {
    auto all_chords_track = get_track_with_all_chords(tracks);
    MChord::collect_chords(all_chords_track, {2, 1}, {1, 2});
    const MTrack &track = all_chords_track.begin()->second;
    const auto &all_chords = track.chords;
    if (all_chords.empty()) {
        return;
    }
    const bool is_human = is_human_performance(all_chords, sigmap);
    auto &opers = midi_import_operations.data()->track_opers;
    if (opers.is_human_performance.can_redefine_default_later()) {
        opers.is_human_performance.set_default_value(is_human);
    }

    if (is_human) {
        if (opers.quant_value.can_redefine_default_later()) {
            opers.quant_value.set_default_value(MidiOperations::QuantValue::Q_8);
        }
        if (opers.max_voice_count.can_redefine_default_later()) {
            opers.max_voice_count.set_default_value(MidiOperations::VoiceCount::V_2);
        }
        const double ticks_per_sec = MidiTempo::find_basic_tempo(tracks, true) * Constants::division;
        MidiBeat::find_beat_locations(all_chords, sigmap, ticks_per_sec); // and set time sig
    }
}

//--------------------------------------------------------------------------------------------

// remove small intersection with the next chord

void preserve_legato(ReducedFraction &off_time, bool is_off_time_in_tuplet, MidiEventId chord_id, const MidiTimeline<MidiChord> &chords,
                     const MidiTimeline<MidiTuplet::TupletData> &tuplets, const ReducedFraction &basic_quant) {
    const auto &chord = chords.event(chord_id);
    const auto &chord_tick = chords.tick(chord_id);
    MidiEventId it = chords.next(chord_id);
    while (it && chords.event(it).voice != chord.voice) {
        it = chords.next(it);
    }
    if (it) {
        const auto &next_tick = chords.tick(it);
        const auto &next_chord = chords.event(it);
        const auto ioi = next_tick - chord_tick;
        const auto cross = off_time - next_tick;

        if (next_chord.is_in_tuplet && is_off_time_in_tuplet) {
            // while we don't split tuplet into voices we don't want to have
            // note intersections smaller than tuplet note length
            const auto &tuplet = tuplets.event(next_chord.tuplet);
            const auto tuplet_note_len = tuplet.len / tuplet.tuplet_number;
            if (cross > ReducedFraction(0, 1) && cross < tuplet_note_len) {
                off_time = next_tick;
            }
        } else if (!next_chord.is_in_tuplet && !is_off_time_in_tuplet) {
            if (cross > ReducedFraction(0, 1) && cross < ioi / 2 && cross < basic_quant / 2) {
                off_time = next_tick;
            }
        }
    }
}

std::pair<ReducedFraction, ReducedFraction> quantize_off_time_for_tuplet(const ReducedFraction &note_off_time, MidiEventId chord_id,
                                                                         const MidiTimeline<MidiChord> &chords,
                                                                         const MidiTimeline<MidiTuplet::TupletData> &tuplets,
                                                                         const ReducedFraction &basic_quant,
                                                                         const MidiTuplet::TupletData &tuplet) {
    const auto &chord_tick = chords.tick(chord_id);
    assert(chord_tick < note_off_time);

    const auto tuplet_ratio = MidiTuplet::tuplet_limits(tuplet.tuplet_number).ratio;
    const auto result = find_quantized_tuplet_note_off_time(chord_tick, note_off_time, tuplet.len, tuplet_ratio, tuplet.on_time);
    auto off_time = result.first;
    auto quant = result.second;

    preserve_legato(off_time, true, chord_id, chords, tuplets, basic_quant);

    // verify that offTime is still inside tuplet
    if (off_time < tuplet.on_time) {
        off_time = tuplet.on_time;
        quant = tuplet.len;
    } else if (off_time > tuplet.on_time + tuplet.len) {
        off_time = tuplet.on_time + tuplet.len;
        quant = tuplet.len;
    }

    return {off_time, quant};
}

std::pair<ReducedFraction, ReducedFraction> quantize_off_time_for_non_tuplet(const ReducedFraction &note_off_time, MidiEventId chord_id,
                                                                             const MidiTimeline<MidiChord> &chords,
                                                                             const MidiTimeline<MidiTuplet::TupletData> &tuplets,
                                                                             const ReducedFraction &basic_quant) {
    const auto &chord_tick = chords.tick(chord_id);
    assert(chord_tick < note_off_time);

    const MidiChord &chord = chords.event(chord_id);
    const auto result = find_quantized_note_off_time(chord_tick, note_off_time, basic_quant);
    auto off_time = result.first;
    auto quant = result.second;
    preserve_legato(off_time, false, chord_id, chords, tuplets, basic_quant);

    // verify that offTime is still outside tuplets
    if (chord.is_in_tuplet) {
        const auto &tuplet = tuplets.event(chord.tuplet);
        if (off_time < tuplet.on_time + tuplet.len) {
            off_time = tuplet.on_time + tuplet.len;
            quant = tuplet.len;
            return {off_time, quant};
        }
    }
    MidiEventId next = chords.next(chord_id);
    while (true) {
        if (!next) {
            break;
        }
        const auto &next_chord = chords.event(next);
        if (!next_chord.is_in_tuplet || next_chord.voice != chord.voice) {
            next = chords.next(next);
            continue;
        }
        const bool is_in_same_tuplet = chord.is_in_tuplet && next_chord.tuplet == chord.tuplet;
        const auto &tuplet = tuplets.event(next_chord.tuplet);
        if (is_in_same_tuplet || tuplet.on_time + tuplet.len <= off_time) {
            next = chords.next(next);
            continue;
        }

        if (off_time > tuplet.on_time) {
            off_time = tuplet.on_time;
            quant = tuplet.len;
        }
        break;
    }

    return {off_time, quant};
}

struct QuantPos {
    ReducedFraction time;
    int metrical_level;
    double penalty;
    int prev_pos;
};

struct QuantData {
    MidiEventId chord;
    ReducedFraction quant;
    ReducedFraction quant_for_len;
    ReducedFraction chord_range_start;
    ReducedFraction chord_range_end;
    // if inter on time interval with previous chord
    // is less than min allowed duration
    // then chord can be merged with previous chord
    bool can_merge_with_prev = false;
    int metrical_level_for_len;
    std::vector<QuantPos> positions;
};

#ifndef NDEBUG

bool are_all_voices_same(const std::deque<MidiEventId> &chord_ids, const MidiTimeline<MidiChord> &chords) {
    auto it = chord_ids.begin();
    const int voice = chords.event(*it).voice;
    for (++it; it != chord_ids.end(); ++it) {
        if (chords.event(*it).voice != voice) {
            return false;
        }
    }
    return true;
}

bool are_chords_different(const std::deque<MidiEventId> &chord_ids) {
    muse::HashSet<MidiEventId> chord_set;

    for (const MidiEventId chord_id : chord_ids) {
        const auto it = chord_set.find(chord_id);
        if (it == chord_set.end()) {
            chord_set.insert(chord_id);
        } else {
            return false;
        }
    }

    return true;
}

bool not_less_than_prev(const std::vector<QuantData>::iterator &it, const std::vector<QuantData> &data) {
    if (it != data.begin()) {
        const auto prev = std::prev(it);
        if (prev->chord_range_start > it->chord_range_start) {
            return false;
        }
    }
    return true;
}

bool is_tuplet_range_correct(const MidiTuplet::TupletData &tuplet, const ReducedFraction &range_start, const ReducedFraction &range_end) {
    return range_start == tuplet.on_time && range_end == tuplet.on_time + tuplet.len;
}

void check_off_time(const MidiNote &note, MidiEventId chord_id, const MidiTimeline<MidiChord> &chords,
                    const MidiTimeline<MidiTuplet::TupletData> &tuplets) {
    assert(note.off_time - chords.tick(chord_id) >= MChord::min_allowed_duration());

    if (note.is_in_tuplet) {
        const auto &tuplet = tuplets.event(note.tuplet);

        assert(note.off_time >= tuplet.on_time && note.off_time <= tuplet.on_time + tuplet.len);
    } else {
        const auto &chord = chords.event(chord_id);

        MidiEventId next = chords.next(chord_id);
        while (true) {
            if (!next) {
                break;
            }
            const auto &next_chord = chords.event(next);
            if (!next_chord.is_in_tuplet || next_chord.voice != chord.voice) {
                next = chords.next(next);
                continue;
            }
            const auto &tuplet = tuplets.event(next_chord.tuplet);
            if ((chord.is_in_tuplet && next_chord.tuplet == chord.tuplet) || tuplet.on_time + tuplet.len <= note.off_time) {
                next = chords.next(next);
                continue;
            }

            assert(note.off_time <= tuplet.on_time);
            break;
        }

        MidiEventId prev = chord_id;
        while (true) {
            const auto &prev_chord = chords.event(prev);
            if (prev_chord.bar_index != chord.bar_index) {
                break;
            }
            if (prev_chord.voice != chord.voice || !prev_chord.is_in_tuplet || (chord.is_in_tuplet && prev_chord.tuplet == chord.tuplet)) {
                if (prev != chords.first()) {
                    prev = chords.prev(prev);
                    continue;
                }
            } else {
                const auto &tuplet = tuplets.event(prev_chord.tuplet);

                assert(note.off_time >= tuplet.on_time + tuplet.len);
            }
            break;
        }
    }
}

bool are_on_time_values_different(const MidiTimeline<MidiChord> &chords) {
    muse::BTreeSet<std::tuple<ReducedFraction, int, int>> on_time_voices_bars;
    for (MidiEventId id = chords.first(); id; id = chords.next(id)) {
        const auto &c = chords.event(id);
        const auto tuple = std::make_tuple(chords.tick(id), c.voice, c.bar_index);
        if (on_time_voices_bars.find(tuple) == on_time_voices_bars.end()) {
            on_time_voices_bars.insert(tuple);
        } else {
            return false;
        }
    }
    return true;
}

bool are_tuplet_chords_consistent(const MidiTimeline<MidiChord> &chords) {
    MidiEventId prev_tuplet;
    bool is_in_tuplet = false;
    const int limit = MidiVoice::voice_limit();

    for (int voice = 0; voice != limit; ++voice) {
        for (MidiEventId id = chords.first(); id; id = chords.next(id)) {
            const MidiChord &c = chords.event(id);
            if (c.voice != voice) {
                continue;
            }
            if (c.is_in_tuplet) {
                if (!is_in_tuplet && prev_tuplet.valid() && c.tuplet == prev_tuplet) {
                    LOGD() << "Inconsistent tuplets, bar (from 1):" << (c.bar_index + 1);
                    return false; // there is a non-tuplet chord inside tuplet
                }
                is_in_tuplet = true;
                prev_tuplet = c.tuplet;
            } else {
                is_in_tuplet = false;
            }
        }
    }
    return true;
}

bool are_tuplet_chords_consistent(const std::deque<MidiEventId> &chord_ids, const MidiTimeline<MidiChord> &chords) {
    auto it = chord_ids.begin();
    const bool is_in_tuplet = chords.event(*it).is_in_tuplet;
    const MidiEventId first_tuplet = chords.event(*it).tuplet;
    for (it = std::next(it); it != chord_ids.end(); ++it) {
        const auto &c = chords.event(*it);
        if (is_in_tuplet && (!c.is_in_tuplet || c.tuplet != first_tuplet)) {
            return false;
        }
        if (!is_in_tuplet && c.is_in_tuplet) {
            return false;
        }
    }
    return true;
}

bool are_chords_sorted_by_on_time(const std::deque<MidiEventId> &chord_ids, const MidiTimeline<MidiChord> &chords) {
    for (size_t i = 0; i != chord_ids.size() - 1; ++i) {
        if (chords.tick(chord_ids[i]) >= chords.tick(chord_ids[i + 1])) {
            return false;
        }
    }
    return true;
}

#endif

ReducedFraction quantize_to_large(const ReducedFraction &time, const ReducedFraction &quant) {
    const auto ratio = time / quant;
    auto quantized = quant * (ratio.numerator() / ratio.denominator());
    if (quantized < time) {
        quantized += quant;
    }
    return quantized;
}

ReducedFraction quantize_to_small(const ReducedFraction &time, const ReducedFraction &quant) {
    const auto ratio = time / quant;
    auto quantized = quant * (ratio.numerator() / ratio.denominator());
    if (quantized >= time) {
        quantized -= quant;
    }
    return quantized;
}

void find_metrical_levels(std::vector<QuantData> &data, const std::deque<MidiEventId> &chord_ids, const MidiTimeline<MidiChord> &chords,
                          const MidiTimeline<MidiTuplet::TupletData> &tuplets, const ReducedFraction &tuplet_quant,
                          const ReducedFraction &bar_start, const ReducedFraction &bar_fraction) {
    const auto divs_info = (tuplet_quant != ReducedFraction(-1, 1)) ?
                               Meter::division_info(bar_fraction, {tuplets.event(chords.event(chord_ids.front()).tuplet)}) :
                               Meter::division_info(bar_fraction, {});

    for (QuantData &d : data) {
        for (auto t = d.chord_range_start; t <= d.chord_range_end; t += d.quant) {
            QuantPos p;
            p.time = t;
            p.metrical_level = Meter::level_of_tick(t - bar_start, divs_info);
            d.positions.push_back(p);
        }

        int min_level = std::numeric_limits<int>::max();
        while (true) {
            for (auto t = d.chord_range_start; t <= d.chord_range_end; t += d.quant) {
                if (((t - bar_start) / d.quant_for_len).reduced().denominator() != 1) {
                    continue;
                }
                int level = Meter::level_of_tick(t - bar_start, divs_info);
                if (level < min_level) {
                    min_level = level;
                }
            }
            if (min_level == std::numeric_limits<int>::max()) {
                d.quant_for_len /= 2;

                assert(d.quant_for_len >= MChord::min_allowed_duration());

                continue;
            }
            break;
        }
        d.metrical_level_for_len = min_level;
    }
}

void find_chord_range_ends(std::vector<QuantData> &data, const MidiTimeline<MidiChord> &chords,
                           [[maybe_unused]] const ReducedFraction &range_start, const ReducedFraction &range_end,
                           const ReducedFraction &bar_start, const ReducedFraction &beat_len) {
    for (auto it = data.rbegin(); it != data.rend(); ++it) {
        QuantData &d = *it;
        const auto &chord_tick = chords.tick(d.chord);
        d.chord_range_end = bar_start + quantize_to_small(range_end - bar_start, d.quant);

        assert(chord_tick + beat_len >= range_start);

        if (chord_tick + beat_len < range_end) {
            d.chord_range_end = bar_start + quantize_to_small(chord_tick + beat_len - bar_start, d.quant);
        }
        if (it != data.rbegin()) {
            const auto prev = std::prev(it); // next in terms of time
            if (prev->chord_range_end < d.chord_range_end) {
                d.chord_range_end = bar_start + quantize_to_small(prev->chord_range_end - bar_start, d.quant);
            }
            if (!prev->can_merge_with_prev && d.chord_range_end == prev->chord_range_end) {
                d.chord_range_end -= d.quant;
            }
        }
        if (d.chord_range_end < d.chord_range_start) {
            d.chord_range_end = d.chord_range_start;
        }

        assert(d.chord_range_end < range_end);
        assert(d.chord_range_start <= d.chord_range_end);
        assert(((d.chord_range_end - bar_start) / d.quant).reduced().denominator() == 1);
        assert(((d.chord_range_end - d.chord_range_start) / d.quant).reduced().denominator() == 1);
    }
}

void find_chord_range_starts(std::vector<QuantData> &data, const MidiTimeline<MidiChord> &chords, const ReducedFraction &range_start,
                             const ReducedFraction &range_end, const ReducedFraction &bar_start, const ReducedFraction &beat_len) {
    for (auto it = data.begin(); it != data.end(); ++it) {
        QuantData &d = *it;
        const auto &chord_tick = chords.tick(d.chord);
        while (true) {
            d.chord_range_start = bar_start + quantize_to_large(range_start - bar_start, d.quant);

            assert(chord_tick - beat_len <= range_end);

            if (chord_tick - beat_len > range_start) {
                d.chord_range_start = bar_start + quantize_to_large(chord_tick - beat_len - bar_start, d.quant);
            }

            if (it != data.begin()) {
                const auto prev = std::prev(it);
                if (prev->chord_range_start > d.chord_range_start) {
                    d.chord_range_start = bar_start + quantize_to_large(prev->chord_range_start - bar_start, d.quant);
                }
                if (!d.can_merge_with_prev && d.chord_range_start == prev->chord_range_start) {
                    d.chord_range_start += d.quant;
                }
            }

            if (d.chord_range_start >= range_end) {
                if (d.quant >= MChord::min_allowed_duration() * 2) {
                    d.quant /= 2;
                } else {
                    d.can_merge_with_prev = true;
                }
                continue;
            }
            break;
        }
#ifndef NDEBUG
        assert(not_less_than_prev(it, data));
        assert(d.chord_range_start >= range_start);
        assert(d.chord_range_start < range_end);
        assert(((d.chord_range_start - bar_start) / d.quant).reduced().denominator() == 1);
#endif
    }
}

void find_quants(std::vector<QuantData> &data, const std::deque<MidiEventId> &chord_ids, const MidiTimeline<MidiChord> &chords,
                 const MidiTimeline<MidiTuplet::TupletData> &tuplets, const ReducedFraction &range_start, const ReducedFraction &range_end,
                 const ReducedFraction &basic_quant, const ReducedFraction &tuplet_quant, const ReducedFraction &bar_fraction) {
    for (auto it = chord_ids.begin(); it != chord_ids.end(); ++it) {
        const MidiEventId chord_id = *it;
        const auto &chord_tick = chords.tick(chord_id);
        const auto &chord = chords.event(chord_id);
        QuantData d;
        d.chord = chord_id;
        auto len = MChord::min_note_len(chord_tick, chord);
        if (range_end - range_start < len) {
            len = range_end - range_start;
        }
        if (it != chord_ids.begin()) {
            const MidiEventId prev_chord_id = *std::prev(it);
            if (chord_tick - chords.tick(prev_chord_id) < len) {
                len = chord_tick - chords.tick(prev_chord_id);
            }
            if (len < MChord::min_allowed_duration()) {
                d.can_merge_with_prev = true;
            }
        }
        if (tuplet_quant != ReducedFraction(-1, 1)) {
            const MidiTuplet::TupletData &tuplet = tuplets.event(chords.event(chord_ids.front()).tuplet);
            d.quant = tuplet_quant;
            d.quant_for_len = tuplet.len / tuplet.tuplet_number;
        } else {
            d.quant = quant_for_len(len, basic_quant);
            auto max_quant = basic_quant;
            while (max_quant < bar_fraction) {
                max_quant *= 2;
            }
            d.quant_for_len = quant_for_len(std::min(MChord::min_note_len(chord_tick, chord), range_end - range_start), max_quant);
        }

        assert(d.quant <= range_end - range_start);

        data.push_back(d);
    }
}

ReducedFraction find_tuplet_quant(const std::deque<MidiEventId> &chord_ids, const MidiTimeline<MidiChord> &chords,
                                  const MidiTimeline<MidiTuplet::TupletData> &tuplets) {
    ReducedFraction tuplet_quant(-1, 1);
    const auto &first_chord = chords.event(chord_ids.front());
    if (first_chord.is_in_tuplet) {
        const MidiTuplet::TupletData &tuplet = tuplets.event(first_chord.tuplet);
        const auto tuplet_ratio = MidiTuplet::tuplet_limits(tuplet.tuplet_number).ratio;
        tuplet_quant = quant_for_tuplet(tuplet.len, tuplet_ratio);
    }

    return tuplet_quant;
}

std::vector<QuantData> find_quant_data(const std::deque<MidiEventId> &chord_ids, const MidiTimeline<MidiChord> &chords,
                                       const MidiTimeline<MidiTuplet::TupletData> &tuplets, const ReducedFraction &range_start,
                                       const ReducedFraction &range_end, const ReducedFraction &basic_quant,
                                       const ReducedFraction &bar_start, const ReducedFraction &bar_fraction) {
    assert(!chord_ids.empty());

    std::vector<QuantData> data;
    const auto tuplet_quant = find_tuplet_quant(chord_ids, chords, tuplets);
    const auto beat_len = Meter::beat_length(bar_fraction);

    find_quants(data, chord_ids, chords, tuplets, range_start, range_end, basic_quant, tuplet_quant, bar_fraction);
    find_chord_range_starts(data, chords, range_start, range_end, bar_start, beat_len);
    find_chord_range_ends(data, chords, range_start, range_end, bar_start, beat_len);
    find_metrical_levels(data, chord_ids, chords, tuplets, tuplet_quant, bar_start, bar_fraction);

    return data;
}

struct QuantInfo {
    ReducedFraction on_time;
    double penalty = 0.0;
    MidiEventId chord;
};

int find_last_chord_position(const std::vector<QuantData> &quant_data) {
    int pos_index = -1;
    double min_penalty = std::numeric_limits<double>::max();
    const auto &last_positions = quant_data[quant_data.size() - 1].positions;
    for (size_t i = 0; i != last_positions.size(); ++i) {
        if (last_positions[i].penalty < min_penalty) {
            min_penalty = last_positions[i].penalty;
            pos_index = static_cast<int>(i);
        }
    }

    assert(pos_index != -1);

    return pos_index;
}

void apply_dynamic_programming(std::vector<QuantData> &quant_data, const MidiTimeline<MidiChord> &chords) {
    const auto &opers = midi_import_operations.data()->track_opers;
    const bool is_human = opers.is_human_performance.value();
    const double merge_penalty_coeff = 5.0;

    for (size_t chord_index = 0; chord_index != quant_data.size(); ++chord_index) {
        QuantData &d = quant_data[chord_index];
        const auto &chord_tick = chords.tick(d.chord);
        for (size_t pos = 0; pos != d.positions.size(); ++pos) {
            QuantPos &p = d.positions[pos];

            const auto time_penalty = (chord_tick - p.time).abs_value().to_double();
            const double level_diff = std::abs(d.metrical_level_for_len - p.metrical_level);

            if (is_human) {
                if (p.metrical_level <= d.metrical_level_for_len) {
                    p.penalty = time_penalty + level_diff * d.quant_for_len.to_double();
                } else {
                    p.penalty = time_penalty / (1 + level_diff);
                }
            } else {
                if (p.metrical_level <= d.metrical_level_for_len) {
                    p.penalty = time_penalty * (1 + level_diff);
                } else {
                    p.penalty = time_penalty;
                }
            }

            if (chord_index == 0) {
                continue;
            }

            const QuantData &d_prev = quant_data[chord_index - 1];
            double min_penalty = std::numeric_limits<double>::max();
            int min_pos = -1;

            for (size_t pos_prev = 0; pos_prev != d_prev.positions.size(); ++pos_prev) {
                const QuantPos &p_prev = d_prev.positions[pos_prev];
                if (p_prev.time > p.time) {
                    continue;
                }

                double penalty = p_prev.penalty;
                if (p_prev.time == p.time) {
                    if (!d.can_merge_with_prev) {
                        continue;
                    }
                    penalty += d.quant.to_double() * merge_penalty_coeff;
                }

                if (penalty < min_penalty) {
                    min_penalty = penalty;
                    min_pos = static_cast<int>(pos_prev);
                }
            }

            assert(min_pos != -1);

            p.penalty += min_penalty;
            p.prev_pos = min_pos;
        }
    }
}

void quantize_on_times_in_range(const std::deque<MidiEventId> &chord_ids, const MidiTimeline<MidiChord> &chords,
                                const MidiTimeline<MidiTuplet::TupletData> &tuplets, muse::HashMap<MidiEventId, QuantInfo> &found_on_times,
                                const ReducedFraction &range_start, const ReducedFraction &range_end, const ReducedFraction &basic_quant,
                                const ReducedFraction &bar_start, const ReducedFraction &bar_fraction) {
#ifndef NDEBUG
    assert(!chord_ids.empty());
    assert(are_all_voices_same(chord_ids, chords));
    assert(are_chords_different(chord_ids));
    assert(are_tuplet_chords_consistent(chord_ids, chords));
    assert(are_chords_sorted_by_on_time(chord_ids, chords));

    assert(range_start != ReducedFraction(-1, 1) && range_end != ReducedFraction(-1, 1) && range_start < range_end);

    assert((chords.event(chord_ids.front()).is_in_tuplet) ?
               is_tuplet_range_correct(tuplets.event(chords.event(chord_ids.front()).tuplet), range_start, range_end) :
               true);
#endif
    std::vector<QuantData> quant_data =
        find_quant_data(chord_ids, chords, tuplets, range_start, range_end, basic_quant, bar_start, bar_fraction);
    apply_dynamic_programming(quant_data, chords);

    // backward dynamic programming step - collect optimal chord positions
    int pos_index = find_last_chord_position(quant_data);

    assert(quant_data.size() == chord_ids.size());

    for (size_t chord_index = quant_data.size() - 1;; --chord_index) {
        const QuantPos &p = quant_data[chord_index].positions[pos_index];
        const auto on_time = p.time;
        const MidiEventId chord_id = chord_ids[chord_index];

        const auto found = found_on_times.find(chord_id);
        if (found == found_on_times.end()) {
            QuantInfo info;
            info.chord = chord_id;
            info.on_time = on_time;
            info.penalty = p.penalty;
            found_on_times.insert({chord_id, info});
        } else if (p.penalty < found->second.penalty) {
            found->second.on_time = on_time;
            found->second.penalty = p.penalty;
        }

        if (chord_index == 0) {
            break;
        }
        pos_index = p.prev_pos;
    }
}

// input chords - sorted by onTime value

void apply_tuplet_staccato(MidiTimeline<MidiChord> &chords, const MidiTimeline<MidiTuplet::TupletData> &tuplets) {
    for (MidiEventId chord_id = chords.first(); chord_id; chord_id = chords.next(chord_id)) {
        const auto &chord_tick = chords.tick(chord_id);
        for (MidiNote &note : chords.event(chord_id).notes) {
            if (note.is_in_tuplet && note.staccato) {
                const MidiTuplet::TupletData &tuplet = tuplets.event(note.tuplet);
                // decrease tuplet error by enlarging staccato notes:
                // make note.len = tuplet note length
                const auto tuplet_note_len = tuplet.len / tuplet.tuplet_number;
                note.off_time = chord_tick + tuplet_note_len;
            }
        }
    }
}

void quantize_off_times(MidiTimeline<MidiChord> &quantized_chords, const MidiTimeline<MidiTuplet::TupletData> &tuplets,
                        const ReducedFraction &basic_quant) {
    for (MidiEventId chord_id = quantized_chords.first(); chord_id; chord_id = quantized_chords.next(chord_id)) {
        const auto &chord_tick = quantized_chords.tick(chord_id);
        MidiChord &chord = quantized_chords.event(chord_id);
        // quantize off times
        for (auto &note : chord.notes) {
            // check if note is not in tuplet anymore
            if (note.is_in_tuplet) {
                if (chord_tick >= tuplets.tick(note.tuplet) + tuplets.event(note.tuplet).len) {
                    note.is_in_tuplet = false;
                }
            }

            const auto result = (note.is_in_tuplet) ?
                                    quantize_off_time_for_tuplet(note.off_time, chord_id, quantized_chords, tuplets, basic_quant,
                                                                 tuplets.event(note.tuplet)) :
                                    quantize_off_time_for_non_tuplet(note.off_time, chord_id, quantized_chords, tuplets, basic_quant);
            note.off_time = result.first;
            note.off_time_quant = result.second;
#ifndef NDEBUG
            check_off_time(note, chord_id, quantized_chords, tuplets);
#endif
        }
    }
}

void add_chords_from_prev_range(std::deque<MidiEventId> &chords_to_quant, const MidiTimeline<MidiChord> &chords, bool currently_in_tuplet,
                                int current_bar_index, int voice, const ReducedFraction &bar_start, const ReducedFraction &range_start,
                                const ReducedFraction &basic_quant) {
    if (currently_in_tuplet) {
        return;
    }

    MidiEventId it = chords_to_quant.front();
    if (it == chords.first()) {
        return;
    }
    it = chords.prev(it);

    if (range_start == bar_start) { // new bar
        while (it && chords.event(it).bar_index >= current_bar_index - 1) {
            const auto &c = chords.event(it);
            if (c.voice == voice && c.bar_index == current_bar_index) {
                assert(!c.is_in_tuplet);

                chords_to_quant.push_front(it);
            }
            it = chords.prev(it);
        }
    } else {
        const auto tol = basic_quant / 2;
        while (it && chords.tick(it) > range_start - tol) {
            const auto &c = chords.event(it);
            if (c.voice == voice && !c.is_in_tuplet) {
                chords_to_quant.push_front(it);
            }
            it = chords.prev(it);
        }
    }
}

void quantize_on_times(const MidiTimeline<MidiChord> &chords, const MidiTimeline<MidiTuplet::TupletData> &tuplets,
                       muse::HashMap<MidiEventId, QuantInfo> &found_on_times, const ReducedFraction &basic_quant,
                       const TimeSigMap *sigmap) {
    int max_voice = 0;
    for (int voice = 0; voice <= max_voice; ++voice) {
        int current_bar_index = -1;
        ReducedFraction range_start(-1, 1);
        ReducedFraction range_end(-1, 1);
        ReducedFraction bar_fraction(-1, 1);
        ReducedFraction bar_start(-1, 1);
        bool currently_in_tuplet = false;
        std::deque<MidiEventId> chords_to_quant;

        for (MidiEventId chord_id = chords.first(); chord_id; chord_id = chords.next(chord_id)) {
            const auto &chord = chords.event(chord_id);
            assert(MChord::min_note_len(chords.tick(chord_id), chord) >= MChord::min_allowed_duration());

            if (chord.voice > max_voice) {
                max_voice = chord.voice;
            }
            if (chord.voice != voice) {
                continue;
            }

            if (chords_to_quant.empty()) {
                range_start = range_end;
                currently_in_tuplet = chord.is_in_tuplet;
                if (current_bar_index != chord.bar_index) {
                    current_bar_index = chord.bar_index;
                    bar_start = ReducedFraction::from_ticks(sigmap->bar2tick(current_bar_index, 0));
                    bar_fraction = ReducedFraction(sigmap->timesig(bar_start.ticks()).timesig());
                    if (!currently_in_tuplet) {
                        range_start = bar_start;
                    }
                }
                if (currently_in_tuplet) {
                    const auto &tuplet = tuplets.event(chord.tuplet);
                    range_start = tuplet.on_time;
                    range_end = tuplet.on_time + tuplet.len;
                }
            }

            chords_to_quant.push_back(chord_id);

            MidiEventId next_chord = chords.next(chord_id);
            while (next_chord && chords.event(next_chord).voice != voice) {
                next_chord = chords.next(next_chord);
            }
            if (!next_chord || chords.event(next_chord).bar_index != current_bar_index ||
                chords.event(next_chord).is_in_tuplet != currently_in_tuplet ||
                (chords.event(next_chord).is_in_tuplet && currently_in_tuplet && chords.event(next_chord).tuplet != chord.tuplet)) {
                if (!currently_in_tuplet) {
                    if (next_chord) {
                        const auto &nc = chords.event(next_chord);
                        if (nc.bar_index != current_bar_index) {
                            range_end = ReducedFraction::from_ticks(sigmap->bar2tick(current_bar_index + 1, 0));
                        } else if (nc.is_in_tuplet) {
                            range_end = tuplets.event(nc.tuplet).on_time;
                        }
                    } else {
                        range_end = ReducedFraction::from_ticks(sigmap->bar2tick(current_bar_index + 1, 0));
                    }
                }

                add_chords_from_prev_range(chords_to_quant, chords, currently_in_tuplet, current_bar_index, voice, bar_start, range_start,
                                           basic_quant);

                quantize_on_times_in_range(chords_to_quant, chords, tuplets, found_on_times, range_start, range_end, basic_quant, bar_start,
                                           bar_fraction);
                chords_to_quant.clear();
            }
        }
    }
}

// if on time after quantization become >= note off time
// then shift note off time preserving old note length

void move_off_times(const ReducedFraction &old_on_time, const ReducedFraction &new_on_time, std::vector<MidiNote> &notes) {
    for (auto &note : notes) {
        if (new_on_time >= note.off_time) {
            assert(new_on_time > old_on_time);
            assert(note.off_time > old_on_time);

            note.off_time += new_on_time - old_on_time;
        }
    }
}

MidiTimeline<MidiChord> find_quantized_chords(const MidiTimeline<MidiChord> &source,
                                              const muse::HashMap<MidiEventId, QuantInfo> &found_on_times) {
    MidiTimeline<MidiChord> quantized_chords;
    for (MidiEventId id = source.first(); id; id = source.next(id)) {
        const auto pos = found_on_times.find(id);
        if (pos == found_on_times.end()) {
            continue;
        }
        const QuantInfo &i = pos->second;
        const MidiChord &chord = source.event(i.chord);
        const auto &old_on_time = source.tick(i.chord);

        MidiEventId found;
        const auto [lo, hi] = quantized_chords.equal_range(i.on_time);
        for (MidiEventId it = lo; it != hi; it = quantized_chords.next(it)) {
            if (quantized_chords.event(it).voice == chord.voice) {
                found = it;
                break;
            }
        }
        if (found) {
            MidiChord &fc = quantized_chords.event(found);
            fc.notes.insert(fc.notes.end(), chord.notes.begin(), chord.notes.end()); // merge chords with equal on times
            move_off_times(old_on_time, i.on_time, fc.notes);
            if (chord.is_in_tuplet) {
                if (!fc.is_in_tuplet) {
                    fc.is_in_tuplet = true;
                    fc.tuplet = chord.tuplet;
                }
#ifndef NDEBUG
                else {
                    assert(fc.tuplet == chord.tuplet);
                }
#endif
            }
        } else {
            MidiChord midi_chord(chord); // copy chord
            move_off_times(old_on_time, i.on_time, midi_chord.notes);
            quantized_chords.insert(i.on_time, std::move(midi_chord));
        }
    }

    return quantized_chords;
}

void remove_useless_tuplet_references(MidiTimeline<MidiChord> &chords, const MidiTimeline<MidiTuplet::TupletData> &tuplets) {
    for (MidiEventId id = chords.first(); id; id = chords.next(id)) {
        const auto &chord_tick = chords.tick(id);
        MidiChord &chord = chords.event(id);
        if (chord.is_in_tuplet) {
            const auto &tuplet = tuplets.event(chord.tuplet);
            if (chord_tick >= tuplet.on_time + tuplet.len) {
                chord.is_in_tuplet = false;
            }
        }
        for (auto &note : chord.notes) {
            if (note.is_in_tuplet) {
                const auto &tuplet = tuplets.event(note.tuplet);
                if (note.off_time <= tuplet.on_time) {
                    note.is_in_tuplet = false;
                }
            }
        }
    }
}

void quantize_chords(MidiTimeline<MidiChord> &chords, const MidiTimeline<MidiTuplet::TupletData> &tuplets, const TimeSigMap *sigmap,
                     const ReducedFraction &basic_quant) {
#ifndef NDEBUG
    assert(MidiTuplet::are_tuplet_references_valid(chords, tuplets));
    assert(are_on_time_values_different(chords));
    assert(are_tuplet_chords_consistent(chords));
    assert(MChord::are_notes_long_enough(chords));
    assert(MChord::are_bar_indexes_successive(chords));
#endif
    apply_tuplet_staccato(chords, tuplets); // apply staccato for tuplet off times
    muse::HashMap<MidiEventId, QuantInfo> found_on_times;
    quantize_on_times(chords, tuplets, found_on_times, basic_quant, sigmap);
    auto quantized_chords = find_quantized_chords(chords, found_on_times);
#ifndef NDEBUG
    assert(MidiTuplet::are_tuplet_references_valid(quantized_chords, tuplets));
#endif
    quantize_off_times(quantized_chords, tuplets, basic_quant);
    std::swap(chords, quantized_chords);

    remove_useless_tuplet_references(chords, tuplets);
}
}} // namespace mu::iex::midi::Quantize
