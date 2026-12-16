// SPDX-License-Identifier: GPL-3.0-only
module engrave.render:spacing;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;
import :api;

namespace engrave::score::rendering::score {
struct AlignmentLayout {
    static void align_items_with_their_snapping_chain(LayoutDataStore &store, const loia::Vec<SnapNode> &elements, const System *system);
    static void align_items_for_system(LayoutDataStore &store, const loia::Vec<const EngravingItem *> &elements, const System *system);
    static void align_items_group(LayoutDataStore &store, const loia::Vec<const EngravingItem *> &elements, const System *system);
    static void align_items_group(LayoutDataStore &store, const loia::Vec<SnapNode> &elements, const System *system);
    static void align_hopo_letters(LayoutDataStore &store, const HammerOnPullOff *hopo, const System *system);

private:
    static void move_item_to_y(LayoutDataStore &store, const EngravingItem *item, double y, const System *system);
    static void move_item_to_y(LayoutDataStore &store, SnapNode node, double y, const System *system);
    static double y_optical_center(const EngravingItem *item);
    static double y_optical_center(SnapNode node);
    static bool is_above(const EngravingItem *item);
    static bool is_above(SnapNode node);
};

struct Autoplace {

    static void autoplace_segment_element(const EngravingItem *item, EngravingItem::LayoutData *ldata, bool above, bool add);
    static void autoplace_measure_element(const EngravingItem *item, EngravingItem::LayoutData *ldata, bool above, bool add);

    static inline void autoplace_segment_element(const EngravingItem *item, EngravingItem::LayoutData *ldata, bool add = true) {
        autoplace_segment_element(item, ldata, item->place_above(), add);
    }

    static inline void autoplace_measure_element(const EngravingItem *item, EngravingItem::LayoutData *ldata, bool add = true) {
        autoplace_measure_element(item, ldata, item->place_above(), add);
    }

    static void autoplace_spanner_segment(const Spanner *spanner, const System *system, ElementType seg_type, const Shape &shape,
                                          Spatium min_distance, bool autoplace, PointF &pos, staff_idx_t staff_idx = engrave::base::nidx,
                                          loia::u32 seg_idx = SnapNode::no_segment);

    static double distance_to_move_item(const EngravingItem *item, const SkylineLine &staff_skyline, const Shape &shape, bool above,
                                        double min_skyline_horizontal_clearance, double min_distance);
    static double distance_to_move_item(const EngravingItem *item, ElementType item_type, const SkylineLine &staff_skyline,
                                        const Shape &shape, bool above, double min_skyline_horizontal_clearance, double min_distance,
                                        loia::u32 seg_idx = SnapNode::no_segment);

    static void do_autoplace_element(const EngravingItem *item, EngravingItem::LayoutData *ldata, const System *system, bool above,
                                     bool add, double min_skyline_horizontal_clearance, double spatium);

    static bool items_should_ignore_each_other(const EngravingItem *item_to_autoplace, const EngravingItem *item_in_skyline);
    static bool items_should_ignore_each_other(const EngravingItem *item_to_autoplace, ElementType type1,
                                               const EngravingItem *item_in_skyline, ElementType type2,
                                               loia::u32 seg_idx1 = SnapNode::no_segment);
};

struct HorizontalSpacing {

    static double compute_spacing_for_full_system(LayoutDataStore &store, const System *system, double stretch_reduction = 1.0,
                                                  double squeeze_factor = 1.0, bool override_min_measure_width = false);
    static double update_spacing_for_last_added_measure(LayoutDataStore &store, const System *system,
                                                        bool start_of_continuous_layout_region = false);
    static void squeeze_system_to_fit(LayoutDataStore &store, const System *system, double &cur_sys_width, double target_sys_width);
    static void justify_system(LayoutDataStore &store, const System *system, double cur_sys_width, double target_system_width);

    static double min_horizontal_distance(const Shape &f, const Shape &s, double spatium, double squeeze_factor = 1.0);
    //! NOTE Temporary solution
    static double shape_spatium(const Shape &s);

    static double min_horizontal_distance(const Segment *f, const Segment *ns, double squeeze_factor);
    static double min_left(const Segment *seg, const Shape &ls);

    static double compute_padding(const ShapeElement &r1, const ShapeElement &r2);
    static KerningType compute_kerning(const ShapeElement &r1, const ShapeElement &r2);
    static double compute_vertical_clearance(const ShapeElement &r1, const ShapeElement &r2, double spatium);

private:
    struct HorizontalSpacingContext {
        const System *system = nullptr;
        double spatium = 0.0;
        double x_cur = 0.0;
        double x_left_barrier = 0.0;
        bool system_is_full = false;
        const Measure *start_meas = nullptr;
        double stretch_reduction = 1.0;
        double squeeze_factor = 1.0;
        double spacing_density = 1.0;
        bool override_min_measure_width = false;
    };

    struct SegmentPosition {
        const Segment *segment;
        double x_pos_in_system_coords;
        bool ignore_for_spacing;

        inline SegmentPosition(const Segment *s, double x, bool ignore_for_spacing = false)
            : segment(s), x_pos_in_system_coords(x), ignore_for_spacing(ignore_for_spacing) {}
    };

    struct Spring {
        double spring_const = 0.0;
        double width = 0.0;
        double pre_tension = 0.0;
        const Segment *segment = nullptr;

        inline Spring(double sc, double w, double pt, const Segment *s) : spring_const(sc), width(w), pre_tension(pt), segment(s) {}
    };

    struct CrossBeamSpacing {
        bool up_down = false;
        bool down_up = false;
        bool can_be_adjusted = true;
        bool has_opposing_beamlets = false;
        bool prevent_cross_staff_kerning = false;
        bool ensure_min_stem_distance = false;
    };

    static void space_measure_group(LayoutDataStore &store, const loia::Vec<const Measure *> &measure_group, HorizontalSpacingContext &ctx);
    static double get_first_segment_x_pos(const Segment *segment, HorizontalSpacingContext &ctx);
    static loia::Vec<SegmentPosition> space_segments(LayoutDataStore &store, const loia::Vec<const Segment *> &seg_list, int start_seg_idx,
                                                     HorizontalSpacingContext &ctx);
    static bool ignore_segment_for_spacing(const Segment *segment);
    static bool ignore_all_segments_for_spacing(const loia::Vec<SegmentPosition> &segment_positions);
    static void space_against_previous_segments(const Segment *segment, loia::Vec<SegmentPosition> &prev_seg_positions,
                                                HorizontalSpacingContext &ctx);
    static bool stop_checking_previous_segments(const SegmentPosition &prev, const SegmentPosition &cur_seg_pos);
    static void check_lyrics_against_left_margin(const Segment *segment, double &x, HorizontalSpacingContext &ctx);
    static void check_lyrics_against_right_margin(loia::Vec<SegmentPosition> &seg_positions, const HorizontalSpacingContext &ctx);
    static double space_lyrics_against_barlines(const Segment *first_seg, const Segment *second_seg, const HorizontalSpacingContext &ctx);
    static void check_large_time_sig_against_right_margin(loia::Vec<SegmentPosition> &seg_positions);
    static void move_right_aligned_segments(LayoutDataStore &store, loia::Vec<SegmentPosition> &placed_segments,
                                            const HorizontalSpacingContext &ctx);
    static void check_collisions_with_cross_staff_stems(const Segment *this_seg, const Segment *next_seg, staff_idx_t staff_idx,
                                                        double &cur_min_dist);

    static double chord_rest_segment_natural_width(LayoutDataStore &store, const Segment *segment, HorizontalSpacingContext &ctx);
    static double compute_segment_duration_stretch(const Segment *cur_seg, const Segment *prev_seg);
    static double duration_stretch_for_mm_rests(const Segment *segment);
    static double duration_stretch_for_ticks(double slope, const Fraction &ticks);
    static bool needs_cue_size_spacing(const Segment *segment);
    static bool needs_header_spacing_exceptions(const Segment *seg, const Segment *next_seg);

    static void apply_cross_beam_spacing_correction(LayoutDataStore &store, const Segment *this_seg, const Segment *next_seg,
                                                    double &width);
    static CrossBeamSpacing compute_cross_beam_spacing(const Segment *this_seg, const Segment *next_seg);
    static double min_stem_dist_on_non_adjacent_cross(const Segment *this_seg, const Segment *next_seg);

    static void enforce_minimum_measure_widths(LayoutDataStore &store, const loia::Vec<const Measure *> &measure_group);
    static double compute_min_measure_width(const Measure *m);
    static void stretch_measure_to_target_width(LayoutDataStore &store, const Measure *m, double target_width);

    static void stretch_segments_to_width(LayoutDataStore &store, loia::Vec<Spring> &springs, double width);

    static void set_positions_and_widths(LayoutDataStore &store, const loia::Vec<SegmentPosition> &segment_positions);

    static bool is_special_note_padding_type(ElementType type);
    static void compute_note_padding(const Note *note, const EngravingItem *item2, ElementType type2, double &padding, double scaling);
    static void compute_ledger_rest_padding(const Rest *rest2, double &padding);
    static bool is_special_lyrics_padding_type(ElementType type);
    static void compute_lyrics_padding(const Lyrics *lyrics1, const EngravingItem *item2, ElementType type2, double &padding);
    static void compute_chord_bracket_padding(const EngravingItem *item1, ElementType type1, const ChordBracket *chord_bracket,
                                              double &padding);

    static bool is_same_voice_kerning_limited(ElementType type);
    static bool is_never_kernable(const EngravingItem *item, ElementType type);
    static bool is_always_kernable(const EngravingItem *item, ElementType type);
    static bool ignore_items(const EngravingItem *item1, ElementType type1, const EngravingItem *item2);

    static KerningType do_compute_kerning_type(const EngravingItem *item1, ElementType type1, const EngravingItem *item2,
                                               ElementType type2);
    static KerningType compute_note_kerning_type(const Note *note, const EngravingItem *item2, ElementType type2);
    static KerningType compute_stem_slash_kerning_type(const Chord *chord, const EngravingItem *item2);
    static KerningType compute_lyrics_kerning_type(const Lyrics *lyrics1, const EngravingItem *item2, ElementType type2);
    static KerningType compute_articulation_and_fermata_kerning(const EngravingItem *item1, ElementType type1, const EngravingItem *item2,
                                                                ElementType type2);

    static void compute_hanging_line_width(const Segment *first_seg, const Segment *next_seg, double &width, bool system_header_gap,
                                           bool system_end);
};

//---------------------------------------------------------
//   VerticalStretchData
//    helper class for spreading staves over a page
//---------------------------------------------------------

struct VerticalGapData {
    const MStyle *style = nullptr;
    System *system = nullptr;
    SysStaff *sys_staff = nullptr;
    const Staff *staff = nullptr;

    VerticalGapData(const MStyle *style, bool first, System *sys, const Staff *st, SysStaff *sst, const Spacer *next_spacer, double y);

    void add_space_between_sections();
    void add_space_around_v_box(bool above);
    void add_space_around_normal_bracket();
    void add_space_around_curly_bracket();
    void inside_curly_bracket();

    double factor() const;
    double spacing() const;
    double actual_added_space() const;

    double add_spacing(double step);
    bool is_fixed_height() const;
    void undo_last_add_spacing();
    double add_fill_spacing(double step, double max_fill);

    void set_normalised_spacing(double new_normalised_spacing);

private:
    void update_factor(double factor);

    bool fixed_height_ = false;
    bool fixed_spacer_ = false;
    double factor_ = 1.0;
    double normalised_spacing_ = 0.0;
    double max_actual_spacing_ = 0.0;
    double added_normalised_space_ = 0.0;
    double fill_spacing_ = 0.0;
    double last_step_ = 0.0;
};

//---------------------------------------------------------
//   VerticalStretchDataList
//    helper class for spreading staves over a page
//---------------------------------------------------------

struct VerticalGapDataList : loia::Vec<VerticalGapData> {
    double sum_stretch_factor() const;
    double smallest(double limit = -1.0) const;
};
} // namespace engrave::score::rendering::score
