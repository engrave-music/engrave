// SPDX-License-Identifier: GPL-3.0-only
// MuseScore-Studio-CLA-applies
// Copyright (C) 2021-2026 MuseScore Limited and others
export module engrave.io.mnx;

import loia;
import engrave.io.mnx.model;
import engrave.score.types;
import engrave.score.dom;

export namespace engrave::io::mnx {

struct MnxChordTargetPosition {
    model::Fraction fraction;
    loia::Optional<unsigned> grace_index;
};

struct MnxExporter {
    MnxExporter(const engrave::score::Score *s, bool export_beams = true, bool export_rest_positions = false);
    ~MnxExporter();
    MnxExporter(const MnxExporter &) = delete;
    MnxExporter &operator=(const MnxExporter &) = delete;

    loia::Expected<void, loia::String> export_mnx();

    // The exported document; model::write_document serializes it.
    inline const model::Root &document() const { return root_; }

    inline const loia::HashMap<engrave::score::staff_idx_t, loia::Pair<loia::usize, int>> &staff_to_part_staff() const {
        return staff_to_part_staff_;
    }

    // utility functions
    engrave::score::EID get_or_assign_eid(const engrave::score::EngravingObject *item);
    static loia::String eid_to_string(const engrave::score::EID &eid);
    loia::usize mnx_measure_index_from_measure(const engrave::score::Measure *measure) const;
    loia::Pair<loia::usize, int> mnx_part_staff_from_staff_idx(engrave::score::staff_idx_t staff_idx) const;
    static model::Fermata mnx_fermata_from_fermata(const engrave::score::Fermata *fermata);
    loia::Optional<MnxChordTargetPosition> mnx_chord_target_position(const engrave::score::Chord *chord,
                                                                     const engrave::score::Measure *measure);

private:
    enum struct ContentContext { SEQUENCE, GRACE, TUPLET, TREMOLO };

    struct ExportContext {
        inline ExportContext(const engrave::score::Part *part_in, const engrave::score::Measure *measure_in,
                             model::PartMeasure &mnx_measure_in, engrave::score::staff_idx_t staff_idx_in,
                             engrave::score::voice_idx_t voice_in, int mnx_part_staff_in)
            : part(part_in), measure(measure_in), mnx_measure(mnx_measure_in), staff_idx(staff_idx_in), voice(voice_in),
              mnx_part_staff(mnx_part_staff_in) {}

        const engrave::score::Part *part{};
        const engrave::score::Measure *measure{};
        model::PartMeasure &mnx_measure;
        engrave::score::staff_idx_t staff_idx{};
        engrave::score::voice_idx_t voice{};
        int mnx_part_staff{}; // 1-based staff number within part.
        loia::Vec<const engrave::score::Tuplet *> tuplet_stack;
        loia::HashSet<const engrave::score::ChordRest *> grace_before_emitted;
        loia::HashSet<const engrave::score::ChordRest *> grace_after_emitted;
    };

    void create_global();
    bool create_parts();
    void create_layout(const loia::Vec<const engrave::score::Staff *> &staves, loia::StrView layout_id);
    void create_sequences(const engrave::score::Part *part, const engrave::score::Measure *measure, model::PartMeasure &mnx_measure);
    void create_arpeggios(const engrave::score::Part *part, const engrave::score::Measure *measure, model::PartMeasure &mnx_measure);
    void create_volta(const engrave::score::Volta *volta);
    void create_slur(const engrave::score::Slur *slur);
    void create_hairpin(const engrave::score::Hairpin *hairpin);
    void create_ottava(const engrave::score::Ottava *ottava);
    // `Content` is a sequence or tuplet content list (model::RecursiveVec<model::SequenceItem>) or the
    // event list of a grace note or tremolo (loia::Vec<model::Event>).
    template <class Content>
    void append_content(Content &content, ExportContext &ctx, const loia::Vec<engrave::score::ChordRest *> &chord_rests,
                        ContentContext context);
    void append_grace(model::RecursiveVec<model::SequenceItem> &content, ExportContext &ctx, engrave::score::GraceNotesView grace_notes);
    void create_beam(ExportContext &ctx, engrave::score::ChordRest *chord_rest);
    // These return the index of the last chord/rest they consumed, or nothing when the container
    // cannot be exported (the chord/rest is then exported on its own).
    loia::Optional<loia::usize> append_tuplet(model::RecursiveVec<model::SequenceItem> &content, ExportContext &ctx,
                                              const loia::Vec<engrave::score::ChordRest *> &chord_rests, loia::usize idx,
                                              engrave::score::ChordRest *chord_rest, const engrave::score::Tuplet *tuplet);
    loia::Optional<loia::usize> append_tremolo(model::RecursiveVec<model::SequenceItem> &content, ExportContext &ctx,
                                               const loia::Vec<engrave::score::ChordRest *> &chord_rests, loia::usize idx,
                                               engrave::score::ChordRest *chord_rest);
    template <class Content>
    bool append_event(Content &content, ExportContext &ctx, engrave::score::ChordRest *chord_rest);
    bool create_rest(model::Event &mnx_event, engrave::score::ChordRest *chord_rest);
    bool create_notes(model::Event &mnx_event, engrave::score::ChordRest *chord_rest);
    void create_ties(loia::Optional<loia::Vec<model::Tie>> &mnx_ties, engrave::score::Note *note);
    const engrave::score::Tuplet *find_top_tuplet(engrave::score::ChordRest *chord_rest, const ExportContext &ctx) const;
    void export_drumset_kit(const engrave::score::Part *part, const engrave::score::Instrument *instrument, model::Part &mnx_part);
    void create_markings(model::Event &mnx_event, engrave::score::ChordRest *cr);
    // The exported event of a chord/rest; valid once all content is exported.
    model::Event *mnx_event_from_cr(const engrave::score::ChordRest *cr);

    void export_spanners();

    const engrave::score::Score *score_{};
    model::Root root_;

    // entity tracking
    loia::u64 last_export_id_ = 0;
    loia::HashMap<const engrave::score::EngravingObject *, engrave::score::EID> export_ids_;
    loia::HashMap<const engrave::score::Measure *, loia::usize> meas_to_mnx_meas_;
    loia::HashMap<const engrave::score::ChordRest *, loia::String> cr_to_mnx_event_; // event ids
    loia::HashMap<loia::String, model::Event *> events_by_id_;                       // built after the content is complete
    loia::HashMap<engrave::score::staff_idx_t, loia::Pair<loia::usize, int>> staff_to_part_staff_;
    loia::Vec<const engrave::score::Staff *> exported_staves_;
    loia::HashSet<int> lyric_verses_; // 1-based verses with lyrics; sorted into line_order on emit

    bool export_beams_{true};
    bool export_rest_positions_{false};
};

struct MnxImporter {
    // Only a validated document can be imported; it must outlive the importer.
    MnxImporter(engrave::score::Score *s, const model::ValidatedMnxIndex &doc);
    ~MnxImporter();
    MnxImporter(const MnxImporter &) = delete;
    MnxImporter &operator=(const MnxImporter &) = delete;

    // Builds the score from the document. Fails when the document cannot be bound to the score;
    // the caller then discards the partly built score.
    loia::Expected<void, loia::String> import_mnx();

    inline const model::ValidatedMnxIndex &document() const { return document_; }

    inline engrave::score::Score *score() const { return score_; }

private:
    struct PairHash {
        template <class A, class B>
        loia::usize operator()(const loia::Pair<A, B> &p) const noexcept {
            const loia::u64 h1 = loia::Hash<A>{}(p.first);
            const loia::u64 h2 = loia::Hash<B>{}(p.second);
            return static_cast<loia::usize>(h1 ^ (h2 + 0x9e3779b97f4a7c15ULL + (h1 << 6) + (h1 >> 2)));
        }
    };

    using GraceNeighborsMap = loia::HashMap<const model::Grace *, loia::Pair<engrave::score::ChordRest *, engrave::score::ChordRest *>>;

    // How the document maps onto the score being built. Filled as parts, measures and events are
    // created; every lookup is checked and reports a missing binding as null or nullopt.
    struct ImportBindings {
        loia::Vec<engrave::score::Measure *> measures;                 // per global measure
        loia::Vec<loia::Vec<engrave::score::staff_idx_t>> part_staves; // per part: the score staff of staff number n at [n - 1]
        loia::Vec<loia::usize> staff_parts;                            // per score staff: its part
        loia::HashMap<const model::Event *, engrave::score::ChordRest *> event_crs;
        loia::HashMap<const model::Note *, engrave::score::Note *> notes;
        loia::HashMap<const model::KitNote *, engrave::score::Note *> kit_notes;

        engrave::score::Measure *measure(loia::usize mnx_measure) const;
        loia::Optional<engrave::score::staff_idx_t> staff(loia::usize part, int staff_num) const;
        loia::Optional<loia::usize> part_of_staff(engrave::score::staff_idx_t staff) const;
        engrave::score::ChordRest *chord_rest(const model::Event &event) const;
        engrave::score::Note *note(const model::Note &note) const;
        engrave::score::Note *kit_note(const model::KitNote &note) const;
    };

    inline const model::Root &root() const { return document_.root(); }

    // Records the first binding failure; import_mnx reports it.
    void fail(loia::String message);
    // The JSON pointer of an event, for diagnostics.
    loia::StrView event_pointer(const model::Event &event) const;

    // settings
    void import_settings();

    // parts
    void import_parts();
    void create_staff(engrave::score::Part *part, loia::usize part_index, int staff_num);

    // brackets and barlines
    void import_brackets();

    // global measures
    void import_global_measures();
    void build_lyric_line_verse_map();
    void create_key_sig(engrave::score::Measure *measure, int key_fifths); // positive = sharps; negative = flats
    void create_time_sig(engrave::score::Measure *measure, const model::Time &time_sig);
    void set_barline(engrave::score::Measure *measure, const model::Barline &barline);
    void create_volta(engrave::score::Measure *measure, const model::Ending &ending);
    // MuseScore cannot place jumps and markers within a measure, so their MNX location is unused.
    void create_jump_or_marker(engrave::score::Measure *measure, loia::Variant<engrave::score::JumpType, engrave::score::MarkerType> type,
                               const loia::Optional<loia::String> &glyph_name = loia::nullopt);
    void create_tempo_mark(engrave::score::Measure *measure, const model::Tempo &tempo);

    // part measures
    void import_part_measures();
    void import_sequences(loia::usize part_index, loia::usize measure_index, engrave::score::Measure *measure);
    // `bar_length` is the length of the measure, which a full-measure rest takes.
    bool import_non_grace_events(const model::Sequence &sequence, const model::Rational &bar_length, engrave::score::Measure *measure,
                                 engrave::score::track_idx_t cur_track_idx, GraceNeighborsMap &grace_neighbors);
    void update_lyric_line_usage_for_event(const model::Event &event, const model::Sequence &sequence, engrave::score::Measure *measure,
                                           engrave::score::track_idx_t cur_track_idx, const model::Rational &start_tick);
    void import_grace_events(const model::Sequence &sequence, const model::Rational &bar_length, engrave::score::Measure *measure,
                             engrave::score::track_idx_t cur_track_idx, const GraceNeighborsMap &grace_neighbors);
    engrave::score::ChordRest *import_event(const model::Event &event, engrave::score::track_idx_t, engrave::score::Measure *measure,
                                            const model::Rational &start_tick, const model::Rational &actual_duration,
                                            const loia::Vec<engrave::score::Tuplet *> &active_tuplets,
                                            engrave::score::TremoloTwoChord *active_tremolo);
    engrave::score::Tuplet *create_tuplet(const model::Tuplet &mnx_tuplet, engrave::score::Measure *measure,
                                          engrave::score::track_idx_t cur_track_idx, const model::Rational &start_tick);
    void create_tremolo(const model::MultiNoteTremolo &mnx_tremolo, engrave::score::Measure *measure,
                        engrave::score::track_idx_t cur_track_idx, const model::Rational &start_tick, const model::Rational &end_tick);
    void process_sequence_pass2(const model::Sequence &sequence, const model::Rational &bar_length, engrave::score::Measure *measure);
    void create_slur(const model::Slur &mnx_slur, engrave::score::ChordRest *start_cr);
    void create_lyrics(const model::Event &mnx_event, engrave::score::ChordRest *cr);
    void create_ties(const loia::Vec<model::Tie> &ties, engrave::score::Note *start_note);
    void create_accidentals(const model::Note &mnx_note, engrave::score::Note *note, engrave::score::Measure *measure);
    void import_rest_properties(const model::Rest &mnx_rest, engrave::score::Rest *rest);
    engrave::score::Rest *emit_gap_rest(engrave::score::Measure *measure, engrave::score::track_idx_t cur_track_idx,
                                        const model::Rational &start_tick, const model::Rational &duration,
                                        engrave::score::Tuplet *tuplet_to_add);
    engrave::score::Note *create_note(const model::Note &mnx_note, const model::EventEntry &entry, engrave::score::Chord *chord,
                                      engrave::score::Staff *base_staff, const engrave::score::Fraction &tick,
                                      engrave::score::track_idx_t cur_track_idx);
    void create_arpeggios(loia::usize part_index, const model::PartMeasure &mnx_measure);
    void create_beams(const model::PartMeasure &mnx_measure);
    void create_clefs(loia::usize part_index, const loia::Vec<model::PositionedClef> &mnx_clefs, engrave::score::Measure *measure);
    void create_dynamics(loia::usize part_index, loia::usize measure_index, engrave::score::Measure *measure);
    void create_dynamic(const model::DynamicGroup &mnx_dynamic, engrave::score::Segment *segment, loia::usize part_index,
                        engrave::score::track_idx_t cur_track_idx, bool use_voice_assignment);
    void create_measure_repeats(loia::usize part_index);
    void create_ottavas(loia::usize part_index, const model::PartMeasure &mnx_measure, engrave::score::Measure *measure);

    // markings
    engrave::score::Articulation *add_articulation(engrave::score::ChordRest *cr, model::Orientation orient, engrave::score::SymId sym_id,
                                                   const char *name);
    void add_fermata(engrave::score::Segment *seg, const model::Fermata &mnx_fermata, engrave::score::track_idx_t track);
    void import_markings(const model::Event &mnx_event, engrave::score::ChordRest *cr, const engrave::score::Fraction &event_end_tick,
                         engrave::score::Measure *measure = nullptr);
    void import_bow_direction(const model::BowDirection &bow_direction, engrave::score::ChordRest *cr);
    void import_breath(const model::BreathMark &breath, engrave::score::ChordRest *cr, const engrave::score::Fraction &event_end_tick,
                       engrave::score::Measure *measure = nullptr);
    void import_strong_accent(const model::StrongAccent &strong_accent, engrave::score::ChordRest *cr);
    void import_tremolo(const model::TremoloSingle &tremolo, engrave::score::ChordRest *cr);
    void import_fermata(const model::Fermata &mnx_fermata, engrave::score::ChordRest *cr);

    // utility funcs
    // The first part staff the layout staff shows, or muse::nidx.
    engrave::score::staff_idx_t mnx_layout_staff_to_staff_idx(const model::Staff &mnx_staff);
    engrave::score::ChordRest *mnx_event_id_to_cr(loia::StrView event_id);
    engrave::score::Note *mnx_note_id_to_note(loia::StrView note_id);
    static void set_and_style_property(engrave::score::EngravingObject *e, engrave::score::Pid id, engrave::score::PropertyValue v);
    loia::Optional<engrave::score::staff_idx_t> resolve_dynamic_staff(loia::usize part_index, const model::DynamicGroup &mnx_dynamic);
    loia::Optional<engrave::score::track_idx_t> resolve_voice_track(loia::usize part_index, loia::usize measure_index,
                                                                    engrave::score::staff_idx_t staff_idx, loia::StrView mnx_voice_id);
    void apply_dynamic_orient(engrave::score::EngravingItem *item, loia::usize part_index, model::MultiStaffOrientation orient);
    void create_hairpin(const model::DynamicGroup &mnx_hairpin, engrave::score::Segment *segment, loia::usize part_index,
                        engrave::score::track_idx_t cur_track_idx, bool use_voice_assignment);

    ImportBindings bindings_;
    loia::HashMap<engrave::score::staff_idx_t, loia::HashMap<loia::String, loia::Pair<engrave::score::Fraction, engrave::score::Fraction>>>
        lyric_line_usage_;
    loia::HashMap<engrave::score::staff_idx_t, loia::HashMap<loia::String, int>> lyric_line_to_verse_;
    // (part, measure) -> the track each imported sequence went to
    loia::HashMap<loia::Pair<loia::usize, loia::usize>, loia::HashMap<const model::Sequence *, engrave::score::track_idx_t>, PairHash>
        part_measure_sequence_tracks_;
    // Each part's transposition with keyFifthsFlipAt replaced by the value MuseScore can represent.
    loia::Vec<loia::Optional<model::PartTransposition>> part_transpositions_;

    struct GroupBarlineOverrideSpan {
        engrave::score::staff_idx_t start_staff{};
        engrave::score::staff_idx_t end_staff{};
        model::BarlineOverride barline_override{};
    };

    loia::Vec<GroupBarlineOverrideSpan> group_barline_overrides_;
    loia::HashMap<loia::Pair<loia::usize, loia::String>, int, PairHash> mnx_kit_component_to_midi_;
    loia::Optional<loia::String> failure_;

    bool use_beams_{};              // if true, only events in mnx beams arrays should be beamed.
    bool use_accidental_display_{}; // if true, all accidentals are force hide or show.

    engrave::score::Score *score_{};
    const model::ValidatedMnxIndex &document_;
};

} // namespace engrave::io::mnx
