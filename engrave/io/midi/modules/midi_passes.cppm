// SPDX-License-Identifier: GPL-3.0-only
// MuseScore-Studio-CLA-applies
// Copyright (C) 2021 MuseScore Limited and others
module engrave.iex.midi:passes;

import loia;
import engrave.engraving.types;
import engrave.engraving.dom;
import :fraction;
import :file;
import :timeline;
import :chord;
import :tuplet;
import :meter_quant;
import :operations;

namespace engrave::io::midi {
namespace MChord {
bool is_grand_staff_program(GM1Program);

MidiEventId find_first_chord_in_range(const MidiTimeline<MidiChord> &chords, const ReducedFraction &start_range_tick,
                                      const ReducedFraction &end_range_tick);

MidiEventId find_first_chord_in_range(const MidiTimeline<MidiChord> &chords, const ReducedFraction &start_range_tick,
                                      const ReducedFraction &end_range_tick, MidiEventId start_chord_id, MidiEventId end_chord_id);

MidiEventId find_end_chord_in_range(const MidiTimeline<MidiChord> &chords, const ReducedFraction &end_range_tick,
                                    MidiEventId start_chord_id, MidiEventId end_chord_id);

ReducedFraction min_note_off_time(const loia::Vec<MidiNote> &notes);
ReducedFraction max_note_off_time(const loia::Vec<MidiNote> &notes);
ReducedFraction min_note_len(const ReducedFraction &on_time, const MidiChord &chord);
ReducedFraction max_note_len(const ReducedFraction &on_time, const MidiChord &chord);

const ReducedFraction &min_allowed_duration();
ReducedFraction find_min_duration(const ReducedFraction &on_time, const loia::Vec<MidiChord> &midi_chords, const ReducedFraction &length);
void sort_notes_by_pitch(MidiTimeline<MidiChord> &chords);
void sort_notes_by_length(MidiTimeline<MidiChord> &chords);

void collect_chords(loia::BTreeMultiMap<int, MTrack> &tracks, const ReducedFraction &human_tol_coeff,
                    const ReducedFraction &non_human_tol_coeff);
void collect_chords(MTrack &track, const ReducedFraction &human_tol_coeff, const ReducedFraction &non_human_tol_coeff);

void remove_overlapping_notes(loia::BTreeMultiMap<int, MTrack> &tracks);
void merge_chords_with_equal_on_time_and_voice(loia::BTreeMultiMap<int, MTrack> &tracks);
void split_unequal_chords(loia::BTreeMultiMap<int, MTrack> &tracks);
int chord_average_pitch(const loia::Vec<MidiNote> &notes, int beg, int end);
int chord_average_pitch(const loia::Vec<MidiNote> &notes);

ReducedFraction find_max_chord_length(const MidiTimeline<MidiChord> &chords);

loia::Vec<MidiEventId> find_chords_for_time_range(int voice, const ReducedFraction &on_time, const ReducedFraction &off_time,
                                                  const MidiTimeline<MidiChord> &chords, const ReducedFraction &max_chord_length);

void set_bar_indexes(MidiTimeline<MidiChord> &chords, const ReducedFraction &basic_quant, const ReducedFraction &last_tick,
                     const engrave::score::TimeSigMap *sigmap);

#ifndef NDEBUG
bool are_on_time_values_different(const MidiTimeline<MidiChord> &chords);
bool are_bar_indexes_successive(const MidiTimeline<MidiChord> &chords);
bool are_notes_long_enough(const MidiTimeline<MidiChord> &chords);
bool is_last_tick_valid(const ReducedFraction &last_tick, const MidiTimeline<MidiChord> &chords);
bool is_last_tick_valid(const ReducedFraction &last_tick, const loia::BTreeMultiMap<int, MTrack> &tracks);
bool are_bar_indexes_set(const MidiTimeline<MidiChord> &chords);
#endif
} // namespace MChord

namespace MidiTuplet {
void remove_empty_tuplets(MTrack &track);
} // namespace MidiTuplet

namespace Quantize {
void set_if_human_performance(const loia::BTreeMultiMap<int, MTrack> &tracks, engrave::score::TimeSigMap *sigmap);
} // namespace Quantize

namespace MidiBeat {
void remove_every2nd_beat(loia::BTreeSet<ReducedFraction> &beat_set);
void find_beat_locations(const MidiTimeline<MidiChord> &all_chords, engrave::score::TimeSigMap *sigmap, double ticks_per_sec);
void adjust_chords_to_beats(loia::BTreeMultiMap<int, MTrack> &tracks);
void set_time_signature(engrave::score::TimeSigMap *sigmap);
} // namespace MidiBeat

namespace MidiVoice {
loia::usize to_int_voice_count(MidiOperations::VoiceCount value);
int voice_limit();
bool separate_voices(loia::BTreeMultiMap<int, MTrack> &tracks, const engrave::score::TimeSigMap *sigmap);

bool split_chord_to_voice(MidiEventId &chord_id, const loia::HashSet<int> &notes_to_move, int new_voice, MidiTimeline<MidiChord> &chords,
                          MidiTimeline<MidiTuplet::TupletData> &tuplets,
                          loia::BTreeMultiMap<ReducedFraction, MidiEventId> &inserted_tuplets, const ReducedFraction &max_chord_length,
                          bool allow_parallel_tuplets = false);

#ifndef NDEBUG
bool are_voices_same(const MidiTimeline<MidiChord> &chords, const MidiTimeline<MidiTuplet::TupletData> &tuplets);
#endif
} // namespace MidiVoice

namespace MidiChordName {
void find_chord_names(const loia::BTreeMultiMap<int, MTrack> &tracks);
void set_chord_names(loia::Vec<MTrack> &tracks);
} // namespace MidiChordName

namespace MidiClef {
bool has_g_fclefs(const engrave::score::InstrumentTemplate *templ);
void create_clefs(engrave::score::Staff *staff, int index_of_operation, bool is_drum_track);
engrave::score::ClefType clef_type_from_average_pitch(int average_pitch);
} // namespace MidiClef

namespace MidiDrum {
void split_drum_voices(loia::BTreeMultiMap<int, MTrack> &tracks);
void split_drum_tracks(loia::BTreeMultiMap<int, MTrack> &tracks);
void set_staff_bracket_for_drums(loia::Vec<MTrack> &tracks);
} // namespace MidiDrum

namespace MidiKey {
void assign_key_list_to_staff(const engrave::score::KeyList &kl, engrave::score::Staff *staff);
void recognize_main_key_sig(loia::Vec<MTrack> &tracks);
} // namespace MidiKey

namespace MidiLyrics {
void extract_lyrics_to_midi_data(const MidiFile *mf);
void set_lyrics_to_score(loia::Vec<MTrack> &tracks);
loia::Vec<loia::String> make_lyrics_list_for_ui();
} // namespace MidiLyrics

namespace Simplify {
void simplify_durations_for_drums(loia::BTreeMultiMap<int, MTrack> &tracks, const engrave::score::TimeSigMap *sigmap);
void simplify_durations_not_drums(loia::BTreeMultiMap<int, MTrack> &tracks, const engrave::score::TimeSigMap *sigmap);
} // namespace Simplify

namespace Swing {
void detect_swing(engrave::score::Staff *staff, MidiOperations::Swing swing_type);
} // namespace Swing

namespace MidiTempo {
ReducedFraction time2_tick(double time, double ticks_per_sec);
double find_basic_tempo(const loia::BTreeMultiMap<int, MTrack> &tracks, bool is_human_performance);
void set_tempo(const loia::BTreeMultiMap<int, MTrack> &tracks, engrave::score::Score *score);
} // namespace MidiTempo

namespace MidiTie {
bool is_tied_for(const engrave::score::Segment *seg, engrave::score::track_idx_t strack, engrave::score::voice_idx_t voice);
bool is_tied_back(const engrave::score::Segment *seg, engrave::score::track_idx_t strack, engrave::score::voice_idx_t voice);

struct TieStateMachine {
    enum class State : char { UNTIED, TIED_FOR, TIED_BOTH, TIED_BACK };

    void add_seg(const engrave::score::Segment *seg, engrave::score::track_idx_t strack);

    inline State state() const { return state_; }

private:
    loia::FlatSet<engrave::score::voice_idx_t> tied_voices;
    State state_ = State::UNTIED;
};

#ifndef NDEBUG
bool are_ties_consistent(const engrave::score::Staff *staff);
#endif
} // namespace MidiTie

namespace MidiInstr {
loia::String instrument_name(GM1Program, bool is_drum_track);
loia::String ms_instr_name(int track_index);
loia::String concatenate_with_comma(const loia::String &left, const loia::String &right);
bool is_grand_staff(const MTrack &t1, const MTrack &t2);
void set_grand_staff_program(loia::Vec<MTrack> &tracks);
void find_instruments_for_all_tracks(const loia::Vec<MTrack> &tracks, bool force_reload = false);
void create_instruments(engrave::score::Score *score, loia::Vec<MTrack> &tracks);

extern void instrument_templates_changed();
} // namespace MidiInstr

namespace LRHand {
bool need_to_split(const MidiTimeline<MidiChord> &chords, GM1Program, bool is_drum_track);
void split_into_left_right_hands(loia::BTreeMultiMap<int, MTrack> &tracks);
} // namespace LRHand
} // namespace engrave::io::midi
