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

#include "layoutcontext.h"

namespace mu::engraving {
struct GuitarBend;
struct GuitarBendSegmentData;
struct GuitarBendHoldSegmentData;
struct Note;
struct System;
} // namespace mu::engraving

namespace mu::engraving::rendering::score {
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
