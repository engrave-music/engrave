// SPDX-License-Identifier: GPL-3.0-only
export module engrave.iex.mnx;

import loia;
import muse.global;
import engrave.mnx.model;
import engrave.engraving.types;
import engrave.engraving.dom;

// --- src/importexport/mnx/internal/export/mnxexporter.h ---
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

export namespace mu::iex::mnxio {
struct MnxChordTargetPosition {
    model::Fraction fraction;
    loia::Optional<unsigned> grace_index;
};

struct MnxExporter {
    inline MnxExporter(engraving::Score *s, bool export_beams = true, bool export_rest_positions = false)
        : score_(s), export_beams_(export_beams), export_rest_positions_(export_rest_positions) {
        root_.mnx.version = model::schema_version;
    }

    loia::Expected<void, loia::String> export_mnx();

    // The exported document; model::write_document serializes it.
    inline const model::Root &document() const { return root_; }

    inline const loia::HashMap<engraving::staff_idx_t, loia::Pair<loia::usize, int>> &staff_to_part_staff() const {
        return staff_to_part_staff_;
    }

    // utility functions
    engraving::EID get_or_assign_eid(engraving::EngravingObject *item);
    static loia::String eid_to_string(const engraving::EID &eid);
    loia::usize mnx_measure_index_from_measure(const engraving::Measure *measure) const;
    loia::Pair<loia::usize, int> mnx_part_staff_from_staff_idx(engraving::staff_idx_t staff_idx) const;
    static model::Fermata mnx_fermata_from_fermata(const engraving::Fermata *fermata);
    loia::Optional<MnxChordTargetPosition> mnx_chord_target_position(const engraving::Chord *chord, const engraving::Measure *measure);

private:
    enum class ContentContext { SEQUENCE, GRACE, TUPLET, TREMOLO };

    struct ExportContext {
        inline ExportContext(const engraving::Part *part_in, const engraving::Measure *measure_in, model::PartMeasure &mnx_measure_in,
                             engraving::staff_idx_t staff_idx_in, engraving::voice_idx_t voice_in, int mnx_part_staff_in)
            : part(part_in), measure(measure_in), mnx_measure(mnx_measure_in), staff_idx(staff_idx_in), voice(voice_in),
              mnx_part_staff(mnx_part_staff_in) {}

        const engraving::Part *part{};
        const engraving::Measure *measure{};
        model::PartMeasure &mnx_measure;
        engraving::staff_idx_t staff_idx{};
        engraving::voice_idx_t voice{};
        int mnx_part_staff{}; // 1-based staff number within part.
        loia::Vec<const engraving::Tuplet *> tuplet_stack;
        loia::HashSet<const engraving::ChordRest *> grace_before_emitted;
        loia::HashSet<const engraving::ChordRest *> grace_after_emitted;
    };

    void create_global();
    bool create_parts();
    void create_layout(const loia::Vec<engraving::Staff *> &staves, loia::StrView layout_id);
    void create_sequences(const engraving::Part *part, const engraving::Measure *measure, model::PartMeasure &mnx_measure);
    void create_arpeggios(const engraving::Part *part, const engraving::Measure *measure, model::PartMeasure &mnx_measure);
    void create_volta(const engraving::Volta *volta);
    void create_slur(const engraving::Slur *slur);
    void create_hairpin(const engraving::Hairpin *hairpin);
    void create_ottava(const engraving::Ottava *ottava);
    // `Content` is a sequence or tuplet content list (model::RecursiveVec<model::SequenceItem>) or the
    // event list of a grace note or tremolo (loia::Vec<model::Event>).
    template <class Content>
    void append_content(Content &content, ExportContext &ctx, const loia::Vec<engraving::ChordRest *> &chord_rests, ContentContext context);
    void append_grace(model::RecursiveVec<model::SequenceItem> &content, ExportContext &ctx, engraving::GraceNotesView grace_notes);
    void create_beam(ExportContext &ctx, engraving::ChordRest *chord_rest);
    // These return the index of the last chord/rest they consumed, or nothing when the container
    // cannot be exported (the chord/rest is then exported on its own).
    loia::Optional<loia::usize> append_tuplet(model::RecursiveVec<model::SequenceItem> &content, ExportContext &ctx,
                                              const loia::Vec<engraving::ChordRest *> &chord_rests, loia::usize idx,
                                              engraving::ChordRest *chord_rest, const engraving::Tuplet *tuplet);
    loia::Optional<loia::usize> append_tremolo(model::RecursiveVec<model::SequenceItem> &content, ExportContext &ctx,
                                               const loia::Vec<engraving::ChordRest *> &chord_rests, loia::usize idx,
                                               engraving::ChordRest *chord_rest);
    template <class Content>
    bool append_event(Content &content, ExportContext &ctx, engraving::ChordRest *chord_rest);
    bool create_rest(model::Event &mnx_event, engraving::ChordRest *chord_rest);
    bool create_notes(model::Event &mnx_event, engraving::ChordRest *chord_rest);
    void create_ties(loia::Optional<loia::Vec<model::Tie>> &mnx_ties, engraving::Note *note);
    const engraving::Tuplet *find_top_tuplet(engraving::ChordRest *chord_rest, const ExportContext &ctx) const;
    void export_drumset_kit(const engraving::Part *part, const engraving::Instrument *instrument, model::Part &mnx_part);
    void create_markings(model::Event &mnx_event, engraving::ChordRest *cr);
    // The exported event of a chord/rest; valid once all content is exported.
    model::Event *mnx_event_from_cr(const engraving::ChordRest *cr);

    void export_spanners();

    engraving::Score *score_{};
    model::Root root_;

    // entity tracking
    loia::HashMap<const engraving::Measure *, loia::usize> meas_to_mnx_meas_;
    loia::HashMap<const engraving::ChordRest *, loia::String> cr_to_mnx_event_; // event ids
    loia::HashMap<loia::String, model::Event *> events_by_id_;                  // built after the content is complete
    loia::HashMap<engraving::staff_idx_t, loia::Pair<loia::usize, int>> staff_to_part_staff_;
    loia::Vec<engraving::Staff *> exported_staves_;
    loia::HashSet<int> lyric_verses_; // 1-based verses with lyrics; sorted into line_order on emit

    bool export_beams_{true};
    bool export_rest_positions_{false};
};

// Sets an optional property, leaving it absent when the value is its default.
template <class T>
void set_unless_default(loia::Optional<T> &field, const T &value, const T &default_value) {
    if (value == default_value) {
        field.reset();
    } else {
        field = value;
    }
}

// The value of an optional property, created if absent.
template <class T>
T &ensure(loia::Optional<T> &field) {
    if (!field) {
        field.emplace();
    }
    return *field;
}
} // namespace mu::iex::mnxio

// --- src/importexport/mnx/internal/import/mnximporter.h ---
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

export namespace mu::iex::mnxio {
struct MnxImporter {
    // `doc` must come from model::load_document, so every lookup below succeeds.
    inline MnxImporter(engraving::Score *s, model::Document &&doc) : score_(s), document_(loia::move(doc)) {}

    void import_mnx();

    inline const model::Document &document() const { return document_; }

    inline engraving::Score *score() const { return score_; }

private:
    struct PairHash {
        template <class A, class B>
        loia::usize operator()(const loia::Pair<A, B> &p) const noexcept {
            const loia::u64 h1 = loia::Hash<A>{}(p.first);
            const loia::u64 h2 = loia::Hash<B>{}(p.second);
            return static_cast<loia::usize>(h1 ^ (h2 + 0x9e3779b97f4a7c15ULL + (h1 << 6) + (h1 >> 2)));
        }
    };

    using GraceNeighborsMap = loia::HashMap<const model::Grace *, loia::Pair<engraving::ChordRest *, engraving::ChordRest *>>;

    inline const model::Root &root() const { return document_.root; }

    inline const model::Index &index() const { return document_.index; }

    // settings
    void import_settings();

    // parts
    void import_parts();
    void create_staff(engraving::Part *part, loia::usize part_index, int staff_num);

    // brackets and barlines
    void import_brackets();

    // global measures
    void import_global_measures();
    void build_lyric_line_verse_map();
    void create_key_sig(engraving::Measure *measure, int key_fifths); // positive = sharps; negative = flats
    void create_time_sig(engraving::Measure *measure, const model::Time &time_sig);
    void set_barline(engraving::Measure *measure, const model::Barline &barline);
    void create_volta(engraving::Measure *measure, const model::Ending &ending);
    // MuseScore cannot place jumps and markers within a measure, so their MNX location is unused.
    void create_jump_or_marker(engraving::Measure *measure, loia::Variant<engraving::JumpType, engraving::MarkerType> type,
                               const loia::Optional<loia::String> &glyph_name = loia::nullopt);
    void create_tempo_mark(engraving::Measure *measure, const model::Tempo &tempo);

    // part measures
    void import_part_measures();
    void import_sequences(loia::usize part_index, loia::usize measure_index, engraving::Measure *measure);
    // `bar_length` is the length of the measure, which a full-measure rest takes.
    bool import_non_grace_events(const model::Sequence &sequence, const model::Rational &bar_length, engraving::Measure *measure,
                                 engraving::track_idx_t cur_track_idx, GraceNeighborsMap &grace_neighbors);
    void update_lyric_line_usage_for_event(const model::Event &event, const model::Sequence &sequence, engraving::Measure *measure,
                                           engraving::track_idx_t cur_track_idx, const model::Rational &start_tick);
    void import_grace_events(const model::Sequence &sequence, const model::Rational &bar_length, engraving::Measure *measure,
                             engraving::track_idx_t cur_track_idx, const GraceNeighborsMap &grace_neighbors);
    engraving::ChordRest *import_event(const model::Event &event, engraving::track_idx_t, engraving::Measure *measure,
                                       const model::Rational &start_tick, const model::Rational &actual_duration,
                                       const loia::Vec<engraving::Tuplet *> &active_tuplets, engraving::TremoloTwoChord *active_tremolo);
    engraving::Tuplet *create_tuplet(const model::Tuplet &mnx_tuplet, engraving::Measure *measure, engraving::track_idx_t cur_track_idx,
                                     const model::Rational &start_tick);
    void create_tremolo(const model::MultiNoteTremolo &mnx_tremolo, engraving::Measure *measure, engraving::track_idx_t cur_track_idx,
                        const model::Rational &start_tick, const model::Rational &end_tick);
    void process_sequence_pass2(const model::Sequence &sequence, const model::Rational &bar_length, engraving::Measure *measure);
    void create_slur(const model::Slur &mnx_slur, engraving::ChordRest *start_cr);
    void create_lyrics(const model::Event &mnx_event, engraving::ChordRest *cr);
    void create_ties(const loia::Vec<model::Tie> &ties, engraving::Note *start_note);
    void create_accidentals(const model::Note &mnx_note, engraving::Note *note, engraving::Measure *measure);
    void import_rest_properties(const model::Rest &mnx_rest, engraving::Rest *rest);
    engraving::Rest *emit_gap_rest(engraving::Measure *measure, engraving::track_idx_t cur_track_idx, const model::Rational &start_tick,
                                   const model::Rational &duration, engraving::Tuplet *tuplet_to_add);
    engraving::Note *create_note(const model::Note &mnx_note, const model::EventEntry &entry, engraving::Chord *chord,
                                 engraving::Staff *base_staff, const engraving::Fraction &tick, engraving::track_idx_t cur_track_idx);
    void create_arpeggios(loia::usize part_index, const model::PartMeasure &mnx_measure);
    void create_beams(const model::PartMeasure &mnx_measure);
    void create_clefs(loia::usize part_index, const loia::Vec<model::PositionedClef> &mnx_clefs, engraving::Measure *measure);
    void create_dynamics(loia::usize part_index, loia::usize measure_index, engraving::Measure *measure);
    void create_dynamic(const model::DynamicGroup &mnx_dynamic, engraving::Segment *segment, loia::usize part_index,
                        engraving::track_idx_t cur_track_idx, bool use_voice_assignment);
    void create_measure_repeats(loia::usize part_index);
    void create_ottavas(loia::usize part_index, const model::PartMeasure &mnx_measure, engraving::Measure *measure);

    // markings
    engraving::Articulation *add_articulation(engraving::ChordRest *cr, model::Orientation orient, engraving::SymId sym_id,
                                              const char *name);
    void add_fermata(engraving::Segment *seg, const model::Fermata &mnx_fermata, engraving::track_idx_t track);
    void import_markings(const model::Event &mnx_event, engraving::ChordRest *cr, const engraving::Fraction &event_end_tick,
                         engraving::Measure *measure = nullptr);
    void import_bow_direction(const model::BowDirection &bow_direction, engraving::ChordRest *cr);
    void import_breath(const model::BreathMark &breath, engraving::ChordRest *cr, const engraving::Fraction &event_end_tick,
                       engraving::Measure *measure = nullptr);
    void import_strong_accent(const model::StrongAccent &strong_accent, engraving::ChordRest *cr);
    void import_tremolo(const model::TremoloSingle &tremolo, engraving::ChordRest *cr);
    void import_fermata(const model::Fermata &mnx_fermata, engraving::ChordRest *cr);

    // utility funcs
    engraving::staff_idx_t mnx_part_staff_to_staff_idx(loia::usize part_index, int staff_num);
    // The first part staff the layout staff shows, or muse::nidx.
    engraving::staff_idx_t mnx_layout_staff_to_staff_idx(const model::Staff &mnx_staff);
    engraving::Measure *mnx_measure_to_measure(loia::usize mnx_meas_idx);
    /// mnx_measure_to_measure for indices that may legitimately not resolve, such as one past
    /// the end of the score. Returns nullptr instead of throwing, so the caller can warn and
    /// carry on rather than aborting the import.
    engraving::Measure *try_mnx_measure_to_measure(loia::usize mnx_meas_idx);
    engraving::ChordRest *mnx_event_id_to_cr(loia::StrView event_id);
    engraving::Note *mnx_note_id_to_note(loia::StrView note_id);
    static void set_and_style_property(engraving::EngravingObject *e, engraving::Pid id, engraving::PropertyValue v);
    engraving::Fraction mnx_measure_pos_to_tick(const model::MeasureRhythmicPosition &meas_pos);
    engraving::staff_idx_t resolve_dynamic_staff(loia::usize part_index, const model::DynamicGroup &mnx_dynamic);
    loia::Optional<engraving::track_idx_t> resolve_voice_track(loia::usize part_index, loia::usize measure_index,
                                                               engraving::staff_idx_t staff_idx, loia::StrView mnx_voice_id);
    void apply_dynamic_orient(engraving::EngravingItem *item, loia::usize part_index, model::MultiStaffOrientation orient);
    void create_hairpin(const model::DynamicGroup &mnx_hairpin, engraving::Segment *segment, loia::usize part_index,
                        engraving::track_idx_t cur_track_idx, bool use_voice_assignment);

    loia::HashMap<loia::Pair<loia::usize, int>, engraving::staff_idx_t, PairHash> mnx_part_staff_to_staff_;
    loia::HashMap<engraving::staff_idx_t, loia::usize> staff_to_mnx_part_;
    loia::HashMap<loia::usize, engraving::Fraction> mnx_meas_to_tick_;
    loia::HashMap<engraving::staff_idx_t, loia::HashMap<loia::String, loia::Pair<engraving::Fraction, engraving::Fraction>>>
        lyric_line_usage_;
    loia::HashMap<engraving::staff_idx_t, loia::HashMap<loia::String, int>> lyric_line_to_verse_;
    // (part, measure) -> the track each imported sequence went to
    loia::HashMap<loia::Pair<loia::usize, loia::usize>, loia::HashMap<const model::Sequence *, engraving::track_idx_t>, PairHash>
        part_measure_sequence_tracks_;
    // Each part's transposition with keyFifthsFlipAt replaced by the value MuseScore can represent.
    loia::Vec<loia::Optional<model::PartTransposition>> part_transpositions_;

    struct GroupBarlineOverrideSpan {
        engraving::staff_idx_t start_staff{};
        engraving::staff_idx_t end_staff{};
        model::BarlineOverride barline_override{};
    };

    loia::Vec<GroupBarlineOverrideSpan> group_barline_overrides_;
    // event tracking
    loia::HashMap<const model::Event *, engraving::ChordRest *> mnx_event_to_cr_;
    loia::HashMap<const model::Note *, engraving::Note *> mnx_note_to_note_;
    loia::HashMap<const model::KitNote *, engraving::Note *> mnx_kit_note_to_note_;
    loia::HashMap<loia::Pair<loia::usize, loia::String>, int, PairHash> mnx_kit_component_to_midi_;

    bool use_beams_{};              // if true, only events in mnx beams arrays should be beamed.
    bool use_accidental_display_{}; // if true, all accidentals are force hide or show.

    engraving::Score *score_{};
    model::Document document_;
};
} // namespace mu::iex::mnxio

// --- src/importexport/mnx/internal/shared/mnxtypesconv.h ---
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

export namespace mu::iex::mnxio {
/// How a MuseScore DynamicType is expressed in MNX.
///
/// MNX spells an accent out as accentPrefix + value + accentSuffix + residualValue, so a
/// single MuseScore dynamic type may need up to four MNX properties to describe it.
struct MnxDynamicMapping {
    loia::Optional<model::DynamicValue> value;                       ///< the dynamic, or the initial attack of an accent
    loia::Optional<model::DynamicValue> residual_value;              ///< the value remaining after an accent's attack (accents only)
    bool is_accent = false;                                          ///< whether MNX models this as a `DynamicAccent`
    model::DynamicPrefix accent_prefix = model::DynamicPrefix::NONE; ///< meaningful only when is_accent is true
    model::DynamicSuffix accent_suffix = model::DynamicSuffix::NONE; ///< meaningful only when is_accent is true
};

// MNX values -> MuseScore values
extern engraving::ArticulationAnchor to_muse_score_articulation_anchor(model::Orientation orient);
extern engraving::BarLineType to_muse_score_bar_line_type(model::BarlineType blt);
extern engraving::BeamMode to_muse_score_beam_mode(int lowest_beam_start);
extern engraving::BracketType to_muse_score_bracket_type(model::StaffSymbol lys);
extern engraving::SymId to_muse_score_breath_mark_sym(const loia::Optional<loia::String> &br_sym);
extern engraving::ClefType to_muse_score_clef_type(const model::Clef &mnx_clef);
extern loia::Vec<loia::String> to_muse_score_dynamic_glyph_names(model::DynamicValue value);
extern loia::StrView to_muse_score_dynamic_glyph_name(model::DynamicPrefix prefix);
extern loia::StrView to_muse_score_dynamic_glyph_name(model::DynamicSuffix suffix);
extern engraving::DurationType to_muse_score_duration_type(model::NoteValueBase nvb);
extern engraving::TDuration to_muse_score_duration(const model::NoteValue &nv);
extern engraving::SymId to_muse_score_fermata_sym_id(const model::FermataSymbol fermata_symbol);
extern engraving::Fraction to_muse_score_fraction(const model::Rational &fraction);
extern engraving::JumpType to_muse_score_jump_type(model::JumpType jt);
extern engraving::Key to_muse_score_key(int fifths);
extern engraving::LyricsSyllabic to_muse_score_lyrics_syllabic(model::EventLyricLineType llt);
extern engraving::NoteVal to_muse_score_note_val(const model::SpelledPitch &pitch, engraving::Key key, int octave_shift);
extern engraving::OttavaType to_muse_score_ottava_type(model::OttavaAmount ottava_amount);
extern engraving::PreferSharpFlat to_muse_score_prefer_sharp_flat(int key_fifths_flip_at);
extern engraving::PlacementV to_muse_score_placement_v(const model::Orientation orient, const engraving::EngravingItem *item);
extern engraving::Fraction to_muse_score_r_tick(const model::RhythmicPosition &position);
extern engraving::SlurStyleType to_muse_score_slur_style_type(model::LineType line_type);
extern engraving::TimeSigType to_muse_score_time_sig_type(loia::Optional<model::TimeSignatureDisplay> display);
extern engraving::TremoloType to_muse_score_tremolo_type(int number_of_beams);
extern engraving::TupletBracketType to_muse_score_tuplet_bracket_type(model::YesNoAuto bracket_option);
extern engraving::TupletNumberType to_muse_score_tuplet_number_type(model::TupletDisplaySetting number_style);

// MuseScore values -> MNX values
extern model::BarlineType to_mnx_bar_line_type(engraving::BarLineType blt);
extern loia::Optional<loia::String> to_mnx_breath_mark_sym(engraving::SymId sym);
extern loia::Optional<model::Clef> to_mnx_clef(engraving::ClefType clef_type);
extern MnxDynamicMapping to_mnx_dynamic_type(engraving::DynamicType type);
/// Recovers an MNX dynamic from the letters that spell it, for dynamics MuseScore renders but
/// has no DynamicType for. Takes arbitrary text rather than pre-validated letters, and returns
/// loia::nullopt unless the whole of it is a dynamic spelling MNX can describe.
extern loia::Optional<MnxDynamicMapping> to_mnx_dynamic_from_letters(loia::StrView dynamic_letters);
/// to_mnx_dynamic_from_letters for text set in a music font. Decomposes each glyph into the letters
/// it spells, so ligatures such as dynamicFFF are read as "fff". Returns loia::nullopt if any
/// glyph is not one MuseScore spells a dynamic with.
extern loia::Optional<MnxDynamicMapping> to_mnx_dynamic_from_sym_ids(loia::Span<const engraving::SymId> sym_ids);
/// The inverse of to_mnx_dynamic_type. Returns loia::nullopt when MuseScore has no type that
/// means exactly what the mapping describes, in which case the dynamic is unclassifiable
/// and belongs in DynamicType::OTHER.
extern loia::Optional<engraving::DynamicType> to_muse_score_dynamic_type(const MnxDynamicMapping &mapping);
extern model::FermataDuration to_mnx_fermata_duration(engraving::FermataType fermata_type);
extern model::FermataSymbol to_mnx_fermata_symbol(engraving::SymId sym);
extern model::Fraction to_mnx_fraction(const engraving::Fraction &fraction);
extern loia::Optional<model::JumpType> to_mnx_jump_type(engraving::JumpType jt);
extern int to_mnx_key_fifths_flip_value(engraving::PreferSharpFlat prefer, const engraving::Interval &key_transposition);
extern model::StaffSymbol to_mnx_layout_symbol(engraving::BracketType bracket_type);
extern model::EventLyricLineType to_mnx_lyric_line_type(engraving::LyricsSyllabic ls);
extern model::Orientation to_mnx_orientation(engraving::ArticulationAnchor anchor);
extern model::Orientation to_mnx_orientation(engraving::PlacementV placement);
extern model::LineType to_mnx_slur_line_type(engraving::SlurStyleType sst);
extern loia::Optional<model::NoteValue> to_mnx_note_value(const engraving::TDuration &duration);
extern loia::Optional<model::OttavaAmount> to_mnx_ottava_amount(engraving::OttavaType ottava_type);
extern loia::Optional<model::Pitch> to_mnx_pitch(const engraving::Note *note);
extern loia::Optional<model::TimeSignatureDisplay> to_mnx_time_signature_display(engraving::TimeSigType type);
extern loia::Optional<model::TimeSignatureUnit> to_mnx_time_signature_unit(int denominator);
extern loia::Optional<int> to_mnx_tremolo_marks(engraving::TremoloType tt);
extern model::YesNoAuto to_mnx_tuplet_bracket_type(engraving::TupletBracketType bracket_option);
extern model::TupletDisplaySetting to_mnx_tuplet_number_type(engraving::TupletNumberType number_style);

// MuseScore -> MuseScore
extern engraving::NoteType dura_type_to_grace_note_type(engraving::DurationType type, bool use_left);

// utilities
extern loia::String make_mnx_voice_id_from_track(int mnx_part_staff_num, engraving::track_idx_t cur_track_idx);
} // namespace mu::iex::mnxio
