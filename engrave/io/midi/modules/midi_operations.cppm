// SPDX-License-Identifier: GPL-3.0-only
// MuseScore-Studio-CLA-applies
// Copyright (C) 2021 MuseScore Limited and others
module;

#include <loia/macros/assert.h>

module engrave.iex.midi:operations;

import loia;
import engrave.engraving.types;
import engrave.engraving.dom;
import :fraction;
import :file;
import :timeline;
import :chord;
import :tuplet;
import :meter_quant;

namespace engrave::io::midi {
struct MTrack {
    // chords store tuplet iterators, so we need to copy class explicitly
    MTrack() = default;
    MTrack(const MTrack &other);
    MTrack(MTrack &&) noexcept = default;
    MTrack &operator=(const MTrack &other);
    MTrack &operator=(MTrack &&) noexcept = default;

    GM1Program program = GM1Program::ACOUSTIC_GRAND_PIANO;
    engrave::score::Staff *staff = nullptr;
    const MidiTrack *mtrack = nullptr;
    loia::String name;
    bool has_key = false;
    int index_of_operation = 0;
    int division = 0;
    bool is_division_in_tps = false; // ticks per second
    bool had_initial_notes = false;

    loia::BTreeMultiMap<ReducedFraction, int> volumes;
    MidiTimeline<MidiChord> chords;
    MidiTimeline<MidiTuplet::TupletData> tuplets; // <tupletOnTime, ...>

    void create_notes(const ReducedFraction &last_tick);
    void process_pending_notes(loia::Vec<MidiChord> &midi_chords, int voice, const ReducedFraction &start_chord_tick_frac,
                               const ReducedFraction &next_chord_tick);
    void process_meta(int tick, const MidiEvent &mm);
    void fill_gap_with_rests(engrave::score::Score *score, int voice, const ReducedFraction &start_chord_tick_frac,
                             const ReducedFraction &rest_length, engrave::score::track_idx_t track);
    loia::Vec<loia::Pair<ReducedFraction, engrave::score::TDuration>> to_duration_list(const engrave::score::Measure *measure, int voice,
                                                                                       const ReducedFraction &start_tick,
                                                                                       const ReducedFraction &len,
                                                                                       Meter::DurationType duration_type);
    void create_keys(engrave::score::Key default_key, const engrave::score::KeyList &all_key_list);
    void update_tuplets_from_chords(const MidiTimeline<MidiTuplet::TupletData> &source_tuplets);
    void update_tuplet(MidiEventId &tuplet_id, const MidiTimeline<MidiTuplet::TupletData> &source_tuplets);
};

namespace MidiOperations {
template <typename T>
struct TrackOp {
    explicit TrackOp(T input_default_value) : can_redefine_default_later_value(true) { operation.emplace(-1, input_default_value); }

    const T &value(int track_index) const {
        const auto it = operation.find(track_index);
        if (it == operation.end()) {
            return operation.find(-1)->second;
        }
        return it->second;
    }

    void set_value(int track_index, T value) {
        LOIA_DEBUG_ASSERT(track_index >= 0);

        if (value != this->value(track_index)) {
            operation[track_index] = value;
        }
    }

    const T &default_value() const { return operation.find(-1)->second; }

    bool can_redefine_default_later() const { return can_redefine_default_later_value; }

    void set_default_value(T value, bool input_can_redefine_default_later = true) {
        LOIA_DEBUG_ASSERT(can_redefine_default_later_value);

        if (!can_redefine_default_later_value) {
            return;
        }
        operation[-1] = value;
        can_redefine_default_later_value = input_can_redefine_default_later;
    }

    void clear() {
        T default_val = default_value();
        operation.clear();
        operation[-1] = default_val;
    }

private:
    // <track index, operation value>
    // if track index == -1 then it's default value (for all tracks)
    loia::HashMap<int, T> operation;
    bool can_redefine_default_later_value;
};

template <typename T>
struct Op {
    explicit Op(T input_default_value)
        : value_value(input_default_value), value_was_set(false), default_value_value{input_default_value},
          can_redefine_default_later_value(true) {}

    T value() const {
        if (!value_was_set) {
            return default_value_value;
        }
        return value_value;
    }

    void set_value(T value) {
        if (value != this->value()) {
            value_value = value;
            value_was_set = true;
        }
    }

    T default_value() const { return default_value_value; }

    bool can_redefine_default_later() const { return can_redefine_default_later_value; }

    void set_default_value(T value, bool input_can_redefine_default_later = true) {
        LOIA_DEBUG_ASSERT(can_redefine_default_later_value);

        if (!can_redefine_default_later_value) {
            return;
        }
        default_value_value = value;
        can_redefine_default_later_value = input_can_redefine_default_later;
    }

private:
    T value_value;
    bool value_was_set;
    T default_value_value;
    bool can_redefine_default_later_value;
};

struct Opers {
    // data that cannot be changed by the user
    TrackOp<int> channel = TrackOp<int>(int());
    TrackOp<loia::String> staff_name = TrackOp<loia::String>(loia::String()); // will be converted to unicode later
    TrackOp<loia::String> midi_instr_name = TrackOp<loia::String>(loia::String());
    TrackOp<loia::Vec<const engrave::score::InstrumentTemplate *>> ms_instr_list =
        TrackOp<loia::Vec<const engrave::score::InstrumentTemplate *>>(loia::Vec<const engrave::score::InstrumentTemplate *>());
    TrackOp<bool> is_drum_track = TrackOp<bool>(false);

    // operations for all tracks
    Op<bool> is_human_performance = Op<bool>(false);
    Op<bool> search_pickup_measure = Op<bool>(true);
    Op<bool> measure_count2x_less = Op<bool>(false);
    Op<bool> show_tempo_text = Op<bool>(true);
    Op<bool> show_chord_names = Op<bool>(true);
    Op<TimeSigNumerator> time_sig_numerator = Op<TimeSigNumerator>(TimeSigNumerator::FOUR);
    Op<TimeSigDenominator> time_sig_denominator = Op<TimeSigDenominator>(TimeSigDenominator::FOUR);

    // operations for individual tracks
    TrackOp<int> track_index_after_reorder = TrackOp<int>(0);
    TrackOp<bool> do_import = TrackOp<bool>(true);
    TrackOp<QuantValue> quant_value = TrackOp<QuantValue>(Quantize::default_quant_value_from_preferences());
    TrackOp<bool> search_tuplets = TrackOp<bool>(true);
    TrackOp<bool> search2plets = TrackOp<bool>(false);
    TrackOp<bool> search3plets = TrackOp<bool>(true);
    TrackOp<bool> search4plets = TrackOp<bool>(true);
    TrackOp<bool> search5plets = TrackOp<bool>(true);
    TrackOp<bool> search7plets = TrackOp<bool>(true);
    TrackOp<bool> search9plets = TrackOp<bool>(true);
    TrackOp<bool> use_dots = TrackOp<bool>(true);
    TrackOp<bool> simplify_durations = TrackOp<bool>(true); // for drum tracks - remove rests and ties
    TrackOp<bool> show_staccato = TrackOp<bool>(true);
    TrackOp<bool> do_staff_split = TrackOp<bool>(false); // for drum tracks - split by voices
    TrackOp<VoiceCount> max_voice_count = TrackOp<VoiceCount>(VoiceCount::V_4);
    TrackOp<bool> change_clef = TrackOp<bool>(true);
    TrackOp<Swing> swing = TrackOp<Swing>(Swing::NONE);
    TrackOp<bool> remove_drum_rests = TrackOp<bool>(true);
    TrackOp<int> lyric_track_index = TrackOp<int>(-1); // empty lyric
    TrackOp<int> ms_instr_index = TrackOp<int>(-1);    // for empty instrument list
};

struct HumanBeatData {
    loia::BTreeSet<ReducedFraction> beat_set;
    // to adapt human beats to a different time sig, if necessary
    int added_first_beats = 0;
    int added_last_beats = 0;
    ReducedFraction first_chord_tick;
    ReducedFraction last_chord_tick;
    ReducedFraction time_sig;
    bool measure_count2x_less = false;
};

struct FileData {
    MidiFile midi_file;
    loia::Vec<MTrack> tracks;
    int processings_of_opened_file = 0;
    loia::i64 file_modification_time = 0;
    bool has_tempo_text = false;
    loia::Vec<loia::u8> h_header_data;
    loia::Vec<loia::u8> v_header_data;
    int track_count = 0;
    Opers track_opers;
    loia::String charset = MidiCharset::default_charset();
    // tracks of <tick, lyric fragment> from karaoke files: there can be
    // multiple lyric tracks, and lyric track count != MIDI track count in
    // general.
    loia::Vec<loia::BTreeMultiMap<ReducedFraction, loia::String>> lyric_tracks;
    loia::BTreeMultiMap<ReducedFraction, loia::String> chord_names;
    HumanBeatData human_beat_data;
};

struct Data {
    FileData *data();
    const FileData *data() const;

    void add_new_midi_file(const loia::String &file_name);
    int current_track() const;
    void set_midi_file_data(const loia::String &file_name, const MidiFile &midi_file);
    void exclude_midi_file(const loia::String &file_name);
    bool has_midi_file(const loia::String &file_name);
    const MidiFile *midi_file(const loia::String &file_name);
    loia::Vec<loia::String> all_midi_files() const;
    void set_operations_file(const loia::String &file_name);

private:
    friend struct CurrentTrackSetter;
    friend struct CurrentMidiFileSetter;

    loia::String current_midi_file;
    loia::String midi_operations_file;
    int current_track_value = -1;

    loia::BTreeMap<loia::String, FileData> data_value; // <file name, tracks data>
};

// scoped setter of current track
struct CurrentTrackSetter {
    inline CurrentTrackSetter(Data &opers, int track) : opers_value(opers) {
        old_value = opers_value.current_track_value;
        opers_value.current_track_value = track;
    }

    inline ~CurrentTrackSetter() { opers_value.current_track_value = old_value; }

private:
    Data &opers_value;
    int old_value;
    // disallow heap allocation - for stack-only usage
    void *operator new(loia::usize);
    void *operator new(loia::usize, void *);
    void *operator new[](loia::usize);
    void *operator new[](loia::usize, void *);
};

// scoped setter of current MIDI file
struct CurrentMidiFileSetter {
    inline CurrentMidiFileSetter(Data &opers, const loia::String &file_name) : opers_value(opers) {
        old_value = opers_value.current_midi_file;
        opers_value.current_midi_file = file_name;
    }

    inline ~CurrentMidiFileSetter() { opers_value.current_midi_file = old_value; }

private:
    Data &opers_value;
    loia::String old_value;
    // disallow heap allocation - for stack-only usage
    void *operator new(loia::usize);
    void *operator new(loia::usize, void *);
    void *operator new[](loia::usize);
    void *operator new[](loia::usize, void *);
};
} // namespace MidiOperations

extern MidiOperations::Data midi_import_operations;
} // namespace engrave::io::midi
