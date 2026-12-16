// SPDX-License-Identifier: GPL-3.0-only
module engrave.render:items;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;
import :api;

namespace engrave::score::rendering::score {
using AccidentalGroups = loia::Vec<loia::Vec<const Accidental *>>;

struct AccidentalsLayout {
    static void layout_accidentals(loia::Span<const Chord *const> chords, LayoutContext &ctx);

private:
    struct AccidentalsLayoutContext {
        LayoutDataStore &store;
        AccidentalsLayoutContext(LayoutDataStore &output, loia::Vec<const Accidental *> acc, loia::Span<const Chord *const> ch);

        loia::Vec<const Accidental *> all_accidentals;
        loia::Span<const Chord *const> chords;
        AccidentalGroups accidental_sub_chords;
        loia::Vec<const Accidental *> stacked_accidentals;
        loia::HashMap<const Accidental *, loia::Vec<const Accidental *>> octaves;
        loia::HashMap<const Accidental *, loia::Vec<const Accidental *>> seconds;
        Shape stacked_accidentals_shape;
        Shape chords_shape;
        loia::usize sub_chords_count_before_octave_merge = 1;

        inline double spatium() const { return spatium_; }

        inline double vertical_accidental_to_accidental_clearance() const { return vertical_accidental_to_accidental_clearance_; }

        inline double vertical_sharp_to_sharp_clearance() const { return vertical_sharp_to_sharp_clearance_; }

        inline double vertical_accidental_to_chord_clearance() const { return vertical_accidental_to_chord_clearance_; }

        inline double accidental_accidental_distance() const { return accidental_accidental_distance_; }

        inline double additional_padding_for_verticals() const { return additional_padding_for_verticals_; }

        inline double x_pos_split_threshold() const { return x_pos_split_threshold_; }

        inline double x_vertical_alignment_threshold() const { return x_vertical_alignment_threshold_; }

        inline double sharp_and_natural_ledger_line_padding() const { return sharp_and_natural_ledger_line_padding_; }

        inline double reduced_flat_to_note_padding() const { return reduced_flat_to_note_padding_; }

        inline double flat_kerning_of_fourth() const { return flat_kerning_of_fourth_; }

        inline double natural_kerning_of_fourth() const { return natural_kerning_of_fourth_; }

        inline bool order_follow_note_displacement() const { return order_follow_note_displacement_; }

        inline bool align_octaves_across_sub_chords() const { return align_octaves_across_sub_chords_; }

        inline bool keep_seconds_together() const { return keep_seconds_together_; }

        inline bool align_offset_octaves() const { return align_offset_octaves_; }

        inline loia::usize large_group_limit() const {
            return ::engrave::score::rendering::score::AccidentalsLayout::AccidentalsLayoutContext::large_group_limit_;
        }

        inline loia::usize small_group_limit() const {
            return ::engrave::score::rendering::score::AccidentalsLayout::AccidentalsLayoutContext::small_group_limit_;
        }

    private:
        void init_constants();

        double spatium_ = 0.0;
        double vertical_accidental_to_accidental_clearance_ = 0.0;
        double vertical_sharp_to_sharp_clearance_ = 0.0;
        double vertical_accidental_to_chord_clearance_ = 0.0;
        double accidental_accidental_distance_ = 0.0;
        double additional_padding_for_verticals_ = 0.0;
        double x_pos_split_threshold_ = 0.0;
        double x_vertical_alignment_threshold_ = 0.0;
        double sharp_and_natural_ledger_line_padding_ = 0.0;
        double reduced_flat_to_note_padding_ = 0.0;
        double flat_kerning_of_fourth_ = 0.0;
        double natural_kerning_of_fourth_ = 0.0;
        bool order_follow_note_displacement_ = false;
        bool align_octaves_across_sub_chords_ = false;
        bool keep_seconds_together_ = false;
        bool align_offset_octaves_ = false;

        static constexpr loia::usize small_group_limit_ = 3;
        static constexpr loia::usize large_group_limit_ = 6;
    };

    struct AccidentalsVectorView {
        inline explicit AccidentalsVectorView(loia::Vec<const Accidental *> &vec) : begin_(vec.begin()), end_(vec.end()) {}

        using iterator = loia::Vec<const Accidental *>::iterator;

        inline iterator begin() { return begin_; }

        inline iterator end() { return end_; }

        inline bool empty() const { return begin_ == end_; }

        inline const Accidental *&pop_front() {
            if (empty()) loia::panic("AccidentalsVectorView::pop_front(): empty view");
            const Accidental *&v = *begin_;
            ++begin_;
            return v;
        }

        inline const Accidental *&pop_back() {
            if (empty()) loia::panic("AccidentalsVectorView::pop_back(): empty view");
            --end_;
            return *end_;
        }

        inline bool remove(const Accidental *v) {
            return remove_if([v](const Accidental *item) { return item == v; });
        }

        template <typename Predicate>
        bool remove_if(Predicate &&pred) {
            auto original_end = end_;
            auto dst = begin_;
            for (auto it = begin_; it != end_; ++it) {
                if (!pred(*it)) {
                    if (dst != it) *dst = loia::move(*it);
                    ++dst;
                }
            }
            end_ = dst;
            return end_ != original_end;
        }

        template <typename Predicate>
        bool reverse_remove_if(Predicate &&pred) {
            auto original_begin = begin_;
            auto dst = end_;
            for (auto it = end_; it != begin_;) {
                --it;
                if (!pred(*it)) {
                    --dst;
                    if (dst != it) *dst = loia::move(*it);
                }
            }
            begin_ = dst;
            return begin_ != original_begin;
        }

    private:
        iterator begin_;
        iterator end_;
    };

    static void collect_accidentals(loia::Span<const Chord *const> chords, loia::Vec<const Accidental *> &all_accidentals,
                                    loia::Vec<const Accidental *> &redundant_accidentals,
                                    loia::Vec<const Accidental *> &invisible_accidentals);
    static bool accidental_is_redundant(const Accidental *acc, loia::Span<const Accidental *const> all_accidentals);

    static void do_accidental_placement(AccidentalsLayoutContext &ctx);

    static void find_octaves_and_seconds(AccidentalsLayoutContext &ctx);

    static void split_into_sub_chords(AccidentalsLayoutContext &ctx);
    static void merge_adjacent_sub_groups_if_too_small(AccidentalsLayoutContext &ctx);
    static void merge_sub_groups_with_octaves_across(AccidentalsLayoutContext &ctx);

    static void create_chords_shape(AccidentalsLayoutContext &ctx);

    static void layout_sub_chord(loia::Vec<const Accidental *> &accidentals, AccidentalsLayoutContext &ctx);
    static void stack_accidental(const Accidental *acc, AccidentalsLayoutContext &ctx);

    static void compute_ordering(loia::Vec<const Accidental *> &accidentals, AccidentalsLayoutContext &ctx);
    static AccidentalGroups split_into_priority_groups(loia::Span<const Accidental *const> accidentals, AccidentalsLayoutContext &ctx);

    static AccidentalGroups split_according_to_accid_displacement(loia::Span<const Accidental *const> accidentals,
                                                                  const AccidentalsLayoutContext &ctx);
    static AccidentalGroups group_accidentals_by_x_pos(loia::Span<const Accidental *const> accidentals,
                                                       const AccidentalsLayoutContext &ctx);
    static void move_octaves_to_second_group(const AccidentalsLayoutContext &ctx, AccidentalGroups &sub_groups);

    static AccidentalGroups split_according_to_note_displacement(loia::Span<const Accidental *const> accidentals,
                                                                 const AccidentalsLayoutContext &ctx);
    static AccidentalGroups group_accidentals_by_note_x_pos(loia::Span<const Accidental *const> accidentals);
    static void move_seconds_in_same_group(const AccidentalsLayoutContext &ctx, AccidentalGroups &sub_groups);

    static void determine_stacking_order(loia::Vec<const Accidental *> &accidentals, AccidentalsLayoutContext &ctx);
    static void compute_standard_ordering(loia::Vec<const Accidental *> &accidentals, AccidentalsLayoutContext &ctx);
    static void compute_compact_ordering(loia::Vec<const Accidental *> &accidentals, AccidentalsLayoutContext &ctx);
    static void compute_ordering_with_least_columns(loia::Vec<const Accidental *> &accidentals, AccidentalsLayoutContext &ctx);
    static void find_and_insert_second(const Accidental *acc, loia::Vec<const Accidental *> &accidentals_placed,
                                       AccidentalsVectorView &accidentals_to_place, AccidentalsLayoutContext &ctx);
    static bool find_and_insert_octave(const Accidental *acc, loia::Vec<const Accidental *> &accidentals_placed,
                                       AccidentalsVectorView &accidentals_to_place, AccidentalsLayoutContext &ctx, bool accept_above = true,
                                       bool accept_below = true);

    static void apply_ordering_offsets(LayoutDataStore &store, loia::Vec<const Accidental *> &accidentals);

    static double min_accidental_to_chord_distance(const Accidental *acc, const Shape &acc_shape, const AccidentalsLayoutContext &ctx);
    static double kerning_limitations_into_chord(const Accidental *acc, const Shape &acc_shape, const ShapeElement &chord_element,
                                                 const AccidentalsLayoutContext &ctx);
    static double compute_padding(const Accidental *acc, const ShapeElement &chord_element, const AccidentalsLayoutContext &ctx);

    static double min_accidental_to_accidental_group_distance(const Accidental *acc, Shape acc_shape, const Shape &accidentals_shape,
                                                              const AccidentalsLayoutContext &ctx);
    static double kerning_of_fourth(const Shape &acc_shape, const ShapeElement &acc_group_shape_element,
                                    const AccidentalsLayoutContext &ctx);
    static void check_zero_column(const Accidental *acc, const AccidentalsLayoutContext &ctx);

    static double additional_padding_for_verticals(const Accidental *acc, const EngravingItem *item, ElementType item_type,
                                                   const AccidentalsLayoutContext &ctx);

    static void vertically_align_accidentals(AccidentalsLayoutContext &ctx);
    static void collect_vertical_sets_of_offset_octaves(loia::HashSet<const Accidental *> &accidentals_already_grouped,
                                                        loia::BTreeMap<const Accidental *, loia::Vec<const Accidental *>> &vertical_sets,
                                                        AccidentalsLayoutContext &ctx);
    static void collect_vertical_sets(loia::HashSet<const Accidental *> &accidentals_already_grouped,
                                      loia::BTreeMap<const Accidental *, loia::Vec<const Accidental *>> &vertical_sets,
                                      AccidentalsLayoutContext &ctx);
    static void align_vertical_sets(AccidentalGroups &vert_sets, AccidentalsLayoutContext &ctx);

    static double vertical_padding(const Accidental *acc1, const Accidental *acc2, const AccidentalsLayoutContext &ctx);
    static bool can_fit_in_same_column(const Accidental *acc1, const Accidental *acc2, AccidentalsLayoutContext &ctx);

    static double horizontal_padding(const Accidental *acc1, const Accidental *acc2, const AccidentalsLayoutContext &ctx);

    static bool is_exception_of_fourth(const Accidental *acc1, const Accidental *acc2);
    static bool is_exception_of_naturals_sixth(const Accidental *acc1, const Accidental *acc2);
    static bool is_octave(const Accidental *acc1, const Accidental *acc2);

    static void set_xpos_relative_to_segment(LayoutDataStore &store, const Accidental *accidental, double x);
    static double x_pos_relative_to_segment(const Accidental *accidental);

    static void sort_top_down(loia::Vec<const Accidental *> &accidentals);

    static bool keep_accidentals_close_to_chord(const Chord *chord);
};

struct ArpeggioLayout {
private:
    static constexpr int arbitrary_arpeggio_length = loia::max_value<int>();
public:

    static void layout_arpeggio2(const Arpeggio *item, LayoutContext &ctx);

    static double inset_distance(const Arpeggio *item, const LayoutContext &ctx, double mag, const Chord *chord);
    static double inset_distance(const Arpeggio *item, const LayoutContext &ctx, double mag, const Chord *chord,
                                 const loia::Vec<const Accidental *> &accidentals);
    static double inset_top(const Arpeggio *item, const Chord *c);
    static double inset_bottom(const Arpeggio *item, const Chord *c);
    static double inset_width(const Arpeggio *item);
    static void clear_accidentals(const Arpeggio *item, LayoutContext &ctx);

    static double compute_height(const Arpeggio *item);
    static double calc_top(const Arpeggio *item, const LayoutConfiguration &conf);
    static double calc_bottom(const Arpeggio *item, double arpeggio_height, const LayoutConfiguration &conf);
};

struct BeamLayout {

    static void layout(const Beam *item, const LayoutContext &ctx);
    static void layout_if_need(const Beam *item, const LayoutContext &ctx);
    static void layout1(const Beam *item, LayoutContext &ctx);

    static bool is_start_of_non_cross_beam(const ChordRest *cr);
    static bool is_start_of_cross_beam(const ChordRest *cr);
    static void detach_beam_for_layout(LayoutDataStore &store, const ChordRest *cr, bool beamed);
    static void create_beams(LayoutContext &ctx, const Measure *measure);
    static void restore_beams(const Measure *m, LayoutContext &ctx);
    static bool measure_may_have_beams_joined_into_next(const Measure *measure);
    static void break_cross_measure_beams(const Measure *measure, LayoutContext &ctx);
    static void layout_non_cross_beams(const ChordRest *cr, LayoutContext &ctx);
    static void vertical_adjust_beamed_rests(const Rest *rest, const Beam *beam, LayoutContext &ctx);
    static void check_cross_pos_and_stem_consistency(const Beam *beam, LayoutContext &ctx);

    static PointF chord_beam_anchor(const Beam *item, const ChordRest *chord, ChordBeamAnchorType anchor_type);
    static double chord_beam_anchor_y(const Beam *item, const ChordRest *chord);
    static void set_trem_anchors(const Beam *item, const LayoutContext &ctx);

private:
    static void beam_grace_notes(LayoutContext &ctx, const Chord *main_note, bool after);

    static void layout2(const Beam *item, const LayoutContext &ctx, loia::Span<const ChordRest *const> chord_rests, SpannerSegmentType,
                        int frag);

    static void create_beam_segments(const Beam *item, const LayoutContext &ctx, loia::Span<const ChordRest *const> chord_rests);
    static bool calc_is_beamlet_before(const Beam *item, const Chord *chord, int i, int level, bool is_after32_break,
                                       bool is_after64_break);
    static void create_beam_segment(const Beam *item, const LayoutContext &ctx, const ChordRest *start_chord, const ChordRest *end_chord,
                                    int level, bool short_stems);
    static void create_beamlet_segment(const Beam *item, const LayoutContext &ctx, const ChordRest *chord, bool is_before, int level);

    static bool compute_up_for_moved_cross(LayoutDataStore &store, const Beam *item);
};

struct ChordBracketLayout {
    static void layout_segment(const Segment *segment, LayoutContext &ctx);
    static void update_horizontal_spacing(const Segment *first_segment, const Segment *second_segment, staff_idx_t staff_idx,
                                          double squeeze_factor, double &min_distance);
    static void update_vertical_geometry(const ChordBracket *bracket, LayoutContext &ctx);

private:
    struct BracketVisualSpan {
        staff_idx_t top_staff = 0;
        staff_idx_t bottom_staff = 0;

        // Staff-local coordinates.
        double top_y = 0.0;
        double bottom_y = 0.0;
    };

    static BracketVisualSpan bracket_visual_span(const ChordBracket *bracket);
    static Shape bracket_collision_shape(const ChordBracket *bracket, const BracketVisualSpan &span, staff_idx_t staff_idx, double x);
    static void layout_horizontal(LayoutDataStore &store, const ChordBracket *bracket);
};

struct GuitarBendLayout {
    /* If system is different from nullptr, only the segment belonging to it is laid out.
     * Otherwise, all segments which have a system are laid out. */
    static void update_segments_and_layout(const GuitarBend *item, LayoutContext &ctx, System *system = nullptr);
    static void update_hold_segments_and_layout(const GuitarBend *item, LayoutContext &ctx, System *system = nullptr);

    static void layout_standard_staff(const GuitarBend *bend, GuitarBendSegmentData &seg, LayoutContext &ctx);
    static void layout_tab_staff(const GuitarBend *bend, GuitarBendSegmentData &seg, LayoutContext &ctx);
    static void layout_hold_line(const GuitarBend *bend, GuitarBendHoldSegmentData &seg);

private:
    // Standard staff layout
    static void layout_angular_bend(const GuitarBend *bend, GuitarBendSegmentData &seg, LayoutContext &ctx);
    static void compute_up(LayoutDataStore &store, const GuitarBend *item);
    static void compute_is_inside(LayoutDataStore &store, const GuitarBend *item);
    static void avoid_bad_staff_line_intersection(const GuitarBend *bend, const GuitarBendSegmentData &seg, PointF &point);
    static void adjust_x(LayoutDataStore &store, const GuitarBend *bend, const GuitarBendSegmentData &seg, PointF &start_pos,
                         PointF &end_pos, const Note *start_note, const Note *end_note);
    static void layout_slight_bend(const GuitarBend *bend, GuitarBendSegmentData &seg, LayoutContext &);

    // TAB layout
    static void layout_bend_tab_staff(const GuitarBend *bend, GuitarBendSegmentData &seg, LayoutContext &ctx);
    static PointF compute_start_pos(const GuitarBend *bend, const GuitarBendSegmentData &seg, const Note *start_note, double dist_above_tab,
                                    double vertical_pad, double arrow_height);
    static PointF compute_end_pos(const GuitarBend *bend, const GuitarBendSegmentData &seg, const Note *end_note, double dist_above_tab,
                                  double vertical_pad, double arrow_height, double arrow_width, const PointF &start_pos,
                                  const PointF &prev_end_point);
    static void check_conflict_with_other_bends(const GuitarBend *bend, GuitarBendSegmentData &seg);
    static bool start_on_end_note(const GuitarBend *bend);
};

struct GuitarDiveLayout {
    friend struct GuitarBendLayout;

    static void update_dive_sequences(loia::Span<const engrave::score::GuitarBend *const> bends, const LayoutContext &ctx);
    static void layout_dive_tab_staff(const GuitarBend *bend, GuitarBendSegmentData &seg, LayoutContext &ctx);

private:
    struct PrevSegmentRef {
        const LineSegmentDataBase *seg = nullptr;
        bool is_hold = false;
    };

    static PointF compute_start_pos_on_staff(const GuitarBend *bend, const GuitarBendSegmentData &seg, LayoutContext &ctx);
    static PointF compute_end_pos_on_staff(const GuitarBend *bend, const GuitarBendSegmentData &seg, LayoutContext &ctx);

    static PointF compute_start_pos_above_staff(const GuitarBend *bend, const GuitarBendSegmentData &seg, LayoutContext &ctx);
    static PointF compute_end_pos_above_staff(const GuitarBend *bend, const GuitarBendSegmentData &seg, LayoutContext &);

    static PrevSegmentRef find_prev_hold_or_bend_segment(const GuitarBend *bend, const GuitarBendSegmentData &seg,
                                                         bool exclude_full_release_dive = false);

    static void layout_dip(const GuitarBend *bend, GuitarBendSegmentData &seg, LayoutContext &ctx);
    static void layout_scoop(const GuitarBend *bend, GuitarBendSegmentData &seg, LayoutContext &ctx);

    static RectF get_note_and_parentheses_shape(const Note *note);
};

struct ParenthesisLayout {
    static void layout_parentheses(const EngravingItem *parent, const LayoutContext &ctx);
    static void layout_chord_parentheses(const Chord *chord, Chord::LayoutData *ldata);
    static void layout_parenthesis(const Parenthesis *item, Parenthesis::LayoutData *ldata, const LayoutContext &ctx);

    static double compute_parenthesis_padding(const EngravingItem *item1, ElementType type1, const EngravingItem *item2, ElementType type2);
    static double compute_internal_parenthesis_padding(const EngravingItem *item1, ElementType type1, const EngravingItem *item2,
                                                       ElementType type2);

    static void create_path_and_shape(const Parenthesis *item, Parenthesis::LayoutData *ldata);
    static void create_smufl_shape(const Parenthesis *item, Parenthesis::LayoutData *ldata);
    static void create_path_and_shape(const EngravingItem *owner, ParenthesisData &data, double spatium);
    static void create_smufl_shape(const EngravingItem *owner, ParenthesisData &data, double mag_s);
private:
    static void layout_parentheses(const Parenthesis *left_paren, const Parenthesis *right_paren, Shape &dummy_item_shape,
                                   bool item_add_to_skyline, const LayoutContext &ctx);

    static void set_layout_values(const Parenthesis *item, Parenthesis::LayoutData *ldata, const LayoutContext &ctx);
    static void set_clef_values(const Parenthesis *item, Parenthesis::LayoutData *ldata);
    static void set_time_sig_values(const Parenthesis *item, Parenthesis::LayoutData *ldata, const LayoutContext &ctx);
    static void set_chord_values(const Chord *chord, const NoteParenthesisInfo &info, ParenthesisData &data);
    static void set_harmony_values(const Parenthesis *item, Parenthesis::LayoutData *ldata, const LayoutContext &ctx);
    static void set_default_values(const Parenthesis *item, Parenthesis::LayoutData *ldata);

    static Shape get_parent_shape(const EngravingItem *parent);

    static Shape get_note_shape(const Note *note);

    static bool is_internal_paren_padding(const EngravingItem *item1, ElementType type1, const EngravingItem *item2, ElementType type2);
    static double compute_external_parenthesis_padding(const EngravingItem *item1, ElementType type1, const EngravingItem *item2,
                                                       ElementType type2);
};

using RestGroup = loia::Vec<const Rest *>;
using RestGroups = loia::Vec<RestGroup>;
using InterruptionPoints = loia::Array<loia::SmallVec<Fraction, 8>, ::engrave::score::voices>;

struct RestLayout {
    static void layout_rest(const Rest *item, Rest::LayoutData *ldata, const LayoutContext &ctx);
    static void fill_shape(const Rest *item, Rest::LayoutData *ldata, const LayoutConfiguration &conf);

    static void resolve_vertical_rest_conflicts(LayoutContext &ctx, const Segment *segment, staff_idx_t staff_idx);
    static void resolve_rest_vs_chord(LayoutDataStore &store, loia::Span<const Rest *const> rests, loia::Span<const Chord *const> chords,
                                      const Staff *staff, const Segment *segment);
    static void resolve_rest_vs_rest(loia::Span<const Rest *const> rests, const Staff *staff, const Segment *segment, LayoutContext &ctx,
                                     bool consider_beams = false);

    static void align_rests(const System *system, LayoutContext &ctx);
    static void check_full_measure_rest_collisions(const System *system, LayoutContext &ctx);

private:
    static void fill_shape(const Rest *item, Rest::LayoutData *ldata);
    static void fill_shape(const MMRest *item, MMRest::LayoutData *ldata, const LayoutConfiguration &conf);

    static int compute_natural_line(int lines);
    static int compute_voice_offset(const Rest *item, Rest::LayoutData *ldata); // Vertical displacement in multi-voice cases
    static int compute_whole_or_breve_rest_offset(const Rest *item, int voice_offset, int lines);

    static void update_symbol(const Rest *item, Rest::LayoutData *ldata);

    static RestGroups compute_rest_groups(const System *system, LayoutContext &ctx);
    static InterruptionPoints compute_interruption_points(const Measure *measure, staff_idx_t staff_idx);

    static void layout_rest_for_jianpu(const Rest *item, Rest::LayoutData *ldata, const LayoutContext &ctx);
};

struct SlurTieLayout {
    struct TieSegRef {
        const Tie *tie = nullptr;
        SlurTieSegmentData *seg = nullptr;
    };

    static loia::u32 layout_system(const Slur *item, System *system, LayoutContext &ctx);
    static void layout_tapping_half_slur(const Tapping *tapping, TappingHalfSlurData &half_slur, System *system, LayoutContext &ctx);

    static SlurTieSegmentData *layout_tie_for(const Tie *item, System *system, LayoutContext &ctx);
    static SlurTieSegmentData *layout_tie_back(const Tie *item, System *system, LayoutContext &ctx);
    static void resolve_vertical_tie_collisions(const loia::Vec<TieSegRef> &stacked_ties);

    static void compute_up(const Slur *slur, LayoutContext &ctx);
    static void calculate_direction(const Tie *item, const LayoutContext &ctx);

    static void compute_bezier(const Tie *tie, SlurTieSegmentData &tie_seg, PointF shoulder_offset = PointF());
    static void compute_bezier(const Slur *slur, SlurTieSegmentData &slur_seg, PointF shoulder_offset = PointF(),
                               const LayoutContext *ctx = nullptr);
    static double note_optical_center_for_tie(const Note *note, bool up);
    static void create_slur_segments(const Slur *item, LayoutContext &ctx);

    static void adjust_overlapping_slurs(const loia::Vec<System::SpannerSegmentRef> &segment_refs, const LayoutContext *ctx = nullptr);

    static void layout_laissez_vib_chord(const Chord *chord, LayoutContext &ctx);

private:
    static void slur_pos(const Slur *item, SlurTiePos *sp, LayoutContext &ctx);
    static void adjust_for_tapping_half_slurs(const Tapping *tapping, bool up, SlurTiePos *sp, const Note *end_note);
    static void avoid_pre_bends_on_tab(const Chord *sc, const Chord *ec, SlurTiePos *sp);
    static void fix_articulations(const ChordRest *start_cr, const ChordRest *end_cr, double spatium, PointF &pt, const Chord *c, double up,
                                  bool stem_side);
    static void adjust_end_points(const EngravingItem *owner, bool up, SlurTieSegmentData &slur_seg);
    static void adjust_slur_floating_end_point_angles(const Slur *slur, const SlurTieSegmentData &slur_seg, PointF &p1, PointF &p2,
                                                      bool incoming_partial, bool outgoing_partial);

    static void layout_segment(const Slur *slur, SlurTieSegmentData &seg, const PointF &p1, const PointF &p2, const LayoutContext *ctx);
    static void avoid_collisions(const Slur *slur, SlurTieSegmentData &slur_seg, PointF &pp1, PointF &p2, PointF &p3, PointF &p4,
                                 engrave::base::draw::Transform &to_system_coordinates, double &slur_angle, const LayoutContext *ctx);
    static Shape get_segment_shapes(const Slur *slur, const SlurTieSegmentData &slur_seg, const ChordRest *start_cr,
                                    const ChordRest *end_cr, const LayoutContext *ctx);
    static Shape get_segment_shape(const Slur *slur, const SlurTieSegmentData &slur_seg, const Segment *seg, const ChordRest *start_cr,
                                   const ChordRest *end_cr);
    static void add_min_clearance_to_shapes(Shape &seg_shapes, double spatium, bool slur_up, const ChordRest *start_cr,
                                            const ChordRest *end_cr);
    static double compute_arc_clearance(double spatium, double slur_length, double slur_angle);
    static void compute_adjustment_balance(const Slur *slur, const SlurTieSegmentData &slur_seg, const ChordRest *start_cr,
                                           const ChordRest *end_cr, double &left_balance, double &right_balance);
    static bool has_articulation_above(bool slur_up, const ChordRest *chord_rest);
    static double compute_adjustment_step(int up_sign, double spatium, double slur_length);
    static bool stem_side_for_beam(const ChordRest *cr, bool up, bool start);

    static bool is_over_beams(const ChordRest *start_cr, const ChordRest *end_cr, bool up);
    static double compute_shoulder_height(const EngravingItem *owner, bool is_tapping_half_slur, bool up, const ChordRest *start_cr,
                                          const ChordRest *end_cr, double slur_length_in_sp, PointF shoulder_offset);

    static double ending_x_for_open_ended_slur_tie(const Measure *measure, staff_idx_t staff_idx);

    static bool tie_segment_should_be_skipped(const Tie *item);
    static void compute_start_and_end_system(const Tie *item, SlurTiePos &slur_tie_pos);
    static PointF compute_default_start_or_end_point(const Tie *tie, Grip start_or_end);
    static void correct_for_cross_staff(const Tie *tie, SlurTiePos &s_pos, SpannerSegmentType type);
    static void force_horizontal(const Tie *tie, SlurTiePos &s_pos);
    static void correct_for_jianpu(const Tie *item, SlurTiePos &s_pos);
    static void adjust_x(const Tie *tie, SlurTieSegmentData &tie_segment, SlurTiePos &s_pos, Grip start_or_end);
    static void adjust_xfor_ledger_lines(const Tie *tie, bool start, const Chord *chord, const Note *note, const PointF &chord_system_pos,
                                         double padding, double &resulting_x);
    static void adjust_yfor_ledger_lines(const Tie *tie, SlurTieSegmentData &tie_segment, SlurTiePos &s_pos);
    static void adjust_y(const Tie *tie, SlurTieSegmentData &tie_segment);
    static bool has_end_point_above_note(const Tie *tie, const SlurTieSegmentData &tie_segment);

    static double default_stem_length_start(const TremoloTwoChord *tremolo);
    static double default_stem_length_end(const TremoloTwoChord *tremolo);

    static bool is_direction_mixture(const Chord *c1, const Chord *c2, LayoutContext &ctx);

    static void compute_mid_thickness(const EngravingItem *owner, bool is_slur, SlurStyleType style_type, double scaling_factor,
                                      SlurTieSegmentData &slur_tie_seg, double slur_tie_length_in_sp);
    static void fill_shape(const EngravingItem *owner, ElementType seg_type, SlurStyleType style_type, SlurTieSegmentData &slur_tie_seg,
                           double slur_tie_length_in_sp);
    static bool should_hide_slur_segment(const Slur *slur);

    static void add_line_attach_points(const Tie *tie, const SlurTieSegmentData &segment, LayoutDataStore &store);
    static void add_partial_tie_line_attach_points(const PartialTie *tie, const SlurTieSegmentData &segment, LayoutDataStore &store);

    static void calculate_is_inside(const Tie *item, LayoutDataStore &store);

    static SlurTieSegmentData *create_laissez_vib_segment(const LaissezVib *item, LayoutContext &ctx);
    static void calculate_laissez_vib_x(const LaissezVib *lv, SlurTieSegmentData &segment, SlurTiePos &s_pos, bool smufl);
    static void calculate_laissez_vib_y(const LaissezVib *lv, SlurTieSegmentData &segment, SlurTiePos &s_pos);

    static SlurTieSegmentData *create_partial_tie_segment(const PartialTie *item, LayoutContext &ctx);
    static SlurTieSegmentData *layout_partial_tie(const PartialTie *item, LayoutContext &ctx);

    static void set_partial_tie_end_pos(const PartialTie *item, SlurTiePos &s_pos);
};

struct StemLayout {
    // all in spatium units
    static constexpr double stafftype_tab_defaultstemlen_up = 3.0;
    static constexpr double stafftype_tab_defaultstemdist_up = 1.0;
    static constexpr double stafftype_tab_defaultstemposy_up =
        -::engrave::score::rendering::score::StemLayout::stafftype_tab_defaultstemdist_up;
    static constexpr double stafftype_tab_defaultstemlen_dn = 3.0;
    static constexpr double stafftype_tab_defaultstemdist_dn = 1.0;
    static constexpr double stafftype_tab_defaultstemposy_dn =
        ::engrave::score::rendering::score::StemLayout::stafftype_tab_defaultstemdist_dn;
    static constexpr double stafftype_tab_defaultstemlen_thru = 3.5;
    static constexpr double stafftype_tab_defaultstemposx = 0.75;
    // TAB STEM NOTATION
    // the ratio between the length of a full stem and the length of a short stem
    // (used for half note stems, in some TAB styles)
    static constexpr double stafftype_tab_shortstemratio = 0.5;
    // metrics of slashes through half note stems
    static constexpr double stafftype_tab_slash_width = 1.2;  /* X width of half note slash */
    static constexpr double stafftype_tab_slash_slanty = 0.8; /* the Y coord of the slash slant */
    static constexpr double stafftype_tab_slash_thick = 0.4;  /* slash thickness */
    static constexpr double stafftype_tab_slash_displ = 0.8;  /* the total displacement between one slash and the next:
                                                      includes slash thickness and empty space between slashes*/
    // the total height of a double slash
    static constexpr double stafftype_tab_slash_2_totheight = (::engrave::score::rendering::score::StemLayout::stafftype_tab_slash_thick +
                                                               ::engrave::score::rendering::score::StemLayout::stafftype_tab_slash_displ +
                                                               ::engrave::score::rendering::score::StemLayout::stafftype_tab_slash_slanty);
    // the initial Y coord for a double shash on an UP stem = topmost corner of topmost slash
    static constexpr double stafftype_tab_slash_2_starty_up =
        ((::engrave::score::rendering::score::StemLayout::stafftype_tab_defaultstemlen_up -
          ::engrave::score::rendering::score::StemLayout::stafftype_tab_slash_2_totheight) *
         0.5);
    // the initial Y coord for a double shash on an DN stem = topmost corner of topmost slash
    static constexpr double stafftype_tab_slash_2_starty_dn =
        ((::engrave::score::rendering::score::StemLayout::stafftype_tab_defaultstemlen_up +
          ::engrave::score::rendering::score::StemLayout::stafftype_tab_slash_2_totheight) *
         0.5);

    static double calc_default_stem_length(const Chord *item, const LayoutContext &ctx);
    static int min_staff_overlap(bool up, int staff_lines, int beam_count, bool has_hook, double beam_spacing, bool use_wide_beams,
                                 bool is_full_size);

    static double stem_pos_x(const ChordRest *item);
    static double stem_pos_x(const Chord *item);
    static double stem_pos_x(const Rest *item);

    static PointF stem_pos(const ChordRest *item);
    static PointF stem_pos(const Chord *item);
    static PointF stem_pos(const Rest *item);

    static double tab_stem_length(const Chord *item, const StaffType *st);

    static inline double tab_stem_pos_x() { return ::engrave::score::rendering::score::StemLayout::stafftype_tab_defaultstemposx; }

    static double tab_rest_stem_pos_y(const ChordRest *item, const StaffType *st);
    static PointF tab_stem_pos(const Chord *item, const StaffType *st);

private:
    static int stem_length_beam_addition(const Chord *item, const LayoutContext &ctx);
    static int max_reduction(const Chord *item, const LayoutContext &ctx, int extension_outside_staff);
    static int stem_optical_adjustment(const Chord *item, int stem_end_position);
    static int calc_min_stem_length(const Chord *item, const LayoutContext &ctx);
    static int calc4_beams_exception(const Chord *item, int stem_length);

    static int calc_beam_count(const Chord *item);
};

struct TappingLayout {
    static void layout_tapping(const Tapping *item, Tapping::LayoutData *ldata, LayoutContext &ctx);

private:
    static void layout_left_hand_tapping(const Tapping *item, Tapping::LayoutData *ldata, const MStyle &style, bool tab_staff,
                                         LayoutContext &ctx);
    static void update_half_slurs(const Tapping *item, Tapping::LayoutData *ldata, const MStyle &style, bool tab_staff, LayoutContext &ctx);
    static void layout_half_slur(const Tapping *item, TappingHalfSlurData &slur, LayoutContext &ctx);

    static void layout_right_hand_tapping(const Tapping *item, Tapping::LayoutData *ldata, const MStyle &style, bool tab_staff,
                                          LayoutContext &ctx);
};

struct TremoloLayout {

    static void layout(const TremoloTwoChord *item, const LayoutContext &ctx);
    static void layout(const TremoloSingleChord *item, const LayoutContext &ctx);

    static loia::Pair<double, double> extended_stem_len_with_two_note_tremolo(const TremoloTwoChord *tremolo, double stem_len1,
                                                                              double stem_len2);

    static void create_beam_segments(const TremoloTwoChord *item, const LayoutContext &ctx);
private:
    static void layout_one_note_tremolo(const TremoloSingleChord *item, const LayoutContext &ctx, double x, double y, double h,
                                        double spatium);
    static void layout_two_notes_tremolo(const TremoloTwoChord *item, const LayoutContext &ctx);
    static void calc_is_up(LayoutDataStore &store, const TremoloTwoChord *item);
};

struct TupletLayout {
    static void layout(const Tuplet *item, LayoutContext &ctx);

    static void layout_tuplet_and_nested_tuplets(const Tuplet *t, LayoutContext &ctx);
    static bool is_top_tuplet(const ChordRest *cr);
    static bool not_top_tuplet(const ChordRest *cr);

private:
    static void create_number(const Tuplet *item, LayoutContext &ctx);
    static void compute_direction(LayoutDataStore &store, const Tuplet *item);
    static void compute_start_end_cr(const Tuplet *item, const ChordRest **cr1, const ChordRest **cr2);
    static void layout_bracket(const Tuplet *item, const ChordRest *cr1, const ChordRest *cr2, LayoutContext &ctx);
    static bool place_number_on_rhythmic_center(const Tuplet *item, const ChordRest *cr1, const ChordRest *cr2, LayoutContext &ctx);
    static bool is_symmetric(const Tuplet *item, const ChordRest *cr1, const ChordRest *cr2);
    static double compute_rhythmic_center(const Tuplet *item, const ChordRest *end_chord);
    static Fraction center_tick(const Tuplet *item);
    static void extend_to_end_of_duration(LayoutDataStore &store, const Tuplet *item, const ChordRest *end_cr);
};
} // namespace engrave::score::rendering::score
