module;
#include <loia/macros/assert.h>

module engrave.render;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;
import :items;
import :text;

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

using namespace engrave::score;
using namespace engrave::base::draw;
using namespace engrave::score::rendering::score;

void GuitarBendLayout::update_segments_and_layout(const GuitarBend *item, LayoutContext &ctx, System *system) {
    const Note *start_note = to_note(item->start_element());
    const Note *end_note = to_note(item->end_element());
    if (!start_note || !end_note) {
        return;
    }

    System *system1 = start_note->find_measure()->system();
    System *system2 = end_note->find_measure()->system();

    if (!system1) { // system2 may be null if the end note's system hasn't been laid out yet
        return;
    }

    loia::u32 segments_needed = system1 == system2 ? 1 : 2;
    if (item->bend_segments().size() != segments_needed) {
        item->fixup_value_line_segments(segments_needed, ctx.mut_layout_data());
    }

    item->move_value_line_segment_to_system(0, system1, ctx.mut_layout_data());
    auto &segments = ctx.mut_ldata(item)->bend_segments;
    if (segments_needed == 1) {
        segments[0].segment_type = SpannerSegmentType::SINGLE;
    } else {
        segments[0].segment_type = SpannerSegmentType::BEGIN;
        item->move_value_line_segment_to_system(1, system2, ctx.mut_layout_data());
        segments[1].segment_type = SpannerSegmentType::END;
    }

    for (GuitarBendSegmentData &segment : segments) {
        if (!segment.system || (system && segment.system != system)) {
            continue;
        }
        segment.track = item->track();
        TLayout::layout_guitar_bend_segment(item, segment, ctx);
    }

    TLayout::fill_note_shape(start_note, ctx.mut_ldata(start_note));
}

void GuitarBendLayout::update_hold_segments_and_layout(const GuitarBend *item, LayoutContext &ctx, System *system) {
    GuitarBend::LayoutData *ldata = ctx.mut_ldata(item);
    const Note *start_note = ldata->hold_start_note;
    const Note *end_note = ldata->hold_end_note;
    if (!start_note || !end_note) {
        return;
    }

    System *system1 = start_note->find_measure()->system();
    System *system2 = end_note->find_measure()->system();

    if (!system1) {
        return;
    }

    loia::u32 segments_needed = system1 == system2 ? 1 : 2;
    if (ldata->hold_segments.size() != segments_needed) {
        item->fixup_hold_segments(segments_needed, ctx.mut_layout_data());
    }

    item->move_hold_segment_to_system(0, system1, ctx.mut_layout_data());
    auto &segments = ldata->hold_segments;
    if (segments_needed == 1) {
        segments[0].segment_type = SpannerSegmentType::SINGLE;
    } else {
        segments[0].segment_type = SpannerSegmentType::BEGIN;
        item->move_hold_segment_to_system(1, system2, ctx.mut_layout_data());
        segments[1].segment_type = SpannerSegmentType::END;
    }

    for (GuitarBendHoldSegmentData &segment : segments) {
        if (!segment.system || (system && segment.system != system)) {
            continue;
        }
        segment.track = item->track();
        layout_hold_line(item, segment);
    }

    TLayout::fill_note_shape(start_note, ctx.mut_ldata(start_note));
}

void GuitarBendLayout::layout_standard_staff(const GuitarBend *bend, GuitarBendSegmentData &seg, LayoutContext &ctx) {
    if (bend->bend_type() == GuitarBendType::DIP) {
        GuitarDiveLayout::layout_dip(bend, seg, ctx);
    } else if (bend->bend_type() == GuitarBendType::SCOOP) {
        GuitarDiveLayout::layout_scoop(bend, seg, ctx);
    } else if (bend->bend_type() == GuitarBendType::SLIGHT_BEND) {
        layout_slight_bend(bend, seg, ctx);
    } else {
        layout_angular_bend(bend, seg, ctx);
    }
}

void GuitarBendLayout::layout_angular_bend(const GuitarBend *bend, GuitarBendSegmentData &seg, LayoutContext &ctx) {
    compute_up(ctx.mut_layout_data(), bend);
    compute_is_inside(ctx.mut_layout_data(), bend);

    const Note *start_note = bend->start_note();
    const Note *end_note = bend->end_note();
    if (!start_note || !end_note) {
        return;
    }

    System *start_system = start_note->chord()->segment()->system();
    if (!start_system) {
        return;
    }

    const bool up = bend->ldata()->up();
    const int up_sign = up ? -1 : 1;
    const bool is_inside = bend->ldata()->is_inside();
    const double spatium = bend->spatium();
    const double vertical_padding = 0.2 * spatium;
    const double horizontal_indent = 0.2 * spatium;
    double height_diff = end_note->y() - start_note->y();

    PointF start_pos;
    PointF end_pos;

    if (seg.is_single_begin_type()) {
        const Chord *start_chord = start_note->chord();
        PointF start_note_pos = start_note->pos() + start_chord->pos() + start_chord->segment()->pos() + start_chord->measure()->pos();
        start_pos = start_note_pos;

        double x_off = (is_inside ? 1 : 0.5) * start_note->width() + horizontal_indent * start_note->mag();
        double y_off = up_sign * vertical_padding * start_note->mag();
        if (!is_inside) {
            y_off += up_sign * 0.5 * start_note->height();
        }

        start_pos += PointF(x_off, y_off);
    } else {
        System *end_system = end_note->chord()->segment()->system();
        if (!end_system) {
            return;
        }
        double x = end_system->first_note_rest_segment_x(true);
        double y = end_note->y() + up_sign * 0.5 * end_note->height() - 0.5 * height_diff;
        start_pos = PointF(x, y);
    }

    if (seg.is_single_end_type()) {
        const Chord *end_chord = end_note->chord();
        PointF end_note_pos = end_note->pos() + end_chord->pos() + end_chord->segment()->pos() + end_chord->measure()->pos();
        end_pos = end_note_pos;

        double x_off = (is_inside ? 0 : 0.5) * end_note->width() - horizontal_indent * end_note->mag();
        double y_off = up_sign * vertical_padding * end_note->mag();
        if (!is_inside) {
            y_off += up_sign * 0.5 * end_note->height();
        }

        end_pos += PointF(x_off, y_off);
    } else {
        double x = start_system->ending_x_for_open_ended_lines();
        double y = start_note->y() + up_sign * 0.5 * start_note->height() + 0.5 * height_diff;
        end_pos = PointF(x, y);
    }

    avoid_bad_staff_line_intersection(bend, seg, start_pos);
    avoid_bad_staff_line_intersection(bend, seg, end_pos);
    adjust_x(ctx.mut_layout_data(), bend, seg, start_pos, end_pos, start_note, end_note);

    if (bend->is_dive() && bend->overlapping_bend_or_dive()) {
        double y_off = (up ? -1 : 1) * spatium;
        start_pos.set_y(start_pos.y() + y_off);
        end_pos.set_y(end_pos.y() + y_off);
    }

    seg.pos = start_pos;
    seg.p2 = end_pos - start_pos;

    const double vertex_height_min = 0.75 * spatium;
    const double vertex_height_max = 2.0 * spatium;

    PointF rel_end_point = end_pos - start_pos;
    double angle = -loia::atan(rel_end_point.y() / rel_end_point.x());

    double base_length = rel_end_point.x();
    double min_length = spatium;
    double vertex_height = vertex_height_min + 0.1 * (base_length - min_length);
    vertex_height = loia::min(vertex_height, vertex_height_max);

    PointF vertex = 0.5 * rel_end_point;
    PointF vertex_displ = PointF(up_sign * vertex_height * loia::sin(angle), up_sign * vertex_height * loia::cos(angle));
    vertex += vertex_displ;

    PointF vertex_abs_coord = vertex + start_pos;
    avoid_bad_staff_line_intersection(bend, seg, vertex_abs_coord);
    vertex = vertex_abs_coord - start_pos;

    seg.vertex_point = vertex;

    if (seg.is_single_begin_type()) {
        start_note->add_start_line_attach_point(seg.effective_pos(), bend, ctx.mut_layout_data());
    }
    if (seg.is_single_end_type()) {
        end_note->add_end_line_attach_point(seg.effective_pos() + seg.pos2(), bend, ctx.mut_layout_data());
    }

    PainterPath path;
    path.line_to(vertex + seg.vertex_point_off);
    path.line_to(seg.pos2());
    seg.path = path;

    RectF r = RectF(PointF(0.0, 0.0), vertex + seg.vertex_point_off);
    r.unite(RectF(vertex + seg.vertex_point_off, seg.pos2()));
    seg.bbox = r;
}

void GuitarBendLayout::compute_up(LayoutDataStore &store, const GuitarBend *item) {
    // NOTE: at some point, it would be good to find a way to reuse the logic of Tie::computeUp() (M.S.)

    GuitarBend::LayoutData *layout_data = store.mut_data(*item);

    if (item->direction() != DirectionV::AUTO) {
        layout_data->set_up(item->direction() == DirectionV::UP);
        return;
    }

    const Measure *measure = item->score()->tick2measure(item->tick());
    if (!measure) {
        return;
    }
    if (measure->rendered().has_voices(item->staff_idx())) {
        layout_data->set_up(item->track() % 2);
        return;
    }

    const Note *start_n = item->start_note();
    const Chord *start_chord = start_n->chord();
    const Note *end_n = item->end_note();
    const Chord *end_chord = end_n->chord();

    if (start_chord->up() != end_chord->up()) {
        layout_data->set_up(true);
        return;
    }

    if (start_chord->notes().size() == 1 && start_chord->stem()) {
        layout_data->set_up(!start_chord->up());
        return;
    }

    if (end_chord->notes().size() == 1 && end_chord->stem()) {
        layout_data->set_up(!end_chord->up());
        return;
    }

    int bend_count = 0;
    int index_of_this = 0;
    for (const Note *note : (start_chord->notes().size() > 1 ? start_chord->notes() : end_chord->notes())) {
        for (const Spanner *spanner : note->spanner_for()) {
            if (spanner->is_guitar_bend()) {
                if (spanner == item) {
                    index_of_this = bend_count;
                }
                ++bend_count;
            }
        }
    }

    bool up = index_of_this >= loia::floor(double(bend_count) / 2);
    layout_data->set_up(up);
}

void GuitarBendLayout::compute_is_inside(LayoutDataStore &store, const GuitarBend *item) {
    GuitarBend::LayoutData *layout_data = store.mut_data(*item);
    const Note *start_n = item->start_note();
    const Chord *start_chord = start_n->chord();
    const Note *end_n = item->end_note();
    const Chord *end_chord = end_n->chord();

    if (start_chord->notes().size() <= 2 || end_chord->notes().size() <= 2) {
        layout_data->set_is_inside(false);
        return;
    }

    if (start_n == start_chord->up_note() || start_n == start_chord->down_note() || end_n == end_chord->up_note() ||
        end_n == end_chord->down_note()) {
        layout_data->set_is_inside(false);
        return;
    }

    layout_data->set_is_inside(true);
}

void GuitarBendLayout::avoid_bad_staff_line_intersection(const GuitarBend *bend, const GuitarBendSegmentData &seg, PointF &point) {
    int up_sign = bend->ldata()->up() ? -1 : 1;
    double spatium = bend->spatium();
    double line_dist = spatium * bend->staff()->line_distance(bend->tick());
    double closest_staff_line_y = line_dist * loia::round(point.y() / line_dist);

    bool is_inside_staff = closest_staff_line_y >= 0 && closest_staff_line_y <= 4 * spatium;
    if (is_inside_staff && seg.autoplace && bend->style().style_b(Sid::AUTOPLACE_ENABLED)) {
        const double min_line_dist = 0.5 * bend->style().style_absolute(Sid::STAFF_LINE_WIDTH) + 0.15 * spatium;
        double point_line_dist = point.y() - closest_staff_line_y;
        if (loia::abs(point_line_dist) < min_line_dist) {
            point.set_y(closest_staff_line_y + up_sign * min_line_dist);
        }
    }
}

void GuitarBendLayout::adjust_x(LayoutDataStore &store, const GuitarBend *bend, const GuitarBendSegmentData &seg, PointF &start_pos,
                                PointF &end_pos, const Note *start_note, const Note *end_note) {
    GuitarBend::LayoutData *layout_data = store.mut_data(*bend);
    bool up = bend->ldata()->up();
    const Chord *start_chord = start_note->chord();
    const Chord *end_chord = end_note->chord();

    bool adjust_start =
        seg.is_single_begin_type() && ((start_chord->stem() && start_chord->up() && up) || (up && start_note != start_chord->up_note()) ||
                                       (!up && start_note != start_chord->down_note()));
    bool adjust_end = seg.is_single_end_type() && ((end_chord->stem() && !end_chord->up() && !up) ||
                                                   (up && end_note != end_chord->up_note()) || (!up && end_note != end_chord->down_note()));

    if (!layout_data->is_inside() && !adjust_start && !adjust_end) {
        return;
    }

    const double vert_margin = 0.1 * bend->spatium();
    const double padding = 0.2 * bend->spatium();

    if (seg.is_single_begin_type()) {
        Shape start_chord_shape =
            start_chord->shape().translate(start_chord->pos() + start_chord->segment()->pos() + start_chord->measure()->pos());
        double point_to_clear = start_chord_shape.right_most_edge_at_height(start_pos.y() - vert_margin, start_pos.y() + vert_margin);
        point_to_clear += padding;
        double resulting_x = loia::max(start_pos.x(), point_to_clear);
        start_pos.set_x(resulting_x);
    }

    if (seg.is_single_end_type()) {
        Shape end_chord_shape = end_chord->shape().translate(end_chord->pos() + end_chord->segment()->pos() + end_chord->measure()->pos());
        double point_to_clear = end_chord_shape.left_most_edge_at_height(end_pos.y() - vert_margin, end_pos.y() + vert_margin);
        point_to_clear -= padding;
        double resulting_x = loia::min(end_pos.x(), point_to_clear);
        end_pos.set_x(resulting_x);
    }
}

void GuitarBendLayout::layout_slight_bend(const GuitarBend *bend, GuitarBendSegmentData &seg, LayoutContext &) {
    const Note *start_note = bend->start_note();
    LOIA_DEBUG_ASSERT(start_note);

    const Chord *start_chord = start_note->chord();
    PointF start_note_pos = start_note->pos() + start_chord->pos() + start_chord->segment()->pos() + start_chord->measure()->pos();

    double spatium = bend->spatium();
    PointF start_pos = start_note_pos + PointF(start_note->width() + 0.25 * spatium, -0.25 * spatium);
    PointF end_pos(1.25 * spatium, -1.0 * spatium);
    PointF curve(end_pos.x(), 0.0);

    seg.pos = start_pos;
    seg.p2 = end_pos;
    seg.vertex_point = curve;

    seg.bbox = RectF(PointF(), seg.pos2()).normalized();

    PainterPath path;
    path.cubic_to(PointF(0.0, 0.0), curve + seg.vertex_point_off, seg.pos2());
    seg.path = path;
}

void GuitarBendLayout::check_conflict_with_other_bends(const GuitarBend *this_bend, GuitarBendSegmentData &seg) {
    const Note *start_note = this_bend->start_note();
    const Chord *start_chord = start_note->chord();

    const GuitarBend *other_bend = nullptr;
    for (const Note *note : start_chord->notes()) {
        if (note->string() >= start_note->string()) {
            continue;
        }
        const GuitarBend *bend_for = note->bend_for();
        if (bend_for) {
            other_bend = bend_for;
            break;
        }
    }

    if (!other_bend) {
        return;
    }

    if (other_bend->ldata()->bend_digit() != this_bend->ldata()->bend_digit()) {
        if (this_bend->bend_type() != GuitarBendType::PRE_BEND) {
            double spatium = this_bend->spatium();
            PointF end_point_move(spatium, spatium);
            seg.p2 = seg.pos2() + end_point_move;
            seg.arrow.translate(end_point_move);
            seg.vertex_point = seg.vertex_point + PointF(end_point_move.x(), 0.0);

            if (seg.bend_text) {
                seg.bend_text->pos = seg.bend_text->pos + end_point_move + PointF(0.35 * seg.bend_text->bbox.width(), 0.0);
            }
        }
    }
}

bool GuitarBendLayout::start_on_end_note(const GuitarBend *bend) {
    GuitarBendType bend_t = bend->bend_type();
    if (!(bend_t == GuitarBendType::PRE_BEND || bend_t == GuitarBendType::GRACE_NOTE_BEND || bend_t == GuitarBendType::PRE_DIVE)) {
        return false;
    }

    bool pre_bends_align_to_grace = bend->style().style_b(Sid::ALIGN_PRE_BEND_AND_PRE_DIVE_TO_GRACE_NOTE);
    if (!pre_bends_align_to_grace && (bend_t == GuitarBendType::PRE_BEND || bend_t == GuitarBendType::PRE_DIVE)) {
        return true;
    }

    if (bend_t == GuitarBendType::PRE_BEND || bend_t == GuitarBendType::GRACE_NOTE_BEND) {
        const Chord *start_chord = bend->start_note()->chord();
        loia::usize bends_count = 0;
        for (const Note *note : start_chord->notes()) {
            if (note->bend_for()) {
                ++bends_count;
            }
        }

        if (bends_count < bend->end_note()->chord()->notes().size()) {
            return true;
        }
    }

    return false;
}

void GuitarBendLayout::layout_tab_staff(const GuitarBend *bend, GuitarBendSegmentData &seg, LayoutContext &ctx) {
    if (bend->is_dive()) {
        GuitarDiveLayout::layout_dive_tab_staff(bend, seg, ctx);
    } else {
        layout_bend_tab_staff(bend, seg, ctx);
    }
}

void GuitarBendLayout::layout_bend_tab_staff(const GuitarBend *bend, GuitarBendSegmentData &seg, LayoutContext &ctx) {
    const Note *start_note = bend->start_note();
    const Note *end_note = bend->end_note();
    if (!start_note || !end_note) {
        return;
    }

    double spatium = bend->spatium();
    const MStyle &style = bend->style();
    const double vertical_pad = 0.25 * spatium;
    const double dist_above_tab =
        style.style_d(Sid::GUITAR_BEND_HEIGHT_ABOVE_TAB_STAFF) * spatium * bend->staff()->line_distance(bend->tick());
    const double arrow_width = style.style_absolute(Sid::GUITAR_BEND_ARROW_WIDTH);
    const double arrow_height = style.style_absolute(Sid::GUITAR_BEND_ARROW_HEIGHT);
    const double line_width = bend->line_width();

    PointF start_pos = PointF(0.0, 0.0);
    PointF end_pos = PointF(0.0, 0.0);
    PointF vertex = PointF(0.0, 0.0);
    PolygonF arrow;

    const GuitarBend *prev_bend = bend->find_preceding_bend();
    const GuitarBendSegmentData *prev_bend_seg =
        prev_bend && !prev_bend->bend_segments().empty() && !prev_bend->is_full_release() ? prev_bend->back_bend_segment() : nullptr;
    const GuitarBendHoldSegmentData *prev_hold_line =
        prev_bend && prev_bend->has_hold_line() && !prev_bend->hold_segments().empty() && prev_bend->end_note() != bend->start_note() ?
            prev_bend->back_hold_segment() :
            nullptr;

    PointF prev_end_point = PointF(0.0, 0.0);
    if (prev_hold_line) {
        prev_end_point = prev_hold_line->pos2() + prev_hold_line->effective_pos();
    } else if (prev_bend_seg) {
        const PolygonF &prev_arrow = prev_bend_seg->arrow;
        if (!prev_arrow.empty()) {
            prev_end_point = prev_arrow.front() + prev_bend_seg->effective_pos();
            prev_end_point += PointF(0.0, (prev_bend->is_release_bend() ? -0.5 : 0.5) * line_width);
        }
    }

    if (seg.is_single_begin_type() && bend->bend_type() != GuitarBendType::PRE_BEND && !prev_end_point.is_null()) {
        start_pos = prev_end_point;
    } else {
        start_pos = compute_start_pos(bend, seg, start_note, dist_above_tab, vertical_pad, arrow_height);
    }

    end_pos = compute_end_pos(bend, seg, end_note, dist_above_tab, vertical_pad, arrow_height, arrow_width, start_pos, prev_end_point);
    end_pos.set_x(
        loia::max(start_pos.x(), end_pos.x())); // Edge case for ultra-ultra-narrow situations: ensure bend doesn't end before its start

    vertex = bend->bend_type() == GuitarBendType::PRE_BEND && !bend->angled_pre_bend() ? 0.5 * (start_pos + end_pos) :
                                                                                         PointF(end_pos.x(), start_pos.y());

    arrow = bend->is_release_bend() ?
                arrow << PointF(0, arrow_height) << PointF(arrow_width * .5, 0.0) << PointF(-arrow_width * .5, 0.0) // arrow-down
                :
                arrow << PointF(0, -arrow_height) << PointF(arrow_width * .5, 0.0) << PointF(-arrow_width * .5, 0.0); // arrow-up

    if (start_on_end_note(bend)) {
        if (!start_note->override_bend_visibility_rules()) {
            ctx.mut_ldata(start_note)->visible = false;
        }
        if (!end_note->override_bend_visibility_rules()) {
            ctx.mut_ldata(end_note)->visible = true;
        }
    } else if (bend->bend_type() != GuitarBendType::SLIGHT_BEND &&
               (!style.style_b(Sid::SHOW_FRET_ON_FULL_BEND_RELEASE) || !bend->is_full_release())) {
        if (bend->bend_type() == GuitarBendType::GRACE_NOTE_BEND || bend->bend_type() == GuitarBendType::PRE_BEND) {
            if (!start_note->override_bend_visibility_rules()) {
                ctx.mut_ldata(start_note)->visible = true;
            }
        }
        if (!end_note->override_bend_visibility_rules()) {
            ctx.mut_ldata(end_note)->visible = false;
        }
    }

    seg.pos = start_pos;
    seg.p2 = end_pos - start_pos;
    seg.vertex_point = vertex - start_pos;

    arrow.translate(seg.pos2());
    seg.arrow = arrow;

    ValueTextData &guitar_bend_text = *seg.bend_text;
    guitar_bend_text.content = StyledText(bend->ldata()->bend_digit());
    TextLayout::layout_value_text(bend, guitar_bend_text);
    double vertical_text_pad = 0.2 * spatium;
    PointF centering(-0.5 * guitar_bend_text.bbox.width(),
                     (bend->is_release_bend() ? vertical_text_pad : -(guitar_bend_text.bbox.height() + vertical_text_pad)));
    guitar_bend_text.pos = arrow.front() + centering;

    GuitarBendLayout::check_conflict_with_other_bends(bend, seg);

    PainterPath path;
    if (bend->angled_pre_bend()) {
        path.line_to(seg.vertex_point + seg.vertex_point_off);
        path.line_to(seg.pos2());
    } else {
        path.cubic_to(PointF(0.0, 0.0), seg.vertex_point + seg.vertex_point_off, seg.pos2());
    }
    seg.path = path;

    RectF r;
    if (engrave::base::real_is_null(seg.pos2().x())) {
        r = RectF(-0.5 * line_width, 0.0, line_width, seg.arrow.front().y());
    } else {
        r = RectF(PointF(), PointF(seg.arrow[1].x(), seg.arrow[0].y()));
    }
    seg.bbox = r.normalized();
}

PointF GuitarBendLayout::compute_start_pos(const GuitarBend *bend, const GuitarBendSegmentData &seg, const Note *start_note,
                                           double dist_above_tab, double vertical_pad, double arrow_height) {
    const Chord *start_chord = start_note->chord();
    PointF start_note_pos = start_note->pos() + start_chord->pos() + start_chord->segment()->pos() + start_chord->measure()->pos();

    const double spatium = bend->spatium();
    const double line_width = bend->line_width();
    const double horizontal_indent = 0.25 * spatium;
    System *system = seg.system;

    PointF start_pos;

    if (start_on_end_note(bend)) {
        const Note *end_n = bend->end_note();
        start_pos = end_n->system_pos();
        const Chord *end_chord = end_n->chord();
        bool start_from_the_side = bend->bend_type() == GuitarBendType::GRACE_NOTE_BEND ||
                                   (end_chord->notes().size() > 1 && end_n->string() > end_chord->up_string());
        if (start_from_the_side) {
            start_pos += PointF(end_n->width() + horizontal_indent, -0.5 * end_n->height() + 0.5 * line_width);
        } else {
            start_pos += PointF(0.5 * end_n->width(), -0.5 * end_n->height() - vertical_pad);
        }
        return start_pos;
    }

    if (bend->bend_type() == GuitarBendType::PRE_BEND) {
        start_pos = start_note->system_pos();
        start_pos += PointF(0.5 * start_note->width(), -0.5 * start_note->height() - vertical_pad);
        return start_pos;
    }

    if (bend->is_release_bend()) {
        if (seg.is_single_begin_type()) {
            start_pos.set_x(start_note_pos.x());
            start_pos.set_y(-dist_above_tab - arrow_height + 0.5 * line_width);
        } else {
            start_pos.set_x(system->first_note_rest_segment_x(true));
            start_pos.set_y(-dist_above_tab);
        }
        return start_pos;
    }

    if (seg.is_single_begin_type()) {
        start_pos = start_note_pos;
        start_pos += PointF(start_note->width() + horizontal_indent, -0.5 * start_note->height() + 0.5 * line_width);
    } else {
        start_pos.set_x(system->first_note_rest_segment_x(true));
        start_pos.set_y(0.5 * spatium);
    }

    return start_pos;
}

PointF GuitarBendLayout::compute_end_pos(const GuitarBend *bend, const GuitarBendSegmentData &seg, const Note *end_note,
                                         double dist_above_tab, double vertical_pad, double arrow_height, double arrow_width,
                                         const PointF &start_pos, const PointF &prev_end_point) {
    const Chord *end_chord = end_note->chord();
    PointF end_note_pos = end_note->pos() + end_chord->pos() + end_chord->segment()->pos() + end_chord->measure()->pos();

    const MStyle &style = bend->style();
    const double partial_bend_height = style.style_absolute(Sid::GUITAR_BEND_PARTIAL_BEND_HEIGHT);
    const double spatium = bend->spatium();
    System *system = seg.system;

    PointF end_pos;

    if (bend->bend_type() == GuitarBendType::PRE_BEND && !bend->angled_pre_bend()) {
        end_pos = PointF(start_pos.x(), -dist_above_tab); // TODO: style
        return end_pos;
    }

    if (bend->is_release_bend()) {
        if (seg.is_single_end_type()) {
            end_pos = end_note_pos;
            end_pos += PointF(0.5 * end_note->width(), 0.0);
            if (bend->is_full_release()) {
                end_pos.set_y(end_pos.y() - 0.5 * end_note->height() - arrow_height - vertical_pad);
            } else {
                end_pos.set_y(start_pos.y() + partial_bend_height);
            }
        } else {
            end_pos.set_x(system->ending_x_for_open_ended_lines() - 0.5 * arrow_width);
            end_pos.set_y(-arrow_height);
        }
        return end_pos;
    }

    if (bend->bend_type() == GuitarBendType::SLIGHT_BEND) {
        const double slight_bend_width = 1.25 * spatium;
        end_pos = start_pos + PointF(slight_bend_width, 0.0);
    } else {
        if (seg.is_single_end_type()) {
            end_pos = end_note_pos;
            end_pos += PointF(0.5 * end_note->width(), 0.0);
        } else {
            end_pos.set_x(system->ending_x_for_open_ended_lines() - 0.5 * arrow_width);
        }
    }
    end_pos = PointF(end_pos.x(), prev_end_point.is_null() ? -dist_above_tab : start_pos.y() - partial_bend_height); // TODO: style
    end_pos.set_x(loia::max(end_pos.x(), start_pos.x() + 0.75 * spatium));

    return end_pos;
}

void GuitarBendLayout::layout_hold_line(const GuitarBend *start_bend, GuitarBendHoldSegmentData &seg) {
    if (!seg.system || !start_bend || start_bend->bend_segments().empty()) {
        return;
    }

    const double spatium = start_bend->spatium();
    const double line_width = start_bend->hold_line_width();

    PointF start_pos = PointF();
    PointF end_pos = PointF();

    const Note *end_note = start_bend->ldata()->hold_end_note;

    const Chord *end_chord = end_note->chord();
    PointF end_note_pos = end_note->pos() + end_chord->pos() + end_chord->segment()->pos() + end_chord->measure()->pos();

    if (start_bend->is_full_release() || start_bend->bend_segments().empty()) {
        return;
    }
    const loia::u32 start_seg_idx = static_cast<loia::u32>(start_bend->bend_segments().size() - 1);
    const GuitarBendSegmentData *start_bend_segment = start_bend->bend_segment_at(start_seg_idx);
    seg.start_bend_seg_idx = start_seg_idx;

    const GuitarBend *end_bend = nullptr;
    seg.end_bend_seg_idx = GuitarBendHoldSegmentData::no_bend_segment;
    if (seg.is_single_end_type()) {
        const GuitarBend *bend = end_note->bend_for();
        if (bend && bend != start_bend && !bend->bend_segments().empty()) {
            end_bend = bend;
            seg.end_bend_seg_idx = 0;
        }
    }

    if (seg.is_single_begin_type()) {
        start_pos =
            start_bend_segment->effective_pos() + (start_bend->is_dive() ? start_bend_segment->pos2() : start_bend_segment->arrow.front());
        if (!start_bend->is_dive()) {
            double gap = seg.dash_length * line_width;
            start_pos += PointF(gap, (start_bend->is_release_bend() ? -0.5 : +0.5) * line_width);
        }
    } else {
        start_pos.set_x(seg.system->first_note_rest_segment_x(true));
        start_pos.set_y(start_bend->front_hold_segment()->effective_pos().y());
    }

    if (seg.is_single_end_type()) {
        if (end_bend) {
            if (end_bend->bend_type() == GuitarBendType::PRE_DIVE || end_bend->bend_type() == GuitarBendType::PRE_BEND) {
                const Note *note = start_on_end_note(end_bend) ? end_bend->end_note() : end_bend->start_note();
                end_pos.set_x(note->system_pos().x() + 0.5 * note->ldata()->bbox().width());
            } else {
                end_pos.set_x(end_note_pos.x());
            }
        } else {
            end_pos.set_x(end_note_pos.x() + end_note->chord()->segment()->width() - 1.5 * spatium);
        }
    } else {
        end_pos.set_x(seg.system->ending_x_for_open_ended_lines());
    }

    const double min_len = spatium;
    end_pos.set_x(loia::max(start_pos.x() + min_len, end_pos.x()));

    end_pos.set_y(start_pos.y());

    seg.pos = start_pos;
    seg.p2 = end_pos - start_pos;

    if (start_bend->dip_vibrato_type() != VibratoType::NONE) {
        SymId sym_id = SymId::NO_SYM;
        switch (start_bend->dip_vibrato_type()) {
            case VibratoType::GUITAR_VIBRATO: sym_id = SymId::GUITAR_VIBRATO_STROKE; break;
            case VibratoType::GUITAR_VIBRATO_WIDE: sym_id = SymId::GUITAR_WIDE_VIBRATO_STROKE; break;
            default: sym_id = SymId::NO_SYM;
        }
        double line_length = seg.pos2().x();
        double sym_advance = start_bend->sym_advance(sym_id);
        int syms_count = loia::floor(line_length / sym_advance);
        syms_count = loia::max(syms_count, 1);
        seg.sym_ids = SymIdList::filled(syms_count, sym_id);
        seg.pos.ry() += 0.5 * start_bend->sym_height(sym_id);
        RectF bbox = start_bend->sym_bbox(sym_id);
        for (loia::usize i = 1; i < seg.sym_ids.size(); ++i) {
            bbox.unite(bbox.translated(PointF(sym_advance, 0.0)));
        }
        seg.bbox = bbox;
        seg.shape.clear();
        seg.shape.add(bbox, start_bend, ElementType::GUITAR_BEND_HOLD_SEGMENT, false, seg.visible);
        return;
    }

    seg.sym_ids.clear();
    RectF r(0.0, -0.5 * line_width, seg.pos2().x(), line_width);
    seg.bbox = r;
    seg.shape.clear();
    seg.shape.add(r, start_bend, ElementType::GUITAR_BEND_HOLD_SEGMENT, false, seg.visible);
}
