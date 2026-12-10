export module engrave.engraving.rendering;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import engrave.engraving.dom;

// --- src/engraving/rendering/paddingtable.h ---
export extern "C++" {
    /*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

    namespace mu::engraving {

    template <typename T>
    struct PaddingVector : loia::Array<T, ::mu::engraving::tot_element_types> {
        T &operator[](loia::usize i) { return loia::Array<T, ::mu::engraving::tot_element_types>::operator[](i); }

        T &operator[](ElementType et) {
            return loia::Array<T, ::mu::engraving::tot_element_types>::operator[](static_cast<loia::usize>(et));
        }

        const T &at(ElementType et) const {
            const auto idx = static_cast<loia::usize>(et);
            if (idx >= this->size()) {
                loia::panic("PaddingVector::at");
            }
            return loia::Array<T, ::mu::engraving::tot_element_types>::operator[](idx);
        }
    };

    struct PaddingTable : public PaddingVector<PaddingVector<double>> {
    public:
        void update(const MStyle &style);

    private:
        void init(double min_pad_unit);
    };

    struct ParenPaddingTable {
    public:
        virtual ~ParenPaddingTable() = default;

        virtual void update(const MStyle &style) = 0;
        double padding(ElementType type1, ElementType type2) const;

    protected:
        void init(double min_pad_unit);
        PaddingVector<double> paren_before_;
        PaddingVector<double> paren_after_;
    };

    struct NoteParenPaddingTable : public ParenPaddingTable {
        void update(const MStyle &style) override;
    };

    struct KeySigParenPaddingTable : public ParenPaddingTable {
        void update(const MStyle &style) override;
    };

    struct TimeSigParenPaddingTable : public ParenPaddingTable {
        void update(const MStyle &style) override;
    };

    struct ClefParenPaddingTable : public ParenPaddingTable {
        void update(const MStyle &style) override;
    };

    struct ParenPaddingTables {
        inline void update(const MStyle &style) {
            note_paren_padding_table.update(style);
            key_sig_paren_padding_table.update(style);
            time_sig_paren_padding_table.update(style);
            clef_paren_padding_table.update(style);
        }

        const ParenPaddingTable &get_table_for(const EngravingItem *item) const;

    private:
        NoteParenPaddingTable note_paren_padding_table;
        KeySigParenPaddingTable key_sig_paren_padding_table;
        TimeSigParenPaddingTable time_sig_paren_padding_table;
        ClefParenPaddingTable clef_paren_padding_table;
    };

    struct PaddingTables {
        inline const PaddingTable &horizontal_padding_table() const { return horizontal_padding_table_; }

        inline const ParenPaddingTable &parenthesis_padding_table_for(const EngravingItem *item) const {
            return paren_padding_tables_.get_table_for(item);
        }

        inline void update(const MStyle &style) {
            horizontal_padding_table_.update(style);
            paren_padding_tables_.update(style);
        }

    private:
        PaddingTable horizontal_padding_table_;
        ParenPaddingTables paren_padding_tables_;
    };
    } // namespace mu::engraving
} // extern "C++"

// --- src/engraving/rendering/score/accidentalslayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct LayoutContext;

using AccidentalGroups = loia::Vec<loia::Vec<Accidental *>>;

struct AccidentalsLayout {
    static void layout_accidentals(const loia::Vec<Chord *> &chords, LayoutContext &ctx);

private:
    struct AccidentalsLayoutContext {
        AccidentalsLayoutContext(loia::Vec<Accidental *> acc, loia::Vec<Chord *> ch);

        loia::Vec<Accidental *> all_accidentals;
        loia::Vec<Chord *> chords;
        AccidentalGroups accidental_sub_chords;
        loia::Vec<Accidental *> stacked_accidentals;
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
            return ::mu::engraving::rendering::score::AccidentalsLayout::AccidentalsLayoutContext::large_group_limit_;
        }

        inline loia::usize small_group_limit() const {
            return ::mu::engraving::rendering::score::AccidentalsLayout::AccidentalsLayoutContext::small_group_limit_;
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
        inline explicit AccidentalsVectorView(loia::Vec<Accidental *> &vec) : begin_(vec.begin()), end_(vec.end()) {}

        using iterator = loia::Vec<Accidental *>::iterator;

        inline iterator begin() { return begin_; }

        inline iterator end() { return end_; }

        inline bool empty() const { return begin_ == end_; }

        inline Accidental *&pop_front() {
            if (empty()) loia::panic("AccidentalsVectorView::pop_front(): empty view");
            Accidental *&v = *begin_;
            ++begin_;
            return v;
        }

        inline Accidental *&pop_back() {
            if (empty()) loia::panic("AccidentalsVectorView::pop_back(): empty view");
            --end_;
            return *end_;
        }

        inline bool remove(Accidental *v) {
            return remove_if([v](Accidental *item) { return item == v; });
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

    static void collect_accidentals(const loia::Vec<Chord *> chords, loia::Vec<Accidental *> &all_accidentals,
                                    loia::Vec<Accidental *> &redundant_accidentals, loia::Vec<Accidental *> &invisible_accidentals);
    static bool accidental_is_redundant(const Accidental *acc, const loia::Vec<Accidental *> &all_accidentals);

    static void do_accidental_placement(AccidentalsLayoutContext &ctx);

    static void find_octaves_and_seconds(const AccidentalsLayoutContext &ctx);

    static void split_into_sub_chords(AccidentalsLayoutContext &ctx);
    static void merge_adjacent_sub_groups_if_too_small(AccidentalsLayoutContext &ctx);
    static void merge_sub_groups_with_octaves_across(AccidentalsLayoutContext &ctx);

    static void create_chords_shape(AccidentalsLayoutContext &ctx);

    static void layout_sub_chord(loia::Vec<Accidental *> &accidentals, AccidentalsLayoutContext &ctx);
    static void stack_accidental(Accidental *acc, AccidentalsLayoutContext &ctx);

    static void compute_ordering(loia::Vec<Accidental *> &accidentals, AccidentalsLayoutContext &ctx);
    static AccidentalGroups split_into_priority_groups(loia::Vec<Accidental *> &accidentals, AccidentalsLayoutContext &ctx);

    static AccidentalGroups split_according_to_accid_displacement(loia::Vec<Accidental *> &accidentals,
                                                                  const AccidentalsLayoutContext &ctx);
    static AccidentalGroups group_accidentals_by_x_pos(loia::Vec<Accidental *> &accidentals, const AccidentalsLayoutContext &ctx);
    static void move_octaves_to_second_group(AccidentalGroups &sub_groups);

    static AccidentalGroups split_according_to_note_displacement(loia::Vec<Accidental *> &accidentals, const AccidentalsLayoutContext &ctx);
    static AccidentalGroups group_accidentals_by_note_x_pos(const loia::Vec<Accidental *> &accidentals);
    static void move_seconds_in_same_group(AccidentalGroups &sub_groups);

    static void determine_stacking_order(loia::Vec<Accidental *> &accidentals, AccidentalsLayoutContext &ctx);
    static void compute_standard_ordering(loia::Vec<Accidental *> &accidentals, AccidentalsLayoutContext &ctx);
    static void compute_compact_ordering(loia::Vec<Accidental *> &accidentals, AccidentalsLayoutContext &ctx);
    static void compute_ordering_with_least_columns(loia::Vec<Accidental *> &accidentals, AccidentalsLayoutContext &ctx);
    static void find_and_insert_second(Accidental *acc, loia::Vec<Accidental *> &accidentals_placed,
                                       AccidentalsVectorView &accidentals_to_place, AccidentalsLayoutContext &ctx);
    static bool find_and_insert_octave(Accidental *acc, loia::Vec<Accidental *> &accidentals_placed,
                                       AccidentalsVectorView &accidentals_to_place, AccidentalsLayoutContext &ctx, bool accept_above = true,
                                       bool accept_below = true);

    static void apply_ordering_offsets(loia::Vec<Accidental *> &accidentals);

    static double min_accidental_to_chord_distance(Accidental *acc, const Shape &acc_shape, const AccidentalsLayoutContext &ctx);
    static double kerning_limitations_into_chord(Accidental *acc, const Shape &acc_shape, const ShapeElement &chord_element,
                                                 const AccidentalsLayoutContext &ctx);
    static double compute_padding(Accidental *acc, const ShapeElement &chord_element, const AccidentalsLayoutContext &ctx);

    static double min_accidental_to_accidental_group_distance(Accidental *acc, Shape acc_shape, const Shape &accidentals_shape,
                                                              const AccidentalsLayoutContext &ctx);
    static double kerning_of_fourth(const Shape &acc_shape, const ShapeElement &acc_group_shape_element,
                                    const AccidentalsLayoutContext &ctx);
    static void check_zero_column(Accidental *acc, const AccidentalsLayoutContext &ctx);

    static double additional_padding_for_verticals(const Accidental *acc, const EngravingItem *item, ElementType item_type,
                                                   const AccidentalsLayoutContext &ctx);

    static void vertically_align_accidentals(AccidentalsLayoutContext &ctx);
    static void collect_vertical_sets_of_offset_octaves(loia::HashSet<Accidental *> &accidentals_already_grouped,
                                                        loia::BTreeMap<Accidental *, loia::Vec<Accidental *>> &vertical_sets,
                                                        AccidentalsLayoutContext &ctx);
    static void collect_vertical_sets(loia::HashSet<Accidental *> &accidentals_already_grouped,
                                      loia::BTreeMap<Accidental *, loia::Vec<Accidental *>> &vertical_sets, AccidentalsLayoutContext &ctx);
    static void align_vertical_sets(AccidentalGroups &vert_sets, AccidentalsLayoutContext &ctx);

    static double vertical_padding(const Accidental *acc1, const Accidental *acc2, const AccidentalsLayoutContext &ctx);
    static bool can_fit_in_same_column(const Accidental *acc1, const Accidental *acc2, AccidentalsLayoutContext &ctx);

    static double horizontal_padding(const Accidental *acc1, const Accidental *acc2, const AccidentalsLayoutContext &ctx);

    static bool is_exception_of_fourth(const Accidental *acc1, const Accidental *acc2);
    static bool is_exception_of_naturals_sixth(const Accidental *acc1, const Accidental *acc2);
    static bool is_octave(const Accidental *acc1, const Accidental *acc2);

    static void set_xpos_relative_to_segment(Accidental *accidental, double x);
    static double x_pos_relative_to_segment(const Accidental *accidental);

    static void sort_top_down(loia::Vec<Accidental *> &accidentals);

    static bool keep_accidentals_close_to_chord(const Chord *chord);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/alignmentlayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct AlignmentLayout {
    static void align_items_with_their_snapping_chain(const loia::Vec<SnapNode> &elements, const System *system);
    static void align_items_for_system(const loia::Vec<EngravingItem *> &elements, const System *system);
    static void align_items_group(const loia::Vec<EngravingItem *> &elements, const System *system);
    static void align_items_group(const loia::Vec<SnapNode> &elements, const System *system);
    static void align_hopo_letters(HammerOnPullOff *hopo, const System *system);

private:
    static void move_item_to_y(EngravingItem *item, double y, const System *system);
    static void move_item_to_y(SnapNode node, double y, const System *system);
    static double y_optical_center(const EngravingItem *item);
    static double y_optical_center(SnapNode node);
    static bool is_above(const EngravingItem *item);
    static bool is_above(SnapNode node);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/autoplace.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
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
                                          Spatium min_distance, bool autoplace, PointF &pos, staff_idx_t staff_idx = muse::nidx,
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
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/dynamicslayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct LayoutConfiguration;

struct DynamicsLayout {
    static void layout_dynamic(Dynamic *item, Dynamic::LayoutData *ldata, const LayoutConfiguration &conf);

private:
    static void do_layout_dynamic(Dynamic *item, Dynamic::LayoutData *ldata, const LayoutConfiguration &conf);
    static double compute_custom_text_offset(Dynamic *item, Dynamic::LayoutData *ldata, const LayoutConfiguration &conf);
    static void layout_dynamic_to_end_of_previous(const Dynamic *item, TextBase::LayoutData *ldata);
    static void manage_barline_collisions(const Dynamic *item, TextBase::LayoutData *ldata);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/horizontalspacing.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct HorizontalSpacing {

    static double compute_spacing_for_full_system(System *system, double stretch_reduction = 1.0, double squeeze_factor = 1.0,
                                                  bool override_min_measure_width = false);
    static double update_spacing_for_last_added_measure(System *system, bool start_of_continuous_layout_region = false);
    static void squeeze_system_to_fit(System *system, double &cur_sys_width, double target_sys_width);
    static void justify_system(System *system, double cur_sys_width, double target_system_width);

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
        System *system = nullptr;
        double spatium = 0.0;
        double x_cur = 0.0;
        double x_left_barrier = 0.0;
        bool system_is_full = false;
        Measure *start_meas = nullptr;
        double stretch_reduction = 1.0;
        double squeeze_factor = 1.0;
        double spacing_density = 1.0;
        bool override_min_measure_width = false;
    };

    struct SegmentPosition {
        Segment *segment;
        double x_pos_in_system_coords;
        bool ignore_for_spacing;

        inline SegmentPosition(Segment *s, double x, bool ignore_for_spacing = false)
            : segment(s), x_pos_in_system_coords(x), ignore_for_spacing(ignore_for_spacing) {}
    };

    struct Spring {
        double spring_const = 0.0;
        double width = 0.0;
        double pre_tension = 0.0;
        Segment *segment = nullptr;

        inline Spring(double sc, double w, double pt, Segment *s) : spring_const(sc), width(w), pre_tension(pt), segment(s) {}
    };

    struct CrossBeamSpacing {
        bool up_down = false;
        bool down_up = false;
        bool can_be_adjusted = true;
        bool has_opposing_beamlets = false;
        bool prevent_cross_staff_kerning = false;
        bool ensure_min_stem_distance = false;
    };

    static void space_measure_group(const loia::Vec<Measure *> &measure_group, HorizontalSpacingContext &ctx);
    static double get_first_segment_x_pos(Segment *segment, HorizontalSpacingContext &ctx);
    static loia::Vec<SegmentPosition> space_segments(const loia::Vec<Segment *> &seg_list, int start_seg_idx,
                                                     HorizontalSpacingContext &ctx);
    static bool ignore_segment_for_spacing(const Segment *segment);
    static bool ignore_all_segments_for_spacing(const loia::Vec<SegmentPosition> &segment_positions);
    static void space_against_previous_segments(Segment *segment, loia::Vec<SegmentPosition> &prev_seg_positions,
                                                HorizontalSpacingContext &ctx);
    static bool stop_checking_previous_segments(const SegmentPosition &prev, const SegmentPosition &cur_seg_pos);
    static void check_lyrics_against_left_margin(Segment *segment, double &x, HorizontalSpacingContext &ctx);
    static void check_lyrics_against_right_margin(loia::Vec<SegmentPosition> &seg_positions, const HorizontalSpacingContext &ctx);
    static double space_lyrics_against_barlines(Segment *first_seg, Segment *second_seg, const HorizontalSpacingContext &ctx);
    static void check_large_time_sig_against_right_margin(loia::Vec<SegmentPosition> &seg_positions);
    static void move_right_aligned_segments(loia::Vec<SegmentPosition> &placed_segments, const HorizontalSpacingContext &ctx);
    static void check_collisions_with_cross_staff_stems(const Segment *this_seg, const Segment *next_seg, staff_idx_t staff_idx,
                                                        double &cur_min_dist);

    static double chord_rest_segment_natural_width(Segment *segment, HorizontalSpacingContext &ctx);
    static double compute_segment_duration_stretch(const Segment *cur_seg, const Segment *prev_seg);
    static double duration_stretch_for_mm_rests(const Segment *segment);
    static double duration_stretch_for_ticks(double slope, const Fraction &ticks);
    static bool needs_cue_size_spacing(const Segment *segment);
    static bool needs_header_spacing_exceptions(const Segment *seg, const Segment *next_seg);

    static void apply_cross_beam_spacing_correction(Segment *this_seg, Segment *next_seg, double &width);
    static CrossBeamSpacing compute_cross_beam_spacing(Segment *this_seg, Segment *next_seg);
    static double min_stem_dist_on_non_adjacent_cross(const Segment *this_seg, const Segment *next_seg);

    static void enforce_minimum_measure_widths(const loia::Vec<Measure *> measure_group);
    static double compute_min_measure_width(Measure *m);
    static void stretch_measure_to_target_width(Measure *m, double target_width);

    static void stretch_segments_to_width(loia::Vec<Spring> &springs, double width);

    static void set_positions_and_widths(const loia::Vec<SegmentPosition> &segment_positions);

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
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/layoutcontext.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct LayoutContext;

struct LayoutConfiguration {
    LayoutConfiguration(LayoutContext *s);

    // Native files retain their view mode; engraving always uses page geometry.
    inline LayoutMode view_mode() const { return LayoutMode::PAGE; }

    inline bool is_mode(LayoutMode m) const { return m == LayoutMode::PAGE; }

    inline bool is_line_mode() const { return is_mode(LayoutMode::LINE); }

    inline bool is_linear_mode() const { return false; }

    inline bool is_float_mode() const { return is_mode(LayoutMode::FLOAT); }

    inline bool is_show_v_box() const { return options().is_show_v_box; }

    inline double note_head_width() const { return options().note_head_width; }

    int page_number_offset() const;
    bool is_vertical_spread_enabled() const;
    double max_system_distance() const;

    const EngravingFont *engraving_font() const;

    const MStyle &style() const;

    inline const PropertyValue &style_v(Sid idx) const { return style().style_v(idx); }

    inline Spatium style_s(Sid idx) const { return style().style_s(idx); }

    inline double style_absolute(Sid idx) const { return style().style_absolute(idx); }

    inline loia::String style_st(Sid idx) const { return style().style_st(idx); }

    inline bool style_b(Sid idx) const { return style().style_b(idx); }

    inline double style_d(Sid idx) const { return style().style_d(idx); }

    inline int style_i(Sid idx) const { return style().style_i(idx); }

    inline double spatium() const { return style_d(Sid::SPATIUM); }

    inline double default_spatium() const { return style().default_spatium(); }

    inline double point(const Spatium sp) const { return sp.val() * spatium(); }

    inline double mag_s(double mag) const { return mag * (spatium() / default_spatium()); }

    inline double lo_width() const { return style_d(Sid::PAGE_WIDTH) * ::mu::engraving::dpi; }

    inline double lo_height() const { return style_d(Sid::PAGE_HEIGHT) * ::mu::engraving::dpi; }

    inline bool first_system_indent() const { return style_b(Sid::ENABLE_INDENTATION_ON_FIRST_SYSTEM); }

private:
    const Score *score() const;
    const LayoutOptions &options() const;

    LayoutContext *get_score_ = nullptr;
};

struct DomAccessor {

    DomAccessor(LayoutContext *s);

    // Const access
    DomHandleRange<Part> parts() const;
    loia::usize visible_part_count() const;
    loia::Vec<Part *> visible_parts() const;

    loia::usize npages() const;
    const loia::Vec<Page *> &pages() const;

    const loia::Vec<System *> &systems() const;

    loia::usize nstaves() const;
    loia::usize visible_staff_count() const;
    DomHandleRange<Staff> staves() const;
    const Staff *staff(staff_idx_t idx) const;
    bool all_staves_invisible() const;

    loia::usize ntracks() const;

    loia::usize nmeasures() const;

    const Measure *tick2measure(const Fraction &tick) const;
    const Measure *tick2measure_mm(const Fraction &tick) const;
    const Measure *first_measure() const;
    const Measure *last_measure() const;
    const Measure *last_measure_mm() const;

    const SpannerMap &spanner_map() const;

    const Segment *last_segment() const;

    const ChordRest *find_cr(Fraction tick, track_idx_t track) const;

    const RangeLocks *system_locks() const;
    const RangeLocks *page_locks() const;

    const PaddingTable &padding_table() const;

    DomHandleRange<BracketItem> brackets(staff_idx_t staff_idx) const;

    // Mutable access
    loia::Vec<Page *> &pages();
    loia::Vec<System *> &systems();

    MeasureBase *first();
    Measure *first_measure();
    Measure *last_measure();
    Measure *last_measure_mm();
    Measure *tick2measure(const Fraction &tick);
    Measure *tick2measure_mm(const Fraction &tick);

    ChordRest *find_cr(Fraction tick, track_idx_t track);

    // Create/Remove
    const Score *score() const;
    Score *score();
    DummyParent *dummy_parent() const;
    void add_element_tracked(EngravingItem *);
    void add_element_linked(EngravingItem *item, bool add_to_linked_staves = true, bool ctrl_modifier = false);
    void remove_element_tracked(EngravingItem *item);
    void remove_element_linked(EngravingItem *item);
    void add_element(EngravingItem *item);
    void remove_element(EngravingItem *item);
    void update_locks_on_create_mm_rest(Measure *first, Measure *last);
    void change_parent(EngravingItem *element, EngravingItem *parent, staff_idx_t staff, bool change_links_parents = true);

    void add_unmanaged_spanner(Spanner *s);
    loia::Vec<Spanner *> unmanaged_spanners() const;

private:
    LayoutContext *get_score_ = nullptr;
};

struct LayoutState {

    // Const
    inline bool first_system() const { return first_system_; }

    inline bool first_system_indent() const { return first_system_indent_; }

    inline bool start_with_long_names() const { return start_with_long_names_; }

    inline const Fraction &tick() const { return tick_; }

    inline const Fraction &start_tick() const { return start_tick_; }

    inline const Fraction &end_tick() const { return end_tick_; }

    inline bool is_layout_all() const { return is_layout_all_; }

    inline const Page *page() const { return page_; }

    inline page_idx_t page_idx() const { return page_idx_; }

    inline const loia::Vec<System *> &system_list() const { return system_list_; }

    inline const System *prev_system() const { return prev_system_; }

    inline const System *cur_system() const { return cur_system_; }

    inline const MeasureBase *prev_measure() const { return prev_measure_; }

    inline const MeasureBase *cur_measure() const { return cur_measure_; }

    inline const MeasureBase *next_measure() const { return next_measure_; }

    inline const MeasureBase *system_old_measure() const { return system_old_measure_; }

    inline const MeasureBase *page_old_measure() const { return page_old_measure_; }

    inline int measure_number() const { return measure_number_; }

    inline bool range_done() const { return range_done_; }

    inline const loia::HashSet<System *> &systems_needing_centering() const { return systems_needing_centering_; }

    inline bool must_recompute_headers_footers() const { return must_recompute_headers_footers_; }

    inline double total_brackets_width() const { return total_brackets_width_; }

    // Mutable
    inline void set_first_system(bool val) { first_system_ = val; }

    inline void set_first_system_indent(bool val) { first_system_indent_ = val; }

    inline void set_start_with_long_names(bool val) { start_with_long_names_ = val; }

    inline void set_tick(const Fraction &t) { tick_ = t; }

    inline void set_start_tick(const Fraction &t) { start_tick_ = t; }

    inline void set_end_tick(const Fraction &t) { end_tick_ = t; }

    inline void set_is_layout_all(bool v) { is_layout_all_ = v; }

    inline Page *page() { return page_; }

    inline void set_page(Page *p) { page_ = p; }

    inline void set_page_idx(page_idx_t idx) { page_idx_ = idx; }

    inline loia::Vec<System *> &system_list() { return system_list_; }

    inline void set_system_list(const loia::Vec<System *> &l) { system_list_ = l; }

    inline System *prev_system() { return prev_system_; }

    inline void set_prev_system(System *s) { prev_system_ = s; }

    inline System *cur_system() { return cur_system_; }

    inline void set_cur_system(System *s) { cur_system_ = s; }

    inline MeasureBase *prev_measure() { return prev_measure_; }

    inline void set_prev_measure(MeasureBase *m) { prev_measure_ = m; }

    inline MeasureBase *cur_measure() { return cur_measure_; }

    inline void set_cur_measure(MeasureBase *m) { cur_measure_ = m; }

    inline MeasureBase *next_measure() { return next_measure_; }

    inline void set_next_measure(MeasureBase *m) { next_measure_ = m; }

    inline void set_system_old_measure(MeasureBase *m) { system_old_measure_ = m; }

    inline void set_page_old_measure(MeasureBase *m) { page_old_measure_ = m; }

    inline void set_measure_number(int n) { measure_number_ = n; }

    inline void set_range_done(bool val) { range_done_ = val; }

    inline void add_system_needing_centering(System *s) { systems_needing_centering_.insert(s); }

    inline void remove_system_needing_centering(System *s) { systems_needing_centering_.erase(s); }

    inline void clear_systems_needing_centering() { systems_needing_centering_.clear(); }

    inline void set_must_recompute_headers_footers(bool val) { must_recompute_headers_footers_ = val; }

    inline void set_total_brackets_width(double val) { total_brackets_width_ = val; }

private:

    bool first_system_ = true;
    bool first_system_indent_ = true;
    bool start_with_long_names_ = true;

    Fraction tick_{0, 1};
    Fraction start_tick_;
    Fraction end_tick_;
    bool is_layout_all_ = false;

    Page *page_ = nullptr;
    page_idx_t page_idx_ = 0; // index in Score->page()s

    loia::Vec<System *> system_list_; // reusable systems
    System *prev_system_ = nullptr;   // used during page layout
    System *cur_system_ = nullptr;

    MeasureBase *prev_measure_ = nullptr;
    MeasureBase *cur_measure_ = nullptr;
    MeasureBase *next_measure_ = nullptr;
    MeasureBase *system_old_measure_ = nullptr;
    MeasureBase *page_old_measure_ = nullptr;
    int measure_number_ = 0;

    bool range_done_ = false;

    loia::HashSet<System *>
        systems_needing_centering_; // systems which have been laid out and still need SystemLayout::centerElementsBetweenStaves

    bool must_recompute_headers_footers_ =
        false; // we may need to re-compute headers/footers after laying out all pages if they contained a page count

    // cache
    double total_brackets_width_ = -1.0;
};

struct LayoutContext {
    LayoutContext(Score *s);
    ~LayoutContext();

    LayoutContext(const LayoutContext &) = delete;
    LayoutContext &operator=(const LayoutContext &) = delete;

    bool is_valid() const;
    LayoutDataStore &mut_layout_data();

    // Conf
    EngravingFontPtr engraving_font() const;

    inline const LayoutConfiguration &conf() const { return configuration_; }

    // Dom access
    const DomAccessor &dom() const;
    DomAccessor &mut_dom();

    // State
    const LayoutState &state() const;
    LayoutState &mut_state();

    // Groups and segment borrows exist only for this layout run.
    GraceNotesGroup &update_grace_group(Chord *chord, bool after);
    const GraceNotesGroup *grace_group(const Chord *chord, bool after) const;

private:

    friend struct LayoutConfiguration;
    friend struct DomAccessor;

    inline Score *score() { return score_; }

    Score *score_ = nullptr;

    LayoutConfiguration configuration_;
    DomAccessor dom_;
    LayoutState state_;
    // Keep SIMD implementation headers from changing global math overloads in layout clients.
    struct GraceGroups;
    loia::Optional<loia::Box<GraceGroups>> grace_groups_;
    void clear_grace_attachments(EngravingObject *object) const;
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/layoutdatadispatch.h ---
/* SPDX-License-Identifier: GPL-3.0-only */

export namespace mu::engraving::rendering::score {
template <typename Item, loia::usize ChunkSize, ElementType... Types>
struct LayoutDataBinding {
    using Data = typename Item::LayoutData;
    static_assert(!__is_polymorphic(Data));
    static constexpr loia::usize chunk_size = ChunkSize;

    template <typename Action>
    static constexpr void bind(auto &table, loia::Array<bool, 256> &seen) {
        const auto invoke = +[](Action &action) -> decltype(auto) { return action.template operator()<Data>(); };
        if constexpr (sizeof...(Types) == 0) {
            table.fill(invoke);
        } else {
            (([&] {
                 const auto idx = static_cast<unsigned char>(Types);
                 if (seen[idx]) loia::consteval_fail("duplicate ElementType in LayoutDataDispatch");
                 seen[idx] = true;
                 table[idx] = invoke;
             }()),
             ...);
        }
    }
};

template <typename... Bindings>
struct LayoutDataDispatch {
    static_assert(loia::is_same_v<loia::underlying_type_t<ElementType>, unsigned char>);

    template <typename Action>
    static decltype(auto) dispatch(ElementType type, Action action) {
        using Result = decltype(action.template operator()<EngravingItem::LayoutData>());
        static constexpr auto table = [] {
            loia::Array<Result (*)(Action &), 256> result{};
            loia::Array<bool, 256> seen{};
            (Bindings::template bind<Action>(result, seen), ...);
            return result;
        }();
        return table[static_cast<unsigned char>(type)](action);
    }
};

// The unqualified binding supplies the default before the explicit entries override it.
using LayoutDataTypes = LayoutDataDispatch<
    LayoutDataBinding<EngravingItem, 64>, LayoutDataBinding<Accidental, 64, ElementType::ACCIDENTAL>,
    LayoutDataBinding<Ambitus, 16, ElementType::AMBITUS>,
    LayoutDataBinding<Arpeggio, 16, ElementType::ARPEGGIO, ElementType::CHORD_BRACKET>,
    LayoutDataBinding<Articulation, 16, ElementType::ARTICULATION, ElementType::ORNAMENT>,
    LayoutDataBinding<BagpipeEmbellishment, 16, ElementType::BAGPIPE_EMBELLISHMENT>, LayoutDataBinding<BarLine, 16, ElementType::BAR_LINE>,
    LayoutDataBinding<Beam, 64, ElementType::BEAM>, LayoutDataBinding<TremoloTwoChord, 16, ElementType::TREMOLO_TWOCHORD>,
    LayoutDataBinding<Bend, 16, ElementType::BEND>, LayoutDataBinding<Dynamic, 16, ElementType::DYNAMIC>,
    LayoutDataBinding<Expression, 16, ElementType::EXPRESSION>,
    LayoutDataBinding<TextBase, 64, ElementType::CAPO, ElementType::HARP_DIAGRAM, ElementType::INSTRUMENT_CHANGE, ElementType::JUMP,
                      ElementType::LYRICS, ElementType::MARKER, ElementType::MEASURE_NUMBER, ElementType::MMREST_RANGE,
                      ElementType::PLAY_COUNT_TEXT, ElementType::PLAYTECH_ANNOTATION, ElementType::REHEARSAL_MARK, ElementType::STAFF_TEXT,
                      ElementType::STAVE_SHARING_LABEL, ElementType::STICKING, ElementType::STRING_TUNINGS, ElementType::SYSTEM_TEXT,
                      ElementType::TAPPING_TEXT, ElementType::TEMPO_TEXT, ElementType::TEXT, ElementType::TRIPLET_FEEL>,
    LayoutDataBinding<Chord, 64, ElementType::CHORD>, LayoutDataBinding<ChordLine, 16, ElementType::CHORDLINE>,
    LayoutDataBinding<Clef, 16, ElementType::CLEF>, LayoutDataBinding<DeadSlapped, 16, ElementType::DEAD_SLAPPED>,
    LayoutDataBinding<FiguredBassItem, 16, ElementType::FIGURED_BASS_ITEM>, LayoutDataBinding<FiguredBass, 16, ElementType::FIGURED_BASS>,
    LayoutDataBinding<Fingering, 16, ElementType::FINGERING>,
    LayoutDataBinding<SlurTie, 16, ElementType::SLUR, ElementType::TIE, ElementType::PARTIAL_TIE, ElementType::LAISSEZ_VIB,
                      ElementType::HAMMER_ON_PULL_OFF>,
    LayoutDataBinding<Fermata, 16, ElementType::FERMATA>,
    LayoutDataBinding<TextLineBase, 16, ElementType::VOLTA, ElementType::OTTAVA, ElementType::LET_RING, ElementType::GRADUAL_TEMPO_CHANGE,
                      ElementType::PALM_MUTE, ElementType::WHAMMY_BAR, ElementType::RASGUEADO, ElementType::HARMONIC_MARK,
                      ElementType::PICK_SCRAPE, ElementType::TEXTLINE, ElementType::PEDAL, ElementType::NOTELINE,
                      ElementType::TEXTLINE_BASE>,
    LayoutDataBinding<Glissando, 16, ElementType::GLISSANDO>, LayoutDataBinding<Trill, 16, ElementType::TRILL>,
    LayoutDataBinding<Vibrato, 16, ElementType::VIBRATO>,
    LayoutDataBinding<LyricsLine, 16, ElementType::LYRICSLINE, ElementType::PARTIAL_LYRICSLINE>,
    LayoutDataBinding<Hairpin, 16, ElementType::HAIRPIN>, LayoutDataBinding<FretDiagram, 16, ElementType::FRET_DIAGRAM>,
    LayoutDataBinding<GuitarBend, 16, ElementType::GUITAR_BEND>, LayoutDataBinding<Harmony, 16, ElementType::HARMONY>,
    LayoutDataBinding<InstrumentName, 16, ElementType::INSTRUMENT_NAME>, LayoutDataBinding<KeySig, 16, ElementType::KEYSIG>,
    LayoutDataBinding<MeasureBase, 16, ElementType::HBOX, ElementType::VBOX, ElementType::TBOX, ElementType::FBOX>,
    LayoutDataBinding<Segment, 64, ElementType::SEGMENT>, LayoutDataBinding<Measure, 64, ElementType::MEASURE>,
    LayoutDataBinding<MeasureRepeat, 16, ElementType::MEASURE_REPEAT>, LayoutDataBinding<MMRest, 16, ElementType::MMREST>,
    LayoutDataBinding<Note, 64, ElementType::NOTE>, LayoutDataBinding<Rest, 64, ElementType::REST>,
    LayoutDataBinding<Tuplet, 16, ElementType::TUPLET>, LayoutDataBinding<Spacer, 16, ElementType::SPACER>,
    LayoutDataBinding<StaffState, 16, ElementType::STAFF_STATE>, LayoutDataBinding<System, 16, ElementType::SYSTEM>,
    LayoutDataBinding<Tapping, 16, ElementType::TAPPING>, LayoutDataBinding<TimeSig, 16, ElementType::TIMESIG>,
    LayoutDataBinding<TremoloBar, 16, ElementType::TREMOLOBAR>, LayoutDataBinding<TimeTickAnchor, 16, ElementType::TIME_TICK_ANCHOR>,
    LayoutDataBinding<Parenthesis, 16, ElementType::PARENTHESIS>
>;
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/layoutdatafactory.h ---
/* SPDX-License-Identifier: GPL-3.0-only */

export namespace mu::engraving { namespace rendering::score {
const ItemLayoutData &empty_layout_data(ElementType type);
}} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/passbase.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct LayoutContext;

struct PassBase {
    virtual ~PassBase() = default;

    void run(Score *score, LayoutContext &ctx);

private:

    virtual void do_run(Score *score, LayoutContext &ctx) = 0;
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/scorelayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct ScoreLayout {

    static void layout_range(Score *score, const Fraction &st, const Fraction &et);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/scorerenderer.h ---
export extern "C++" {
    /*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

    namespace mu::engraving::rendering::score {

    struct ScoreRenderer {
        ScoreRenderer();
        ~ScoreRenderer();

        // Import/standalone scratch is transferred to Document's runtime owner.
        LayoutDataStore &layout_data_store(Score &score);
        LayoutDataStore &create_layout_data_store(Score &score);
        loia::Optional<loia::Box<LayoutDataStore>> take_layout_data_store(Score &score);
        void release_layout_data_store(Score &score);
        // Test-only observation of item-level rendering entry points.
        static inline void (*layout_hook)(const EngravingItem *) = nullptr;

        struct ScorePaintOptions {
            bool print_page_background = true;
            int from_page = -1; // 0 is first
            int to_page = -1;
            int device_dpi = -1;

            loia::UniqueFn<bool() const> on_new_page;
        };

        template <typename T>
        void layout_item(T item) {
            static_assert(is_supported_v<T>, "unsupported ScoreRenderer::layout_item target");
            do_layout_item(static_cast<EngravingItem *>(item));
        }

        // Main interface
        void layout_score(Score *score, const Fraction &st, const Fraction &et) const;
        void layout_headers_footers(Score *score) const;

        SizeF page_size_inch(const Score *score) const;
        void paint_score(muse::draw::Painter *painter, Score *score, const ScorePaintOptions &opt) const;

        //! TODO Investigation is required, probably these functions or their calls should not be.
        // Other
        void layout_beam1(Beam *item);
        void layout_stem(Chord *item);

        // Layout Text 1
        void layout_text1(TextBase *item, bool base = false);

        bool score_has_timestamp_headers_footers(const Score *score) const;

    private:
        template <typename T, typename... Ts>
        static constexpr bool is_supported_ptr_v = loia::is_pointer_v<T> && (loia::is_convertible_v<T, Ts *> || ...);

        template <typename T>
        static constexpr bool is_supported_v =
            loia::is_same_v<T, EngravingItem *> ||
            is_supported_ptr_v<T, Accidental, Arpeggio, BarLine, Box, Clef, Dynamic, FiguredBassItem, FretDiagram, Harmony, Image, KeySig,
                               SLine, Lyrics, Parenthesis, Rest, Spanner, Slur, SlurTie, Spacer, StaffText, TextBase, Text, TimeSig>;

        struct ScratchLayouts;
        loia::Optional<loia::Box<ScratchLayouts>> scratch_layouts_;
        // Layout Single Item
        void do_layout_item(EngravingItem *item);
    };
    } // namespace mu::engraving::rendering::score
} // extern "C++"

// --- src/engraving/rendering/score/tdraw.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct TDraw {

    static void draw_item(const EngravingItem *item, muse::draw::Painter *painter); // factory
    static void draw_layout_artifact(ElementType kind, const EngravingItem *owner, loia::u32 sub_index, muse::draw::Painter *painter);

private:
    static void draw(const Accidental *item, muse::draw::Painter *painter);
    static void draw(const Ambitus *item, muse::draw::Painter *painter);
    static void draw(const Arpeggio *item, muse::draw::Painter *painter);
    static void draw(const ChordBracket *item, muse::draw::Painter *painter);
    static void draw(const Articulation *item, muse::draw::Painter *painter);

    static void draw(const BagpipeEmbellishment *item, muse::draw::Painter *painter);
    static void draw(const BarLine *item, muse::draw::Painter *painter);
    static void draw(const Beam *item, muse::draw::Painter *painter);
    static void draw(const Bend *item, muse::draw::Painter *painter);
    static void draw(const Breath *item, muse::draw::Painter *painter);

    static void draw(const ChordLine *item, muse::draw::Painter *painter);
    static void draw(const Clef *item, muse::draw::Painter *painter);
    static void draw(const Capo *item, muse::draw::Painter *painter);

    static void draw(const DeadSlapped *item, muse::draw::Painter *painter);
    static void draw(const Dynamic *item, muse::draw::Painter *painter);

    static void draw(const Expression *item, muse::draw::Painter *painter);

    static void draw(const Fermata *item, muse::draw::Painter *painter);
    static void draw(const FiguredBass *item, muse::draw::Painter *painter);
    static void draw(const FiguredBassItem *item, muse::draw::Painter *painter);
    static void draw(const Fingering *item, muse::draw::Painter *painter);
    static void draw(const FretDiagram *item, muse::draw::Painter *painter);

    static void draw(const HarpPedalDiagram *item, muse::draw::Painter *painter);
    static void draw(const Harmony *item, muse::draw::Painter *painter);

    static void draw(const Image *item, muse::draw::Painter *painter);
    static void draw(const InstrumentChange *item, muse::draw::Painter *painter);
    static void draw(const InstrumentName *item, muse::draw::Painter *painter);

    static void draw(const Jump *item, muse::draw::Painter *painter);

    static void draw(const KeySig *item, muse::draw::Painter *painter);

    static void draw(const Lyrics *item, muse::draw::Painter *painter);

    static void draw(const Marker *item, muse::draw::Painter *painter);
    static void draw(const MeasureNumber *item, muse::draw::Painter *painter);
    static void draw(const MeasureRepeat *item, muse::draw::Painter *painter);
    static void draw(const MMRest *item, muse::draw::Painter *painter);
    static void draw(const MMRestRange *item, muse::draw::Painter *painter);

    static void draw(const Note *item, muse::draw::Painter *painter);
    static void draw(const NoteHead *item, muse::draw::Painter *painter);

    static void draw(const Ornament *item, muse::draw::Painter *painter);

    static void draw(const Parenthesis *item, muse::draw::Painter *painter);
    static void draw(const PlayCountText *item, muse::draw::Painter *painter);
    static void draw(const PlayTechAnnotation *item, muse::draw::Painter *painter);

    static void draw(const RehearsalMark *item, muse::draw::Painter *painter);
    static void draw(const Rest *item, muse::draw::Painter *painter);

    static void draw(const StaffText *item, muse::draw::Painter *painter);
    static void draw(const StaveSharingLabel *item, muse::draw::Painter *painter);
    static void draw(const Sticking *item, muse::draw::Painter *painter);
    static void draw(const StringTunings *item, muse::draw::Painter *painter);
    static void draw(const Symbol *item, muse::draw::Painter *painter);
    static void draw(const FSymbol *item, muse::draw::Painter *painter);
    static void draw(const SystemDivider *item, muse::draw::Painter *painter);
    static void draw(const SystemText *item, muse::draw::Painter *painter);

    static void draw(const Tapping *item, muse::draw::Painter *painter);
    static void draw(const TempoText *item, muse::draw::Painter *painter);
    static void draw(const Text *item, muse::draw::Painter *painter);
    static void draw(const TimeSig *item, muse::draw::Painter *painter);
    static void draw(const TremoloSingleChord *item, muse::draw::Painter *painter);
    static void draw(const TremoloTwoChord *item, muse::draw::Painter *painter);
    static void draw(const TremoloBar *item, muse::draw::Painter *painter);
    static void draw(const TripletFeel *item, muse::draw::Painter *painter);
    static void draw(const Tuplet *item, muse::draw::Painter *painter);

    static void draw_text_base(const TextBase *item, muse::draw::Painter *painter);
    static void draw_value_text(const EngravingItem *ctx_owner, const ValueTextData &text, muse::draw::Painter *painter);
    static void draw(const TextBlock &text_block, const TextBase *item, muse::draw::Painter *painter);
    static void draw(const TextFragment &text_fragment, const TextBase *item, muse::draw::Painter *painter);
    static void draw_text_line_base_segment(const TextLineBase *tl, const TextLineBaseSegmentData &seg, muse::draw::Painter *painter);

    static void set_mask(const EngravingItem *item, muse::draw::Painter *painter);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/verticalgapdata.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
//---------------------------------------------------------
//   VerticalStretchData
//    helper class for spreading staves over a page
//---------------------------------------------------------

struct VerticalGapData {
    const MStyle *style = nullptr;
    System *system = nullptr;
    SysStaff *sys_staff = nullptr;
    const Staff *staff = nullptr;

    VerticalGapData(const MStyle *style, bool first, System *sys, const Staff *st, SysStaff *sst, Spacer *next_spacer, double y);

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

struct VerticalGapDataList : loia::Vec<VerticalGapData *> {
    void delete_all();
    double sum_stretch_factor() const;
    double smallest(double limit = -1.0) const;
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/arpeggiolayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct ArpeggioLayout {
private:
    static constexpr int arbitrary_arpeggio_length = loia::max_value<int>();
public:

    static void layout_arpeggio2(Arpeggio *item, LayoutContext &ctx);

    static double inset_distance(const Arpeggio *item, const LayoutContext &ctx, double mag, const Chord *chord);
    static double inset_distance(const Arpeggio *item, const LayoutContext &ctx, double mag, const Chord *chord,
                                 const loia::Vec<Accidental *> &accidentals);
    static double inset_top(const Arpeggio *item, const Chord *c);
    static double inset_bottom(const Arpeggio *item, const Chord *c);
    static double inset_width(const Arpeggio *item);
    static void clear_accidentals(Arpeggio *item, LayoutContext &ctx);

    static double compute_height(const Arpeggio *item);
    static double calc_top(const Arpeggio *item, const LayoutConfiguration &conf);
    static double calc_bottom(const Arpeggio *item, double arpeggio_height, const LayoutConfiguration &conf);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/beamlayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct BeamLayout {

    static void layout(Beam *item, const LayoutContext &ctx);
    static void layout_if_need(Beam *item, const LayoutContext &ctx);
    static void layout1(Beam *item, LayoutContext &ctx);

    static bool is_start_of_non_cross_beam(ChordRest *cr);
    static bool is_start_of_cross_beam(ChordRest *cr);
    static void detach_beam_for_layout(ChordRest *cr, bool beamed);
    static void create_beams(LayoutContext &ctx, Measure *measure);
    static void restore_beams(Measure *m, LayoutContext &ctx);
    static bool measure_may_have_beams_joined_into_next(const Measure *measure);
    static void break_cross_measure_beams(Measure *measure, LayoutContext &ctx);
    static void layout_non_cross_beams(ChordRest *cr, LayoutContext &ctx);
    static void vertical_adjust_beamed_rests(Rest *rest, Beam *beam, LayoutContext &ctx);
    static void check_cross_pos_and_stem_consistency(Beam *beam, LayoutContext &ctx);

    static PointF chord_beam_anchor(const Beam *item, const ChordRest *chord, ChordBeamAnchorType anchor_type);
    static double chord_beam_anchor_y(const Beam *item, const ChordRest *chord);
    static void set_trem_anchors(Beam *item, const LayoutContext &ctx);

private:
    static void beam_grace_notes(LayoutContext &ctx, Chord *main_note, bool after);

    static void layout2(Beam *item, const LayoutContext &ctx, const loia::Vec<ChordRest *> &chord_rests, SpannerSegmentType, int frag);

    static void create_beam_segments(Beam *item, const LayoutContext &ctx, const loia::Vec<ChordRest *> &chord_rests);
    static bool calc_is_beamlet_before(const Beam *item, Chord *chord, int i, int level, bool is_after32_break, bool is_after64_break);
    static void create_beam_segment(Beam *item, ChordRest *start_chord, ChordRest *end_chord, int level, bool short_stems);
    static void create_beamlet_segment(Beam *item, const LayoutContext &ctx, ChordRest *chord, bool is_before, int level);

    static bool compute_up_for_moved_cross(Beam *item);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/beamtremololayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

enum class SlopeConstraint : char {
    NO_CONSTRAINT,
    FLAT,
    SMALL_SLOPE,
};

export namespace mu::engraving::rendering::score {
struct BeamTremoloLayout {

    static void setup_l_data(const BeamBase *item, BeamBase::LayoutData *ldata, const LayoutContext &ctx);

    static bool calculate_anchors(const BeamBase *item, BeamBase::LayoutData *ldata, const LayoutContext &ctx,
                                  const loia::Vec<ChordRest *> &chord_rests, const loia::Vec<BeamBase::NotePosition> &note_positions);

    static double chord_beam_anchor_x(const BeamBase::LayoutData *ldata, const ChordRest *chord, ChordBeamAnchorType anchor_type);
    static double chord_beam_anchor_y(const BeamBase::LayoutData *ldata, const ChordRest *chord);
    static PointF chord_beam_anchor(const BeamBase::LayoutData *ldata, const ChordRest *chord, ChordBeamAnchorType anchor_type);
    static int get_max_slope(const BeamBase::LayoutData *ldata);
    static void extend_stem(const BeamBase::LayoutData *ldata, Chord *chord, double addition);
    static int min_stem_length(const ChordRest *cr, const BeamBase::LayoutData *ldata);
    static int stroke_count(const BeamBase::LayoutData *ldata, const ChordRest *cr);
    static bool no_slope(const Beam *beam);

private:

    static int get_target_staff_line(const BeamBase::LayoutData *ldata, const LayoutContext &ctx, const ChordRest *start_chord,
                                     const ChordRest *end_chord, const int staff_lines, const staff_idx_t beam_staff_idx,
                                     const staff_idx_t actual_beam_staff_idx);
    static int compute_desired_slant(const BeamBase *item, const BeamBase::LayoutData *ldata, const BeamBase::NotePosition &start_pos,
                                     const BeamBase::NotePosition &end_pos, loia::Vec<Chord *> closest_chords_to_beam, int target_line,
                                     int dictator, int pointer);
    static SlopeConstraint get_slope_constraint(const BeamBase::LayoutData *ldata, const BeamBase::NotePosition &start_pos,
                                                const BeamBase::NotePosition &end_pos);
    static void offset_beam_with_anchor_shortening(const BeamBase::LayoutData *ldata, const loia::Vec<ChordRest *> &chord_rests,
                                                   int &dictator, int &pointer, int staff_lines, bool is_start_dictator,
                                                   int stem_length_dictator, const int target_line);
    static bool is_valid_beam_position(const bool is_up, int y_pos, bool is_start, bool is_ascending, bool is_flat, int staff_lines,
                                       bool is_outer);
    static bool is_beam_inside_staff(int y_pos, int staff_lines, bool allow_floater);
    static void set_small_inner_beam_pos(const BeamBase::LayoutData *ldata, int &dictator, int &pointer, const int staff_lines,
                                         const bool is_flat, const bool is_small, const LayoutContext &ctx);
    static int get_outer_beam_pos_offset(const BeamBase::LayoutData *ldata, int inner_beam, int beam_count, int staff_lines);
    static void offset_beam_to_remove_collisions(const BeamBase *item, const BeamBase::LayoutData *ldata,
                                                 const loia::Vec<ChordRest *> &chord_rests, int &dictator, int &pointer,
                                                 const double start_x, const double end_x, bool is_flat, bool is_start_dictator);
    static int get_beam_count(const BeamBase::LayoutData *ldata, const loia::Vec<const ChordRest *> &chord_rests);
    static bool is64th_beam_position_exception(const int beam_spacing, int &y_pos, int staff_lines);
    static int find_valid_beam_offset(const BeamBase::LayoutData *ldata, int outer, int beam_count, int staff_lines, bool is_start,
                                      bool is_ascending, bool is_flat);
    static void set_valid_beam_positions(const BeamBase::LayoutData *ldata, int &dictator, int &pointer, int beam_count_d, int beam_count_p,
                                         int staff_lines, bool is_start_dictator, bool is_flat, bool is_ascending);
    static void add_middle_line_slant(const BeamBase::LayoutData *ldata, int &dictator, int &pointer, int beam_count, int target_line,
                                      int interval, int desired_slant);
    static void add8th_space_slant(BeamBase::LayoutData *ldata, PointF &dictator_anchor, int dictator, int pointer, int beam_count,
                                   int interval, int target_line, bool flat);
    static bool calculate_anchors_cross(const BeamBase *item, BeamBase::LayoutData *ldata, const LayoutConfiguration &conf);
    static bool compute_tremolo_up(const BeamBase::LayoutData *ldata);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/boxlayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct BoxLayout {
    static void layout_box(const Box *item, Box::LayoutData *ldata, const LayoutContext &ctx); // factory

    static void layout_h_box(const HBox *item, HBox::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_h_box2(HBox *item, const LayoutContext &ctx);

    static void layout_v_box(const VBox *item, VBox::LayoutData *ldata, const LayoutContext &ctx);

    static void layout_t_box(const TBox *item, TBox::LayoutData *ldata, const LayoutContext &ctx);

    static void layout_f_box(const FBox *item, FBox::LayoutData *ldata, const LayoutContext &ctx);

private:
    static void layout_base_box(const Box *item, Box::LayoutData *ldata, const LayoutContext &ctx); // base class
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/chordbracketlayout.h ---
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

export namespace mu::engraving::rendering::score {
struct ChordBracketLayout {
    static void layout_segment(Segment *segment, LayoutContext &ctx);
    static void update_horizontal_spacing(const Segment *first_segment, const Segment *second_segment, staff_idx_t staff_idx,
                                          double squeeze_factor, double &min_distance);
    static void update_vertical_geometry(ChordBracket *bracket, LayoutContext &ctx);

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
    static void layout_horizontal(ChordBracket *bracket);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/chordlayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct ChordPosInfo {
    loia::Vec<Chord *> chords;
    loia::Vec<Note *> up_stem_notes;
    loia::Vec<Note *> down_stem_notes;
    int up_voices = 0;
    int down_voices = 0;
    double max_up_width = 0.0;
    double max_down_width = 0.0;
    double max_up_mag = 0.0;
    double max_down_mag = 0.0;

    // dots and hooks can affect layout of notes as well as vice versa
    int up_dots = 0;
    int down_dots = 0;
    bool up_hooks = false;
    bool down_hooks = false;

    // also check for grace notes
    bool up_grace = false;
    bool down_grace = false;
};

struct OffsetInfo {
    double up_offset = 0.0;            // offset to apply to upstem chords
    double down_offset = 0.0;          // offset to apply to downstem chords
    double dot_adjust = 0.0;           // additional chord offset to account for dots
    double dot_adjust_threshold = 0.0; // if it exceeds this amount

    // centering adjustments for whole note, breve, and small chords
    double center_up = 0.0;          // offset to apply in order to center upstem chords
    double oversize_up = 0.0;        // adjustment to oversized upstem chord needed if laid out to the right
    double center_down = 0.0;        // offset to apply in order to center downstem chords
    double center_adjust_up = 0.0;   // adjustment to upstem chord needed after centering donwstem chord
    double center_adjust_down = 0.0; // adjustment to downstem chord needed after centering upstem chord

    loia::BTreeSet<track_idx_t> tracks_to_adjust;
};

struct ChordLayout {

    static void layout(Chord *item, LayoutContext &ctx);
    static void layout_note_lines(const Chord *chord);

    static void layout_spanners(Chord *item, LayoutContext &ctx);

    static void layout_articulations(Chord *item, LayoutContext &ctx);
    static void layout_articulations2(Chord *item, LayoutContext &ctx, bool layout_on_cross_beam_side = false);
    static void layout_articulations3(Chord *item, Slur *s, LayoutContext &ctx);

    static void layout_stem(Chord *item, const LayoutContext &ctx);
    static void refresh_shape(Chord *item);

    static void compute_up(const Chord *item, ChordRest::LayoutData *ldata, const LayoutContext &ctx);
    static void compute_up(ChordRest *item, const LayoutContext &ctx);
    static int compute_auto_stem_direction(const loia::Vec<int> &note_distances);
    static bool is_chord_pos_below_beam(const Chord *item, Beam *beam);
    static bool is_chord_pos_below_trem(const Chord *item, TremoloTwoChord *trem);

    static void layout_chords1(LayoutContext &ctx, Segment *segment, staff_idx_t staff_idx);
    static double layout_chords2(loia::Vec<Note *> &notes, bool up, LayoutContext &ctx);
    static void layout_chords3(const loia::Vec<Chord *> &, const loia::Vec<Note *> &, const Staff *, LayoutContext &ctx);
    static void layout_ledger_lines(const loia::Vec<Chord *> &chords, LayoutContext &ctx);
    static void get_note_list_for_dots(Chord *c, loia::Vec<Note *> &, loia::Vec<Note *> &, loia::Vec<int> &);
    static void reposition_grace_notes_after(Segment *segment, loia::usize tracks);
    static void append_grace_notes(Chord *chord, LayoutContext &ctx);
    static Segment *grace_notes_after_segment(const Chord *chord);
    static void clear_line_attach_points(Measure *measure);
    static void update_line_attach_points(Chord *chord, bool is_first_in_measure, LayoutContext &ctx);

    static void layout_chord_base_fingering(Chord *chord, System *system, LayoutContext &ctx);

    static void layout_jianpu_duration_lines(Chord *item, LayoutContext &ctx);
    static void layout_jianpu_octave_dots(Chord *item, LayoutContext &ctx);
    // The chords of relaid measures were laid out afresh, off their bands, while the system's
    // slur segments for them still sit where the bands last put them; those segments move
    // only as far as the bands do.
    static void layout_voice_offsets(System *system, staff_idx_t staff_idx, LayoutContext &ctx,
                                     loia::Span<const MeasureBase *const> relaid = {});

    static void cross_measure_setup(Chord *chord, bool on, LayoutContext &ctx);

    static void check_start_end_slurs(Chord *chord, LayoutContext &ctx);

    static void fill_shape(const ChordRest *item, ChordRest::LayoutData *ldata, const LayoutConfiguration &conf);
    static void fill_shape(const Chord *item, ChordRest::LayoutData *ldata);
    static void fill_shape(const MeasureRepeat *item, MeasureRepeat::LayoutData *ldata, const LayoutConfiguration &conf);

    static void add_line_attach_points(Spanner *spanner);

    static bool chord_has_dots_all_invisible(Chord *chord);

    static double center_x(const Chord *chord);

private:
    friend struct RestLayout;

    static void layout_pitched(Chord *item, LayoutContext &ctx);
    static void layout_tablature(Chord *item, LayoutContext &ctx);

    static void layout_lv_articulation(Chord *item, LayoutContext &ctx);

    static void layout_note2(Note *note, LayoutContext &ctx);

    static void create_paren_groups(Chord *chord);

    static void place_dots(const loia::Vec<Chord *> &chords, const loia::Vec<Note *> &notes, LayoutContext &ctx);

    static void set_dot_relative_line(Note *note, int dot_move, LayoutContext &ctx);
    static void set_dot_x(const loia::Vec<Chord *> &chords, const loia::Array<double, 3 * ::mu::engraving::voices> &dot_pos,
                          const Staff *staff, const double up_dot_pos_x, const double down_dot_pos_x);

    static void skip_accidentals(Segment *segment, track_idx_t start_track, track_idx_t end_track);

    static Shape chord_rest_shape(const ChordRest *item);

    static bool leave_space_for_tie(const Articulation *item);

    static bool compute_up_beam_case(const Chord *item, Beam *beam);
    static bool compute_up_tremolo_case(const Chord *item, TremoloTwoChord *tremolo, const LayoutContext &ctx);

    static void update_ledger_lines(Chord *item, LayoutContext &ctx);

    static ChordPosInfo calculate_chord_pos_info(Segment *segment, staff_idx_t staff_idx, track_idx_t part_start_track,
                                                 track_idx_t part_end_track, LayoutContext &ctx);
    static void calculate_max_note_widths(ChordPosInfo &pos_info, const Fraction &tick, const Staff *staff, LayoutContext &ctx);
    static OffsetInfo centre_chords(const Segment *segment, ChordPosInfo &pos_info, staff_idx_t staff_idx, const Fraction &tick,
                                    LayoutContext &ctx);
    static void calculate_chord_offsets(Segment *segment, staff_idx_t staff_idx, const Fraction &tick, OffsetInfo &offset_info,
                                        ChordPosInfo &pos_info, LayoutContext &ctx);
    static void apply_chord_offsets(Segment *segment, staff_idx_t staff_idx, track_idx_t part_start_track, track_idx_t part_end_track,
                                    OffsetInfo &offset_info, const ChordPosInfo &pos_info, LayoutContext &ctx);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/guitarbendlayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct GuitarBendLayout {
    /* If system is different from nullptr, only the segment belonging to it is laid out.
     * Otherwise, all segments which have a system are laid out. */
    static void update_segments_and_layout(GuitarBend *item, LayoutContext &ctx, System *system = nullptr);
    static void update_hold_segments_and_layout(GuitarBend *item, LayoutContext &ctx, System *system = nullptr);

    static void layout_standard_staff(GuitarBend *bend, GuitarBendSegmentData &seg, LayoutContext &ctx);
    static void layout_tab_staff(GuitarBend *bend, GuitarBendSegmentData &seg, LayoutContext &ctx);
    static void layout_hold_line(GuitarBend *bend, GuitarBendHoldSegmentData &seg);

private:
    // Standard staff layout
    static void layout_angular_bend(GuitarBend *bend, GuitarBendSegmentData &seg, LayoutContext &ctx);
    static void compute_up(GuitarBend *item);
    static void compute_is_inside(GuitarBend *item);
    static void avoid_bad_staff_line_intersection(const GuitarBend *bend, const GuitarBendSegmentData &seg, PointF &point);
    static void adjust_x(GuitarBend *bend, const GuitarBendSegmentData &seg, PointF &start_pos, PointF &end_pos, const Note *start_note,
                         const Note *end_note);
    static void layout_slight_bend(GuitarBend *bend, GuitarBendSegmentData &seg, LayoutContext &);

    // TAB layout
    static void layout_bend_tab_staff(GuitarBend *bend, GuitarBendSegmentData &seg, LayoutContext &ctx);
    static PointF compute_start_pos(const GuitarBend *bend, const GuitarBendSegmentData &seg, Note *start_note, double dist_above_tab,
                                    double vertical_pad, double arrow_height);
    static PointF compute_end_pos(const GuitarBend *bend, const GuitarBendSegmentData &seg, Note *end_note, double dist_above_tab,
                                  double vertical_pad, double arrow_height, double arrow_width, const PointF &start_pos,
                                  const PointF &prev_end_point);
    static void check_conflict_with_other_bends(GuitarBend *bend, GuitarBendSegmentData &seg);
    static bool start_on_end_note(GuitarBend *bend);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/guitardivelayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct GuitarDiveLayout {
    friend struct GuitarBendLayout;

    static void update_dive_sequences(const loia::Vec<mu::engraving::GuitarBend *> &bends, const LayoutContext &ctx);
    static void layout_dive_tab_staff(GuitarBend *bend, GuitarBendSegmentData &seg, LayoutContext &ctx);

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

    static void layout_dip(GuitarBend *bend, GuitarBendSegmentData &seg, LayoutContext &ctx);
    static void layout_scoop(GuitarBend *bend, GuitarBendSegmentData &seg);

    static RectF get_note_and_parentheses_shape(const Note *note);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/harmonylayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct HarmonyLayout {
    static void layout_harmony(Harmony *item, Harmony::LayoutData *ldata, const LayoutContext &ctx);

private:

    struct HarmonyRenderCtx {
        PointF pos = PointF(0.0, 0.0);
        HarmonyRenderItems render_item_list;

        // Reset every single chord
        bool h_align = true;

        // Reset every render() call
        loia::Vec<PointF> stack;
        double scale = 1.0;

        inline double x() const { return pos.x(); }

        inline double y() const { return pos.y(); }

        inline void setx(double v) { pos.set_x(v); }

        inline void movex(double v) { pos.set_x(pos.x() + v); }

        inline void sety(double v) { pos.set_y(v); }

        inline void movey(double v) { pos.set_y(pos.y() + v); }
    };

    static PointF calculate_bounding_rect(const Harmony *item, Harmony::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_modifier_parentheses(const Harmony *item, Harmony::LayoutData *ldata, const LayoutContext &ctx);

    static void render(Harmony *item, Harmony::LayoutData *ldata, const LayoutContext &ctx);
    static void render_display_action(Harmony *item, Harmony::LayoutData *ldata, const Harmony::DisplayAction &action,
                                      HarmonyRenderCtx &harmony_ctx, const LayoutContext &ctx);
    static void render_action_set(Harmony *item, Harmony::LayoutData *ldata, const Harmony::DisplayAction &action,
                                  HarmonyRenderCtx &harmony_ctx, const LayoutContext &ctx);
    static void render_action_move(Harmony *item, const RenderActionMove &a, HarmonyRenderCtx &harmony_ctx);
    static void render_action_move_x_height(Harmony *item, const RenderActionMoveXHeight &a, HarmonyRenderCtx &harmony_ctx);
    static void render_action_push(HarmonyRenderCtx &harmony_ctx);
    static void render_action_pop(const RenderActionPop &a, HarmonyRenderCtx &harmony_ctx);
    static void render_action_paren(Harmony *item, const RenderActionParen &a, HarmonyRenderCtx &harmony_ctx);

    static void kern_characters(const Harmony *item, const loia::String &text, HarmonyRenderCtx &harmony_ctx, const LayoutContext &ctx);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/headerfooterlayout.h ---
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
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

export namespace mu::engraving::rendering::score {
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
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/lyricslayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct LyricsLayout {
private:
    struct LyricsLineRef {
        LyricsLine *line = nullptr;
        loia::u32 seg_idx = 0;
    };

    struct LyricsVerse {
    private:
        loia::Vec<Lyrics *> lyrics_;
        loia::Vec<LyricsLineRef> lines_;
    public:
        inline void add_lyrics(Lyrics *l) { lyrics_.push_back(l); }

        inline void add_line(LyricsLine *line, loia::u32 seg_idx) { lines_.push_back({line, seg_idx}); }

        inline const loia::Vec<Lyrics *> &lyrics() const { return lyrics_; }

        inline const loia::Vec<LyricsLineRef> &lines() const { return lines_; }
    };

    using LyricsVersesMap = loia::BTreeMap<int, LyricsVerse>;

public:
    LyricsLayout() = default;

    static void layout(Lyrics *item, LayoutContext &ctx);
    static void layout(LyricsLine *item);
    static void layout(LyricsLine *line, LyricsLineSegmentData &seg, LayoutContext &ctx);

    static void compute_vertical_positions(System *system, LayoutContext &ctx);

private:
    static void create_or_remove_lyrics_line(Lyrics *item, LayoutContext &ctx);

    static void layout_melisma_line(LyricsLine *line, LyricsLineSegmentData &seg);
    static void layout_dashes(LyricsLine *line, LyricsLineSegmentData &seg);

    static Lyrics *find_next_lyrics(const ChordRest *end_chord_rest, int verse_number,
                                    loia::Optional<PlacementV> placement = loia::nullopt);

    static void compute_vertical_positions(staff_idx_t staff_idx, System *system, LayoutContext &ctx);
    static void collect_lyrics_verses(staff_idx_t staff_idx, System *system, LyricsVersesMap &lyrics_verses_above,
                                      LyricsVersesMap &lyrics_verses_below);

    static void set_default_positions(staff_idx_t staff_idx, const LyricsVersesMap &lyrics_verses_above,
                                      const LyricsVersesMap &lyrics_verses_below, LayoutContext &ctx);

    static void check_collisions_with_staff_elements(System *system, staff_idx_t staff_idx, LayoutContext &ctx,
                                                     const LyricsVersesMap &lyrics_verses_above,
                                                     const LyricsVersesMap &lyrics_verses_below);
    static SkylineLine create_skyline_for_verse(int verse, bool north, const LyricsVersesMap &lyrics_verses, System *system);
    static void move_this_verse_and_outer_ones(int verse, int last_verse, bool above, double diff, const LyricsVersesMap &lyrics_verses);

    static void add_to_skyline(System *system, staff_idx_t staff_idx, LayoutContext &ctx, const LyricsVersesMap &lyrics_verses_above,
                               const LyricsVersesMap &lyrics_verses_below);

    static double lyrics_line_start_x(const LyricsLine *line, const LyricsLineSegmentData &seg);
    static double lyrics_line_end_x(const LyricsLine *line, const LyricsLineSegmentData &seg, const Lyrics *end_lyrics = nullptr);
    static void adjust_lyrics_line_y_offset(const LyricsLine *line, LyricsLineSegmentData &seg, const Lyrics *end_lyrics = nullptr);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/markerlayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct LayoutConfiguration;

struct MarkerLayout {
    static void layout_marker(Marker *item, Marker::LayoutData *ldata, LayoutContext &ctx);

private:
    static void do_layout_marker(Marker *item, Marker::LayoutData *ldata, LayoutContext &ctx);
    static double compute_custom_text_offset(const Marker *item, Marker::LayoutData *ldata, LayoutContext &ctx);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/masklayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct MaskLayout {
    static void compute_masks(LayoutContext &ctx, Page *page);

private:
    struct SystemTextMaskSource {
        const TextBase *dom_text = nullptr;
        const TextLineBase *line_owner = nullptr;
        const ValueTextData *value_text = nullptr;
        PointF value_page_pos;
    };

    static void compute_barline_masks(const Segment *barline_sement, const System *system,
                                      const loia::Vec<SystemTextMaskSource> &all_system_text, LayoutContext &ctx);
    static void mask_barline_for_text(BarLine *barline, const loia::Vec<SystemTextMaskSource> &all_system_text);
    static loia::Vec<SystemTextMaskSource> collect_all_system_text(const System *system);

    static void compute_slur_tie_masks(SlurTie *slur_tie, SlurTieSegmentData &seg);

    static Shape create_filtered_item_shape(const Shape &overlying_item_shape, const Shape &masked_item_shape,
                                            const double collision_padding);
    static Shape create_filtered_item_shape(const Shape &overlying_item_shape, const Shape &masked_item_shape,
                                            const double horizontal_collision_padding, const double vertical_collision_padding);

    static void cleanup_mask(const Shape &item_shape, loia::Vec<RectF> &mask, double min_fragment_length);

    static void mask_tab_string_lines_for_frets(Measure *measure, staff_idx_t staff_idx, const LayoutContext &ctx);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/measurelayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving {
enum class CourtesySegmentPosition : char;
} // namespace mu::engraving

export namespace mu::engraving::rendering::score {
struct MeasureLayout {
    struct MeasureStartEndPos {
        inline MeasureStartEndPos(double x1, double x2) : x1(x1), x2(x2) {}

        double x1;
        double x2;
    };

    MeasureLayout() = default;

    static void layout2(Measure *item, LayoutContext &ctx);

    static void get_next_measure(LayoutContext &ctx);
    static void update_ticks_meas_numbers_and_mm_rests(MeasureBase *current_mb, LayoutContext &ctx);
    static void layout_measure(MeasureBase *current_mb, LayoutContext &ctx);

    static void compute_pre_spacing_items(Measure *m, LayoutContext &ctx);

    static void layout_staff_lines(Measure *m, LayoutContext &ctx);
    static void layout_play_count_text(Measure *m, LayoutContext &ctx);
    static void layout_measure_number(Measure *m, LayoutContext &ctx);
    static void layout_measure_elements(Measure *m, LayoutContext &ctx);

    static void create_end_bar_lines(Measure *m, bool is_last_measure_in_system, LayoutContext &ctx);
    static Segment *add_header_clef(Measure *m, bool is_first_clef, const Staff *staff, LayoutContext &ctx);
    static Segment *add_header_key_sig(Measure *m, bool is_first_keysig, const Staff *staff, LayoutContext &ctx);
    static void add_system_header(Measure *m, bool is_first_system, LayoutContext &ctx);
    static void remove_system_header(Measure *m);
    static void add_system_trailer(Measure *m, Measure *nm, LayoutContext &ctx);
    static void remove_system_trailer(Measure *m, LayoutContext &ctx);

    static void set_repeat_courtesies_and_parens(Measure *m, LayoutContext &ctx);

    static void update_grace_notes(Measure *measure, LayoutContext &ctx);

    static void create_system_begin_bar_line(Measure *m, LayoutContext &ctx);

    static void stretch_measure_in_practice_mode(Measure *m, double target_width, LayoutContext &ctx);

    static void layout_time_tick_anchors(Measure *m, LayoutContext &ctx);

    static MeasureStartEndPos get_measure_start_end_pos(const Measure *measure, const Segment *first_cr_seg, const staff_idx_t staff_idx,
                                                        const bool needs_header_exception, const bool modern_mm_rest,
                                                        const LayoutContext &ctx);

    static void update_key_signatures(const Measure *measure, LayoutContext &ctx);

    static int adjust_measure_number(Measure *m, int measure_number);

private:
    static void bar_lines_set_span(Segment *seg, LayoutContext &ctx);

    static void layout_partial_width(Measure *m, staff_idx_t staff_idx, StaffLinesData &data, LayoutContext &ctx, double w,
                                     double w_partial, bool align_left);

    static void move_to_next_measure(LayoutContext &ctx);

    static void set_clef_seg_visibility(Measure *m, bool is_last_measure_in_system, LayoutContext &ctx);

    static void set_courtesy_time_sig(Measure *m, const Fraction &ref_sig_tick, const Fraction &courtesy_sig_tick,
                                      const SegmentType seg_type, LayoutContext &ctx);
    static void set_courtesy_key_sig(Measure *m, const Fraction &ref_sig_tick, const Fraction &courtesy_sig_tick,
                                     const SegmentType seg_type, LayoutContext &ctx);
    static void set_courtesy_clef(Measure *m, const Fraction &ref_sig_tick, const Fraction &courtesy_sig_tick, const SegmentType seg_type,
                                  LayoutContext &ctx);

    static void remove_repeat_courtesy_parentheses_measure(Measure *m, const bool continuation, LayoutContext &ctx);
    static void remove_repeat_courtesy_parenthesis(EngravingItem *item, const DirectionH direction = DirectionH::AUTO);
    static void add_repeat_courtesy_parentheses(Measure *m, const bool continuation, LayoutContext &ctx);
    static void add_repeat_courtesies(Measure *m, LayoutContext &ctx);
    static void remove_repeat_courtesies(Measure *m);
    static void add_repeat_continuation_courtesies(Measure *m, LayoutContext &ctx);
    static void remove_repeat_continuation_courtesies(Measure *m);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/measurenumberlayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct MeasureNumberLayout {
    static void layout_measure_number(MeasureNumber *item, MeasureNumber::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_mm_rest_range(MMRestRange *item, MMRestRange::LayoutData *ldata, const LayoutContext &ctx);

private:
    static void layout_measure_number_base(MeasureNumberBase *item, MeasureNumberBase::LayoutData *ldata);

    static const Segment *ref_barline_segment(const MeasureNumber *item, bool align_to_barline, AlignH h_placement);
    static void check_barline_collisions(const MeasureNumber *item, const Segment *barline_seg, AlignH h_placement,
                                         MeasureNumber::LayoutData *ldata);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/mmrestlayout.h ---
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

export namespace mu::engraving::rendering::score {
struct MMRestLayout {

    static void create_multi_measure_rests_if_need(Measure *first_measure, LayoutContext &ctx);
    static void layout_mm_rest_range(Measure *m, LayoutContext &ctx);

private:
    static void create_mm_rest(LayoutContext &ctx, Measure *first_measure, Measure *last_measure, const Fraction &len);

    static void reuse_existing_mm_rest(LayoutContext &ctx, Measure *measure, Fraction len);
    static void remove_mm_rest_elements(Measure *measure, LayoutContext &ctx);
    static void clear_display_copies(Measure *measure);
    static void populate_display_copies(Measure *first, Measure *last, Measure *display, LayoutContext &ctx);
    static void copy_annotations(const Segment *source, Segment *display, const LayoutContext &ctx, bool check_visibility);
    static Segment *copy_elements(const Segment *source, Measure *display, const Fraction &tick, LayoutContext &ctx, bool check_visibility,
                                  bool rendered_source = false);

    static bool valid_mm_rest_measure(const LayoutContext &ctx, const Measure *m);
    static bool break_mmr_for_element(Measure *measure, Measure *prev_measure, const LayoutContext &ctx);
    static bool break_multi_measure_rest(const LayoutContext &ctx, Measure *m);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/modifydom.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

// Display-element maintenance. Source repairs live in normalization/normalize.cpp.
export namespace mu::engraving::rendering::score {
struct ModifyDom {

    static void create_stems(const Measure *measure, LayoutContext &ctx);
    static void sort_measure_segments(Measure *measure, LayoutContext &ctx);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/pagelayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct PageLayout {

    static void get_next_page(LayoutContext &ctx);
    static void collect_page(LayoutContext &ctx, loia::Span<System *const> *fitted_systems = nullptr);
    static void repair_shared_spanners(Score &score);

private:
    static void layout_page(LayoutContext &ctx, Page *page, double rest_height, double footer_padding, bool squeeze_to_fit);
    static void distribute_staves(LayoutContext &ctx, Page *page, double footer_padding, bool squeeze_to_fit);

    static void layout_cross_staff_elements(LayoutContext &ctx, Page *page);
    static void layout_cross_staff_slurs(LayoutContext &ctx, System *system);
    static void layout_artic_and_fingering_on_cross_staff_beams(LayoutContext &ctx, System *system);

    static void layout_system_dividers(LayoutContext &ctx, Page *page);
    static void update_system_divider(LayoutContext &ctx, System *system, System *next_system, SystemDividerType type, bool needs_divider);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/parenthesislayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct ParenthesisLayout {
    static void layout_parentheses(const EngravingItem *parent, const LayoutContext &ctx);
    static void layout_chord_parentheses(const Chord *chord, const LayoutContext &ctx);
    static void layout_parenthesis(Parenthesis *item, Parenthesis::LayoutData *ldata, const LayoutContext &ctx);

    static double compute_parenthesis_padding(const EngravingItem *item1, ElementType type1, const EngravingItem *item2, ElementType type2);
    static double compute_internal_parenthesis_padding(const EngravingItem *item1, ElementType type1, const EngravingItem *item2,
                                                       ElementType type2);

    static void create_path_and_shape(Parenthesis *item, Parenthesis::LayoutData *ldata);
    static void create_smufl_shape(Parenthesis *item, Parenthesis::LayoutData *ldata);
    static void create_path_and_shape(const EngravingItem *owner, ParenthesisData &data, double spatium);
    static void create_smufl_shape(const EngravingItem *owner, ParenthesisData &data, double mag_s);
private:
    static void layout_parentheses(Parenthesis *left_paren, Parenthesis *right_paren, Shape &dummy_item_shape, bool item_add_to_skyline,
                                   const LayoutContext &ctx);

    static void set_layout_values(Parenthesis *item, Parenthesis::LayoutData *ldata, const LayoutContext &ctx);
    static void set_clef_values(Parenthesis *item, Parenthesis::LayoutData *ldata);
    static void set_time_sig_values(Parenthesis *item, Parenthesis::LayoutData *ldata, const LayoutContext &ctx);
    static void set_chord_values(const Chord *chord, const NoteParenthesisInfo &info, ParenthesisData &data);
    static void set_harmony_values(Parenthesis *item, Parenthesis::LayoutData *ldata, const LayoutContext &ctx);
    static void set_default_values(Parenthesis *item, Parenthesis::LayoutData *ldata);

    static Shape get_parent_shape(const EngravingItem *parent);

    static Shape get_note_shape(const Note *note);

    static bool is_internal_paren_padding(const EngravingItem *item1, ElementType type1, const EngravingItem *item2, ElementType type2);
    static double compute_external_parenthesis_padding(const EngravingItem *item1, ElementType type1, const EngravingItem *item2,
                                                       ElementType type2);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/restlayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
using RestGroup = loia::Vec<Rest *>;
using RestGroups = loia::Vec<RestGroup>;
using InterruptionPoints = loia::Array<loia::SmallVec<Fraction, 8>, ::mu::engraving::voices>;

struct RestLayout {
    static void layout_rest(const Rest *item, Rest::LayoutData *ldata, const LayoutContext &ctx);
    static void fill_shape(const Rest *item, Rest::LayoutData *ldata, const LayoutConfiguration &conf);

    static void resolve_vertical_rest_conflicts(LayoutContext &ctx, Segment *segment, staff_idx_t staff_idx);
    static void resolve_rest_vs_chord(loia::Vec<Rest *> &rests, loia::Vec<Chord *> &chords, const Staff *staff, Segment *segment);
    static void resolve_rest_vs_rest(loia::Vec<Rest *> &rests, const Staff *staff, Segment *segment, LayoutContext &ctx,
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
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/scorepageviewlayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct ScorePageViewLayout {

    static void layout_page_view(Score *score, LayoutContext &ctx, const Fraction &stick, const Fraction &etick);
    static void layout_headers_footers(LayoutContext &ctx);

private:

    static void init_layout_context(const Score *score, LayoutContext &ctx, const Fraction &stick, const Fraction &etick);
    static void prepare_score(Score *score, const LayoutContext &ctx);

    static void do_layout(LayoutContext &ctx);

    static void do_layout_headers_footers(LayoutContext &ctx);

    static void layout_finished(Score *score, LayoutContext &ctx);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/segmentlayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct SegmentLayout {

    static void layout_measure_independent_elements(const Segment &segment, track_idx_t track, const LayoutContext &ctx);
    static void set_chord_mag(const Staff *staff, const Segment &segment, track_idx_t start_track, track_idx_t end_track,
                              const LayoutConfiguration &conf);
    static void check_staff_move_validity(const Segment &segment, track_idx_t start_track, track_idx_t end_track);
    static void layout_chord_drumset(const Staff *staff, const Segment &segment, track_idx_t start_track, track_idx_t end_track,
                                     const LayoutConfiguration &conf);

    static void compute_chords_up(const Segment &segment, track_idx_t start_track, track_idx_t end_track, const LayoutContext &ctx);

    static void layout_chords_stem(const Segment &segment, track_idx_t start_track, track_idx_t end_track, const LayoutContext &ctx);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/slurtielayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct SlurTieLayout {
    struct TieSegRef {
        Tie *tie = nullptr;
        SlurTieSegmentData *seg = nullptr;
    };

    static loia::u32 layout_system(Slur *item, System *system, LayoutContext &ctx);
    static void layout_tapping_half_slur(Tapping *tapping, TappingHalfSlurData &half_slur, System *system, LayoutContext &ctx);

    static SlurTieSegmentData *layout_tie_for(Tie *item, System *system);
    static SlurTieSegmentData *layout_tie_back(Tie *item, System *system, LayoutContext &ctx);
    static void resolve_vertical_tie_collisions(const loia::Vec<TieSegRef> &stacked_ties);

    static void compute_up(Slur *slur, LayoutContext &ctx);
    static void calculate_direction(Tie *item);

    static void compute_bezier(Tie *tie, SlurTieSegmentData &tie_seg, PointF shoulder_offset = PointF());
    static void compute_bezier(Slur *slur, SlurTieSegmentData &slur_seg, PointF shoulder_offset = PointF(),
                               const LayoutContext *ctx = nullptr);
    static double note_optical_center_for_tie(const Note *note, bool up);
    static void create_slur_segments(Slur *item, LayoutContext &ctx);

    static void adjust_overlapping_slurs(const loia::Vec<System::SpannerSegmentRef> &segment_refs, const LayoutContext *ctx = nullptr);

    static void layout_laissez_vib_chord(Chord *chord, LayoutContext &ctx);

private:
    static void slur_pos(Slur *item, SlurTiePos *sp, LayoutContext &ctx);
    static void adjust_for_tapping_half_slurs(Tapping *tapping, bool up, SlurTiePos *sp, Note *end_note);
    static void avoid_pre_bends_on_tab(const Chord *sc, const Chord *ec, SlurTiePos *sp);
    static void fix_articulations(const ChordRest *start_cr, const ChordRest *end_cr, double spatium, PointF &pt, Chord *c, double up,
                                  bool stem_side);
    static void adjust_end_points(const EngravingItem *owner, bool up, SlurTieSegmentData &slur_seg);
    static void adjust_slur_floating_end_point_angles(const Slur *slur, const SlurTieSegmentData &slur_seg, PointF &p1, PointF &p2,
                                                      bool incoming_partial, bool outgoing_partial);

    static void layout_segment(Slur *slur, SlurTieSegmentData &seg, const PointF &p1, const PointF &p2, const LayoutContext *ctx);
    static void avoid_collisions(Slur *slur, SlurTieSegmentData &slur_seg, PointF &pp1, PointF &p2, PointF &p3, PointF &p4,
                                 muse::draw::Transform &to_system_coordinates, double &slur_angle, const LayoutContext *ctx);
    static Shape get_segment_shapes(Slur *slur, const SlurTieSegmentData &slur_seg, ChordRest *start_cr, ChordRest *end_cr,
                                    const LayoutContext *ctx);
    static Shape get_segment_shape(Slur *slur, const SlurTieSegmentData &slur_seg, Segment *seg, ChordRest *start_cr, ChordRest *end_cr);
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
    static void compute_start_and_end_system(Tie *item, SlurTiePos &slur_tie_pos);
    static PointF compute_default_start_or_end_point(const Tie *tie, Grip start_or_end);
    static void correct_for_cross_staff(Tie *tie, SlurTiePos &s_pos, SpannerSegmentType type);
    static void force_horizontal(Tie *tie, SlurTiePos &s_pos);
    static void correct_for_jianpu(Tie *item, SlurTiePos &s_pos);
    static void adjust_x(Tie *tie, SlurTieSegmentData &tie_segment, SlurTiePos &s_pos, Grip start_or_end);
    static void adjust_xfor_ledger_lines(const Tie *tie, bool start, Chord *chord, Note *note, const PointF &chord_system_pos,
                                         double padding, double &resulting_x);
    static void adjust_yfor_ledger_lines(Tie *tie, SlurTieSegmentData &tie_segment, SlurTiePos &s_pos);
    static void adjust_y(Tie *tie, SlurTieSegmentData &tie_segment);
    static bool has_end_point_above_note(const Tie *tie, const SlurTieSegmentData &tie_segment);

    static double default_stem_length_start(TremoloTwoChord *tremolo);
    static double default_stem_length_end(TremoloTwoChord *tremolo);

    static bool is_direction_mixture(const Chord *c1, const Chord *c2, LayoutContext &ctx);

    static void compute_mid_thickness(const EngravingItem *owner, bool is_slur, SlurStyleType style_type, double scaling_factor,
                                      SlurTieSegmentData &slur_tie_seg, double slur_tie_length_in_sp);
    static void fill_shape(const EngravingItem *owner, ElementType seg_type, SlurStyleType style_type, SlurTieSegmentData &slur_tie_seg,
                           double slur_tie_length_in_sp);
    static bool should_hide_slur_segment(const Slur *slur);

    static void add_line_attach_points(Tie *tie, const SlurTieSegmentData &segment);
    static void add_partial_tie_line_attach_points(PartialTie *tie, const SlurTieSegmentData &segment);

    static void calculate_is_inside(Tie *item);

    static SlurTieSegmentData *create_laissez_vib_segment(LaissezVib *item);
    static void calculate_laissez_vib_x(LaissezVib *lv, SlurTieSegmentData &segment, SlurTiePos &s_pos, bool smufl);
    static void calculate_laissez_vib_y(LaissezVib *lv, SlurTieSegmentData &segment, SlurTiePos &s_pos);

    static SlurTieSegmentData *create_partial_tie_segment(PartialTie *item);
    static SlurTieSegmentData *layout_partial_tie(PartialTie *item);

    static void set_partial_tie_end_pos(PartialTie *item, SlurTiePos &s_pos);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/stavesharinglayout.h ---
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

export namespace mu::engraving::rendering::score {
struct StaveSharingLayout {
    static bool update_stave_sharing_for_full_system(MeasureBase *first_mb, MeasureBase *last_mb, LayoutContext &ctx,
                                                     bool display_measures);
    static void relayout_measures_on_track_map_changed(System *system, LayoutContext &ctx);
    static bool update_stave_sharing_for_last_added_measure(System *system, LayoutContext &ctx);
    static void update_notation_without_recomputing_track_map(Measure *measure, LayoutContext &ctx);

private:
    using TrackGroup = loia::Vec<track_idx_t>;

    struct StaveSharingContext {
        bool update_for_last_added = true;
        bool track_map_changed = false;
        Fraction s_tick = Fraction(0, 1);
        Fraction e_tick = Fraction(0, 1);
        loia::Vec<Segment *> all_segments;
        loia::Vec<Segment *> cr_segments;
        loia::Vec<Segment *> segments_to_update;
        loia::Vec<Segment *> cr_segments_to_update;
        loia::Vec<Spanner *> overlapping_spanners;

        SharedPart *cur_shared_part = nullptr;
        loia::HashSet<Note *> shared_unison_notes;
        loia::Vec<StaveSharingLabel *> old_stave_sharing_labels;
        loia::Vec<StaveSharingLabel *> updated_stave_sharing_labels;

        Score *score = nullptr;
        LayoutContext &layout_ctx;
        const MStyle &style;

        StaveSharingContext(MeasureBase *first, MeasureBase *last, LayoutContext &ctx, bool display_measures = false);
        loia::Span<Segment *const> segments_in_range(loia::Span<Segment *const> segments) const;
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
                                     const TrackGroup &cur_track_group, loia::HashSet<Note *> &local_unison_notes,
                                     const Staff *destination = nullptr);

    static bool check_segment_for_same_voice(Segment *segment, track_idx_t prev_track, track_idx_t next_track);
    static bool check_clef_key_time_sig_for_same_voice(Segment *segment, track_idx_t prev_track, track_idx_t next_track);
    static bool seg_has_local_key_sig(const Segment *segment, const SharedPart *shared_part);
    static bool check_segment_annotations_for_same_voice(Segment *segment, track_idx_t prev_track, track_idx_t next_track);
    static bool check_items_for_same_voice(Segment *segment, track_idx_t prev_track, track_idx_t next_track,
                                           loia::FnRef<bool(const EngravingItem *, const EngravingItem *)> is_equal);
    static bool check_note_spanners_for_unison(const Note *note1, const Note *note2, const StaveSharingContext &ctx);
    static bool check_spanners_for_same_voice(track_idx_t prev_track, track_idx_t next_track, StaveSharingContext &ctx);
    static bool check_articulations_for_same_voice(Chord *chord1, Chord *chord2);

    static bool can_go_to_same_stave(track_idx_t prev_track, track_idx_t next_track, bool allow_voice_crossing, StaveSharingContext &ctx);

    static void update_notation(StaveSharingContext &ctx);
    static void compute_segments_to_update(StaveSharingContext &ctx);
    static void disconnect_all(StaveSharingContext &ctx);

    static EngravingItem *make_shared_item(EngravingItem *origin_item, EngravingItem *possible_shared_item, track_idx_t shared_track,
                                           EngravingObject *shared_parent,
                                           loia::FnRef<bool(const EngravingItem *, const EngravingItem *)> is_equal);

    static void make_shared_notation(StaveSharingContext &ctx);
    static void make_shared_clef_key_time_sigs(StaveSharingContext &ctx);
    static void make_shared_chord_rests(StaveSharingContext &ctx);
    static void make_shared_breaths(StaveSharingContext &ctx);
    static void make_shared_articulations(Chord *origin_chord, Chord *shared_chord);
    static void make_shared_ties_and_note_spanners(Note *origin_note, Note *shared_note);
    static void make_shared_annotations(StaveSharingContext &ctx);
    static void make_shared_spanners(StaveSharingContext &ctx);

    static void make_stave_sharing_labels(StaveSharingContext &ctx);
    static bool unison_note_needs_label(Note *unison_note, bool &is_for_new_system, StaveSharingContext &ctx);
    static loia::String format_unison_label(Note *unison_note, const SharedTrackMap &track_map, bool is_for_new_system,
                                            const StaveSharingContext &ctx);
    static loia::String format_instrument_change_lable(const InstrumentChange *origin_change, const InstrumentChange *shared_change,
                                                       const StaveSharingContext &ctx);

    static void manage_voice_property_and_track_for_shared_items(loia::Span<EngravingItem *const> shared_items,
                                                                 track_idx_t start_origin_track, track_idx_t end_origin_track,
                                                                 const SharedTrackMap &track_map);

    static void cleanup(StaveSharingContext &ctx);
    static void fill_rests_if_need(StaveSharingContext &ctx);
    static void add_measure_rests_if_need(StaveSharingContext &ctx);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/stemlayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct StemLayout {
    // all in spatium units
    static constexpr double stafftype_tab_defaultstemlen_up = 3.0;
    static constexpr double stafftype_tab_defaultstemdist_up = 1.0;
    static constexpr double stafftype_tab_defaultstemposy_up =
        -::mu::engraving::rendering::score::StemLayout::stafftype_tab_defaultstemdist_up;
    static constexpr double stafftype_tab_defaultstemlen_dn = 3.0;
    static constexpr double stafftype_tab_defaultstemdist_dn = 1.0;
    static constexpr double stafftype_tab_defaultstemposy_dn =
        ::mu::engraving::rendering::score::StemLayout::stafftype_tab_defaultstemdist_dn;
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
    static constexpr double stafftype_tab_slash_2_totheight = (::mu::engraving::rendering::score::StemLayout::stafftype_tab_slash_thick +
                                                               ::mu::engraving::rendering::score::StemLayout::stafftype_tab_slash_displ +
                                                               ::mu::engraving::rendering::score::StemLayout::stafftype_tab_slash_slanty);
    // the initial Y coord for a double shash on an UP stem = topmost corner of topmost slash
    static constexpr double stafftype_tab_slash_2_starty_up =
        ((::mu::engraving::rendering::score::StemLayout::stafftype_tab_defaultstemlen_up -
          ::mu::engraving::rendering::score::StemLayout::stafftype_tab_slash_2_totheight) *
         0.5);
    // the initial Y coord for a double shash on an DN stem = topmost corner of topmost slash
    static constexpr double stafftype_tab_slash_2_starty_dn =
        ((::mu::engraving::rendering::score::StemLayout::stafftype_tab_defaultstemlen_up +
          ::mu::engraving::rendering::score::StemLayout::stafftype_tab_slash_2_totheight) *
         0.5);

    static double calc_default_stem_length(Chord *item, const LayoutContext &ctx);
    static int min_staff_overlap(bool up, int staff_lines, int beam_count, bool has_hook, double beam_spacing, bool use_wide_beams,
                                 bool is_full_size);

    static double stem_pos_x(const ChordRest *item);
    static double stem_pos_x(const Chord *item);
    static double stem_pos_x(const Rest *item);

    static PointF stem_pos(const ChordRest *item);
    static PointF stem_pos(const Chord *item);
    static PointF stem_pos(const Rest *item);

    static double tab_stem_length(const Chord *item, const StaffType *st);

    static inline double tab_stem_pos_x() { return ::mu::engraving::rendering::score::StemLayout::stafftype_tab_defaultstemposx; }

    static double tab_rest_stem_pos_y(const ChordRest *item, const StaffType *st);
    static PointF tab_stem_pos(const Chord *item, const StaffType *st);

private:
    static int stem_length_beam_addition(const Chord *item, const LayoutContext &ctx);
    static int max_reduction(const Chord *item, const LayoutContext &ctx, int extension_outside_staff);
    static int stem_optical_adjustment(const Chord *item, int stem_end_position);
    static int calc_min_stem_length(Chord *item, const LayoutContext &ctx);
    static int calc4_beams_exception(const Chord *item, int stem_length);

    static int calc_beam_count(const Chord *item);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/systemheaderlayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited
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

export namespace mu::engraving::rendering::score {
struct SystemHeaderLayout {
    static void update_system_header_width(System *system, LayoutContext &ctx);

    static double layout_brackets(System *system, LayoutContext &ctx);
    static void add_brackets(System *system, Measure *measure, LayoutContext &ctx);
    static double total_bracket_offset(LayoutContext &ctx);
    static void set_brackets_x_position(System *system, double x_position);
    static void layout_brackets_vertical(System *system, LayoutContext &ctx);

    static void compute_instrument_name_offset(System *system, LayoutContext &ctx);
    static void compute_instrument_names_width(System *system, LayoutContext &ctx);
    static void set_instrument_names_vertical_pos(System *system, LayoutContext &ctx);
    static void set_instrument_names_horizontal_pos(System *system);
    static void set_group_brackets_horizontal_pos(System *system);
    static void set_instrument_names(System *system, LayoutContext &ctx);
    static loia::String formatted_instrument_name(const Instrument &instrument, const MStyle &style, bool long_names);

    static loia::String format_shared_voice_label(const loia::Vec<const Instrument *> &instruments, bool trailing_dot_single,
                                                  bool trailing_dot_multiple, int hyphen_limit);

private:
    static System::BracketData *create_bracket(System *system, LayoutContext &ctx, BracketItem *bi, loia::usize column,
                                               staff_idx_t staff_idx, loia::Vec<System::BracketData> &bl, Measure *measure);
    static void compute_group_brackets_widths(System *system, LayoutContext &ctx);
    static void compute_stacked_brackets_width(const System *system, const System::BracketData *first,
                                               const loia::Vec<const System::BracketData *> &all_group_brackets_ordered_by_column,
                                               double &width, loia::Vec<const System::BracketData *> &stack);

    static void set_shared_part_names(SharedPart *shared_part, staff_idx_t start_staff_idx, System *system, LayoutContext &ctx,
                                      const Fraction &tick = {0, 1});

    static void update_group_names(System *system, LayoutContext &ctx, const Fraction &tick);
    static bool use_group_names(const loia::String &instrument_group, LayoutContext &ctx);
    static InstrumentName *update_name(System *system, staff_idx_t staff_idx, LayoutContext &ctx, const loia::String &name,
                                       InstrumentNameType type, InstrumentNameRole role);
    static loia::String formatted_instrument_name(System *system, Part *part, const Fraction &tick, bool long_names);
    static loia::String formatted_group_name(System *system, Part *part, const Fraction &tick, bool long_names);

    static InstrumentLabelVisibility resolve_instrument_label_visibility(const Staff *staff, const Fraction &tick, LayoutContext &ctx,
                                                                         bool first_system);
    static InstrumentNameType resolve_instrument_name_type(InstrumentLabelVisibility visibility);

    static loia::String formatted_shared_staff_label(staff_idx_t staff_idx, const SharedTrackMap &track_map,
                                                     const loia::Vec<Part *> &origin_parts);
    static loia::String format_vertical_shared_label(const loia::Vec<const Instrument *> &instruments, bool trailing_dot_single);

    static loia::String &resolve_tokens(loia::String &str, const loia::String &name, const loia::String &transposition,
                                        const loia::String &number);
    static double name_width_including_group_brackets(InstrumentName *name, System *system);

    static bool stack_labels_vertically(System *system);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/systemlayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct SystemLayout {
    static System *collect_system(LayoutContext &ctx);
    static void layout_system_elements(System *system, LayoutContext &ctx);

    static void layout_system(System *system, LayoutContext &ctx, double xo1);

    static void hide_empty_staves(System *system, LayoutContext &ctx, bool is_first_system);
    static bool can_change_sys_staff_visibility(const System *system, const staff_idx_t staff_idx);

    static void layout2(System *system, LayoutContext &ctx);
    static void restore_layout2(System *system, LayoutContext &ctx);
    static void set_measure_height(System *system, double height, const LayoutContext &ctx);

    static double min_distance(const System *top, const System *bottom, const LayoutContext &ctx);

    static void center_elements_between_staves(const System *system);
    /* Centers the systems which were laid out during this layout but whose page was not
     * collected (e.g. the first system of the next page, re-laid out by a partial layout),
     * so centerElementsBetweenStaves has not been called for them yet. Call it after the
     * system/page collection loop, before any leftover systems are deleted. */
    static void center_pending_systems(LayoutContext &ctx);
    static void center_big_time_sigs_across_staves(const System *system);

    static void update_skyline_for_element(EngravingItem *element, const System *system, double y_move);
    static void remove_element_from_skyline(EngravingItem *element, const System *system);

private:
    struct MeasureState {
        Measure *measure = nullptr;
        double measure_width = 0.0;
        double measure_pos = 0.0;
        loia::BTreeMap<EngravingItem *, PointF> element_positions;
        loia::BTreeMap<EngravingItem *, double> element_widths;
        loia::Vec<loia::Pair<SharedPart *, RenderedStaveSharingStates>> stave_sharing_states;
        bool cur_header = false;
        bool cur_trailer = false;

        void clear();

        void restore_measure(LayoutContext &ctx);
    };

    struct ElementsToLayout {
        System *system;
        loia::Vec<Measure *> measures;
        loia::Vec<Segment *> segments;

        loia::Vec<ChordRest *> chord_rests;
        loia::Vec<Chord *> chords;
        loia::Vec<BarLine *> barlines;
        loia::Vec<TimeSig *> time_sig_above_staves;

        loia::Vec<MeasureNumber *> measure_numbers;
        loia::Vec<MMRestRange *> mmr_ranges;
        loia::Vec<EngravingItem *> markers_and_jumps;

        loia::Vec<Sticking *> stickings;
        loia::Vec<EngravingItem *> fermatas_and_tremolo_bars;
        loia::Vec<FiguredBass *> figured_bass;
        loia::Vec<Dynamic *> dynamics;
        loia::Vec<Expression *> expressions;
        loia::Vec<HarpPedalDiagram *> harp_diagrams;
        loia::Vec<FretDiagram *> fret_diagrams;
        loia::Vec<StaffTextBase *> staff_text;
        loia::Vec<InstrumentChange *> instr_changes;
        loia::Vec<SystemText *> system_text;
        loia::Vec<EngravingItem *> play_tech_capo_string_tun_triplet_feel;
        loia::Vec<RehearsalMark *> reh_marks;
        loia::Vec<TempoText *> tempo_text;
        loia::Vec<Image *> images;
        loia::Vec<Parenthesis *> parenthesis;
        loia::Vec<Harmony *> harmonies;
        loia::Vec<PlayCountText *> play_count_text;

        loia::Vec<Spanner *> slurs;
        loia::Vec<Spanner *> trills;
        loia::Vec<Spanner *> hairpins;
        loia::Vec<Spanner *> ottavas;
        loia::Vec<Spanner *> pedal;
        loia::Vec<Spanner *> voltas;
        loia::Vec<Spanner *> tempo_change_lines;
        loia::Vec<Spanner *> partial_lyrics_lines;
        loia::Vec<Spanner *> all_other_spanners;

        loia::Vec<GuitarBend *> guitar_bends;

        inline ElementsToLayout(System *s) : system(s) {}
    };

    static void collect_elements_to_layout(Measure *measure, ElementsToLayout &elements, const LayoutContext &ctx);
    static void collect_spanners_to_layout(ElementsToLayout &elements, const LayoutContext &ctx);

    static System *get_next_system(LayoutContext &lc);
    static void create_skylines(const ElementsToLayout &elements_to_layout, LayoutContext &ctx);
    static void process_lines(System *system, LayoutContext &ctx, const loia::Vec<Spanner *> &lines, bool align = false);
    static void process_slurs(System *system, LayoutContext &ctx, const loia::Vec<Spanner *> &slurs);
    static void layout_ties(Chord *ch, System *system, const Fraction &stick, LayoutContext &ctx);
    static void do_layout_ties(System *system, const loia::Vec<Segment *> &sl, const Fraction &stick, const Fraction &etick,
                               LayoutContext &ctx);
    static void do_layout_note_spanners_linear(System *system, LayoutContext &ctx);
    static void layout_note_anchored_spanners(System *system, Chord *chord);
    static void update_cross_beams(System *system, LayoutContext &ctx);
    static bool measure_has_cross_stuff_or_modified_beams(const Measure *measure);
    static void restore_old_system_layout(System *system, LayoutContext &ctx);
    static void layout_tuplets(const loia::Vec<ChordRest *> &chord_rests, LayoutContext &ctx);

    static void layout_ties_and_bends(const ElementsToLayout &elements_to_layout, LayoutContext &ctx);

    static double min_vert_space_for_cross_staff_beams(System *system, staff_idx_t staff_idx1, staff_idx_t staff_idx2, LayoutContext &ctx);

    struct CenterableItem {
        EngravingItem *item = nullptr;
        Shape shape; // x relative to the system, y relative to the upper staff of the item's gap
        bool is_lyrics = false;
        bool on_upper_gap_staff = false; // whether the item hangs below the upper staff of its gap or sits above the lower one
        static constexpr loia::u32 no_segment = ~loia::u32{0};
        loia::u32 seg_idx = no_segment;
    };

    // The space between two vertically adjacent visible staves
    struct Gap {
        staff_idx_t upper_staff_idx = muse::nidx;
        staff_idx_t lower_staff_idx = muse::nidx;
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
    static void collect_centerable_items(const System *system, loia::Vec<Gap> &gaps, loia::Vec<MMRest *> &mm_rests_to_center);
    static loia::Vec<loia::Vec<const CenterableItem *>> group_items_to_center_together(const loia::Vec<const CenterableItem *> &items,
                                                                                       double min_horizontal_clearance);
    static void center_items_in_gap(const Gap &gap, const System *system, double min_horizontal_clearance);
    static double gap_converge_distance(const loia::Vec<const CenterableItem *> &group, double y_staff_diff,
                                        double min_horizontal_clearance);
    static double convergence_move_for(const CenterableItem *centerable_item, double converge_distance);
    static void center_item_group(const loia::Vec<const CenterableItem *> &group, const System *system, const SkylineLine &upper_skyline,
                                  const SkylineLine &lower_skyline, double y_staff_diff, double min_horizontal_clearance);
    static void center_mm_rest_between_staves(MMRest *mm_rest, const System *system);

    static bool should_be_justified(System *system, double cur_sys_width, double target_system_width, LayoutContext &ctx);

    static void update_time_sig_above_staves_x_pos(System *system, LayoutContext &ctx);
    static void clear_big_time_sig_not_shown(System *system, LayoutContext &ctx);

    static void layout_sticking(const loia::Vec<Sticking *> stickings, System *system, LayoutContext &ctx);

    static void layout_lyrics(const ElementsToLayout &elements, LayoutContext &ctx);

    static void layout_voltas(const ElementsToLayout &elements_to_layout, LayoutContext &ctx);

    static void layout_dynamic_expression_and_hairpins(const ElementsToLayout &elements_to_layout, LayoutContext &ctx);

    static void layout_parenthesis_and_big_time_sigs(const ElementsToLayout &elements_to_layout);

    static void layout_harmonies(const loia::Vec<Harmony *> harmonies, System *system, LayoutContext &ctx);
    static void layout_fret_diagrams(const ElementsToLayout &elements, System *system, LayoutContext &ctx);

    static void align_rests(const ElementsToLayout &elements_to_layout, LayoutContext &ctx);
    static void check_full_measure_rest_collisions(const ElementsToLayout &elements_to_layout, LayoutContext &ctx);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/tappinglayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct TappingLayout {
    static void layout_tapping(Tapping *item, Tapping::LayoutData *ldata, LayoutContext &ctx);

private:
    static void layout_left_hand_tapping(Tapping *item, Tapping::LayoutData *ldata, const MStyle &style, bool tab_staff,
                                         LayoutContext &ctx);
    static void update_half_slurs(Tapping *item, Tapping::LayoutData *ldata, const MStyle &style, bool tab_staff, LayoutContext &ctx);
    static void layout_half_slur(Tapping *item, TappingHalfSlurData &slur, LayoutContext &ctx);

    static void layout_right_hand_tapping(Tapping *item, Tapping::LayoutData *ldata, const MStyle &style, bool tab_staff,
                                          LayoutContext &ctx);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/textlayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct TextLayout {
    static void layout_base_text_base(const TextBase *item, TextBase::LayoutData *data);
    static void layout_base_text_base(TextBase *item, LayoutContext &ctx);
    static void layout_base_text_base1(const TextBase *item, TextBase::LayoutData *data);
    static void layout_base_text_base1(TextBase *item, const LayoutContext &ctx);
    static void layout_value_text(const EngravingItem *ctx_owner, ValueTextData &text, bool apply_default_pos = true);

    static void compute_text_high_res_shape(const TextBase *item, TextBase::LayoutData *ldata);
    static Shape compute_value_text_high_res_shape(const EngravingItem *ctx_owner, const ValueTextData &text);
    static void layout_text_block(TextBlock *item, const TextBase *t);

    static void substitute_music_font(muse::draw::Font &font, double size);

private:
    static void text_horizontal_layout(const TextBase *item, Shape &shape, double max_block_width, TextBase::LayoutData *ldata);
    static void justify_line(const ValueTextFontParams &params, TextBlock *text_block, double max_block_width);
    static double music_symbol_base_line_adjust(const TextBlock *block, const TextBase *t, const TextFragment &f, loia::usize idx);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/tlayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct TLayout {

    static void layout_item(EngravingItem *item, LayoutContext &ctx); // factory
    static void complete_item_shape(EngravingItem &item, EngravingItem::LayoutData &data, const LayoutConfiguration &conf);

    static void layout_accidental(const Accidental *item, Accidental::LayoutData *ldata, const LayoutConfiguration &conf);
    static void layout_ambitus(const Ambitus *item, Ambitus::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_arpeggio(const Arpeggio *item, Arpeggio::LayoutData *ldata, const LayoutConfiguration &conf);
    static void layout_chord_bracket(const ChordBracket *item, ChordBracket::LayoutData *ldata, const LayoutConfiguration &conf);
    static void layout_articulation(Articulation *item, Articulation::LayoutData *ldata);
    static void fill_articulation_shape(const Articulation *item, Articulation::LayoutData *ldata);

    static void layout_bar_line(const BarLine *item, BarLine::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_bar_line2(BarLine *item, LayoutContext &ctx);
    static void layout_beam(Beam *item, const LayoutContext &ctx);
    static void layout_beam1(Beam *item, LayoutContext &ctx);
    static void layout_bend(const Bend *item, Bend::LayoutData *ldata);

    static void layout_h_box(const HBox *item, HBox::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_v_box(const VBox *item, VBox::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_f_box(const FBox *item, FBox::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_t_box(const TBox *item, TBox::LayoutData *ldata, const LayoutContext &ctx);

    static void layout_bracket(System *system, System::BracketData &b, const LayoutConfiguration &conf);
    static void layout_bracket(System *system, const Score *score, System::BracketData &b, const LayoutConfiguration &conf);
    static void layout_breath(const Breath *item, Breath::LayoutData *ldata, const LayoutConfiguration &conf);

    static void layout_chord(Chord *item, LayoutContext &ctx);
    static void layout_chord_line(const ChordLine *item, ChordLine::LayoutData *ldata, const LayoutConfiguration &conf);
    static void layout_clef(const Clef *item, Clef::LayoutData *ldata, const LayoutConfiguration &conf);
    static void layout_capo(const Capo *item, Capo::LayoutData *ldata, const LayoutContext &ctx);

    static void layout_dead_slapped(const DeadSlapped *item, DeadSlapped::LayoutData *ldata);
    static void layout_dynamic(Dynamic *item, Dynamic::LayoutData *ldata, const LayoutConfiguration &conf);

    static void layout_expression(const Expression *item, Expression::LayoutData *ldata);

    static void layout_fermata(const Fermata *item, Fermata::LayoutData *ldata);
    static void layout_figured_bass(const FiguredBass *item, FiguredBass::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_fingering(const Fingering *item, Fingering::LayoutData *ldata);
    static void layout_fret_diagram(const FretDiagram *item, FretDiagram::LayoutData *ldata, const LayoutContext &ctx);

    static void layout_glissando(Glissando *item, LayoutContext &ctx);
    static void layout_glissando_segment(const Glissando *gliss, LineSegmentDataBase &seg);
    static void layout_grace_notes_group(GraceNotesGroup *item, LayoutContext &ctx);
    static void layout_grace_notes_group2(GraceNotesGroup *item);
    static void layout_gradual_tempo_change_segment(GradualTempoChange *gtc, loia::u32 seg_idx, TextLineBaseSegmentData &seg,
                                                    LayoutContext &ctx);
    static void layout_gradual_tempo_change(GradualTempoChange *item, LayoutContext &ctx);
    static void layout_guitar_bend(GuitarBend *item, LayoutContext &ctx, System *system = nullptr);
    static void layout_guitar_bend_segment(GuitarBend *bend, GuitarBendSegmentData &seg, LayoutContext &ctx);
    static void fill_guitar_bend_segment_shape(const GuitarBend *bend, GuitarBendSegmentData &seg);

    static void layout_hairpin_segment(Hairpin *hp, loia::u32 seg_idx, TextLineBaseSegmentData &seg, LayoutContext &ctx);
    static void layout_hairpin(Hairpin *item, LayoutContext &ctx);
    static void layout_hammer_on_pull_off(HammerOnPullOff *item, LayoutContext &ctx);
    static void layout_hammer_on_pull_off_segment(HammerOnPullOff *hopo, SlurTieSegmentData &seg, LayoutContext &ctx);
    static void layout_harp_pedal_diagram(const HarpPedalDiagram *item, HarpPedalDiagram::LayoutData *ldata);
    static void layout_harmonic_mark_segment(HarmonicMark *item, TextLineBaseSegmentData &seg, LayoutContext &ctx);
    static void layout_harmony(Harmony *item, Harmony::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_hook(const Chord *chord, Chord::HookData &hook);

    static void layout_image(const Image *item, Image::LayoutData *ldata);
    static void layout_instrument_change(const InstrumentChange *item, InstrumentChange::LayoutData *ldata);
    static void layout_instrument_name(const InstrumentName *item, InstrumentName::LayoutData *ldata);

    static void layout_jianpu_duration_line(const ChordRest *cr, ChordRest::JianpuDurationLineData &line, const LayoutContext &ctx);
    static void layout_jianpu_octave_dot(const Note *note, Note::JianpuOctaveDotData &dot, const LayoutContext &ctx);
    static void layout_jump(const Jump *item, Jump::LayoutData *ldata);

    static void layout_key_sig(const KeySig *item, KeySig::LayoutData *ldata, const LayoutConfiguration &conf);

    static void layout_laissez_vib(LaissezVib *item);
    static void layout_ledger_line(const Chord *chord, Chord::LedgerLineData &ll, const LayoutContext &ctx);
    static void layout_let_ring(LetRing *item, LayoutContext &ctx);
    static void layout_let_ring_segment(LetRing *item, TextLineBaseSegmentData &seg, LayoutContext &ctx);
    static void layout_value_line_segment(SLine *line, loia::u32 seg_idx, LineSegmentDataBase &seg, LayoutContext &ctx);
    static void layout_lyrics(Lyrics *item, LayoutContext &ctx);
    static void layout_lyrics_line(LyricsLine *item);
    static void layout_lyrics_line_segment(LyricsLine *line, LyricsLineSegmentData &seg, LayoutContext &ctx);

    static void layout_marker(Marker *item, Marker::LayoutData *ldata, LayoutContext &ctx);
    static void layout_measure_base(MeasureBase *item, LayoutContext &ctx);                                                  // factory
    static void layout_base_measure_base(const MeasureBase *item, MeasureBase::LayoutData *ldata, const LayoutContext &ctx); // base class
    static void layout_measure_number(MeasureNumber *item, MeasureNumber::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_measure_repeat(const MeasureRepeat *item, MeasureRepeat::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_measure_repeat_extender(const MeasureRepeat *item, MeasureRepeat::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_mm_rest(const MMRest *item, MMRest::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_mm_rest_range(MMRestRange *item, MMRestRange::LayoutData *ldata, const LayoutContext &ctx);

    static void layout_note(const Note *item, Note::LayoutData *ldata);
    static KeySigEvent jianpu_key_sig_event(const Note &note);
    static void fill_note_shape(const Note *item, Note::LayoutData *ldata);
    static void layout_note_anchored_value_line(SLine *item, LayoutContext &ctx);
    static void layout_note_line(NoteLine *item, LayoutContext &ctx);
    static void layout_note_line_segment(NoteLine *item, TextLineBaseSegmentData &seg, LayoutContext &ctx);

    static void layout_ornament(const Ornament *item, Ornament::LayoutData *ldata, const LayoutConfiguration &conf);
    static void layout_ornament_cue_note(Ornament *item, LayoutContext &ctx);

    static void layout_ottava(Ottava *item, LayoutContext &ctx);
    static void layout_ottava_segment(Ottava *item, TextLineBaseSegmentData &seg, LayoutContext &ctx);

    static void layout_palm_mute(PalmMute *item, LayoutContext &ctx);
    static void layout_palm_mute_segment(PalmMute *item, TextLineBaseSegmentData &seg, LayoutContext &ctx);
    static void layout_parenthesis(Parenthesis *item, Parenthesis::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_pedal(Pedal *item, LayoutContext &ctx);
    static void layout_pedal_segment(Pedal *item, TextLineBaseSegmentData &seg, LayoutContext &ctx);
    static void layout_pick_scrape_segment(PickScrape *item, TextLineBaseSegmentData &seg, LayoutContext &ctx);
    static void layout_play_count_text(PlayCountText *item, PlayCountText::LayoutData *ldata);
    static void layout_play_tech_annotation(const PlayTechAnnotation *item, PlayTechAnnotation::LayoutData *ldata);

    static void layout_rasgueado_segment(Rasgueado *item, TextLineBaseSegmentData &seg, LayoutContext &ctx);
    static void layout_rehearsal_mark(const RehearsalMark *item, RehearsalMark::LayoutData *ldata);
    static void layout_rest(const Rest *item, Rest::LayoutData *ldata, const LayoutContext &ctx);

    static void layout_value_line(SLine *item, LayoutContext &ctx);
    static void layout_slur(Slur *item, LayoutContext &ctx);
    static void layout_spacer(Spacer *item, LayoutContext &ctx);
    static void layout_spanner(Spanner *item, LayoutContext &ctx);
    static void layout_staff_lines(Measure *m, staff_idx_t staff_idx, StaffLinesData &data, LayoutContext &ctx);
    static void layout_for_width(Measure *m, staff_idx_t staff_idx, StaffLinesData &data, double w, LayoutContext &ctx);
    static void layout_staff_state(const StaffState *item, StaffState::LayoutData *ldata);
    static void layout_staff_text(const StaffText *item, StaffText::LayoutData *ldata);
    static void layout_stave_sharing_label(const StaveSharingLabel *item, StaveSharingLabel::LayoutData *ldata);
    static void layout_staff_type_change(const StaffTypeChange *item, StaffTypeChange::LayoutData *ldata, const LayoutConfiguration &conf);
    static void layout_stem(const Chord *chord, Chord::StemData &stem, const LayoutConfiguration &conf);
    static void layout_stem_slash(const Chord *chord, Chord::StemSlashData &slash, const LayoutConfiguration &conf);
    static void layout_sticking(const Sticking *item, Sticking::LayoutData *ldata);
    static void layout_string_tunings(StringTunings *item, LayoutContext &ctx);

    static void layout_symbol(const Symbol *item, Symbol::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_f_symbol(const FSymbol *item, FSymbol::LayoutData *ldata);

    static void layout_system_divider(const SystemDivider *item, SystemDivider::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_system_text(const SystemText *item, SystemText::LayoutData *ldata);

    static void layout_tab_duration_symbol(const ChordRest *cr, ChordRest::TabDurationData &td);
    static void layout_tab_duration_symbol2(const Chord *chord, ChordRest::TabDurationData &td);
    static void layout_tapping(Tapping *item, Tapping::LayoutData *ldata, LayoutContext &ctx);
    static void layout_tempo_text(const TempoText *item, TempoText::LayoutData *ldata);

    static void layout_text(const Text *item, Text::LayoutData *ldata);

    static void layout_text_line(TextLine *item, LayoutContext &ctx);
    static void layout_text_line_segment(TextLine *item, TextLineBaseSegmentData &seg, LayoutContext &ctx);
    static void layout_text_line_base(TextLineBase *item, LayoutContext &ctx);
    static void layout_text_line_base_segment(TextLineBase *tl, TextLineBaseSegmentData &seg, LayoutContext &ctx);
    static Shape recalculate_text_line_base_segment_shape(const TextLineBase *tl, const TextLineBaseSegmentData &seg);

    static void layout_tie(Tie *item, LayoutContext &ctx);
    static void layout_time_sig(const TimeSig *item, TimeSig::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_time_tick_anchor(TimeTickAnchor *item, LayoutContext &);
    static void layout_tremolo_single(TremoloSingleChord *item, LayoutContext &ctx);
    static void layout_tremolo_two(TremoloTwoChord *item, LayoutContext &ctx);
    static void layout_tremolo_bar(const TremoloBar *item, TremoloBar::LayoutData *ldata);
    static void layout_trill(Trill *item, LayoutContext &ctx);
    static void layout_trill_segment(Trill *trill, SymbolLineSegmentData &seg, LayoutContext &ctx);
    static void fill_trill_segment_shape(const Trill *trill, SymbolLineSegmentData &seg, const LayoutConfiguration &conf);
    static void layout_triplet_feel(const TripletFeel *item, TripletFeel::LayoutData *ldata);
    static void layout_tuplet(Tuplet *item, LayoutContext &ctx);
    static void fill_tuplet_shape(const Tuplet *item, Tuplet::LayoutData *ldata);

    static void layout_vibrato(Vibrato *item, LayoutContext &ctx);
    static void layout_vibrato_segment(Vibrato *vibrato, SymbolLineSegmentData &seg, LayoutContext &ctx);
    static void layout_volta(Volta *item, LayoutContext &ctx);
    static void layout_volta_segment(Volta *item, TextLineBaseSegmentData &seg, LayoutContext &ctx);

    static void layout_whammy_bar_segment(WhammyBar *item, TextLineBaseSegmentData &seg, LayoutContext &ctx);

    static void update_barline_shape(const BarLine *item, BarLine::LayoutData *ldata, const LayoutContext &ctx);

    // layoutSystem;
    static loia::u32 layout_system_lyrics_line(LyricsLine *line, System *system, LayoutContext &ctx);
    static loia::u32 layout_system_value_s_line(SLine *line, System *system, LayoutContext &ctx);

private:

    friend struct SlurTieLayout;
    friend struct PageLayout;

    static void layout_figured_bass_item(const FiguredBassItem *item, FiguredBassItem::LayoutData *ldata, const LayoutContext &ctx);

    static double volta_mid_end_segment_start_x(Volta *volta, System *system, LayoutContext &ctx);

    static void manage_hairpin_snapping(Hairpin *hp, loia::u32 seg_idx, TextLineBaseSegmentData &seg, LayoutContext &ctx);

    static void check_rehearsal_mark_vs_big_time_sig(const RehearsalMark *item, RehearsalMark::LayoutData *ldata);

    static void manage_tempo_change_snapping(GradualTempoChange *gtc, loia::u32 seg_idx, TextLineBaseSegmentData &seg, LayoutContext &ctx);
    static void do_layout_gradual_tempo_change_segment(GradualTempoChange *gtc, loia::u32 seg_idx, TextLineBaseSegmentData &seg,
                                                       LayoutContext &ctx);

    static void align_tab_grace_notes_to_main_stave(GraceNotesGroup *grace_notes, const Staff *notation_staff);

    static void layout_group_bracket(System *system, System::BracketData &b, const LayoutConfiguration &conf);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/tremololayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct TremoloLayout {

    static void layout(TremoloTwoChord *item, const LayoutContext &ctx);
    static void layout(TremoloSingleChord *item, const LayoutContext &ctx);

    static loia::Pair<double, double> extended_stem_len_with_two_note_tremolo(TremoloTwoChord *tremolo, double stem_len1, double stem_len2);

    static void create_beam_segments(TremoloTwoChord *item, const LayoutContext &ctx);
private:
    static void layout_one_note_tremolo(TremoloSingleChord *item, const LayoutContext &ctx, double x, double y, double h, double spatium);
    static void layout_two_notes_tremolo(TremoloTwoChord *item, const LayoutContext &ctx, double x, double y, double h, double spatium);
    static void calc_is_up(TremoloTwoChord *item);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/tupletlayout.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct TupletLayout {
    static void layout(Tuplet *item, LayoutContext &ctx);

    static void layout_tuplet_and_nested_tuplets(Tuplet *t, LayoutContext &ctx);
    static bool is_top_tuplet(ChordRest *cr);
    static bool not_top_tuplet(ChordRest *cr);

private:
    static void create_number(Tuplet *item, LayoutContext &ctx);
    static void compute_direction(Tuplet *item);
    static void compute_start_end_cr(Tuplet *item, const ChordRest **cr1, const ChordRest **cr2);
    static void layout_bracket(Tuplet *item, const ChordRest *cr1, const ChordRest *cr2, LayoutContext &ctx);
    static bool place_number_on_rhythmic_center(Tuplet *item, const ChordRest *cr1, const ChordRest *cr2, LayoutContext &ctx);
    static bool is_symmetric(Tuplet *item, const ChordRest *cr1, const ChordRest *cr2);
    static double compute_rhythmic_center(Tuplet *item, const ChordRest *end_chord);
    static Fraction center_tick(Tuplet *item);
    static void extend_to_end_of_duration(Tuplet *item, const ChordRest *end_cr);
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/passresetlayoutdata.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving::rendering::score {
struct PassResetLayoutData : PassBase {
    PassResetLayoutData() = default;

private:
    void do_run(Score *score, LayoutContext &ctx) override;
};
} // namespace mu::engraving::rendering::score

// --- src/engraving/rendering/score/paint.h ---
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

export namespace mu::engraving::rendering::score {
struct PaintSortEntry {
    const EngravingItem *item = nullptr;     // authored owner (or self)
    ElementType kind = ElementType::INVALID; // item->type() for normal DOM items, or artifact ElementType
    loia::u32 sub_index = 0;                 // index inside owner's LayoutData vector
    int z = 0;
    track_idx_t track = 0;
    PointF page_pos;
};

struct Paint {
    static void paint_score(muse::draw::Painter *painter, Score *score, const ScoreRenderer::ScorePaintOptions &opt);
    static void paint_items(muse::draw::Painter &painter, const loia::Vec<EngravingItem *> &items);
    static void paint_items(muse::draw::Painter &painter, loia::Vec<PaintSortEntry> &entries);
    static loia::Vec<PaintSortEntry> collect_paint_entries(Page *page, const RectF &rect);

    static SizeF page_size_inch(const Score *score);
};
} // namespace mu::engraving::rendering::score
