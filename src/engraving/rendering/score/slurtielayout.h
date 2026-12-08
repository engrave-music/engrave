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
#pragma once

#include <loia/types.h>
#include <loia/vec.h>

#include "dom/system.h"
#include "layoutcontext.h"

namespace mu::engraving {
struct Chord;
struct LaissezVib;
struct Note;
struct PartialTie;
struct Slur;
struct SlurTie;
struct SlurTiePos;
struct SlurTieSegmentData;
struct Tapping;
struct TappingHalfSlurData;
struct Tie;
struct TremoloTwoChord;
enum class Grip : signed char;
} // namespace mu::engraving

namespace muse::draw {
struct Transform;
} // namespace muse::draw

namespace mu::engraving::rendering::score {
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
