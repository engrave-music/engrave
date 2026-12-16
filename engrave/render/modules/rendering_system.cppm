// SPDX-License-Identifier: GPL-3.0-only
module engrave.render:system;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;
import :api;

namespace engrave::score::rendering::score {
struct ScoreLayout {

    static void layout_range(const Score &source, LayoutDataStore &store, const Fraction &st, const Fraction &et);
};

struct BoxLayout {
    static void layout_box(const Box *item, Box::LayoutData *ldata, LayoutContext &ctx); // factory

    static void layout_h_box(const HBox *item, HBox::LayoutData *ldata, LayoutContext &ctx);
    static void layout_h_box2(const HBox *item, LayoutContext &ctx);

    static void layout_v_box(const VBox *item, VBox::LayoutData *ldata, LayoutContext &ctx);

    static void layout_t_box(const TBox *item, TBox::LayoutData *ldata, LayoutContext &ctx);

    static void layout_f_box(const FBox *item, FBox::LayoutData *ldata, LayoutContext &ctx);

private:
    static void layout_base_box(const Box *item, Box::LayoutData *ldata, LayoutContext &ctx); // base class
};

struct HeaderFooterLayout {
    static void layout_header_footer(LayoutContext &ctx, Page *page);

    /// How much the header extends into the page (i.e., not in the margins)
    static double header_extension(const LayoutContext &ctx, const Page *page);

    /// How much the footer extends into the page (i.e., not in the margins)
    static double footer_extension(const LayoutContext &ctx, const Page *page);

    static bool score_has_timestamp_headers_footers(const Score *score);

private:
    static void create_update_header_text(LayoutContext &ctx, Page *page, int area, const loia::String &s);
    static void create_update_footer_text(LayoutContext &ctx, Page *page, int area, const loia::String &s);

    /// Returns false if text is empty and should be removed
    static bool update_header_footer_text(LayoutContext &ctx, Page *page, Text *text, const loia::String &s);

    static void remove_header_text(Page *page, int area);
    static void remove_footer_text(Page *page, int area);

    static TextBlock replace_text_macros(LayoutContext &ctx, const Page *page, const TextBlock &tb);
    static CharFormat format_for_macro(const LayoutContext &ctx, const loia::String &macro);
    static void append_formatted_string(TextFragments &fragments, const loia::String &s, const CharFormat &default_format,
                                        const CharFormat &macro_format);

    static bool contains_timestamp_macros(const loia::String &text);

    static bool must_show_headers_for_page(const LayoutContext &ctx, const Page *page);
    static bool must_show_footers_for_page(const LayoutContext &ctx, const Page *page);
};

struct MMRestLayout {

    static void create_multi_measure_rests_if_need(const Measure *first_measure, LayoutContext &ctx);
    static void layout_mm_rest_range(const Measure *m, LayoutContext &ctx);

private:
    static void create_mm_rest(LayoutContext &ctx, const Measure *first_measure, const Measure *last_measure, const Fraction &len);

    static void reuse_existing_mm_rest(LayoutContext &ctx, Measure *measure, Fraction len);
    static void remove_mm_rest_elements(Measure *measure, LayoutContext &ctx);
    static void clear_display_copies(Measure *measure, LayoutDataStore &store);
    static void populate_display_copies(const Measure *first, const Measure *last, Measure *display, LayoutContext &ctx);
    static void copy_annotations(const Segment *source, Segment *display, const LayoutContext &ctx, bool check_visibility);
    static Segment *copy_elements(const Segment *source, Measure *display, const Fraction &tick, LayoutContext &ctx, bool check_visibility,
                                  bool rendered_source = false);
};
} // namespace engrave::score::rendering::score

// Display-element maintenance. Source repairs live in normalization/normalize.cpp.
namespace engrave::score::rendering::score {
struct ModifyDom {

    static void create_stems(const Measure *measure, LayoutContext &ctx);
    static void sort_measure_segments(const Measure *measure, LayoutContext &ctx);
};

struct PageLayout {

    static void get_next_page(LayoutContext &ctx);
    static void collect_page(LayoutContext &ctx, loia::Span<System *const> *fitted_systems = nullptr);
    static void repair_shared_spanners(LayoutContext &ctx);

private:
    static void layout_page(LayoutContext &ctx, Page *page, double rest_height, double footer_padding, bool squeeze_to_fit);
    static void distribute_staves(LayoutContext &ctx, Page *page, double footer_padding, bool squeeze_to_fit);

    static void layout_cross_staff_elements(LayoutContext &ctx, Page *page);
    static void layout_cross_staff_slurs(LayoutContext &ctx, System *system);
    static void layout_artic_and_fingering_on_cross_staff_beams(LayoutContext &ctx, System *system);

    static void layout_system_dividers(LayoutContext &ctx, Page *page);
    static void update_system_divider(LayoutContext &ctx, System *system, System *next_system, SystemDividerType type, bool needs_divider);
};

struct ScorePageViewLayout {

    static void layout_page_view(const Score *score, LayoutContext &ctx, const Fraction &stick, const Fraction &etick);
    static void layout_headers_footers(LayoutContext &ctx);

private:

    static void init_layout_context(const Score *score, LayoutContext &ctx, const Fraction &stick, const Fraction &etick);
    static void prepare_score(const Score *score, const LayoutContext &ctx);

    static void do_layout(LayoutContext &ctx);

    static void do_layout_headers_footers(LayoutContext &ctx);

    static void layout_finished(const Score *score, LayoutContext &ctx);
};

struct SegmentLayout {

    static void layout_measure_independent_elements(const Segment &segment, track_idx_t track, const LayoutContext &ctx);
    static void set_chord_mag(const Staff *staff, const Segment &segment, track_idx_t start_track, track_idx_t end_track,
                              const LayoutConfiguration &conf);
    static void check_staff_move_validity(const Segment &segment, track_idx_t start_track, track_idx_t end_track, const LayoutContext &ctx);
    static void layout_chord_drumset(const Staff *staff, const Segment &segment, track_idx_t start_track, track_idx_t end_track,
                                     const LayoutConfiguration &conf);

    static void compute_chords_up(const Segment &segment, track_idx_t start_track, track_idx_t end_track, const LayoutContext &ctx);

    static void layout_chords_stem(const Segment &segment, track_idx_t start_track, track_idx_t end_track, const LayoutContext &ctx);
};

struct StaveSharingLayout {
    static bool update_stave_sharing_for_full_system(const MeasureBase *first_mb, const MeasureBase *last_mb, LayoutContext &ctx,
                                                     bool display_measures);
    static void relayout_measures_on_track_map_changed(System *system, LayoutContext &ctx);
    static bool update_stave_sharing_for_last_added_measure(System *system, LayoutContext &ctx);
    static void update_notation_without_recomputing_track_map(const Measure *measure, LayoutContext &ctx);

private:
    using TrackGroup = loia::Vec<track_idx_t>;

    struct StaveSharingContext {
        bool update_for_last_added = true;
        bool track_map_changed = false;
        Fraction s_tick = Fraction(0, 1);
        Fraction e_tick = Fraction(0, 1);
        loia::Vec<const Segment *> all_segments;
        loia::Vec<const Segment *> cr_segments;
        loia::Vec<const Segment *> segments_to_update;
        loia::Vec<const Segment *> cr_segments_to_update;
        loia::Vec<const Spanner *> overlapping_authored_spanners;
        loia::Vec<Spanner *> overlapping_shared_spanners;

        const SharedPart *cur_shared_part = nullptr;
        loia::HashSet<Note *> shared_unison_notes;
        loia::Vec<StaveSharingLabel *> old_stave_sharing_labels;
        loia::Vec<StaveSharingLabel *> updated_stave_sharing_labels;

        const Score *score = nullptr;
        LayoutContext &layout_ctx;
        const MStyle &style;

        StaveSharingContext(const MeasureBase *first, const MeasureBase *last, LayoutContext &ctx, bool display_measures = false);
        loia::Span<const Segment *const> segments_in_range(loia::Span<const Segment *const> segments) const;
        const SharedTrackMap &map_at_tick(const Fraction &tick) const;
        void collect_overlapping_spanners();
    };

    static void update_stave_sharing(StaveSharingContext &ctx);

    static void update_track_maps(StaveSharingContext &ctx);
    static TrackGroup participating_tracks(const StaveSharingContext &ctx);
    static bool is_valid(const SharedTrackMap &map, const TrackGroup &origin_tracks, StaveSharingContext &ctx);
    static loia::Optional<SharedTrackMap> compute_track_map(const TrackGroup &origin_tracks, StaveSharingContext &ctx);

    static bool same_instrument(track_idx_t prev_track, track_idx_t next_track, const Fraction &tick, StaveSharingContext &ctx);
    static bool same_jianpu_numbering(track_idx_t prev_track, track_idx_t next_track, const Fraction &tick, const StaveSharingContext &ctx,
                                      const Staff *destination = nullptr);

    static bool is_unison(track_idx_t prev_track, track_idx_t next_track, StaveSharingContext &ctx);
    static bool can_go_to_same_voice(track_idx_t prev_track, track_idx_t next_track, StaveSharingContext &ctx,
                                     const TrackGroup &cur_track_group, loia::HashSet<const Note *> &local_unison_notes,
                                     const Staff *destination = nullptr);

    static bool check_segment_for_same_voice(const Segment *segment, track_idx_t prev_track, track_idx_t next_track);
    static bool check_clef_key_time_sig_for_same_voice(const Segment *segment, track_idx_t prev_track, track_idx_t next_track);
    static bool seg_has_local_key_sig(const Segment *segment, const SharedPart *shared_part);
    static bool check_segment_annotations_for_same_voice(const Segment *segment, track_idx_t prev_track, track_idx_t next_track);
    static bool check_items_for_same_voice(const Segment *segment, track_idx_t prev_track, track_idx_t next_track,
                                           loia::FnRef<bool(const EngravingItem *, const EngravingItem *)> is_equal);
    static bool check_note_spanners_for_unison(const Note *note1, const Note *note2, const StaveSharingContext &ctx);
    static bool check_spanners_for_same_voice(track_idx_t prev_track, track_idx_t next_track, StaveSharingContext &ctx);
    static bool check_articulations_for_same_voice(const Chord *chord1, const Chord *chord2);

    static bool can_go_to_same_stave(track_idx_t prev_track, track_idx_t next_track, bool allow_voice_crossing, StaveSharingContext &ctx);

    static void update_notation(StaveSharingContext &ctx);
    static void compute_segments_to_update(StaveSharingContext &ctx);
    static void disconnect_all(StaveSharingContext &ctx);

    static EngravingItem *make_shared_item(EngravingItem *origin_item, EngravingItem *possible_shared_item, track_idx_t shared_track,
                                           const EngravingObject *shared_parent, LayoutDataStore &store,
                                           loia::FnRef<bool(const EngravingItem *, const EngravingItem *)> is_equal);

    static void make_shared_notation(StaveSharingContext &ctx);
    static void make_shared_clef_key_time_sigs(StaveSharingContext &ctx);
    static void make_shared_chord_rests(StaveSharingContext &ctx);
    static void make_shared_breaths(StaveSharingContext &ctx);
    static void make_shared_articulations(const Chord *origin_chord, Chord *shared_chord, LayoutDataStore &store);
    static void make_shared_ties_and_note_spanners(const Note *origin_note, Note *shared_note, LayoutDataStore &store);
    static void make_shared_annotations(StaveSharingContext &ctx);
    static void make_shared_spanners(StaveSharingContext &ctx);

    static void make_stave_sharing_labels(StaveSharingContext &ctx);
    static bool unison_note_needs_label(const Note *unison_note, bool &is_for_new_system, StaveSharingContext &ctx);
    static loia::String format_unison_label(const Note *unison_note, const SharedTrackMap &track_map, bool is_for_new_system,
                                            const StaveSharingContext &ctx);
    static StyledText format_instrument_change_lable(const InstrumentChange *origin_change, const InstrumentChange *shared_change,
                                                     const StaveSharingContext &ctx);

    static void manage_voice_property_and_track_for_shared_items(loia::Span<EngravingItem *const> shared_items,
                                                                 track_idx_t start_origin_track, track_idx_t end_origin_track,
                                                                 const SharedTrackMap &track_map);

    static void cleanup(StaveSharingContext &ctx);
    static void fill_rests_if_need(StaveSharingContext &ctx);
    static void add_measure_rests_if_need(StaveSharingContext &ctx);
};

struct SystemHeaderLayout {
    static void update_system_header_width(System *system, LayoutContext &ctx);

    static double layout_brackets(System *system, LayoutContext &ctx);
    static void add_brackets(System *system, const Measure *measure, LayoutContext &ctx);
    static double total_bracket_offset(LayoutContext &ctx);
    static void set_brackets_x_position(System *system, double x_position);
    static void layout_brackets_vertical(System *system, LayoutContext &ctx);

    static void compute_instrument_name_offset(System *system, LayoutContext &ctx);
    static void compute_instrument_names_width(System *system, LayoutContext &ctx);
    static void set_instrument_names_vertical_pos(System *system, LayoutContext &ctx);
    static void set_instrument_names_horizontal_pos(System *system, LayoutDataStore &store);
    static void set_group_brackets_horizontal_pos(System *system);
    static void set_instrument_names(System *system, LayoutContext &ctx);
    static loia::String formatted_instrument_name(const Instrument &instrument, const MStyle &style, bool long_names);

    static loia::String format_shared_voice_label(loia::Span<const Instrument *const> instruments, bool trailing_dot_single,
                                                  bool trailing_dot_multiple, int hyphen_limit);

private:
    static System::BracketData *create_bracket(System *system, LayoutContext &ctx, const BracketItem *bi, loia::usize column,
                                               staff_idx_t staff_idx, loia::Vec<System::BracketData> &bl, const Measure *measure);
    static void compute_group_brackets_widths(System *system, LayoutContext &ctx);
    static void compute_stacked_brackets_width(const System *system, const System::BracketData *first,
                                               loia::Span<const System::BracketData *const> all_group_brackets_ordered_by_column,
                                               double &width, loia::Vec<const System::BracketData *> &stack);

    static void set_shared_part_names(const SharedPart *shared_part, staff_idx_t start_staff_idx, System *system, LayoutContext &ctx,
                                      const Fraction &tick = {0, 1});

    static void update_group_names(System *system, LayoutContext &ctx, const Fraction &tick);
    static bool use_group_names(const loia::String &instrument_group, LayoutContext &ctx);
    static InstrumentName *update_name(System *system, staff_idx_t staff_idx, LayoutContext &ctx, const loia::String &name,
                                       InstrumentNameType type, InstrumentNameRole role);
    static loia::String formatted_instrument_name(const System *system, const Part *part, const Fraction &tick, bool long_names);
    static loia::String formatted_group_name(const System *system, const Part *part, const Fraction &tick, bool long_names);

    static InstrumentLabelVisibility resolve_instrument_label_visibility(const Staff *staff, const Fraction &tick, LayoutContext &ctx,
                                                                         bool first_system);
    static InstrumentNameType resolve_instrument_name_type(InstrumentLabelVisibility visibility);

    static loia::String formatted_shared_staff_label(staff_idx_t staff_idx, const SharedTrackMap &track_map, const SharedPart *shared_part);
    static loia::String format_vertical_shared_label(loia::Span<const Instrument *const> instruments, bool trailing_dot_single);

    static loia::String &resolve_tokens(loia::String &str, const loia::String &name, const loia::String &transposition,
                                        const loia::String &number);
    static double name_width_including_group_brackets(const InstrumentName *name, const System *system);

    static bool stack_labels_vertically(const System *system);
};

struct SystemLayout {
    static System *collect_system(LayoutContext &ctx);
    static void layout_system_elements(System *system, LayoutContext &ctx);

    static void layout_system(System *system, LayoutContext &ctx, double xo1);

    static void hide_empty_staves(System *system, LayoutContext &ctx, bool is_first_system);
    static bool can_change_sys_staff_visibility(const System *system, const staff_idx_t staff_idx);

    static void layout2(System *system, LayoutContext &ctx);
    static void restore_layout2(System *system, LayoutContext &ctx);
    static void set_measure_height(System *system, double height, LayoutContext &ctx);

    static double min_distance(System *top, const System *bottom, const LayoutContext &ctx);

    static void center_elements_between_staves(LayoutDataStore &store, const System *system);
    /* Centers the systems which were laid out during this layout but whose page was not
     * collected (e.g. the first system of the next page, re-laid out by a partial layout),
     * so centerElementsBetweenStaves has not been called for them yet. Call it after the
     * system/page collection loop, before any leftover systems are deleted. */
    static void center_pending_systems(LayoutContext &ctx);
    static void center_big_time_sigs_across_staves(LayoutDataStore &store, const System *system);

    static void update_skyline_for_element(const EngravingItem *element, const System *system, double y_move);
    static void remove_element_from_skyline(const EngravingItem *element, const System *system);

private:
    struct MeasureState {
        const Measure *measure = nullptr;
        double measure_width = 0.0;
        double measure_pos = 0.0;
        loia::BTreeMap<const EngravingItem *, PointF> element_positions;
        loia::BTreeMap<const EngravingItem *, double> element_widths;
        loia::Vec<loia::Pair<const SharedPart *, RenderedStaveSharingStates>> stave_sharing_states;
        bool cur_header = false;
        bool cur_trailer = false;

        void clear();

        void restore_measure(LayoutContext &ctx);
    };

    struct ElementsToLayout {
        System *system;
        loia::Vec<const Measure *> measures;
        loia::Vec<const Segment *> segments;

        loia::Vec<const ChordRest *> chord_rests;
        loia::Vec<const Chord *> chords;
        loia::Vec<const BarLine *> barlines;
        loia::Vec<const TimeSig *> time_sig_above_staves;

        loia::Vec<const MeasureNumber *> measure_numbers;
        loia::Vec<const MMRestRange *> mmr_ranges;
        loia::Vec<const EngravingItem *> markers_and_jumps;

        loia::Vec<const Sticking *> stickings;
        loia::Vec<const EngravingItem *> fermatas_and_tremolo_bars;
        loia::Vec<const FiguredBass *> figured_bass;
        loia::Vec<const Dynamic *> dynamics;
        loia::Vec<const Expression *> expressions;
        loia::Vec<const HarpPedalDiagram *> harp_diagrams;
        loia::Vec<const FretDiagram *> fret_diagrams;
        loia::Vec<const StaffTextBase *> staff_text;
        loia::Vec<const InstrumentChange *> instr_changes;
        loia::Vec<const SystemText *> system_text;
        loia::Vec<const EngravingItem *> play_tech_capo_string_tun_triplet_feel;
        loia::Vec<const RehearsalMark *> reh_marks;
        loia::Vec<const TempoText *> tempo_text;
        loia::Vec<const Image *> images;
        loia::Vec<const Parenthesis *> parenthesis;
        loia::Vec<const Harmony *> harmonies;
        loia::Vec<const PlayCountText *> play_count_text;

        loia::Vec<const Spanner *> slurs;
        loia::Vec<const Spanner *> trills;
        loia::Vec<const Spanner *> hairpins;
        loia::Vec<const Spanner *> ottavas;
        loia::Vec<const Spanner *> pedal;
        loia::Vec<const Spanner *> voltas;
        loia::Vec<const Spanner *> tempo_change_lines;
        loia::Vec<const Spanner *> partial_lyrics_lines;
        loia::Vec<const Spanner *> all_other_spanners;

        loia::Vec<const GuitarBend *> guitar_bends;

        inline ElementsToLayout(System *s) : system(s) {}
    };

    static void collect_elements_to_layout(const Measure *measure, ElementsToLayout &elements, const LayoutContext &ctx);
    static void collect_spanners_to_layout(ElementsToLayout &elements, const LayoutContext &ctx);

    static System *get_next_system(LayoutContext &lc);
    static void create_skylines(const ElementsToLayout &elements_to_layout, LayoutContext &ctx);
    static void process_lines(System *system, LayoutContext &ctx, loia::Span<const Spanner *const> lines, bool align = false);
    static void process_slurs(System *system, LayoutContext &ctx, loia::Span<const Spanner *const> slurs);
    static void layout_ties(const Chord *ch, System *system, const Fraction &stick, LayoutContext &ctx);
    static void do_layout_ties(System *system, loia::Span<const Segment *const> sl, const Fraction &stick, const Fraction &etick,
                               LayoutContext &ctx);
    static void do_layout_note_spanners_linear(System *system, LayoutContext &ctx);
    static void layout_note_anchored_spanners(System *system, const Chord *chord, LayoutDataStore &store);
    static void update_cross_beams(System *system, LayoutContext &ctx);
    static bool measure_has_cross_stuff_or_modified_beams(const Measure *measure);
    static void restore_old_system_layout(System *system, LayoutContext &ctx);
    static void layout_tuplets(loia::Span<const ChordRest *const> chord_rests, LayoutContext &ctx);

    static void layout_ties_and_bends(const ElementsToLayout &elements_to_layout, LayoutContext &ctx);

    static double min_vert_space_for_cross_staff_beams(System *system, staff_idx_t staff_idx1, staff_idx_t staff_idx2, LayoutContext &ctx);

    struct CenterableItem {
        const EngravingItem *item = nullptr;
        Shape shape; // x relative to the system, y relative to the upper staff of the item's gap
        bool is_lyrics = false;
        bool on_upper_gap_staff = false; // whether the item hangs below the upper staff of its gap or sits above the lower one
        static constexpr loia::u32 no_segment = ~loia::u32{0};
        loia::u32 seg_idx = no_segment;
    };

    // The space between two vertically adjacent visible staves
    struct Gap {
        staff_idx_t upper_staff_idx = engrave::base::nidx;
        staff_idx_t lower_staff_idx = engrave::base::nidx;
        double y_staff_diff =
            0.0; // Inside a gap, everything is expressed relative to its upper staff, so we need the y diff between staves
        loia::Vec<CenterableItem> items;
    };

    static bool snap_chain_should_be_centered_between_staves(SnapNode node, const System *system);
    static bool element_should_be_centered_between_staves(const EngravingItem *item, const System *system, bool place_above);
    static bool mm_rest_should_be_centered_between_staves(const MMRest *mm_rest, const System *system);
    static bool whammy_bar_should_be_centered_between_staves(const WhammyBar *wbar, const TextLineBaseSegmentData &seg,
                                                             const System *system);
    static bool element_has_another_stacked_outside(const EngravingItem *element, ElementType element_type, const Shape &element_shape,
                                                    const SkylineLine &skyline_line, loia::u32 seg_idx = CenterableItem::no_segment);
    static bool shapes_stack_vertically(const Shape &shape1, const Shape &shape2, double min_horizontal_clearance);
    static void collect_centerable_items(const System *system, loia::Vec<Gap> &gaps, loia::Vec<const MMRest *> &mm_rests_to_center);
    static loia::Vec<loia::Vec<const CenterableItem *>> group_items_to_center_together(loia::Span<const CenterableItem *const> items,
                                                                                       double min_horizontal_clearance);
    static void center_items_in_gap(LayoutDataStore &store, const Gap &gap, const System *system, double min_horizontal_clearance);
    static double gap_converge_distance(loia::Span<const CenterableItem *const> group, double y_staff_diff,
                                        double min_horizontal_clearance);
    static double convergence_move_for(const CenterableItem *centerable_item, double converge_distance);
    static void center_item_group(LayoutDataStore &store, loia::Span<const CenterableItem *const> group, const System *system,
                                  const SkylineLine &upper_skyline, const SkylineLine &lower_skyline, double y_staff_diff,
                                  double min_horizontal_clearance);
    static void center_mm_rest_between_staves(LayoutDataStore &store, const MMRest *mm_rest, const System *system);

    static bool should_be_justified(System *system, double cur_sys_width, double target_system_width, LayoutContext &ctx);

    static void update_time_sig_above_staves_x_pos(System *system, LayoutContext &ctx);
    static void clear_big_time_sig_not_shown(System *system, LayoutContext &ctx);

    static void layout_sticking(loia::Span<const Sticking *const> stickings, System *system, LayoutContext &ctx);

    static void layout_lyrics(const ElementsToLayout &elements, LayoutContext &ctx);

    static void layout_voltas(const ElementsToLayout &elements_to_layout, LayoutContext &ctx);

    static void layout_dynamic_expression_and_hairpins(const ElementsToLayout &elements_to_layout, LayoutContext &ctx);

    static void layout_parenthesis_and_big_time_sigs(LayoutDataStore &store, const ElementsToLayout &elements_to_layout);

    static void layout_harmonies(loia::Span<const Harmony *const> harmonies, System *system, LayoutContext &ctx);
    static void layout_fret_diagrams(const ElementsToLayout &elements, System *system, LayoutContext &ctx);

    static void align_rests(const ElementsToLayout &elements_to_layout, LayoutContext &ctx);
    static void check_full_measure_rest_collisions(const ElementsToLayout &elements_to_layout, LayoutContext &ctx);
};

void reset_score_layout_data(LayoutContext &ctx);
} // namespace engrave::score::rendering::score
