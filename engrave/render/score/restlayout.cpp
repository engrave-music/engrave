module;
#include "engrave/base/macros/global.h"
#include "engrave/score/macros.h"

module engrave.render;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;
import :items;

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

using namespace engrave::base;
using namespace engrave::score;

namespace engrave::score::rendering::score {
namespace {
int clamp_to_int(double value) {
    if (loia::is_nan(value)) {
        return 0;
    }
    constexpr double k_min = static_cast<double>(loia::min_value<int>());
    constexpr double k_max = static_cast<double>(loia::max_value<int>());
    return static_cast<int>(loia::clamp(value, k_min, k_max));
}

// Dots start start_x after the rest origin; visible ones keep the dot-note distance.
void layout_rest_dots(const Rest *item, Rest::LayoutData *ldata, const LayoutContext &ctx, loia::usize count, double start_x, double y) {
    ldata->dots.resize(count);
    const loia::usize authored = loia::usize(loia::max(item->dots(), 0));
    const loia::usize first = authored > count && item->on_jianpu_staff() ? authored - count : 0;
    const double dot_mag = item->mag() * ctx.conf().style_d(Sid::DOT_MAG);
    const double dot_mag_s = dot_mag * (item->style().spatium() / item->default_spatium());
    const RectF dot_bbox = item->score()->engraving_font()->bbox(SymId::AUGMENTATION_DOT, dot_mag_s);
    double visible_x = start_x + ctx.conf().style_absolute(Sid::DOT_NOTE_DISTANCE) * item->mag();
    double visible_dx = ctx.conf().style_absolute(Sid::DOT_DOT_DISTANCE) * item->mag();
    double invisible_x = start_x;
    for (loia::usize i = 0; i < ldata->dots.size(); ++i) {
        NoteDotData &dot = ldata->dots[i];
        dot.track = item->track();
        dot.mag = dot_mag;
        dot.bbox = dot_bbox;
        apply_dot_overrides(*item, static_cast<loia::u32>(first + i), dot);
        if (dot.visible) {
            dot.pos = PointF(visible_x, y);
            visible_x += visible_dx;
        } else {
            invisible_x += 0.1 * item->spatium();
            dot.pos = PointF(invisible_x, y);
            invisible_x += item->sym_width(SymId::AUGMENTATION_DOT) * dot.mag;
        }
    }
}

void collect_chords_and_rest_const(const Segment *segment, staff_idx_t staff_idx, loia::Vec<const Chord *> &chords,
                                   loia::Vec<const Rest *> &rests) {
    if (!segment) {
        return;
    }

    const track_idx_t start_track = staff_idx * ::engrave::score::voices;
    const track_idx_t end_track = start_track + ::engrave::score::voices;

    for (track_idx_t track = start_track; track < end_track; ++track) {
        const EngravingItem *e = segment->effective_element(track);
        if (!e) {
            continue;
        }
        if (e->is_chord() && !to_chord_rest(e)->staff_move()) {
            chords.push_back(to_chord(e));
        } else if (e->is_rest() && !to_chord_rest(e)->staff_move() && !to_rest(e)->is_full_measure_rest()) {
            rests.push_back(to_rest(e));
        }
    }
}

void collect_chords_overlapping_rests_const(const Segment *segment, staff_idx_t staff_idx, loia::Vec<const Chord *> &chords) {
    const track_idx_t start_track = staff_idx * ::engrave::score::voices;
    const track_idx_t end_track = start_track + ::engrave::score::voices;

    loia::BTreeSet<track_idx_t> tracks_to_check;
    for (track_idx_t track = start_track; track < end_track; ++track) {
        const EngravingItem *item = segment->effective_element(track);
        if (!item || !item->is_rest()) {
            tracks_to_check.insert(track);
        }
    }

    const Fraction cur_tick = segment->rtick();
    for (const auto *prev_seg : rendered_before(*segment)) {
        if (!prev_seg->is_chord_rest_type()) {
            continue;
        }
        const Fraction prev_seg_tick = prev_seg->rtick();
        for (track_idx_t track : tracks_to_check) {
            const EngravingItem *e = prev_seg->effective_element(track);
            if (!e || !e->is_chord()) {
                continue;
            }
            const Chord *chord = to_chord(e);
            const Fraction chord_end_tick = prev_seg_tick + chord->actual_ticks();
            if (chord_end_tick <= cur_tick) {
                continue;
            }

            chords.push_back(chord);
        }
    }
}
} // namespace

void RestLayout::layout_rest(const Rest *item, Rest::LayoutData *ldata, const LayoutContext &ctx) {
    const Staff *stf = item->staff();
    const bool is_jianpu = stf && stf->is_jianpu_staff(item->tick());
    // Layout data outlives a staff type change and a rest becoming a gap.
    if ((item->is_gap() || !is_jianpu) && !ldata->jianpu_duration_lines.read().empty()) {
        ldata->jianpu_duration_lines.reset();
    }

    if (item->is_gap()) {
        if (is_jianpu) {
            layout_rest_dots(item, ldata, ctx, 0, 0.0, 0.0);
        }
        ldata->tab_dur.reset();
        ldata->reset();
        return;
    }

    //! NOTE The types are listed here explicitly to show what types there are (see Rest::add method)
    //! and accordingly show what depends on.
    for (const EngravingItem *e : item->el()) {
        switch (e->type()) {
            case ElementType::DEAD_SLAPPED: {
                const DeadSlapped *ds = item_cast<const DeadSlapped *>(e);
                TLayout::layout_dead_slapped(ds, ctx.mut_ldata(ds));
            } break;
            case ElementType::SYMBOL: {
                const Symbol *s = item_cast<const Symbol *>(e);
                // LD_X not clear yet
                TLayout::layout_symbol(s, ctx.mut_ldata(s), ctx);
            } break;
            case ElementType::IMAGE: {
                const Image *im = item_cast<const Image *>(e);
                TLayout::layout_image(im, ctx.mut_ldata(im));
            } break;
            default: UNREACHABLE;
        }
    }

    if (item->dead_slapped()) {
        ldata->set_is_skip_draw(true);
        return;
    }
    ldata->set_is_skip_draw(false);

    double spatium = item->spatium();

    ldata->set_pos_x(0.0);
    const StaffType *stt = item->staff_type();
    if (stt && stt->is_tab_staff()) {
        // if rests are shown and note values are shown as duration symbols
        if (stt->show_rests() && stt->gen_durations()) {
            DurationType type = item->duration_type().type();
            int dots = item->duration_type().dots();
            // if rest is whole measure, convert into actual type and dot values
            if (type == DurationType::V_MEASURE && item->measure()) {
                Fraction ticks = item->measure()->ticks();
                TDuration dur = TDuration(ticks).type();
                type = dur.type();
                dots = dur.dots();
            }
            ChordRest::TabDurationData &td = ldata->tab_dur.emplace();
            td.tab = stt;
            td.text = stt->duration_string(type, dots);
            TLayout::layout_tab_duration_symbol(item, td);
            // The symbol draws its own dots; dots of a previous staff type's layout go.
            layout_rest_dots(item, ldata, ctx, 0, 0.0, 0.0);
            ldata->set_bbox(td.bbox);
            ldata->set_pos(0.0, 0.0); // no rest is drawn: reset any position might be set for it
            return;
        }
        // if no rests or no duration symbols, clear any dur. symbol and chain into standard staff mngmt
        // this is to ensure horiz space is reserved for rest, even if they are not displayed
        // Rest::draw() will skip their drawing, if not needed
        ldata->tab_dur.reset();
    } else {
        ldata->tab_dur.reset();
    }

    if (is_jianpu) {
        ldata->sym = SymId::NO_SYM;
        layout_rest_for_jianpu(item, ldata, ctx);
        fill_shape(item, ldata, ctx.conf());
        return;
    }

    ldata->dotline = Rest::get_dotline(item->duration_type().type());

    double y_off = item->offset().y();
    const StaffType *st = stf ? stf->staff_type_for_element(item) : 0;
    double line_dist = st ? st->line_distance().val() : 1.0;
    int user_line = real_is_null(y_off) ? 0 : loia::lrint(y_off / (line_dist * spatium));
    int lines = st ? st->lines() : 5;

    int natural_line = compute_natural_line(lines);       // Measured in 1sp steps
    int voice_offset = compute_voice_offset(item, ldata); // Measured in 1sp steps
    int whole_rest_offset = compute_whole_or_breve_rest_offset(item, voice_offset, lines);
    int final_line = natural_line + voice_offset + whole_rest_offset;

    ldata->sym = item->get_symbol(item->duration_type().type(), final_line + user_line, lines);

    ldata->set_pos_y(final_line * line_dist * spatium);
    if (!item->should_not_be_drawn()) {
        fill_shape(item, ldata, ctx.conf());
    }

    layout_rest_dots(item, ldata, ctx, loia::usize(item->dots()), item->sym_width_no_ledger_lines(ldata),
                     item->dot_line() * item->spatium() * .5);
    fill_shape(item, ldata, ctx.conf());
}

void RestLayout::fill_shape(const Rest *item, Rest::LayoutData *ldata, const LayoutConfiguration &conf) {
    switch (item->type()) {
        case ElementType::REST: fill_shape(to_rest(item), static_cast<Rest::LayoutData *>(ldata)); break;
        case ElementType::MMREST: fill_shape(static_cast<const MMRest *>(item), static_cast<MMRest::LayoutData *>(ldata), conf); break;
        default: UNREACHABLE; return;
    }
}

void RestLayout::layout_rest_for_jianpu(const Rest *item, Rest::LayoutData *ldata, const LayoutContext &ctx) {
    const Measure *measure = item->measure();
    if (!measure) {
        return;
    }
    const Fraction tick = measure->tick();
    const Staff *staff = item->staff();
    const StaffType *st = staff->staff_type_for_element(item);

    // The Jianpu y origin is the centre of the digit, which starts half a spatium
    // above the middle of the measure.
    const double hy = -item->spatium() * .5 * item->mag();
    const double hx = 0.0;
    ldata->set_pos(hx, hy);

    const track_idx_t track = staff2track(item->staff_idx() + item->staff_move());
    const bool staff_visible = !staff->is_lines_invisible(tick);

    // The font and coordinates TDraw draws the zero in.
    engrave::base::draw::Font font(st->jianpu_font());
    font.set_point_size_f(font.point_size_f() * item->mag_s());

    engrave::base::draw::FontMetrics fm(font);
    const double width = fm.width(loia::String("0"));
    const double height = st->jianpu_box_h() * item->mag_s();

    ldata->jianpu_digit_box = RectF(0, -height * .5, width, height);
    ldata->set_bbox(ldata->jianpu_digit_box);
    // A rest that is not drawn shows none of its marks either.
    const bool drawn = !item->should_not_be_drawn();
    const int lines = drawn ? jianpu_augmentation_lines_for_duration(item->duration_type()) : 0;
    if (lines <= 0) {
        ldata->jianpu_duration_lines.reset();
    } else {
        auto &line_data = ldata->jianpu_duration_lines.ensure();
        line_data.clear();
        line_data.reserve(loia::usize(lines));
        const bool visible = staff_visible && item->visible();
        for (int i = 0; i < lines; ++i) {
            ChordRest::JianpuDurationLineData line;
            line.track = track;
            line.visible = visible;
            line.len = width;
            line.pos = PointF(hx + width * 1.2 * (i + 1), hy);
            TLayout::layout_jianpu_duration_line(item, line, ctx);
            line_data.push_back(line);
        }
    }

    // Dots the lines leave follow the last line, or the digit, centred on the digit.
    const int dots = drawn ? jianpu_residual_dots(item->duration_type().type(), item->dots()) : 0;
    const double dots_x = lines ? hx + width * 1.2 * lines + width : width;
    layout_rest_dots(item, ldata, ctx, loia::usize(dots), dots_x, 0.0);
}

void RestLayout::resolve_vertical_rest_conflicts(LayoutContext &ctx, const Segment *segment, staff_idx_t staff_idx) {
    const Staff *staff_for_idx = ctx.dom().staff(staff_idx);
    if (staff_for_idx && staff_for_idx->is_jianpu_staff(segment->tick())) {
        // Jianpu rests stack in per-voice bands (ChordLayout::layout_voice_offsets) instead.
        return;
    }

    loia::Vec<const Rest *> rests;
    loia::Vec<const Chord *> chords;

    collect_chords_and_rest_const(segment, staff_idx, chords, rests);

    if (rests.empty()) {
        return;
    }

    collect_chords_overlapping_rests_const(segment, staff_idx, chords);

    for (const Rest *rest : rests) {
        rest->vertical_clearance(ctx.mut_layout_data()).reset();
    }

    const Staff *staff = ctx.dom().staff(staff_idx);
    if (!chords.empty()) {
        resolve_rest_vs_chord(ctx.mut_layout_data(), rests, chords, staff, segment);
    }

    if (rests.size() < 2) {
        return;
    }

    resolve_rest_vs_rest(rests, staff, segment, ctx);
}

void RestLayout::resolve_rest_vs_chord(LayoutDataStore &store, loia::Span<const Rest *const> rests, loia::Span<const Chord *const> chords,
                                       const Staff *staff, const Segment *segment) {
    Fraction tick = segment->tick();
    int lines = staff->lines(tick);
    double spatium = staff->spatium(tick);
    double line_distance = staff->line_distance(tick) * spatium;
    if (line_distance <= 0.0 || !loia::is_finite(line_distance)) {
        return;
    }

    for (const Rest *rest : rests) {
        if (!rest->visible() || !rest->autoplace()) {
            continue;
        }
        bool is_whole_or_half = rest->is_whole_rest() || rest->duration_type() == DurationType::V_HALF;
        double min_rest_to_chord_clearance = is_whole_or_half ? 0.55 * spatium : 0.35 * spatium;
        RestVerticalClearance &rest_vertical_clearance = rest->vertical_clearance(store);
        for (const Chord *chord : chords) {
            if (!chord->visible() || !chord->autoplace()) {
                continue;
            }

            bool rest_above = rest->voice() < chord->voice() || (chord->slash() && !(rest->voice() % 2));
            int up_sign = rest_above ? -1 : 1;
            double rest_y_offset = rest->offset().y();
            bool ignore_y_offset = (rest_above && rest_y_offset > 0) || (!rest_above && rest_y_offset < 0);
            PointF offset = ignore_y_offset ? PointF(0, rest_y_offset) : PointF(0, 0);

            Shape chord_shape = chord->shape().translate(chord->pos());
            chord_shape.remove_invisibles();
            static const auto ignored_types = [] {
                constexpr ElementType entries[] = {ElementType::ARPEGGIO};
                return loia::FlatSet<ElementType>::from_span(entries);
            }();
            chord_shape.remove_types(ignored_types);
            if (chord_shape.empty()) {
                continue;
            }

            double clearance = 0.0;
            Shape rest_shape = rest->shape().translate(rest->pos() - offset);
            if (chord->segment() == rest->segment()) {
                clearance = rest_above ? rest_shape.vertical_clearance(chord_shape) : chord_shape.vertical_clearance(rest_shape);
            } else {
                const Note *limit_note = rest_above ? chord->up_note() : chord->down_note();
                RectF note_shape = limit_note->sym_bbox(limit_note->note_head()).translated(limit_note->pos());
                clearance = rest_above ? note_shape.top() - rest_shape.bottom() : rest_shape.top() - note_shape.bottom();
                min_rest_to_chord_clearance = 0.0;
            }

            if (clearance == loia::max_value<double>() || !loia::is_finite(clearance)) {
                continue;
            }
            double margin = clearance - min_rest_to_chord_clearance;
            int margin_in_steps = clamp_to_int(loia::floor(margin / line_distance));
            if (rest_above) {
                rest_vertical_clearance.set_below(margin_in_steps);
            } else {
                rest_vertical_clearance.set_above(margin_in_steps);
            }
            if (margin > 0) {
                continue;
            }

            rest->vertical_clearance(store).set_locked(true);
            bool out_above_staff = rest_above && rest_shape.bottom() + margin < min_rest_to_chord_clearance;
            bool out_below_staff = !rest_above && rest_shape.top() - margin > (lines - 1) * line_distance - min_rest_to_chord_clearance;
            bool use_half_space_steps = (out_above_staff || out_below_staff) && !is_whole_or_half;
            double y_move;
            if (use_half_space_steps) {
                int steps = clamp_to_int(loia::ceil(loia::abs(margin) / (line_distance / 2)));
                y_move = steps * line_distance / 2 * up_sign;
                store.mut_data(*rest)->move_y(y_move);
            } else {
                int steps = clamp_to_int(loia::ceil(loia::abs(margin) / line_distance));
                y_move = steps * line_distance * up_sign;
                store.mut_data(*rest)->move_y(y_move);
            }
            for (const Rest *merged_rest : rest->ldata()->merged_rests) {
                store.mut_data(*merged_rest)->move_y(y_move);
            }
            if (is_whole_or_half) {
                update_symbol(rest, store.mut_data(*rest)); // Because it may need to use the symbol with ledger line now
            }
        }
    }
}

void RestLayout::resolve_rest_vs_rest(loia::Span<const Rest *const> rests, const Staff *staff, const Segment *segment, LayoutContext &ctx,
                                      bool consider_beams) {
    if (rests.empty()) {
        return;
    }

    Fraction tick = segment->tick();
    double spatium = staff->spatium(tick);
    double line_distance = staff->line_distance(tick) * spatium;
    if (line_distance <= 0.0 || !loia::is_finite(line_distance)) {
        return;
    }
    int lines = staff->lines(tick);
    const double min_rest_to_rest_clearance = 0.55 * spatium;

    for (loia::usize i = 0; i < rests.size() - 1; ++i) {
        const Rest *rest1 = rests[i];
        if (!rest1->visible() || !rest1->autoplace()) {
            continue;
        }

        RestVerticalClearance &rest1_clearance = rest1->vertical_clearance(ctx.mut_layout_data());
        Shape shape1 = rest1->shape().translate(rest1->pos() - rest1->offset());

        const Rest *rest2 = rests[i + 1];
        if (!rest2->visible() || !rest2->autoplace()) {
            continue;
        }

        const auto &merged1 = rest1->ldata()->merged_rests;
        const auto &merged2 = rest2->ldata()->merged_rests;
        if (loia::find(merged1.begin(), merged1.end(), rest2) != merged1.end() ||
            loia::find(merged2.begin(), merged2.end(), rest1) != merged2.end()) {
            continue;
        }

        Shape shape2 = rest2->shape().translate(rest2->pos() - rest2->offset());
        RestVerticalClearance &rest2_clearance = rest2->vertical_clearance(ctx.mut_layout_data());

        double clearance;
        bool first_above = rest1->voice() < rest2->voice();
        if (first_above) {
            clearance = shape1.vertical_clearance(shape2);
        } else {
            clearance = shape2.vertical_clearance(shape1);
        }
        if (clearance == loia::max_value<double>() || !loia::is_finite(clearance)) {
            continue;
        }
        double margin = clearance - min_rest_to_rest_clearance;
        int margin_in_steps = clamp_to_int(loia::floor(margin / line_distance));
        if (first_above) {
            rest1_clearance.set_below(margin_in_steps);
            rest2_clearance.set_above(margin_in_steps);
        } else {
            rest1_clearance.set_above(margin_in_steps);
            rest2_clearance.set_below(margin_in_steps);
        }

        if (margin > 0) {
            continue;
        }

        int steps = clamp_to_int(loia::ceil(loia::abs(margin) / line_distance));
        // Move the two rests away from each other
        int step1 = loia::floor(double(steps) / 2);
        int step2 = loia::ceil(double(steps) / 2);
        int max_step1 = first_above ? rest1_clearance.above() : rest1_clearance.below();
        int max_step2 = first_above ? rest2_clearance.below() : rest2_clearance.above();
        max_step1 = loia::max(max_step1, 0);
        max_step2 = loia::max(max_step2, 0);
        if (step1 > max_step1) {
            step2 += step1 - max_step1; // First rest is locked, try move the second more
        }
        if (step2 > max_step2) {
            step1 += step2 - max_step2; // Second rest is locked, try move the first more
        }
        step1 = loia::min(step1, max_step1);
        step2 = loia::min(step2, max_step2);
        ctx.mut_ldata(rest1)->move_y(step1 * line_distance * (first_above ? -1 : 1));
        ctx.mut_ldata(rest2)->move_y(step2 * line_distance * (first_above ? 1 : -1));

        const Beam *beam1 = rest1->beam();
        const Beam *beam2 = rest2->beam();
        if (beam1 && beam2 && consider_beams) {
            shape1 = rest1->shape().translate(rest1->pos() - rest1->offset());
            shape2 = rest2->shape().translate(rest2->pos() - rest2->offset());

            const ChordRest *beam1_start = beam1->rendered_elements().front();
            const ChordRest *beam1_end = beam1->rendered_elements().back();
            double y1_start = BeamLayout::chord_beam_anchor_y(beam1, beam1_start) - beam1_start->page_pos().y();
            double y1_end = BeamLayout::chord_beam_anchor_y(beam1, beam1_end) - beam1_end->page_pos().y();
            double beam1_ymid = 0.5 * (y1_start + y1_end);

            const ChordRest *beam2_start = beam2->rendered_elements().front();
            const ChordRest *beam2_end = beam2->rendered_elements().back();
            double y2_start = BeamLayout::chord_beam_anchor_y(beam2, beam2_start) - beam2_start->page_pos().y();
            double y2_end = BeamLayout::chord_beam_anchor_y(beam2, beam2_end) - beam2_end->page_pos().y();
            double beam2_ymid = 0.5 * (y2_start + y2_end);

            double center_y = 0.5 * (beam1_ymid + beam2_ymid);

            double upper_bound = shape1.bottom();
            double lower_bound = shape2.top();
            int steps2 = 0;
            if (center_y < upper_bound) {
                steps2 = loia::floor((center_y - upper_bound) / line_distance);
            } else if (center_y > lower_bound) {
                steps2 = loia::ceil((center_y - lower_bound) / line_distance);
            }
            double move_y = steps2 * line_distance;
            ctx.mut_ldata(rest1)->move_y(move_y);
            ctx.mut_ldata(rest2)->move_y(move_y);
            shape1.translate(PointF(0.0, move_y));
            shape2.translate(PointF(0.0, move_y));

            double half_line_distance = 0.5 * line_distance;
            if (shape1.bottom() < -half_line_distance) {
                ctx.mut_ldata(rest1)->move_y(half_line_distance);
            } else if (center_y >= (lines - 1) * line_distance + half_line_distance) {
                ctx.mut_ldata(rest2)->move_y(-half_line_distance);
            }

            rest1->vertical_clearance(ctx.mut_layout_data()).set_locked(true);
            rest2->vertical_clearance(ctx.mut_layout_data()).set_locked(true);
            TLayout::layout_beam(beam1, ctx);
            TLayout::layout_beam(beam2, ctx);
        }

        bool rest1_is_whole_or_half = rest1->is_whole_rest() || rest1->duration_type() == DurationType::V_HALF;
        bool rest2_is_whole_or_half = rest2->is_whole_rest() || rest2->duration_type() == DurationType::V_HALF;

        if (rest1_is_whole_or_half) {
            update_symbol(rest1, ctx.mut_ldata(rest1));
        }
        if (rest2_is_whole_or_half) {
            update_symbol(rest2, ctx.mut_ldata(rest2));
        }
    }
}

void RestLayout::align_rests(const System *system, LayoutContext &ctx) {
    RestGroups rest_groups = compute_rest_groups(system, ctx);

    for (RestGroup &group : rest_groups) {
        if (group.size() <= 1) {
            continue;
        }

        const Rest *first_rest = group.front();
        const bool align_upwards = first_rest->voice() == 0;
        const double line_dist = first_rest->staff()->line_distance(first_rest->tick()) * first_rest->spatium();

        double y_outer_rest = align_upwards ? loia::max_value<double>() : loia::lowest_value<double>();
        for (const Rest *rest : group) {
            double y_rest = rest->ldata()->pos().y();
            y_outer_rest = align_upwards ? loia::min(y_outer_rest, y_rest) : loia::max(y_outer_rest, y_rest);
        }
        for (const Rest *rest : group) {
            double y_cur = rest->ldata()->pos().y();
            double y_result = y_outer_rest;
            double rest_vert_clearance =
                line_dist * (align_upwards ? rest->vertical_clearance().above() : rest->vertical_clearance().below());
            double vert_padding = line_dist;
            rest_vert_clearance = loia::max(0.0, rest_vert_clearance - vert_padding);
            double required_move = y_outer_rest - y_cur;
            if (loia::abs(required_move) > rest_vert_clearance) {
                y_result = align_upwards ? y_cur - rest_vert_clearance : y_cur + rest_vert_clearance;
            }
            ctx.mut_ldata(rest)->set_pos_y(y_result);
            if (rest->is_whole_rest() || rest->duration_type() == DurationType::V_HALF) {
                update_symbol(rest, ctx.mut_ldata(rest));
            }
        }
    }
}

RestGroups RestLayout::compute_rest_groups(const System *system, LayoutContext &ctx) {
    RestGroups rest_groups;

    for (staff_idx_t staff_idx = 0; staff_idx < ctx.dom().nstaves(); ++staff_idx) {
        for (const MeasureBase *mb : system->measures()) {
            if (!(mb->is_measure() && to_measure(mb)->rendered().has_voices(staff_idx))) {
                continue;
            }

            const Measure *measure = to_measure(mb);
            // Jianpu rests sit in their voice bands (ChordLayout::layout_voice_offsets) with their lines.
            if (ctx.dom().staff(staff_idx)->is_jianpu_staff(measure->tick())) {
                continue;
            }
            track_idx_t s_track = staff2track(staff_idx);

            InterruptionPoints interruption_points = compute_interruption_points(measure, staff_idx);

            for (voice_idx_t voice = 0; voice < ::engrave::score::voices; ++voice) {
                rest_groups.push_back(RestGroup());

                const auto &interruption_points_on_this_voice = interruption_points[voice];
                loia::usize interruption_idx = 0;
                track_idx_t track = s_track + voice;

                for (const auto *segment : measure->segments_view(SegmentType::CHORD_REST)) {
                    if (interruption_idx < interruption_points_on_this_voice.size() &&
                        segment->rtick() >= interruption_points_on_this_voice[interruption_idx]) {
                        rest_groups.push_back(RestGroup());
                        ++interruption_idx;
                    }

                    const EngravingItem *item = segment->effective_element(track);
                    if (!(item && item->is_rest() && item->visible())) {
                        continue;
                    }
                    const Rest *rest = to_rest(item);
                    if (rest->staff_move() == 0 && !rest->is_gap() && rest->align_with_other_rests()) {
                        rest_groups.back().push_back(rest);
                    }
                }
            }
        }
    }

    return rest_groups;
}

InterruptionPoints RestLayout::compute_interruption_points(const Measure *measure, staff_idx_t staff_idx) {
    InterruptionPoints interruption_points;

    track_idx_t s_track = staff_idx * ::engrave::score::voices;
    track_idx_t e_track = s_track + ::engrave::score::voices;

    // Compute all-voices interruptions
    for (const auto *segment : measure->segments_view(SegmentType::CHORD_REST)) {
        for (track_idx_t track = s_track; track < e_track; ++track) {
            const EngravingItem *item = segment->effective_element(track);
            if (!item) {
                continue;
            }
            const bool gap_rest = item->is_rest() && to_rest(item)->is_gap();
            // TODO: The fact that "merged" rests exists in both voices and are just graphically overlapped is a messy way of
            // doing it and way too fragile, because it means that any logic that may move one rest can break the "merging".
            // A more solid way of merging rests would be to *delete* the second voice rests, i.e. turn them into gap rests [M.S.].
            const bool has_merged_rest = item->is_rest() && !to_rest(item)->ldata()->merged_rests.empty();
            const bool invisible = item->is_chord() ? to_chord(item)->all_elements_invisible() : !item->visible();
            if (gap_rest || has_merged_rest || invisible) {
                for (voice_idx_t voice = 0; voice < ::engrave::score::voices; ++voice) {
                    interruption_points[voice].push_back(segment->rtick());
                    interruption_points[voice].push_back(segment->rtick() + to_chord_rest(item)->actual_ticks());
                }
                break;
            }
        }
    }

    auto interrupt_here = [&](const ChordRest *chord_rest) {
        Fraction cr_ticks = chord_rest->ticks();
        if (cr_ticks > Fraction(1, 8)) {
            return true;
        }

        BeamMode beam_mode_chord_rest = Groups::base_beam_mode(chord_rest);
        switch (beam_mode_chord_rest) {
            case BeamMode::BEGIN:
                // Beam certainly starts here
                return true;
            case BeamMode::BEGIN16:
            case BeamMode::BEGIN32:
            case BeamMode::MID:
            case BeamMode::END:
                // Beam certainly doesn not start here
                return false;
            default: break;
        }

        // If BeamMode is AUTO or NONE check measure beaming
        const Groups &groups = chord_rest->staff()->group(chord_rest->tick());
        BeamMode beam_mode_measure = groups.beam_mode(chord_rest->rtick().ticks(), chord_rest->duration_type().type());
        return beam_mode_measure == BeamMode::BEGIN;
    };

    // Compute voice-spefic interruptions
    for (voice_idx_t voice = 0; voice < ::engrave::score::voices; ++voice) {
        track_idx_t track = s_track + voice;
        for (const auto *segment : measure->segments_view(SegmentType::CHORD_REST)) {
            if (const ChordRest *this_cr = to_chord_rest(segment->effective_element(track))) {
                if (this_cr->is_rest()) {
                    const Segment *prev_segment = segment->prev_with_elements_on_track(track);
                    bool has_adjacent_rest = prev_segment && prev_segment->effective_element(track)->is_rest();
                    if (has_adjacent_rest) {
                        continue;
                    }
                }
                if (interrupt_here(this_cr)) {
                    interruption_points[voice].push_back(segment->rtick());
                }
            }
        }
    }

    for (voice_idx_t voice = 0; voice < ::engrave::score::voices; ++voice) {
        auto &points = interruption_points[voice];
        loia::sort(points.begin(), points.end());
        points.erase(loia::unique(points.begin(), points.end()), points.end());
    }

    return interruption_points;
}

void RestLayout::check_full_measure_rest_collisions(const System *system, LayoutContext &ctx) {
    for (staff_idx_t staff_idx = 0; staff_idx < ctx.dom().nstaves(); ++staff_idx) {
        for (const MeasureBase *mb : system->measures()) {
            if (!(mb->is_measure() && to_measure(mb)->rendered().has_voices(staff_idx))) {
                continue;
            }

            const Measure *measure = to_measure(mb);
            // Jianpu voice bands already keep the voices apart (ChordLayout::layout_voice_offsets).
            if (ctx.dom().staff(staff_idx)->is_jianpu_staff(measure->tick())) {
                continue;
            }
            const Rest *full_measure_rest = nullptr;

            const Segment *first_cr_seg = measure->first(SegmentType::CHORD_REST);
            IF_ASSERT_FAILED(first_cr_seg) { continue; }
            track_idx_t start_track = staff2track(staff_idx);
            track_idx_t end_track = start_track + ::engrave::score::voices;
            for (track_idx_t track = start_track; track < end_track; ++track) {
                const EngravingItem *item = first_cr_seg->effective_element(track);
                if (item && item->is_rest() && to_rest(item)->is_full_measure_rest()) {
                    full_measure_rest = to_rest(item);
                    break;
                }
            }

            if (!full_measure_rest) {
                continue;
            }

            double x_rest = full_measure_rest->page_pos().x() - system->page_pos().x();
            Shape rest_shape = full_measure_rest->shape().translate(PointF(x_rest, full_measure_rest->ldata()->pos().y()));

            Shape measure_shape;
            for (const auto *rendered : measure->rendered()) {
                const Segment &segment = *rendered;
                if (!segment.is_active()) {
                    continue;
                }
                double x_segment = segment.page_pos().x() - system->page_pos().x();
                measure_shape.add(segment.staff_shape(staff_idx).translated(PointF(x_segment, 0.0)));
            }
            measure_shape.remove_if([](const ShapeElement &shape_el) {
                const EngravingItem *shape_item = shape_el.item();
                return shape_item && ((shape_item->is_rest() && to_rest(shape_item)->is_full_measure_rest()) || shape_item->is_bar_line() ||
                                      shape_item->is_accidental() || shape_item->is_fermata());
            });

            if (measure_shape.size() == 0) {
                continue;
            }

            const double spatium = full_measure_rest->spatium();
            const double line_dist = full_measure_rest->staff()->line_distance(full_measure_rest->tick()) * spatium;
            if (line_dist <= 0.0 || !loia::is_finite(line_dist)) {
                continue;
            }
            const double min_horizontal_distance = 4 * spatium;
            const double min_vert_clearance = 0.75 * spatium;

            bool align_above = full_measure_rest->voice() == 0;
            double vertical_clearance = align_above ? rest_shape.vertical_clearance(measure_shape, min_horizontal_distance) :
                                                      measure_shape.vertical_clearance(rest_shape, min_horizontal_distance);

            if (vertical_clearance == loia::max_value<double>() || !loia::is_finite(vertical_clearance)) {
                continue;
            }
            if (vertical_clearance < min_vert_clearance) {
                double diff = min_vert_clearance - vertical_clearance;
                int step_moves = clamp_to_int(loia::ceil(diff / line_dist));
                double y_move = step_moves * line_dist;
                ctx.mut_ldata(full_measure_rest)->move_y(align_above ? -y_move : y_move);
                update_symbol(full_measure_rest, ctx.mut_ldata(full_measure_rest));
            }
        }
    }
}

void RestLayout::fill_shape(const Rest *item, Rest::LayoutData *ldata) {
    Shape shape(Shape::Type::COMPOSITE);

    if (!item->is_gap() && !item->should_not_be_drawn()) {
        shape.add(ChordLayout::chord_rest_shape(item));
        // Shape completion also visits rests skipped by the glyph layout pass.
        if (ldata->sym.has_value() && ldata->sym == SymId::NO_SYM && item->on_jianpu_staff()) {
            shape.add(ldata->jianpu_digit_box, item);
            // Lines hang off the rest horizontally but sit on the staff vertically.
            for (const ChordRest::JianpuDurationLineData &line : item->jianpu_duration_lines()) {
                shape.add(line.bbox.translated(line.pos - PointF(0.0, ldata->pos().y())), item, ElementType::JIANPU_DURATION_LINE, false,
                          line.visible);
            }
        } else if (ldata->sym.has_value()) {
            shape.add(item->sym_bbox(ldata->sym), item);
        }
        for (const NoteDotData &dot : item->dot_list()) {
            if (dot.add_to_skyline()) {
                shape.add(item->sym_bbox(SymId::AUGMENTATION_DOT).translated(dot.effective_pos()), item, ElementType::NOTEDOT, false,
                          dot.visible);
            }
        }
    }

    for (const EngravingItem *e : item->el()) {
        if (e->add_to_skyline()) {
            shape.add(e->shape().translate(e->pos()));
        }
    }

    ldata->set_shape(shape);
}

void RestLayout::fill_shape(const MMRest *item, MMRest::LayoutData *ldata, const LayoutConfiguration &conf) {
    Shape shape(Shape::Type::COMPOSITE);

    double v_stroke_height = conf.style_absolute(Sid::MM_REST_H_BAR_V_STROKE_HEIGHT);
    shape.add(RectF(0.0, -(v_stroke_height * .5), ldata->rest_width, v_stroke_height), item);
    if (item->show_number()) {
        shape.add(item->number_rect().translated(item->number_pos()), item);
    }

    ldata->set_shape(shape);
}

int RestLayout::compute_natural_line(int lines) {
    int line = (lines % 2) ? loia::floor(double(lines) / 2) : loia::ceil(double(lines) / 2);
    return line;
}

int RestLayout::compute_voice_offset(const Rest *item, Rest::LayoutData *ldata) {
    ldata->merged_rests.clear();
    const Segment *s = item->segment();
    const Measure *measure = item->measure();
    bool offset_voices =
        s && measure && (item->voice() > 0 || measure->rendered().has_voices(item->staff_idx(), item->tick(), item->actual_ticks()));
    if (offset_voices && item->voice() == 0) {
        // do not offset voice 1 rest if there exists a matching invisible rest in voice 2;
        const EngravingItem *e = s->effective_element(item->track() + 1);
        if (e && e->is_rest() && !e->visible() && !to_rest(e)->is_gap()) {
            const Rest *r = to_rest(e);
            if (r->global_ticks() == item->global_ticks()) {
                offset_voices = false;
            }
        }
    }

    if (offset_voices && item->voice() < 2) {
        // in slash notation voices 1 and 2 are not offset outside the staff
        // if the staff contains slash notation then only offset rests in voices 3 and 4
        track_idx_t base_track = item->staff_idx() * ::engrave::score::voices;
        for (voice_idx_t v = 0; v < ::engrave::score::voices; ++v) {
            const EngravingItem *e = s->effective_element(base_track + v);
            if (e && e->is_chord() && to_chord(e)->slash()) {
                offset_voices = false;
                break;
            }
        }
    }

    if (offset_voices && item->staff()->should_merge_matching_rests()) {
        // automatically merge matching rests if nothing in any other voice
        // this is not always the right thing to do do, but is useful in choral music
        // and can be enabled via a staff property
        bool match_found = false;
        track_idx_t base_track = item->staff_idx() * ::engrave::score::voices;
        for (voice_idx_t v = 0; v < ::engrave::score::voices; ++v) {
            if (v == item->voice()) {
                continue;
            }
            const EngravingItem *e = s->effective_element(base_track + v);
            // try to find match in any other voice
            if (e) {
                if (e->is_rest()) {
                    const Rest *r = to_rest(e);
                    if (r->global_ticks() == item->global_ticks() && r->duration_type() == item->duration_type()) {
                        match_found = true;
                        ldata->merged_rests.push_back(r);
                        continue;
                    }
                }
                // no match found; no sense looking for anything else
                match_found = false;
                break;
            }
        }
        if (match_found) {
            offset_voices = false;
        }
    }

    if (!offset_voices) {
        return 0;
    }

    bool up = item->voice() == 0 || item->voice() == 2;
    int up_sign = up ? -1 : 1;
    int voice_line_offset = item->style().style_b(Sid::MULTI_VOICE_REST_TWO_SPACE_OFFSET) ? 2 : 1;

    return voice_line_offset * up_sign;
}

int RestLayout::compute_whole_or_breve_rest_offset(const Rest *item, int voice_offset, int lines) {
    int line_move = 0;
    if (item->is_whole_rest()) {
        bool move_to_line_above =
            (lines > 5) || ((lines > 1 || voice_offset == -1 || voice_offset == 2) && !(voice_offset == -2 || voice_offset == 1));
        if (move_to_line_above) {
            line_move = -1;
        }
    } else if (item->is_breve_rest() && lines == 1) {
        line_move = 1;
    }

    return line_move;
}

void RestLayout::update_symbol(const Rest *item, Rest::LayoutData *ldata) {
    Fraction t = item->tick();
    const Staff *st = item->staff();
    if (st->is_jianpu_staff(t)) {
        return;
    }

    double line_distance = st->line_distance(t) * item->spatium();
    int lines = st->lines(t);

    double y = item->pos().y();
    int line = loia::floor(y / line_distance);

    ldata->sym = item->get_symbol(item->duration_type().type(), line, lines);
    fill_shape(item, ldata);
}
} // namespace engrave::score::rendering::score
