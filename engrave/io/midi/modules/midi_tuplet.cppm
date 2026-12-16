// SPDX-License-Identifier: GPL-3.0-only
// MuseScore-Studio-CLA-applies
// Copyright (C) 2021 MuseScore Limited and others
export module engrave.io.midi:tuplet;

import loia;
import engrave.score.types;
import engrave.score.dom;
import :fraction;
import :timeline;
import :chord;

namespace engrave::io::midi::MidiTuplet {
struct TupletData {
    int voice;
    Fraction on_time;
    Fraction len;
    int tuplet_number;
    loia::Vec<engrave::score::DurationElement *> elements;
};

struct TupletLimits {
    // ratio - for conversion from tuplet durations to regular durations
    // for example, 8th note in triplet * 3/2 = regular 8th note
    Fraction ratio;
    int min_note_count;
    int min_note_count_add_voice;
    int min_note_count_staccato;
    int min_note_count_human;
};

export struct TupletInfo {
    int id;
    Fraction on_time = {-1, 1}; // invalid
    Fraction len = {-1, 1};
    int tuplet_number = -1;
    // <chord onTime, chord id>
    loia::BTreeMap<Fraction, MidiEventId> chords;
    Fraction tuplet_sum_error;
    Fraction regular_sum_error;
    Fraction sum_length_of_rests;
    int first_chord_index = -1;
    loia::BTreeMap<Fraction, int> staccato_chords; // <onTime, note index>
};

export struct TiedTuplet {
    int tuplet_id;
    int voice;
    MidiEventId chord;                // chord the tuplet is tied with
    loia::Vec<int> tied_note_indexes; // indexes of tied notes of that chord
};

const TupletLimits &tuplet_limits(int tuplet_number);

bool has_non_trivial_chord(const Fraction &chord_on_time, const loia::Vec<MidiNote> &notes, const Fraction &tuplet_on_time,
                           const Fraction &tuplet_len);

bool is_tuplet_useless(int voice, const Fraction &on_time, const Fraction &len, const Fraction &max_chord_length,
                       const MidiTimeline<MidiChord> &chords);

MidiEventId remove_tuplet(MidiEventId tuplet_id, MidiTimeline<TupletData> &tuplets, const Fraction &max_chord_length,
                          MidiTimeline<MidiChord> &chords);

MidiEventId remove_tuplet_if_empty(MidiEventId tuplet_id, MidiTimeline<TupletData> &tuplets, const Fraction &max_chord_length,
                                   MidiTimeline<MidiChord> &chords);

const TupletInfo &tuplet_from_id(int id, const loia::Vec<TupletInfo> &tuplets);
TupletInfo &tuplet_from_id(int id, loia::Vec<TupletInfo> &tuplets);

loia::Pair<Fraction, Fraction> tuplet_interval(const TupletInfo &tuplet, const MidiTimeline<MidiChord> &chords,
                                               const Fraction &basic_quant);

loia::Vec<loia::Pair<Fraction, Fraction>> find_tuplet_intervals(const loia::Vec<TupletInfo> &tuplets, const MidiTimeline<MidiChord> &chords,
                                                                const Fraction &basic_quant);

loia::Vec<TupletData> find_tuplets_in_bar_for_duration(int voice, const Fraction &bar_start_tick, const Fraction &duration_on_time,
                                                       const Fraction &duration_len, const MidiTimeline<TupletData> &tuplet_events);

loia::Vec<MidiEventId> find_tuplets_for_time_range(int voice, const Fraction &on_time, const Fraction &len,
                                                   const MidiTimeline<TupletData> &tuplet_events, bool strict_comparison);

MidiEventId find_tuplet_containing_time(int voice, const Fraction &time, const MidiTimeline<TupletData> &tuplet_events,
                                        bool strict_comparison);

// Find tuplets and set bar indexes
void find_all_tuplets(MidiTimeline<TupletData> &tuplets, MidiTimeline<MidiChord> &chords, const engrave::score::TimeSigMap *sigmap,
                      const Fraction &basic_quant);

Fraction find_on_time_between_chords(MidiEventId chord_id, const MidiTimeline<MidiChord> &chords, const Fraction &basic_quant,
                                     const Fraction &bar_start);

bool have_intersection(const loia::Pair<Fraction, Fraction> &interval1, const loia::Pair<Fraction, Fraction> &interval2,
                       bool strict_comparison = true);
bool have_intersection(const loia::Pair<Fraction, Fraction> &interval, const loia::Vec<loia::Pair<Fraction, Fraction>> &intervals,
                       bool strict_comparison = true);

loia::Vec<TupletInfo> detect_tuplets(MidiEventId start_bar_chord_id, MidiEventId end_bar_chord_id, const Fraction &start_bar_tick,
                                     const Fraction &bar_fraction, MidiTimeline<MidiChord> &chords, const Fraction &basic_quant,
                                     int bar_index);

void filter_tuplets(loia::Vec<TupletInfo> &tuplets, const MidiTimeline<MidiChord> &chords, const Fraction &basic_quant);

void add_element_to_tuplet(int voice, const Fraction &on_time, const Fraction &len, engrave::score::DurationElement *el,
                           MidiTimeline<TupletData> &tuplets);

void create_tuplet_notes(engrave::score::Staff *staff, const MidiTimeline<TupletData> &tuplets);

int tuplet_voice_limit();

export void set_voices_from_prev_bars(loia::Vec<TiedTuplet> &back_tied_tuplets, loia::Vec<TupletInfo> &tuplets,
                                      loia::BTreeSet<int> &pending_tuplets, const loia::HashSet<MidiEventId> &pending_non_tuplets,
                                      loia::BTreeMap<int, loia::Vec<loia::Pair<Fraction, Fraction>>> &tuplet_intervals,
                                      loia::BTreeMap<int, loia::Vec<loia::Pair<Fraction, Fraction>>> &back_tuplet_intervals,
                                      MidiTimeline<MidiChord> &chords, const Fraction &basic_quant, const Fraction &bar_start);

bool exclude_extra_voice_tuplets(loia::Vec<TupletInfo> &tuplets, loia::Vec<MidiEventId> &non_tuplets,
                                 loia::Vec<TiedTuplet> &back_tied_tuplets, const MidiTimeline<MidiChord> &chords,
                                 const Fraction &basic_quant, const Fraction &bar_start, int bar_index);

loia::Vec<TiedTuplet> find_back_tied_tuplets(const MidiTimeline<MidiChord> &chords, const loia::Vec<TupletInfo> &tuplets,
                                             const Fraction &prev_bar_start, const Fraction &start_bar_tick, const Fraction &basic_quant,
                                             int current_bar_index);

void assign_voices(loia::Vec<TupletInfo> &tuplets, loia::Vec<MidiEventId> &non_tuplets, loia::Vec<TiedTuplet> &back_tied_tuplets,
                   MidiTimeline<MidiChord> &chords, const Fraction &basic_quant, const Fraction &bar_start, int bar_index);

loia::Pair<Fraction, Fraction> chord_interval(MidiEventId chord_id, const MidiTimeline<MidiChord> &chords, const Fraction &basic_quant,
                                              const Fraction &bar_start);

#ifndef NDEBUG
bool are_all_tuplets_referenced(const MidiTimeline<MidiChord> &chords, const MidiTimeline<TupletData> &tuplet_events);
bool are_tuplet_references_valid(const MidiTimeline<MidiChord> &chords, const MidiTimeline<TupletData> &tuplet_events);
bool is_tuplet_range_ok(const Fraction &chord_on_time, const MidiChord &chord, const MidiTimeline<TupletData> &tuplets);
bool are_tuplet_ranges_ok(const MidiTimeline<MidiChord> &chords, const MidiTimeline<TupletData> &tuplets);
bool are_all_tuplets_different(const MidiTimeline<TupletData> &tuplets);
bool have_tuplets_enough_elements(const engrave::score::Staff *staff);
bool have_overlapping_voices(const loia::Vec<MidiEventId> &non_tuplets, const loia::Vec<TupletInfo> &tuplets,
                             const loia::Vec<TiedTuplet> &back_tied_tuplets, const MidiTimeline<MidiChord> &chords,
                             const Fraction &basic_quant, const Fraction &bar_start);
#endif
} // namespace engrave::io::midi::MidiTuplet
