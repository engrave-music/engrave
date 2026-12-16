module;
#include "engrave/base/macros/global.h"

module engrave.render;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;
import :spacing;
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

void GuitarDiveLayout::update_dive_sequences(const loia::Vec<const GuitarBend *> &bends, const LayoutContext &ctx) {
    loia::Vec<const GuitarBend *> dives;
    for (const GuitarBend *bend : bends) {
        if ((bend->bend_type() == GuitarBendType::DIVE || bend->bend_type() == GuitarBendType::PRE_DIVE) &&
            bend->staff_type()->is_tab_staff()) {
            dives.push_back(bend);
        }
    }

    for (const GuitarBend *dive : dives) {
        dive->compute_bend_text(ctx.mut_layout_data());
        ctx.mut_ldata(dive)->reset_dive_levels();
    }

    for (loia::usize i = dives.size(); i-- > 0;) {
        const GuitarBend *dive = dives[i];
        if (!dive->ldata()->dive_levels().empty()) {
            continue;
        }

        // On-staff vs above-staff layout
        DirectionV tab_pos = dive->dive_tab_pos();

        loia::FlatSet<int> dive_levels;
        loia::HashSet<const GuitarBend *> dive_sequence;

        dive_levels.insert(dive->tot_bend_amount_including_preceding_bends());
        dive_sequence.insert(dive);

        // Consider dives part of the same sequence if they are directly connected
        // or if they are spanned by the same whammy bar line

        if (const WhammyBar *whammy_bar = dive->find_overlapping_whammy_bar(dive->tick(), dive->tick2())) {
            for (loia::usize j = i; j-- > 0;) {
                const GuitarBend *earlier_dive = dives[j];
                if (earlier_dive->tick() >= whammy_bar->tick()) {
                    dive_levels.insert(earlier_dive->tot_bend_amount_including_preceding_bends());
                    dive_sequence.insert(earlier_dive);
                    if (earlier_dive->dive_tab_pos() != DirectionV::AUTO) {
                        tab_pos = earlier_dive->dive_tab_pos();
                    }
                }
            }
        }

        const GuitarBend *prev_dive = dive->find_preceding_bend();
        while (prev_dive) {
            dive_levels.insert(prev_dive->tot_bend_amount_including_preceding_bends());
            dive_sequence.insert(prev_dive);
            if (prev_dive->dive_tab_pos() != DirectionV::AUTO) {
                tab_pos = prev_dive->dive_tab_pos();
            }
            prev_dive = prev_dive->find_preceding_bend();
        }

        bool layout_above_staff =
            tab_pos == DirectionV::UP || (tab_pos == DirectionV::AUTO && ctx.conf().style_b(Sid::GUITAR_DIVES_ABOVE_STAFF));

        for (const GuitarBend *d : dive_sequence) {
            ctx.mut_ldata(d)->set_dive_levels(dive_levels);
            ctx.mut_ldata(d)->set_above_staff(layout_above_staff);
        }
    }
}

void GuitarDiveLayout::layout_dive_tab_staff(const GuitarBend *bend, GuitarBendSegmentData &seg, LayoutContext &ctx) {
    if (bend->bend_type() == GuitarBendType::DIP) {
        layout_dip(bend, seg, ctx);
        return;
    }
    if (bend->bend_type() == GuitarBendType::SCOOP) {
        layout_scoop(bend, seg, ctx);
        return;
    }

    const Note *start_note = bend->start_note();
    const Note *end_note = bend->end_note();
    if (!start_note || !end_note) {
        return;
    }

    const Chord *start_chord = start_note->chord();
    const Chord *end_chord = end_note->chord();
    if (start_note->string() != start_chord->up_string() || end_note->string() != end_chord->up_string()) {
        return; // On TAB only one dive line can exist and only from the top note
    }

    if (bend->bend_type() == GuitarBendType::PRE_DIVE) {
        bool align_to_grace = ctx.conf().style_b(Sid::ALIGN_PRE_BEND_AND_PRE_DIVE_TO_GRACE_NOTE);
        for (const Note *note : start_chord->notes()) {
            if (!note->override_bend_visibility_rules()) {
                ctx.mut_ldata(note)->visible = align_to_grace;
            }
        }
        for (const Note *note : end_chord->notes()) {
            if (!note->override_bend_visibility_rules()) {
                ctx.mut_ldata(note)->visible = !align_to_grace;
            }
        }
    } else if (bend->is_full_release_dive() || seg.is_end_type()) {
        for (const Note *note : end_chord->notes()) {
            if (!note->override_bend_visibility_rules()) {
                ctx.mut_ldata(note)->visible = true;
            }
            const auto visible = ctx.mut_ldata(note)->visible;
            ctx.mut_ldata(note)->reset();
            ctx.mut_ldata(note)->visible = visible;
            ctx.mut_ldata(note)->ghost = true;
        }
        TLayout::layout_chord(end_note->chord(), ctx);
    } else if (!bend->is_full_release_dive() || !ctx.conf().style_b(Sid::SHOW_FRET_ON_FULL_BEND_RELEASE)) {
        for (const Note *note : end_chord->notes()) {
            if (!note->override_bend_visibility_rules()) {
                ctx.mut_ldata(note)->visible = false;
            }
        }
    }

    bool above_staff = bend->ldata()->above_staff();
    if (above_staff) {
        seg.pos = compute_start_pos_above_staff(bend, seg, ctx);
        seg.p2 = compute_end_pos_above_staff(bend, seg, ctx) - seg.pos;
    } else {
        seg.pos = compute_start_pos_on_staff(bend, seg, ctx);
        seg.p2 = compute_end_pos_on_staff(bend, seg, ctx) - seg.pos;
    }

    ValueTextData &bend_text = *seg.bend_text;
    if (seg.is_single_end_type()) {
        bend_text.content = StyledText(bend->ldata()->bend_digit());
        TextLayout::layout_value_text(bend, bend_text);
        double vertical_text_pad = 0.35 * bend->spatium();
        PointF bend_text_pos = seg.pos2();
        if (above_staff) {
            if (bend->bend_type() == GuitarBendType::PRE_DIVE && bend->bend_amount_in_quarter_tones() < 0) {
                bend_text_pos = PointF(); // If predive is downwards the text must be above the start
            }
            bend_text_pos += PointF(-0.5 * bend_text.bbox.width(), -bend_text.bbox.height() - vertical_text_pad);
        } else {
            bend_text_pos +=
                PointF(-0.5 * bend_text.bbox.width(),
                       seg.effective_pos().y() + seg.pos2().y() > 0 ? vertical_text_pad : -bend_text.bbox.height() - vertical_text_pad);
        }
        bend_text.pos = bend_text_pos;
    } else {
        bend_text.blocks.clear();
        bend_text.shape.clear();
        bend_text.bbox = RectF();
        bend_text.frame = RectF();
        bend_text.pos = PointF();
    }

    PainterPath path;
    if (bend->is_slack()) {
        const double slack_line_len = 2 * bend->spatium();
        PointF vertex_point = seg.pos2() - PointF(0.5 * slack_line_len, 0.0);
        path.line_to(vertex_point);
        seg.p2 = seg.pos2() + PointF(0.5 * slack_line_len, 0.0);
    }
    path.line_to(seg.pos2());
    seg.path = path;

    const double line_width = bend->line_width();
    RectF r = RectF(PointF(), seg.pos2()).normalized();
    if (engrave::base::real_is_null(r.height())) {
        r.set_height(line_width);
    }
    if (engrave::base::real_is_null(r.width())) {
        r.set_width(line_width);
    }
    seg.bbox = r;
}

PointF GuitarDiveLayout::compute_start_pos_on_staff(const GuitarBend *bend, const GuitarBendSegmentData &seg, LayoutContext &ctx) {
    if (bend->bend_type() == GuitarBendType::PRE_DIVE) {
        const Note *note = ctx.conf().style_b(Sid::ALIGN_PRE_BEND_AND_PRE_DIVE_TO_GRACE_NOTE) ? bend->start_note() : bend->end_note();
        if (bend->bend_amount_in_quarter_tones() > 0) {
            note = note->chord()->up_note();
        } else {
            note = note->chord()->down_note();
        }
        PointF note_pos = note->system_pos();
        RectF note_bbox = get_note_and_parentheses_shape(note);
        double vertical_padding = 0.25 * bend->spatium();
        note_pos += PointF(0.5 * note_bbox.width(), bend->bend_amount_in_quarter_tones() > 0 ? note_bbox.top() - vertical_padding :
                                                                                               note_bbox.bottom() + vertical_padding);
        return note_pos;
    }

    PrevSegmentRef prev = find_prev_hold_or_bend_segment(bend, seg, /*excludeFullReleaseDive*/ true);
    if (prev.seg) {
        return prev.seg->effective_pos() + prev.seg->pos2();
    }

    PointF start_pos;
    const Note *start_note = bend->start_note();
    RectF start_note_bbox = get_note_and_parentheses_shape(start_note);
    if (seg.is_single_begin_type()) {
        start_pos = start_note->system_pos();
        double horizontal_indent = 0.25 * bend->spatium();
        start_pos += PointF(start_note_bbox.right() + horizontal_indent, -0.5 * start_note_bbox.height() + 0.5 * bend->line_width());
    } else {
        start_pos.set_x(seg.system->first_note_rest_segment_x(true));
        start_pos.set_y(bend->front_bend_segment()->pos.y() + bend->front_bend_segment()->p2.y());
    }

    return start_pos;
}

PointF GuitarDiveLayout::compute_end_pos_on_staff(const GuitarBend *bend, const GuitarBendSegmentData &seg, LayoutContext &) {
    double spatium = bend->spatium();

    double x = 0.0;
    if (seg.is_single_end_type()) {
        const Note *end_note = bend->end_note();
        PointF end_note_pos = end_note->system_pos();
        RectF end_note_bbox = get_note_and_parentheses_shape(end_note);

        if (bend->is_full_release_dive()) {
            x = end_note_pos.x() + end_note_bbox.left() - 0.25 * spatium;
            double y = end_note_pos.y() + end_note_bbox.top() + 0.5 * bend->line_width();
            return PointF(x, y);
        }

        x = bend->bend_type() == GuitarBendType::PRE_DIVE ? seg.effective_pos().x() : end_note_pos.x() + 0.5 * end_note_bbox.width();
    } else {
        x = seg.system->ending_x_for_open_ended_lines();

        if (bend->is_full_release_dive()) {
            /* Full release dives end at the same y as they started, so we can use the startNote's position
             * here in the case that the segment is BEGIN type (bc its endNote hasn't been laid out yet) */
            const Note *start_note = bend->start_note();
            PointF start_note_pos = start_note->system_pos();
            RectF start_note_bbox = get_note_and_parentheses_shape(start_note);
            double y = start_note_pos.y() + start_note_bbox.top() + 0.5 * bend->line_width();
            return PointF(x, y);
        }
    }

    if (bend->bend_type() == GuitarBendType::PRE_DIVE) {
        PrevSegmentRef prev = find_prev_hold_or_bend_segment(bend, seg);
        if (prev.seg && prev.is_hold) {
            double y = prev.seg->effective_pos().y() + prev.seg->pos2().y();
            return PointF(x, y);
        }
    }

    int dive_level = bend->tot_bend_amount_including_preceding_bends();
    bool above_staff = dive_level > 0;

    const StaffType *staff_type = bend->staff_type();
    IF_ASSERT_FAILED(staff_type) { return PointF(x, 0.0); }
    int staff_lines = staff_type->lines();
    double line_dist = bend->absolute_from_spatium(staff_type->line_distance());

    if (!seg.is_single_end_type()) {
        double y = above_staff ? -line_dist : staff_lines * line_dist;
        return PointF(x, y);
    }

    const loia::FlatSet<int> &dive_levels = bend->ldata()->dive_levels();
    loia::Ring<int> dive_levels_in_this_direction;
    for (int level : dive_levels) {
        if (above_staff && level > 0) {
            dive_levels_in_this_direction.push_back(level);
        } else if (!above_staff && level < 0) {
            dive_levels_in_this_direction.push_front(level);
        }
    }

    loia::usize level_number = engrave::base::nidx;
    for (loia::usize i = 0; i < dive_levels_in_this_direction.size(); ++i) {
        if (dive_levels_in_this_direction[i] == dive_level) {
            level_number = i;
            break;
        }
    }
    IF_ASSERT_FAILED(level_number != engrave::base::nidx) { return PointF(x, 0.0); }

    double zero_dive_level = above_staff ? -1.5 * line_dist : line_dist * (staff_lines + 0.5);
    double increment = spatium;

    double y = zero_dive_level + (above_staff ? -1 : 1) * (increment * level_number);

    return PointF(x, y);
}

PointF GuitarDiveLayout::compute_start_pos_above_staff(const GuitarBend *bend, const GuitarBendSegmentData &seg, LayoutContext &ctx) {
    PrevSegmentRef prev = find_prev_hold_or_bend_segment(bend, seg);
    if (prev.seg) {
        return prev.seg->effective_pos() + prev.seg->pos2();
    }

    PointF start_pos;

    if (seg.is_single_begin_type()) {
        const Note *note =
            bend->bend_type() == GuitarBendType::PRE_BEND && !ctx.conf().style_b(Sid::ALIGN_PRE_BEND_AND_PRE_DIVE_TO_GRACE_NOTE) ?
                bend->end_note() :
                bend->start_note();
        RectF note_bbox = get_note_and_parentheses_shape(note);
        start_pos.set_x(note->system_pos().x() + 0.5 * note_bbox.width());

        const StaffType *staff_type = bend->staff_type();
        IF_ASSERT_FAILED(staff_type) { start_pos.set_y(0.0); }
        else {
            double spatium = bend->spatium();
            double line_dist = bend->absolute_from_spatium(staff_type->line_distance());
            const double base_line = -1.5 * line_dist;
            const double increment = spatium;
            loia::FlatSet<int> dive_levels = bend->ldata()->dive_levels();
            dive_levels.insert(0); // Because for dives above the staff we need the zero level too
            loia::usize zero_level = engrave::base::index_of(dive_levels, 0);
            double tot_increment = increment * zero_level;
            start_pos.set_y(base_line - tot_increment);
        }
    } else {
        start_pos.set_x(seg.system->first_note_rest_segment_x(true));
        start_pos.set_y(bend->front_bend_segment()->pos.y());
    }

    return start_pos;
}

PointF GuitarDiveLayout::compute_end_pos_above_staff(const GuitarBend *bend, const GuitarBendSegmentData &seg, LayoutContext &) {
    double spatium = bend->spatium();

    double x = 0.0;
    if (seg.is_single_end_type()) {
        const Note *end_note = bend->end_note();
        PointF end_note_pos = end_note->system_pos();
        RectF end_note_bbox = get_note_and_parentheses_shape(end_note);
        x = bend->bend_type() == GuitarBendType::PRE_DIVE ? seg.effective_pos().x() : end_note_pos.x() + 0.5 * end_note_bbox.width();
    } else {
        x = seg.system->ending_x_for_open_ended_lines();
    }

    if (bend->bend_type() == GuitarBendType::PRE_DIVE) {
        PrevSegmentRef prev = find_prev_hold_or_bend_segment(bend, seg);
        if (prev.seg && prev.is_hold) {
            double y = prev.seg->effective_pos().y() + prev.seg->pos2().y();
            return PointF(x, y);
        }
    }

    int ending_level = bend->tot_bend_amount_including_preceding_bends();
    int starting_level = ending_level - bend->bend_amount_in_quarter_tones();

    loia::FlatSet<int> dive_levels = bend->ldata()->dive_levels();
    dive_levels.insert(0); // Because for dives above the staff we need the zero level too

    loia::usize ending_idx = engrave::base::index_of(dive_levels, ending_level);
    loia::usize starting_idx = engrave::base::index_of(dive_levels, starting_level);
    IF_ASSERT_FAILED(ending_idx != engrave::base::nidx && starting_idx != engrave::base::nidx && ending_idx != starting_idx) {
        return PointF(x, 0.0);
    }

    int steps = static_cast<int>(ending_idx) - static_cast<int>(starting_idx);
    double increment = spatium;

    double y = seg.pos.y() - steps * increment;

    return PointF(x, y);
}

GuitarDiveLayout::PrevSegmentRef GuitarDiveLayout::find_prev_hold_or_bend_segment(const GuitarBend *bend, const GuitarBendSegmentData &seg,
                                                                                  bool exclude_full_release_dive) {
    const GuitarBend *prev_bend = bend->find_preceding_bend();
    if (!prev_bend) {
        return {};
    }

    if (prev_bend->has_hold_line() && !prev_bend->hold_segments().empty() && prev_bend->end_note() != bend->start_note() &&
        prev_bend->back_hold_segment()->system == seg.system) {
        return {prev_bend->back_hold_segment(), true};
    }

    if (!prev_bend->bend_segments().empty() && !(exclude_full_release_dive && prev_bend->is_full_release_dive()) &&
        prev_bend->back_bend_segment()->system == seg.system) {
        return {prev_bend->back_bend_segment(), false};
    }

    return {};
}

void GuitarDiveLayout::layout_dip(const GuitarBend *bend, GuitarBendSegmentData &seg, LayoutContext &ctx) {
    const Note *start_note = bend->start_note();
    IF_ASSERT_FAILED(start_note) { return; }

    PointF note_pos = start_note->system_pos();
    double center_x = note_pos.x() + 0.5 * start_note->width();
    double spatium = bend->spatium();
    double base_y = loia::min(-spatium, note_pos.y() - 0.5 * start_note->height() - spatium);

    const double v_height = 2 * spatium;
    const double v_width = 2 * spatium;

    bool upwards = bend->bend_amount_in_quarter_tones() > 0;
    PointF start = PointF(center_x - 0.5 * v_width, upwards ? base_y : base_y - v_height);
    PointF vertex = PointF(center_x, upwards ? base_y - v_height : base_y) - start;
    PointF end = PointF(center_x + 0.5 * v_width, upwards ? base_y : base_y - v_height) - start;

    seg.pos = start;
    seg.p2 = end;

    PainterPath path;
    path.line_to(vertex);
    path.line_to(end);
    seg.path = path;

    RectF bbox = RectF(PointF(), vertex).normalized().united(RectF(vertex, end).normalized());
    seg.bbox = bbox;

    ValueTextData &bend_text = *seg.bend_text;
    bend_text.content = StyledText(bend->ldata()->bend_digit());
    TextLayout::layout_value_text(bend, bend_text);
    double vertical_text_pad = 0.35 * spatium;
    bend_text.pos = PointF(vertex.x() - 0.5 * bend_text.bbox.width(), bbox.top() - vertical_text_pad - bend_text.bbox.height());
}

void GuitarDiveLayout::layout_scoop(const GuitarBend *bend, GuitarBendSegmentData &seg, LayoutContext &ctx) {
    const Note *start_note = bend->start_note();
    IF_ASSERT_FAILED(start_note) { return; }

    const SymId scoop_sym = SymId::GUITAR_VIBRATO_BAR_SCOOP;
    RectF bbox = bend->sym_bbox(scoop_sym);
    seg.bbox = bbox;

    PointF pos = start_note->system_pos();
    const double spatium = bend->spatium();
    const double left_pad = 0.25 * spatium;
    const double down_pad = 0.35 * spatium;

    double y_move = bbox.height();
    if (bend->staff_type() && bend->staff_type()->is_tab_staff()) {
        y_move -= 0.5 * start_note->height();
    } else {
        y_move += start_note->line() % 2 ? 0.0 : down_pad;
    }

    Shape chord_shape = start_note->chord()->shape();
    static const auto ignored_types = [] {
        constexpr ElementType entries[] = {ElementType::GUITAR_BEND, ElementType::GUITAR_BEND_SEGMENT, ElementType::BEAM};
        return loia::FlatSet<ElementType>::from_span(entries);
    }();
    chord_shape.remove_types(ignored_types);

    double x_move =
        -HorizontalSpacing::min_horizontal_distance(Shape(bbox.translated(0.0, start_note->y())), chord_shape, spatium) - left_pad;

    start_note->chord()
        ->segment()
        ->staff_shape(start_note->staff_idx(), ctx.mut_layout_data())
        .add(bbox.translated(x_move, y_move + start_note->y()));

    seg.pos = pos + PointF(x_move, y_move);
    seg.p2 = PointF();
}

RectF GuitarDiveLayout::get_note_and_parentheses_shape(const Note *note) {
    const auto *paren_info = note->chord()->layout_parenthesis_group(note);
    RectF note_bbox = note->ldata()->bbox();

    if (!paren_info) {
        return note_bbox;
    }

    const ParenthesisData &left_paren = paren_info->left;
    const ParenthesisData &right_paren = paren_info->right;

    note_bbox.unite(left_paren.bbox().translated(left_paren.effective_pos() - note->pos()));
    note_bbox.unite(right_paren.bbox().translated(right_paren.effective_pos() - note->pos()));

    return note_bbox;
}
