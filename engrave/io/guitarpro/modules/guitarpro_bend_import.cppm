// SPDX-License-Identifier: GPL-3.0-only
export module engrave.iex.guitarpro:bend_import;

import loia;
import muse.global;
import engrave.engraving.types;
import engrave.engraving.dom;
import engrave.engraving.rw;

/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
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

namespace engrave::io::guitarpro {
inline constexpr int gp_pitch_per_quartertone = 25;

// ---- shared types ----

struct SegmentData {
    double start_factor = 0.0;
    double end_factor = 1.0;
    int quarter_tones = 0;
};

// tie between originally tied notes should be removed and instead the bend after last grace note should be placed
struct LastGraceNoteData {
    bool should_move_tie = false;
    double end_factor = 1.0; // grace notes' durations are split equally and they have startFactor 0 (bend starts from the beginning)
};

struct GraceNotesImportInfo {
    loia::Vec<SegmentData> data;
    LastGraceNoteData last_note_data;
};

using segment_data_map_t = loia::BTreeMap<loia::usize, SegmentData>;
using grace_segment_map_t =
    loia::BTreeMap<loia::usize /* idx in chord */, GraceNotesImportInfo>; // each note can have multiple grace notes connected

using GraceAfterTrackMap = loia::BTreeMap<engrave::score::track_idx_t, loia::BTreeMap<engrave::score::Fraction, grace_segment_map_t>>;

using TiedNotesTrackMap = loia::BTreeMap<engrave::score::track_idx_t, loia::BTreeMap<engrave::score::Fraction, segment_data_map_t>>;

// ---- bend types ----

struct BendChordData {
    engrave::score::Fraction start_tick;
    segment_data_map_t note_data_by_idx;
};

struct BendSegment {
    int start_time = -1;
    int middle_time = -1;
    int end_time = -1;
    int start_pitch = -1;
    int end_pitch = -1;

    inline int pitch_diff() const { return end_pitch - start_pitch; }
};

enum class BendType { NORMAL_BEND, PREBEND, HOLD, SLIGHT_BEND };

enum class ConnectionToNextNoteType {
    NONE,               // note doesn't connect to next tied note -> using "grace note after"
    MAIN_NOTE_CONNECTS, // new note isn't added, only adding bend between 2 originally tied notes
    LAST_GRACE_CONNECTS // grace notes are created and last of them connects to next tied note with bend
};

struct ImportedBendInfo {
    const engrave::score::Note *note = nullptr;
    loia::Vec<BendSegment> segments;
    BendType type = BendType::NORMAL_BEND;
    int time_offset_from_start = 0;
    int pitch_offset_from_start = 0;

    ConnectionToNextNoteType connection_type = ConnectionToNextNoteType::NONE;
};

struct ChordImportedBendData {
    const engrave::score::Chord *chord = nullptr;
    loia::HashMap<const engrave::score::Note *, ImportedBendInfo> data_by_note;
};

using tied_chords_bend_data_chunk_t = loia::BTreeMap<engrave::score::Fraction, ChordImportedBendData>;

// ---- dive types ----

enum class DiveType {
    NONE,
    DIVE,
    PRE_DIVE,
};

struct ImportedDiveInfo {
    const engrave::score::Note *note = nullptr;
    DiveType type = DiveType::NONE;
    int quarter_tones = 0;
    double start_factor = 0.0;
    double end_factor = 1.0;
    loia::Vec<SegmentData> grace_dive_segments;
};

// ---- data contexts ----

struct BendDataContextSplitChord {
    loia::BTreeMap<engrave::score::track_idx_t, loia::BTreeMap<int, BendChordData>> bend_data_by_end_tick;
    loia::BTreeMap<engrave::score::track_idx_t, loia::BTreeMap<int, loia::Vec<engrave::score::Fraction>>> bend_chord_durations;
    loia::BTreeMap<engrave::score::track_idx_t, loia::BTreeSet<engrave::score::Fraction>> reduntant_chord_ticks;
    loia::BTreeMap<engrave::score::track_idx_t, loia::BTreeSet<engrave::score::Fraction>> chord_ticks_for_tie_back;
};

struct BendDataContext {
    GraceAfterTrackMap grace_after_bend_data;
    TiedNotesTrackMap tied_notes_bends_data;
    loia::BTreeMap<engrave::score::track_idx_t, loia::BTreeMap<engrave::score::Fraction, segment_data_map_t>> prebend_data;
    loia::BTreeMap<engrave::score::track_idx_t, loia::BTreeMap<engrave::score::Fraction, segment_data_map_t>> slight_bend_data;
    loia::Optional<loia::Box<BendDataContextSplitChord>> split_chord_ctx;
};

struct DiveDataContext {
    GraceAfterTrackMap grace_after_dive_data;
    TiedNotesTrackMap tied_notes_dives_data;
    loia::BTreeMap<engrave::score::track_idx_t, loia::BTreeMap<engrave::score::Fraction, segment_data_map_t>> pre_dive_data;
};

struct BendInfoConverter {
    static ImportedBendInfo fill_bend_info(const engrave::score::Note *note, const engrave::score::PitchValues &pitch_values);
};

struct DiveDataCollector {
    DiveDataCollector() = default;

    void collect_dive_data(const engrave::score::Chord *chord, const engrave::score::PitchValues &pitch_values);

    inline DiveDataContext &context() { return ctx_; }

private:
    struct PrevWhammy {
        int dest_pitch = 0;
        engrave::score::Fraction end_tick;
    };

    DiveDataContext ctx_;
    loia::HashMap<engrave::score::track_idx_t, PrevWhammy> last_whammy_by_track_;
};

int gp_pitch_to_quarter_tones(int gp_pitch);

struct DiveInfoConverter {
    static ImportedDiveInfo fill_dive_info(const engrave::score::Note *note, const engrave::score::PitchValues &pitch_values,
                                           bool is_continued_whammy = false);

    static ImportedDiveInfo from_pitch_values(const engrave::score::PitchValues &pitch_values, bool is_continued_whammy = false);
};

struct BendChordDurationSplitter {
    static loia::Vec<engrave::score::Fraction> find_valid_note_split(const engrave::score::Fraction &total_duration,
                                                                     const loia::Vec<engrave::score::Fraction> &proportions,
                                                                     int max_denominator);
};

struct BendDataCollectorSplitChord {

    void store_bend_data(const engrave::score::Note *note, const engrave::score::PitchValues &pitch_values);
    BendDataContextSplitChord collect_bend_data_context();

private:
    struct ChordBends {
        loia::Vec<ImportedBendInfo> bends;
        loia::HashMap<const engrave::score::Note *, loia::usize> index_by_note;
    };

    loia::BTreeMap<engrave::score::track_idx_t, loia::BTreeMap<engrave::score::Fraction, ChordBends>> bend_info_for_note_;

    void fill_bends_durations(BendDataContextSplitChord &bend_data_ctx);
    void fill_bend_data(BendDataContextSplitChord &bend_data_ctx);
};

struct BendDataCollector {

    BendDataCollector(engrave::score::Score *score);
    void store_bend_data(const engrave::score::Note *note, const engrave::score::PitchValues &pitch_values);
    BendDataContext collect_bend_data_context();

private:
    engrave::score::Score *score_ = nullptr;
    loia::BTreeMap<engrave::score::track_idx_t,
                   loia::BTreeMap<engrave::score::Fraction, loia::HashMap<const engrave::score::Note *, ImportedBendInfo>>>
        bend_info_for_note_;

    loia::BTreeMap<engrave::score::track_idx_t, loia::BTreeMap<engrave::score::Fraction, tied_chords_bend_data_chunk_t>>
        regrouped_data_by_tied_chords_;

    loia::Optional<loia::Box<BendDataCollectorSplitChord>> bend_data_collector_split_chord_;

    // converts bendInfoForNote_ to regroupedData_, leaves bendInfoForNote_ empty
    // bendInfoForNote_ is needed to store separate bend data for each note, while regroupedData_ stores in format, comfortoble for import
    void regroup_bend_data_by_tied_chords();
    void fill_bend_data_context(BendDataContext &bend_data_ctx);

    // if first chord in chunk has more segments than tied notes, move segments forward to other notes
    void move_segments_to_tied_notes(tied_chords_bend_data_chunk_t &data_chunk, ImportedBendInfo &data_for_first_note,
                                     loia::usize note_idx);
};

struct BendDataProcessorSplitChord {
    BendDataProcessorSplitChord(engrave::score::Score *score);
    void process_bends(const BendDataContextSplitChord &bend_data_ctx);

private:
    engrave::score::Score *score_ = nullptr;
};

struct BendBuilder {
    void add_elements_to_score(engrave::score::Score *score, const BendDataContext &bend_ctx, const DiveDataContext &dive_ctx);

private:
    loia::Optional<loia::Box<BendDataProcessorSplitChord>> bend_data_processor_split_chord_;
};

struct GuitarBendImporter {

    GuitarBendImporter(engrave::score::Score *score);

    void collect_bend(engrave::score::Note *note, const engrave::score::PitchValues &pitch_values);
    void collect_dive(const engrave::score::Chord *chord, const engrave::score::PitchValues &pitch_values);
    void add_elements_to_score();

private:

    BendDataCollector bend_collector_;
    DiveDataCollector dive_collector_;
    BendBuilder bend_builder_;
    engrave::score::Score *score_ = nullptr;
};
} // namespace engrave::io::guitarpro
