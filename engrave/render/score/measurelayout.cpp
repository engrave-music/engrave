module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"
#include "engrave/score/macros.h"

module engrave.render;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;
import engrave.score.editing;
import :items;
import :system;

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
using namespace engrave::score::rtti;
using namespace engrave::score::rendering::score;

//---------------------------------------------------------
//   layout2
//    called after layout of page
//---------------------------------------------------------

void MeasureLayout::layout2(const Measure *item, LayoutContext &ctx) {
    LOIA_DEBUG_ASSERT(item->system());
    LOIA_DEBUG_ASSERT(ctx.dom().nstaves() == item->mstaves().size());

    for (loia::usize staff_idx = 0; staff_idx < ctx.dom().nstaves(); ++staff_idx) {
        if (const Spacer *sp = item->vspacer_down(staff_idx)) {
            TLayout::layout_spacer(sp, ctx);
            double y = item->system()->staff(staff_idx)->y() + sp->staff_offset_y();
            ctx.mut_ldata(sp)->set_pos(item->spatium() * .5, y + sp->staff()->staff_height(item->tick()));
        }
        if (const Spacer *sp = item->vspacer_up(staff_idx)) {
            TLayout::layout_spacer(sp, ctx);
            double y = item->system()->staff(staff_idx)->y() + sp->staff_offset_y();
            ctx.mut_ldata(sp)->set_pos(item->spatium() * .5, y - sp->absolute_gap());
        }
    }

    TLayout::layout_base_measure_base(item, ctx.mut_ldata(item), ctx);

    //---------------------------------------------------
    //    layout cross-staff ties
    //---------------------------------------------------

    auto layout_cross_staff_ties = [](const Chord *chord, const Measure *item, const Fraction &stick, LayoutContext &ctx) -> void {
        for (const Note *note : chord->notes()) {
            const Tie *tie_for = note->tie_for();
            const Tie *tie_back = note->tie_back();
            const LaissezVib *lv = note->laissez_vib();
            if (lv && lv->is_cross_staff()) {
                SlurTieLayout::layout_laissez_vib_chord(chord, ctx);
            }
            if (tie_for && !lv && tie_for->is_cross_staff()) {
                SlurTieLayout::layout_tie_for(tie_for, item->system(), ctx);
            }
            if (tie_back && tie_back->tick() < stick && tie_back->is_cross_staff()) {
                SlurTieLayout::layout_tie_back(tie_back, item->system(), ctx);
            }
        }
    };

    const Fraction stick = item->system()->measures().front()->tick();
    const loia::usize tracks = ctx.dom().ntracks();
    static const SegmentType st{SegmentType::CHORD_REST};
    for (track_idx_t track = 0; track < tracks; ++track) {
        if (!ctx.dom().staff(track2staff(track))->layout_show()) {
            track += ::engrave::score::voices - 1;
            continue;
        }
        for (const auto *seg : item->segments_view(st)) {
            const EngravingItem *element = seg->effective_element(track);
            if (!element || !element->is_chord()) {
                continue;
            }
            const Chord *chord = to_chord(element);
            layout_cross_staff_ties(chord, item, stick, ctx);

            for (const Chord *grace_chord : chord->grace_notes()) {
                layout_cross_staff_ties(grace_chord, item, stick, ctx);
            }
        }
    }
}

void MeasureLayout::move_to_next_measure(LayoutContext &ctx) {
    LayoutState &state = ctx.mut_state();

    state.set_prev_measure(state.cur_measure());
    state.set_cur_measure(state.next_measure());
    if (!state.cur_measure()) {
        state.set_next_measure(ctx.conf().is_show_v_box() ? ctx.dom().score()->first() : ctx.dom().score()->first_measure());
    } else {
        const MeasureBase *m = ctx.conf().is_show_v_box() ? state.cur_measure()->next() : state.cur_measure()->next_measure();
        state.set_next_measure(m);
    }
}

void MeasureLayout::layout_measure(const MeasureBase *current_mb, LayoutContext &ctx) {
    if (!current_mb || !current_mb->is_measure()) {
        return;
    }

    const Measure *measure = to_measure(current_mb);

    if (!measure->ldata()->need_layout()) {
        return;
    }

    if (ctx.conf().is_linear_mode() && (measure->tick() < ctx.state().start_tick() || measure->tick() > ctx.state().end_tick())) {
        return;
    }

    if (ctx.dom().all_staves_invisible()) {
        return;
    }

    ctx.mut_ldata(measure)->set_need_layout(false);

    // Semantic repairs have run at the score layout boundary.
    for (const Segment &segment : measure->segments()) {
        for (const EngravingItem *item : segment.effective_elements()) {
            if (item && item->is_chord() && item->staff()->layout_show())
                ChordLayout::layout_note_lines(ctx.mut_layout_data(), to_chord(item));
        }
    }
    ModifyDom::create_stems(measure, ctx);
    if (measure->is_mm_rest()) ModifyDom::sort_measure_segments(measure, ctx);
    measure->rebuild_rendered_segments(ctx.mut_layout_data());
    // --------------------
    //
    // calculate accidentals and note lines,
    // create stem and set stem direction
    //

    const DomAccessor &dom = ctx.dom();
    const LayoutConfiguration &conf = ctx.conf();

    for (loia::usize staff_idx = 0; staff_idx < dom.nstaves(); ++staff_idx) {
        const Staff *staff = dom.staff(staff_idx);

        track_idx_t start_track = staff_idx * ::engrave::score::voices;
        track_idx_t end_track = start_track + ::engrave::score::voices;

        for (const auto *rendered : measure->rendered()) {
            const Segment &segment = *rendered;
            if (!staff->layout_show() && !segment.is_type(SegmentType::TIME_SIG_TYPES)) {
                continue;
            }

            SegmentLayout::layout_measure_independent_elements(segment, start_track, ctx);

            if (!segment.is_just_type(SegmentType::CHORD_REST)) {
                continue;
            }

            //! NOTE Maybe it makes sense to group these methods by chord

            SegmentLayout::set_chord_mag(staff, segment, start_track, end_track, conf);

            SegmentLayout::layout_chord_drumset(staff, segment, start_track, end_track, conf);

            SegmentLayout::compute_chords_up(segment, start_track, end_track, ctx);

            SegmentLayout::layout_chords_stem(segment, start_track, end_track, ctx);
        }
    }

    BeamLayout::create_beams(ctx, measure);

    /* HACK: The real beam layout is computed at much later stage (you can't do the beams until you know
     * horizontal spacing). However, horizontal spacing needs to know stems extensions to avoid collision
     * with stems, and stems extensions depend on beams. Solution: we compute dummy beams here, *before*
     * horizontal spacing. It is pointless for the beams themselves, but it *does* correctly extend the
     * stems, thus allowing to compute horizontal spacing correctly. (M.S.) */
    for (const Segment &s : measure->segments()) {
        if (!s.is_chord_rest_type()) {
            continue;
        }
        for (const EngravingItem *item : s.effective_elements()) {
            if (!item || !item->is_chord_rest()) {
                continue;
            }
            if (const Staff *staff = ctx.dom().staff(item->v_staff_idx()); staff && staff->layout_show()) {
                BeamLayout::layout_non_cross_beams(to_chord_rest(item), ctx);
            }
        }
    }

    for (staff_idx_t staff_idx = 0; staff_idx < ctx.dom().nstaves(); ++staff_idx) {
        const Staff *staff = ctx.dom().staff(staff_idx);
        if (!staff->layout_show()) {
            continue;
        }

        for (const Segment &segment : measure->segments()) {
            if (segment.is_chord_rest_type()) {
                ChordLayout::layout_chords1(ctx, &segment, staff_idx);
                RestLayout::resolve_vertical_rest_conflicts(ctx, &segment, staff_idx);
                for (voice_idx_t voice = 0; voice < ::engrave::score::voices; ++voice) {
                    const ChordRest *cr = to_chord_rest(segment.effective_element(staff_idx * ::engrave::score::voices + voice));
                    if (cr) {
                        for (const Lyrics *l : cr->lyrics()) {
                            if (l) {
                                TLayout::layout_lyrics(l, ctx);
                            }
                        }
                    }
                }
            }
        }
    }

    for (const auto *rendered : measure->rendered()) {
        const Segment &segment = *rendered;
        if (segment.is_breath_type()) {
            for (const EngravingItem *e : segment.effective_elements()) {
                if (e && e->is_breath()) {
                    TLayout::layout_item(e, ctx);
                }
            }
        } else if (segment.is_chord_rest_type()) {
            ChordBracketLayout::layout_segment(&segment, ctx);
            for (const EngravingItem *e : segment.effective_annotations()) {
                if (e->is_symbol() || e->is_harmony() || e->is_fret_diagram()) {
                    TLayout::layout_item(e, ctx);
                }
            }
        }
    }

    const Segment *seg = measure->rendered().find_segment_r(SegmentType::START_REPEAT_BAR_LINE, Fraction(0, 1));
    if (measure->repeat_start()) {
        if (!seg) {
            seg = measure->get_rendered_segment_r(SegmentType::START_REPEAT_BAR_LINE, Fraction(0, 1), ctx.mut_layout_data());
        }
        seg->set_enabled(true, ctx.mut_layout_data());
        bar_lines_set_span(seg, ctx); // this also creates necessary barlines
        for (loia::usize staff_idx = 0; staff_idx < ctx.dom().nstaves(); ++staff_idx) {
            const track_idx_t track = staff_idx * ::engrave::score::voices;
            const BarLine *b = to_bar_line(seg->effective_element(track));
            if (b) {
                auto *b_ldata = ctx.mut_ldata(b);
                if (seg->owns_generated(b)) {
                    if (auto *gen_b = to_bar_line(seg->find_generated_mut(track, ctx.mut_layout_data()))) {
                        gen_b->set_bar_line_type(BarLineType::START_REPEAT);
                    }
                    b_ldata->bar_line_type.reset();
                } else {
                    b_ldata->bar_line_type = BarLineType::START_REPEAT;
                }
                TLayout::layout_bar_line(b, b_ldata, ctx);
            }
        }
    } else if (seg) {
        seg->set_enabled(false, ctx.mut_layout_data());
    }

    for (const auto *rendered : measure->rendered()) {
        const Segment &s = *rendered;
        if (s.is_end_bar_line_type()) {
            continue;
        }
        s.create_shapes(ctx.mut_layout_data());
    }

    // The active sequence depends on the visibility calculated by create_shapes().
    measure->compute_rendered_ticks(ctx.mut_layout_data());
}

void MeasureLayout::update_grace_notes(const Measure *measure, LayoutContext &ctx) {
    // Attachments are pass-local, but staff shapes survive the context. Rebuild
    // base shapes even when a previous pass has already cleared its borrows.
    for (const auto *rendered : measure->rendered()) {
        const Segment &segment = *rendered;
        for (track_idx_t track = 0; track < ctx.dom().ntracks(); ++track) {
            if (segment.pre_appended_item(track)) {
                segment.clear_pre_appended(track, ctx.mut_layout_data());
            }
        }
        segment.create_shapes(ctx.mut_layout_data());
    }

    // Append grace notes to appropriate segment
    for (const Segment &s : measure->segments()) {
        if (!s.is_chord_rest_type()) {
            continue;
        }
        for (const EngravingItem *el : s.effective_elements()) {
            if (el && el->is_chord() && !to_chord(el)->grace_notes().empty()) {
                ChordLayout::append_grace_notes(to_chord(el), ctx);
            }
        }
    }

    // Layout grace note groups
    for (const auto *rendered : measure->rendered()) {
        const Segment &s = *rendered;
        for (track_idx_t track = 0; track < ctx.dom().ntracks(); ++track) {
            if (GraceNotesGroup *gng = s.pre_appended_item(track)) {
                TLayout::layout_grace_notes_group(gng, ctx);
                gng->add_to_shape(ctx.mut_layout_data());
            }
        }
    }
}

void MeasureLayout::get_next_measure(LayoutContext &ctx) {

    move_to_next_measure(ctx);

    const auto *current = ctx.state().cur_measure();
    if (!current || !current->is_measure()) return;

    // Normalization has already set the source timeline and measure numbers.
    // The layout cursor can advance over a generated multi-measure rest.
    MMRestLayout::create_multi_measure_rests_if_need(to_measure(current), ctx);
    const auto *display = to_measure(ctx.state().cur_measure());
    ctx.mut_state().set_tick(display->end_tick());
    ctx.mut_ldata(display)->set_need_layout(true);
}

/****************************************************************
 * computePreSpacingItems
 * Computes information that is needed before horizontal spacing.
 * Caution: assumes that the system is known! (which is why we
 * cannot compute this stuff in LayoutMeasure::getNextMeasure().)
 * **************************************************************/
void MeasureLayout::compute_pre_spacing_items(const Measure *m, LayoutContext &ctx) {
    // Compute chord properties
    bool is_first_chord_in_measure = true;
    ChordLayout::clear_line_attach_points(m, ctx.mut_layout_data());
    for (const Segment &seg : m->segments()) {
        if (!seg.is_chord_rest_type()) {
            continue;
        }
        for (const EngravingItem *e : seg.effective_elements()) {
            if (!e || !e->is_chord()) {
                continue;
            }
            const Chord *chord = to_chord(e);
            const Staff *staff = chord->staff();
            if (staff && !staff->layout_show()) {
                continue;
            }

            ChordLayout::update_line_attach_points(chord, is_first_chord_in_measure, ctx);
            for (const Chord *gn : chord->grace_notes()) {
                ChordLayout::update_line_attach_points(gn, false, ctx);
            }
            if (chord->arpeggio()) {
                ArpeggioLayout::clear_accidentals(chord->arpeggio(), ctx);
            }

            ChordLayout::layout_articulations(chord, ctx);
            ChordLayout::check_start_end_slurs(chord, ctx);
            ChordLayout::layout_articulations2(chord, ctx);
            chord->compute_kerning_exceptions(ctx.mut_layout_data());
        }

        for (const EngravingItem *annotation : seg.effective_annotations()) {
            if (annotation->is_fermata()) {
                TLayout::layout_item(annotation, ctx);
            }
        }

        ChordBracketLayout::layout_segment(&seg, ctx);
        seg.create_shapes(ctx.mut_layout_data());
        is_first_chord_in_measure = false;
    }
}

void MeasureLayout::layout_staff_lines(const Measure *m, LayoutContext &ctx) {
    auto &staff_lines = ctx.mut_ldata(m)->staff_lines;
    const loia::usize nstaves = m->mstaves().size();
    staff_lines.resize(nstaves);
    for (staff_idx_t staff_idx = 0; staff_idx < nstaves; ++staff_idx) {
        if (m->is_cutaway_clef(staff_idx) && (ctx.dom().staff(staff_idx)->cutaway() || !m->visible(staff_idx))) {
            // draw short staff lines for a courtesy clef on a hidden measure
            const Segment *clef_seg = m->rendered().find_segment_r(SegmentType::CLEF, m->ticks());
            double staff_mag = ctx.dom().staff(staff_idx)->staff_mag(m->tick());
            double partial_width = clef_seg ? m->width() - clef_seg->x() + clef_seg->min_left() +
                                                  ctx.conf().style_absolute(Sid::CLEF_LEFT_MARGIN) * staff_mag :
                                              0.0;
            layout_partial_width(m, staff_idx, staff_lines[staff_idx], ctx, m->width(), partial_width / (m->spatium() * staff_mag), true);
        } else {
            // normal staff lines
            TLayout::layout_staff_lines(m, staff_idx, staff_lines[staff_idx], ctx);
        }
    }
}

void MeasureLayout::layout_play_count_text(const Measure *m, LayoutContext &ctx) {
    if (!m->repeat_end()) {
        return;
    }

    const Score *score = m->score();
    const loia::Vec<MStaff> &measure_staves = m->mstaves();

    for (staff_idx_t staff_idx = 0; staff_idx < score->nstaves(); ++staff_idx) {
        if (staff_idx >= measure_staves.size()) {
            break;
        }
        track_idx_t track = staff2track(staff_idx);

        const Segment *end_bar_seg = m->rendered().last(SegmentType::BAR_LINE_TYPES);
        const PlayCountText *play_count =
            end_bar_seg ? to_play_count_text(end_bar_seg->find_annotation(ElementType::PLAY_COUNT_TEXT, track, track)) : nullptr;
        if (!play_count) {
            continue;
        }

        StyledText text;
        const int repeat_count = m->repeat_count();
        loia::String default_text = engrave::base::text_ops::arg(
            TConv::translated_user_name(ctx.conf().style_v(Sid::REPEAT_PLAY_COUNT_PRESET).value<RepeatPlayCountPreset>()), repeat_count);

        switch (play_count->play_count_text_setting()) {
            case AutoCustomHide::AUTO: text = StyledText(default_text.view()); break;
            case AutoCustomHide::CUSTOM:
                text = play_count->play_count_custom_text();
                if (text.empty()) {
                    text = StyledText(default_text.view());
                }
                break;
            case AutoCustomHide::HIDE: ctx.mut_ldata(play_count)->set_is_skip_draw(true); break;
        }

        play_count->create_blocks(ctx.mut_ldata(play_count), false, &text);
    }
}

void MeasureLayout::layout_measure_number(const Measure *m, LayoutContext &ctx) {
    auto &numbers = ctx.mut_ldata(m)->generated_numbers;
    const auto count = loia::min(m->score()->nstaves(), m->mstaves().size());
    for (loia::usize i = count; i < numbers.size(); ++i) delete numbers[i];
    if (numbers.size() > count) numbers.resize(count);
    for (staff_idx_t idx = 0; idx < count; ++idx) {
        const MeasureNumber *number = m->measure_number(idx);
        const bool show = m->show_measure_number_on_staff(idx);
        if (number || !show) {
            if (idx < numbers.size()) delete loia::exchange(numbers[idx], nullptr);
            if (!show) continue;
        } else {
            if (idx >= numbers.size()) numbers.resize(count, nullptr);
            if (!numbers[idx]) {
                MeasureNumber *mn = nullptr;
                {
                    ScopedLayoutAllocation allocation(ctx.mut_layout_data());
                    mn = Factory::create_measure_number(ctx.mut_layout_data().layout_dummy());
                }
                mn->set_track(staff2track(idx));
                mn->set_generated(true);
                m->add_generated_number(mn, idx, ctx.mut_layout_data());
                number = mn;
            } else {
                number = numbers[idx];
            }
        }
        TLayout::layout_measure_number(number, ctx.mut_ldata(number), ctx);
    }
}

MeasureLayout::MeasureStartEndPos MeasureLayout::get_measure_start_end_pos(const Measure *measure, const Segment *first_cr_seg,
                                                                           const staff_idx_t staff_idx, const bool needs_header_exception,
                                                                           const bool modern_mm_rest, const LayoutContext &ctx) {
    if (!measure || !first_cr_seg) {
        return MeasureStartEndPos(0.0, 0.0);
    }

    const auto view = measure->rendered();
    const Segment *s2 = nullptr;
    for (const auto *candidate : view.after(*first_cr_seg)) {
        if (!candidate->is_active()) continue;
        if (modern_mm_rest && !candidate->is_chord_rest_type() && !candidate->is_breath_type() &&
            candidate->effective_element(staff_idx * ::engrave::score::voices)) {
            s2 = candidate;
            break;
        }

        if (!modern_mm_rest &&
            (candidate->is_clef_repeat_announce_type() ||
             (candidate->is_time_sig_repeat_announce_type() && !candidate->has_time_sig_above_staves()) ||
             candidate->is_key_sig_repeat_announce_type() || candidate->is_end_bar_line_type()) &&
            candidate->effective_element(staff_idx * ::engrave::score::voices)) {
            s2 = candidate;
            break;
        }
    }

    double x1 = 0.0;
    for (const auto *s1 : view.before(*first_cr_seg)) {
        if (s1->is_active() && !s1->has_time_sig_above_staves() && !s1->all_elements_invisible()) {
            x1 = loia::max(x1, s1->x() + s1->min_right());
            if (s1->is_courtesy_segment()) {
                break;
            }
        }
    }

    double x2 = s2 ? s2->x() - s2->min_left() : measure->width();

    const auto *prev = view.before(*first_cr_seg).first();
    bool header_exception = measure->header() && prev && !prev->is_start_repeat_bar_line_type() && needs_header_exception;
    if (header_exception) { //needs this exception on header bar
        // Set x1 to the imaginary barline located the minimum barline->note distance to the left of the rest's segment
        x1 = first_cr_seg->x() - ctx.conf().style_absolute(Sid::BAR_NOTE_DISTANCE);
    }

    return MeasureStartEndPos(x1, x2);
}

//-----------------------------------------------------------------------------
//  layoutMeasureElements()
//  lays out all the element of a measure
//  LEGACY: this method used to be called stretchMeasure() and was used to
//  distribute the remaining space at the end of a system. That task is now
//  performed elsewhere and only the layout tasks are kept.
//-----------------------------------------------------------------------------

void MeasureLayout::layout_measure_elements(const Measure *m, LayoutContext &ctx) {
    //---------------------------------------------------
    //    layout individual elements
    //---------------------------------------------------

    for (const auto *rendered : m->rendered()) {
        const Segment &s = *rendered;
        if (!s.enabled()) {
            continue;
        }

        // After the rest of the spacing is calculated we position grace-notes-after.
        ChordLayout::reposition_grace_notes_after(&s, ctx.dom().ntracks(), ctx);

        for (const EngravingItem *e : s.effective_elements()) {
            if (!e) {
                continue;
            }
            staff_idx_t staff_idx = e->staff_idx();
            bool modern_mm_rest = e->is_mm_rest() && !to_mm_rest(e)->is_old_style();
            if ((e->is_rest() && to_rest(e)->is_full_measure_rest()) || e->is_mm_rest() || e->is_measure_repeat()) {
                //
                // element has to be centered in free space
                //    x1 - left measure position of free space
                //    x2 - right measure position of free space

                const MeasureStartEndPos measure_start_end =
                    get_measure_start_end_pos(m, &s, staff_idx, e->is_mm_rest(), modern_mm_rest, ctx);

                const double x1 = measure_start_end.x1;
                const double x2 = measure_start_end.x2;

                if (e->is_mm_rest()) {
                    const MMRest *mmrest = to_mm_rest(e);
                    // center multimeasure rest
                    double d = ctx.conf().style_absolute(Sid::MULTI_MEASURE_REST_MARGIN);
                    double w = x2 - x1 - 2 * d;
                    MMRest::LayoutData *mmrest_ld = ctx.mut_ldata(mmrest);
                    mmrest_ld->rest_width = w;
                    TLayout::layout_mm_rest(mmrest, ctx.mut_ldata(mmrest), ctx);
                    mmrest_ld->set_pos_x(x1 - s.x() + d);
                } else if (e->is_measure_repeat() && !(to_measure_repeat(e)->num_measures() % 2)) {
                    // two- or four-measure repeat, center on following barline
                    double measure_width = x2 - s.x() + .5 * (m->style_p(Sid::BAR_WIDTH));
                    ctx.mut_ldata(e)->set_pos_x(measure_width - .5 * e->width());
                    if (to_measure_repeat(e)->num_measures() == 4 && ctx.conf().style_b(Sid::FOUR_MEASURE_REPEAT_SHOW_EXTENDERS)) {
                        TLayout::layout_measure_repeat_extender(to_measure_repeat(e), ctx.mut_ldata(to_measure_repeat(e)), ctx);
                    }
                } else {
                    // full measure rest or one-measure repeat, center within this measure
                    TLayout::layout_item(e, ctx);
                    Shape sh = e->ldata()->shape();
                    auto sh_el = sh.find_first(ElementType::REST);
                    //! HACK Previously, bbox of rest was used here
                    //! Now we are using a shape, and in the shape we need to find the part related to rest
                    //! But in some cases, the information about what the ShapeElement belongs to will disappear at the moment (item is null),
                    //! in this case, let's just take the first element, it currently corresponds to the rest
                    if (!sh_el) {
                        sh_el = sh.get_first();
                    }
                    if (sh_el) {
                        ctx.mut_ldata(e)->set_pos_x((x2 - x1 - sh_el->width()) * .5 + x1 - s.x() - sh_el->x());
                    }
                }
                s.create_shape(staff_idx, ctx.mut_layout_data()); // DEBUG
            } else if (e->is_rest()) {
                ctx.mut_ldata(e)->set_pos_x(0);
            } else if (e->is_chord()) {
                const Chord *c = to_chord(e);
                if (c->tremolo_single_chord()) {
                    TremoloLayout::layout(c->tremolo_single_chord(), ctx);
                }

                if (c->tremolo_two_chord()) {
                    const TremoloTwoChord *tr = c->tremolo_two_chord();
                    const Chord *c1 = tr->chord1();
                    const Chord *c2 = tr->chord2();
                    if (c1 && !c1->staff_move() && c2 && !c2->staff_move()) {
                        TremoloLayout::layout(tr, ctx);
                    }
                }

                for (const Chord *g : c->grace_notes()) {
                    if (g->tremolo_single_chord()) {
                        TremoloLayout::layout(g->tremolo_single_chord(), ctx);
                    }

                    if (g->tremolo_two_chord()) {
                        const TremoloTwoChord *tr = g->tremolo_two_chord();
                        const Chord *gc1 = tr->chord1();
                        const Chord *gc2 = tr->chord2();
                        if (gc1 && !gc1->staff_move() && gc2 && !gc2->staff_move()) {
                            TremoloLayout::layout(tr, ctx);
                        }
                    }
                }
            } else if (e->is_bar_line()) {
                ctx.mut_ldata(e)->set_pos_y(0.0);
                // for end barlines, x position was set in createEndBarLines
                if (s.segment_type() != SegmentType::END_BAR_LINE) {
                    ctx.mut_ldata(e)->set_pos_x(0.0);
                }
            }
        }
    }
}

void MeasureLayout::bar_lines_set_span(const Segment *seg, LayoutContext &ctx) {
    int track = 0;
    for (const Staff *staff : ctx.dom().staves()) {
        const BarLine *bl = to_bar_line(seg->effective_element(track)); // get existing bar line for this staff, if any
        if (bl) {
            if (bl->generated()) {
                auto *bl_ldata = ctx.mut_ldata(bl);
                if (seg->owns_generated(bl)) {
                    if (auto *gen_bl = to_bar_line(seg->find_generated_mut(track, ctx.mut_layout_data()))) {
                        gen_bl->set_span_staff(staff->bar_line_span());
                        gen_bl->set_span_from(staff->bar_line_from());
                        gen_bl->set_span_to(staff->bar_line_to());
                    }
                    bl_ldata->span_staff.reset();
                    bl_ldata->span_from.reset();
                    bl_ldata->span_to.reset();
                } else {
                    bl_ldata->span_staff = staff->bar_line_span();
                    bl_ldata->span_from = staff->bar_line_from();
                    bl_ldata->span_to = staff->bar_line_to();
                }
            }
        } else {
            BarLine *gen_bl = nullptr;
            {
                ScopedLayoutAllocation layout_alloc(ctx.mut_layout_data());
                gen_bl = Factory::create_bar_line(ctx.mut_layout_data().layout_dummy());
            }
            gen_bl->set_track(track);
            gen_bl->set_generated(true);
            gen_bl->set_span_staff(staff->bar_line_span());
            gen_bl->set_span_from(staff->bar_line_from());
            gen_bl->set_span_to(staff->bar_line_to());
            seg->add_generated(gen_bl, ctx.mut_layout_data());
            TLayout::layout_bar_line(gen_bl, ctx.mut_ldata(gen_bl), ctx);
        }
        track += ::engrave::score::voices;
    }
}

//---------------------------------------------------------
//   createEndBarLines
//    actually creates or modifies barlines
//    return the width change for measure
//---------------------------------------------------------

void MeasureLayout::create_end_bar_lines(const Measure *m, bool is_last_measure_in_system, LayoutContext &ctx) {
    const loia::usize nstaves = ctx.dom().nstaves();
    const Segment *barline_seg = m->rendered().find_segment_r(SegmentType::END_BAR_LINE, m->ticks());
    const Measure *next_measure = m->next_measure();
    double barline_width = 0.0;
    bool section_break_hide_courtesy = false;
    if (const LayoutBreak *section_break_element = m->section_break_element()) {
        section_break_hide_courtesy = !section_break_element->show_courtesy();
    }

    m->set_has_courtesy_key_sig(false, ctx.mut_layout_data());
    //  Set flag "hasCourtesyKeySig" if this measure needs a courtesy key sig.
    //  This flag is later used to set a double end bar line and to actually
    //  create the courtesy key sig.

    bool has_key_sig = false;
    bool has_time_sig = false;
    bool has_courtesy_time_sig = false;
    if (next_measure && !section_break_hide_courtesy) {
        //  Don't change barlines at the end of a section break,
        //  and don't create courtesy key/time signatures.
        const bool show_courtesy_key_sig = (is_last_measure_in_system && ctx.conf().style_b(Sid::GEN_COURTESY_KEYSIG)) ||
                                           (m->repeat_jump() && ctx.conf().style_b(Sid::SHOW_COURTESIES_OTHER_JUMPS));

        Fraction tick = m->end_tick();
        for (staff_idx_t staff_idx = 0; staff_idx < nstaves; ++staff_idx) {
            const Staff *staff = ctx.dom().staff(staff_idx);
            const KeySigEvent key1 = staff->rendered_key_sig_event(tick - Fraction::eps());
            const KeySigEvent key2 = staff->rendered_key_sig_event(tick);
            if (key1 == key2) {
                continue;
            }
            // locate a key sig. in next measure and, if found,
            // check if it has court. sig turned off
            const Segment *key_sig_seg = next_measure->find_segment(SegmentType::KEY_SIG, tick);
            if (key_sig_seg) {
                has_key_sig = true;
                const KeySig *key_sig = to_key_sig(key_sig_seg->element(staff_idx * ::engrave::score::voices));
                if (key_sig && !key_sig->show_courtesy()) {
                    continue;
                }
            }
            if (show_courtesy_key_sig) {
                m->set_has_courtesy_key_sig(true, ctx.mut_layout_data());
            }
            break;
        }

        bool show_courtesy_time_sig = (is_last_measure_in_system && ctx.conf().style_b(Sid::GEN_COURTESY_TIMESIG)) ||
                                      (m->repeat_jump() && ctx.conf().style_b(Sid::SHOW_COURTESIES_OTHER_JUMPS));

        const Segment *time_sig_seg = next_measure->find_segment_r(SegmentType::TIME_SIG, Fraction(0, 1));
        if (time_sig_seg) {
            for (track_idx_t track = 0; track < nstaves * ::engrave::score::voices; track += ::engrave::score::voices) {
                const TimeSig *time_sig = to_time_sig(time_sig_seg->element(track));
                if (!time_sig) {
                    continue;
                }
                has_time_sig = true;
                if (time_sig->show_courtesy_sig() && show_courtesy_time_sig) {
                    has_courtesy_time_sig = true;
                }
                break;
            }
        }
    }

    bool next_meas_repeat =
        next_measure && next_measure->repeat_start() && !m->repeat_end() && !is_last_measure_in_system && m->next() == next_measure;

    bool barline_before_repeat_sigs = ctx.conf().style_b(Sid::BARLINE_BEFORE_SIG_CHANGE) && (has_time_sig || has_key_sig);

    if (next_meas_repeat && !barline_before_repeat_sigs) {
        // we may skip barline at end of a measure immediately before a start repeat:
        // next measure is repeat start, this measure is not a repeat end,
        // this is not last measure of system, no intervening frame
        if (!barline_seg) {
            return;
        }
        barline_seg->set_enabled(false, ctx.mut_layout_data());
    } else {
        BarLineType bl_type = next_measure ? BarLineType::NORMAL : BarLineType::END;
        if (!barline_seg) {
            barline_seg = m->get_rendered_segment_r(SegmentType::END_BAR_LINE, m->ticks(), ctx.mut_layout_data());
        }
        barline_seg->set_enabled(true, ctx.mut_layout_data());

        const bool is_repeat_sig_barline = ctx.conf().style_b(Sid::BARLINE_BEFORE_SIG_CHANGE) && next_meas_repeat;

        const int key_sig_barline_mode = ctx.conf().style_i(Sid::KEY_SIG_COURTESY_BARLINE_MODE);
        const bool before_ks_courtesy =
            key_sig_barline_mode == int(CourtesyBarlineMode::DOUBLE_BEFORE_COURTESY) && m->has_courtesy_key_sig();
        const bool always_double_ks = key_sig_barline_mode == int(CourtesyBarlineMode::ALWAYS_DOUBLE) && has_key_sig;
        const bool before_repeat_ks = is_repeat_sig_barline && has_key_sig && ctx.conf().style_b(Sid::DOUBLE_BARLINE_BEFORE_KEY_SIG);
        if (before_ks_courtesy || always_double_ks || before_repeat_ks) {
            bl_type = BarLineType::DOUBLE;
        }

        const int time_sig_barline_mode = ctx.conf().style_i(Sid::TIME_SIG_COURTESY_BARLINE_MODE);
        const bool before_ts_courtesy = time_sig_barline_mode == int(CourtesyBarlineMode::DOUBLE_BEFORE_COURTESY) && has_courtesy_time_sig;
        const bool always_double_ts = time_sig_barline_mode == int(CourtesyBarlineMode::ALWAYS_DOUBLE) && has_time_sig;
        const bool before_repeat_ts = is_repeat_sig_barline && has_time_sig && ctx.conf().style_b(Sid::DOUBLE_BARLINE_BEFORE_TIME_SIG);

        if (before_ts_courtesy || always_double_ts || before_repeat_ts) {
            bl_type = BarLineType::DOUBLE;
        }

        bool force = false;
        if (m->repeat_end()) {
            bl_type = BarLineType::END_REPEAT;
            force = true;
        }

        for (staff_idx_t staff_idx = 0; staff_idx < nstaves; ++staff_idx) {
            track_idx_t track = staff_idx * ::engrave::score::voices;
            const BarLine *bar_line = to_bar_line(barline_seg->effective_element(track));
            const Staff *staff = ctx.dom().staff(staff_idx);
            if (!bar_line) {
                BarLine *gen_bl = nullptr;
                {
                    ScopedLayoutAllocation layout_alloc(ctx.mut_layout_data());
                    gen_bl = Factory::create_bar_line(ctx.mut_layout_data().layout_dummy());
                }
                gen_bl->set_track(track);
                gen_bl->set_generated(true);
                gen_bl->set_span_staff(staff->bar_line_span());
                gen_bl->set_span_from(staff->bar_line_from());
                gen_bl->set_span_to(staff->bar_line_to());
                gen_bl->set_bar_line_type(bl_type);
                barline_seg->add_generated(gen_bl, ctx.mut_layout_data());
                bar_line = gen_bl;
            } else {
                auto *bl_ldata = ctx.mut_ldata(bar_line);
                bl_ldata->bar_line_type.reset();
                bl_ldata->span_staff.reset();
                bl_ldata->span_from.reset();
                bl_ldata->span_to.reset();
                // do not change bar line type if bar line is user modified
                // and its not a repeat start/end barline (forced)

                if (bar_line->generated()) {
                    if (barline_seg->owns_generated(bar_line)) {
                        if (auto *gen_bl = to_bar_line(barline_seg->find_generated_mut(track, ctx.mut_layout_data()))) {
                            gen_bl->set_span_staff(staff->bar_line_span());
                            gen_bl->set_span_from(staff->bar_line_from());
                            gen_bl->set_span_to(staff->bar_line_to());
                            gen_bl->set_bar_line_type(bl_type);
                        }
                    } else {
                        bl_ldata->span_staff = staff->bar_line_span();
                        bl_ldata->span_from = staff->bar_line_from();
                        bl_ldata->span_to = staff->bar_line_to();
                        bl_ldata->bar_line_type = bl_type;
                    }
                } else if (bar_line->display_bar_line_type() != bl_type && force) {
                    bl_ldata->bar_line_type = bl_type;
                }
            }

            TLayout::layout_bar_line(bar_line, ctx.mut_ldata(bar_line), ctx);
            barline_width = loia::max(barline_width, bar_line->width());
        }
        // right align within segment
        for (staff_idx_t staff_idx = 0; staff_idx < nstaves; ++staff_idx) {
            track_idx_t track = staff_idx * ::engrave::score::voices;
            const BarLine *bar_line = to_bar_line(barline_seg->effective_element(track));
            if (!bar_line) {
                continue;
            }
            ctx.mut_ldata(bar_line)->move_x(barline_width - bar_line->width());
        }
        barline_seg->create_shapes(ctx.mut_layout_data());
    }

    set_clef_seg_visibility(m, is_last_measure_in_system, ctx);
}

void MeasureLayout::set_clef_seg_visibility(const Measure *m, bool is_last_measure_in_system, LayoutContext &ctx) {
    const loia::usize nstaves = ctx.dom().nstaves();
    bool section_break_hide_courtesy = false;
    if (const LayoutBreak *section_break_element = m->section_break_element()) {
        section_break_hide_courtesy = !section_break_element->show_courtesy();
    }
    const Measure *next_measure = m->next_measure();

    const Segment *clef_seg = m->rendered().find_segment_r(SegmentType::CLEF, m->ticks());
    if (!clef_seg && next_measure) {
        clef_seg = next_measure->rendered().find_segment_r(SegmentType::CLEF, Fraction(0, 1));
    }

    if (!clef_seg) {
        return;
    }

    bool visible_clef = false;
    bool clef_found = false;
    for (staff_idx_t staff_idx = 0; staff_idx < nstaves; ++staff_idx) {
        if (!ctx.dom().staff(staff_idx)->layout_show()) {
            continue;
        }

        const track_idx_t track = staff_idx * ::engrave::score::voices;
        const Clef *clef = to_clef(clef_seg->effective_element(track));
        if (!clef) {
            continue;
        }

        clef_found = true;

        const bool show_courtesy = ctx.conf().style_b(Sid::GEN_COURTESY_CLEF) && clef->show_courtesy(); // normally show a courtesy clef
        // check if the measure is the last measure of the system or the last measure before a frame
        const bool last_measure = is_last_measure_in_system || (next_measure ? !(m->next() == next_measure) : true);
        if (!next_measure || section_break_hide_courtesy || (last_measure && !show_courtesy)) {
            // hide the courtesy clef in the final measure of a section, or if the measure is the final measure of a system
            // and the score style or the clef style is set to "not show courtesy clef",
            // or if the clef is at the end of the very last measure of the score
            auto *clef_ldata = ctx.mut_ldata(clef);
            clef_ldata->clear_bbox();
            clef_ldata->sym_id = SymId::NO_SYM;
            clef_seg->create_shape(staff_idx, ctx.mut_layout_data());
        } else {
            TLayout::layout_clef(clef, ctx.mut_ldata(clef), ctx.conf());
            clef_seg->create_shape(staff_idx, ctx.mut_layout_data());
            visible_clef = true;
        }
    }

    if (visible_clef) { // there is at least one visible clef in the clef segment
        ctx.mut_ldata(clef_seg)->visible = true;
    } else if (!visible_clef && clef_found) { // all (courtesy) clefs in the clef segment are not visible
        ctx.mut_ldata(clef_seg)->visible = false;
    } else { // should never happen
        LOGD("Clef Segment without Clef elements at tick %d/%d", clef_seg->tick().numerator(), clef_seg->tick().denominator());
        ctx.mut_ldata(clef_seg)->visible = false;
        return;
    }
}

void MeasureLayout::set_courtesy_time_sig(const Measure *m, const Fraction &ref_sig_tick, const Fraction &courtesy_sig_tick,
                                          const SegmentType courtesy_seg_type, LayoutContext &ctx) {
    // Find original element
    const loia::usize nstaves = ctx.dom().nstaves();
    const Fraction courtesy_sig_r_tick = courtesy_sig_tick - m->tick();
    const Measure *prev_measure = m->prev_measure_mm();

    const bool is_trailer = courtesy_seg_type == SegmentType::TIME_SIG_ANNOUNCE;
    const bool is_continuation_courtesy = courtesy_seg_type == SegmentType::TIME_SIG_START_REPEAT_ANNOUNCE;

    const Segment *prev_courtesy_segment =
        prev_measure ? prev_measure->rendered().find_segment_r(SegmentType::TIME_SIG_REPEAT_ANNOUNCE, prev_measure->ticks()) : nullptr;

    // Cont. courtesies - check for sig at the start of the measure OR end of previous measure if changesBeforeBarline... is on
    const bool check_prev_measure = is_continuation_courtesy && prev_measure &&
                                    ((prev_measure->repeat_end() && ctx.conf().style_b(Sid::CHANGES_BEFORE_BARLINE_REPEATS)) ||
                                     (prev_measure->repeat_jump() && ctx.conf().style_b(Sid::CHANGES_BEFORE_BARLINE_OTHER_JUMPS)));
    const Segment *ts_seg_at_courtesy_tick = m->find_segment_r(SegmentType::TIME_SIG, courtesy_sig_r_tick);
    ts_seg_at_courtesy_tick = !ts_seg_at_courtesy_tick && check_prev_measure ?
                                  prev_measure->find_segment_r(SegmentType::TIME_SIG, courtesy_sig_tick - prev_measure->tick()) :
                                  ts_seg_at_courtesy_tick;
    const bool should_show_cont_courtesy = prev_measure && prev_measure->has_courtesy_time_sig();

    const Segment *courtesy_sig_seg = m->rendered().find_segment_r(courtesy_seg_type, courtesy_sig_r_tick);
    for (track_idx_t track = 0; track < nstaves * ::engrave::score::voices; track += ::engrave::score::voices) {
        const Staff *staff = ctx.dom().staff(track2staff(track));
        const TimeSig *actual_time_sig = staff->rendered_time_sig(ref_sig_tick);
        const TimeSig *cur_time_sig = staff->rendered_time_sig(courtesy_sig_tick - Fraction::eps());
        if (!actual_time_sig || !cur_time_sig) {
            continue;
        }

        // Show repeat courtesy if the sigs are different
        // Show continuation courtesy if there's a repeat courtesy before it
        // Show trailer courtesy only when there's a time sig element in the next bar
        const bool sigs_different = actual_time_sig->sig() != cur_time_sig->sig();
        const bool needs_courtesy = is_continuation_courtesy ? should_show_cont_courtesy && prev_courtesy_segment &&
                                                                   prev_courtesy_segment->effective_element(track) :
                                    is_trailer               ? actual_time_sig->tick() == m->end_tick() :
                                                               sigs_different;
        // If there is a real key sig at this tick (in this bar or the previous), don't create a courtesy
        const bool has_sig_at_tick =
            ts_seg_at_courtesy_tick && ts_seg_at_courtesy_tick->enabled() && ts_seg_at_courtesy_tick->element(track);
        // Only show courtesy if its real signature has courtesies enabled
        const bool actual_show_courtesy = actual_time_sig && actual_time_sig->show_courtesy_sig();
        const bool show = actual_show_courtesy && needs_courtesy && !has_sig_at_tick && ctx.conf().style_b(Sid::GEN_COURTESY_TIMESIG);

        if (!courtesy_sig_seg) {
            if (!show) {
                continue;
            }

            // Create a segment if one doesn't already exist
            courtesy_sig_seg = m->get_rendered_segment_r(courtesy_seg_type, courtesy_sig_r_tick, ctx.mut_layout_data());
            m->set_trailer(m->trailer() || is_trailer, ctx.mut_layout_data());
        }
        if (!is_continuation_courtesy) {
            m->set_has_courtesy_time_sig(true, ctx.mut_layout_data());
        }
        courtesy_sig_seg->set_trailer(is_trailer, ctx.mut_layout_data());
        courtesy_sig_seg->set_enabled(true, ctx.mut_layout_data());

        // Find courtesy element or create if it doesn't exist
        const TimeSig *courtesy_time_sig = nullptr;
        const EngravingItem *time_sig_elem = courtesy_sig_seg->effective_element(track);
        if (time_sig_elem && time_sig_elem->is_time_sig()) {
            courtesy_time_sig = to_time_sig(time_sig_elem);
        }

        // this time sig shouldn't be shown, remove from segment
        if (!show) {
            if (courtesy_time_sig) {
                if (courtesy_sig_seg->owns_generated(courtesy_time_sig)) {
                    if (auto *gen_ts = to_time_sig(courtesy_sig_seg->find_generated_mut(track, ctx.mut_layout_data()))) {
                        courtesy_sig_seg->remove_generated(gen_ts, ctx.mut_layout_data());
                        gen_ts->delete_later();
                    }
                } else {
                    ctx.mut_ldata(courtesy_time_sig)->set_is_skip_draw(true);
                }
            }
            continue;
        }

        if (!courtesy_time_sig) {
            TimeSig *gen_ts = nullptr;
            {
                ScopedLayoutAllocation layout_alloc(ctx.mut_layout_data());
                gen_ts = Factory::create_time_sig(ctx.mut_layout_data().layout_dummy());
            }
            gen_ts->set_track(track);
            gen_ts->set_generated(true);
            gen_ts->set_is_courtesy(true);
            courtesy_sig_seg->add_generated(gen_ts, ctx.mut_layout_data());
            courtesy_time_sig = gen_ts;
        }

        // Layout & create shapes
        ctx.mut_ldata(courtesy_time_sig)->set_is_skip_draw(false);
        if (courtesy_sig_seg->owns_generated(courtesy_time_sig)) {
            if (auto *gen_ts = to_time_sig(courtesy_sig_seg->find_generated_mut(track, ctx.mut_layout_data()))) {
                gen_ts->set_from(actual_time_sig);
                if (gen_ts->is_styled(Pid::SCALE)) {
                    // If this courtesyTimeSig was previously disabled its scale style may have not been updated
                    gen_ts->set_scale(gen_ts->property_default(Pid::SCALE).value<ScaleF>());
                }
            }
        }

        TLayout::layout_time_sig(courtesy_time_sig, ctx.mut_ldata(courtesy_time_sig), ctx);
    }

    if (courtesy_sig_seg &&
        ((!is_continuation_courtesy && !m->has_courtesy_time_sig()) || !ctx.conf().style_b(Sid::GEN_COURTESY_TIMESIG))) {
        // Whole segment shouldn't be shown, remove any existing courtesy signatures
        if (!is_continuation_courtesy) {
            m->set_has_courtesy_time_sig(false, ctx.mut_layout_data());
        }
        if (courtesy_sig_seg) {
            courtesy_sig_seg->set_enabled(false, ctx.mut_layout_data());
        }
    }

    if (courtesy_sig_seg && courtesy_sig_seg->enabled()) {
        if (courtesy_sig_seg->has_effective_elements()) {
            courtesy_sig_seg->create_shapes(ctx.mut_layout_data());
        } else {
            courtesy_sig_seg->set_enabled(false, ctx.mut_layout_data());
            if (!is_continuation_courtesy) {
                m->set_has_courtesy_time_sig(false, ctx.mut_layout_data());
            }
        }
    }
}

void MeasureLayout::set_courtesy_key_sig(const Measure *m, const Fraction &ref_sig_tick, const Fraction &courtesy_sig_tick,
                                         const SegmentType courtesy_seg_type, LayoutContext &ctx) {
    // Find original element
    const loia::usize nstaves = ctx.dom().nstaves();
    const Fraction courtesy_sig_r_tick = courtesy_sig_tick - m->tick();
    const Measure *prev_measure = m->prev_measure_mm();

    const bool is_trailer = courtesy_seg_type == SegmentType::KEY_SIG_ANNOUNCE;
    const bool is_continuation_courtesy = courtesy_seg_type == SegmentType::KEY_SIG_START_REPEAT_ANNOUNCE;

    const Segment *prev_courtesy_segment =
        prev_measure ? prev_measure->rendered().find_segment_r(SegmentType::KEY_SIG_REPEAT_ANNOUNCE, prev_measure->ticks()) : nullptr;

    // Cont. courtesies - check for sig at the start of the measure OR end of previous measure if changesBeforeBarline... is on
    const bool check_prev_measure = is_continuation_courtesy && prev_measure &&
                                    ((prev_measure->repeat_end() && ctx.conf().style_b(Sid::CHANGES_BEFORE_BARLINE_REPEATS)) ||
                                     (prev_measure->repeat_jump() && ctx.conf().style_b(Sid::CHANGES_BEFORE_BARLINE_OTHER_JUMPS)));
    const Segment *ks_seg_at_courtesy_tick = m->find_segment_r(SegmentType::KEY_SIG, courtesy_sig_r_tick);
    ks_seg_at_courtesy_tick = !ks_seg_at_courtesy_tick && check_prev_measure ?
                                  prev_measure->find_segment_r(SegmentType::KEY_SIG, courtesy_sig_tick - prev_measure->tick()) :
                                  ks_seg_at_courtesy_tick;

    const bool should_show_cont_courtesy = prev_measure && prev_measure->has_courtesy_key_sig();

    const Segment *courtesy_sig_seg = m->rendered().find_segment_r(courtesy_seg_type, courtesy_sig_r_tick);
    for (track_idx_t track = 0; track < nstaves * ::engrave::score::voices; track += ::engrave::score::voices) {
        // Find reference signature
        const Staff *staff = ctx.dom().staff(track2staff(track));
        const Fraction ref_sig_element_tick = staff->current_key_tick(ref_sig_tick);
        const Measure *ref_measure = ctx.dom().tick2measure_mm(ref_sig_element_tick);
        const Segment *actual_key_sig_seg =
            ref_measure ? (ref_measure->is_mm_rest() ?
                               ref_measure->rendered().find_segment_r(SegmentType::KEY_SIG, ref_sig_element_tick - ref_measure->tick()) :
                               ref_measure->find_segment_r(SegmentType::KEY_SIG, ref_sig_element_tick - ref_measure->tick())) :
                          nullptr;
        const EngravingItem *el = actual_key_sig_seg ?
                                      (actual_key_sig_seg->measure()->is_mm_rest() ? actual_key_sig_seg->effective_element(track) :
                                                                                     actual_key_sig_seg->element(track)) :
                                      nullptr;
        const KeySig *actual_key_sig = el ? to_key_sig(el) : nullptr;

        const KeySigEvent ref_key = staff->rendered_key_sig_event(ref_sig_tick);
        // Get info from correct tick for repeats
        // For trailers and pre-repeat courtesies, signatures should be different
        const bool sigs_different = staff->rendered_key(m->end_tick() - Fraction::eps()) != ref_key.key();
        const bool needs_courtesy = is_continuation_courtesy ? should_show_cont_courtesy && prev_courtesy_segment &&
                                                                   prev_courtesy_segment->effective_element(track) :
                                                               sigs_different;
        // Only show key sig changes on pitched staves
        const bool staff_is_pitched_at_next_meas =
            ctx.dom().last_measure_mm() == m || (m->next_measure_mm() && staff->is_pitched_staff(m->next_measure_mm()->tick()));
        // If there is a real key sig at this tick (in this bar or the previous), don't create a courtesy
        const bool has_sig_at_tick =
            ks_seg_at_courtesy_tick && ks_seg_at_courtesy_tick->enabled() && ks_seg_at_courtesy_tick->element(track);
        // Only show courtesy if its real signature has courtesies enabled
        const bool actual_show_courtesy = actual_key_sig ? actual_key_sig->show_courtesy() : true;
        const bool show = actual_show_courtesy && staff_is_pitched_at_next_meas && needs_courtesy && !has_sig_at_tick &&
                          ctx.conf().style_b(Sid::GEN_COURTESY_KEYSIG);

        if (!courtesy_sig_seg) {
            if (!show) {
                continue;
            }

            // Create a segment if one doesn't already exist
            courtesy_sig_seg = m->get_rendered_segment_r(courtesy_seg_type, courtesy_sig_r_tick, ctx.mut_layout_data());
            m->set_trailer(m->trailer() || is_trailer, ctx.mut_layout_data());
        }
        if (!is_continuation_courtesy) {
            m->set_has_courtesy_key_sig(true, ctx.mut_layout_data());
        }
        courtesy_sig_seg->set_trailer(is_trailer, ctx.mut_layout_data());
        courtesy_sig_seg->set_enabled(true, ctx.mut_layout_data());

        // Find courtesy element or create if it doesn't exist
        const KeySig *courtesy_key_sig = nullptr;
        const EngravingItem *key_sig_elem = courtesy_sig_seg->effective_element(track);
        if (key_sig_elem && key_sig_elem->is_key_sig()) {
            courtesy_key_sig = to_key_sig(key_sig_elem);
        }

        // this key sig shouldn't be shown, remove from segment
        if (!show) {
            if (courtesy_key_sig) {
                if (courtesy_sig_seg->owns_generated(courtesy_key_sig)) {
                    if (auto *gen_ks = to_key_sig(courtesy_sig_seg->find_generated_mut(track, ctx.mut_layout_data()))) {
                        courtesy_sig_seg->remove_generated(gen_ks, ctx.mut_layout_data());
                        gen_ks->delete_later();
                    }
                } else {
                    ctx.mut_ldata(courtesy_key_sig)->set_is_skip_draw(true);
                }
            }
            continue;
        }

        if (!courtesy_key_sig) {
            KeySig *gen_ks = nullptr;
            {
                ScopedLayoutAllocation layout_alloc(ctx.mut_layout_data());
                gen_ks = Factory::create_key_sig(ctx.mut_layout_data().layout_dummy());
            }
            gen_ks->set_track(track);
            gen_ks->set_generated(true);
            gen_ks->set_is_courtesy(true);
            courtesy_sig_seg->add_generated(gen_ks, ctx.mut_layout_data());
            courtesy_key_sig = gen_ks;
        }
        ctx.mut_ldata(courtesy_key_sig)->set_is_skip_draw(false);
        if (courtesy_sig_seg->owns_generated(courtesy_key_sig)) {
            if (auto *gen_ks = to_key_sig(courtesy_sig_seg->find_generated_mut(track, ctx.mut_layout_data()))) {
                gen_ks->set_key_sig_event(ref_key);
            }
        }

        // Layout & create shapes
        TLayout::layout_key_sig(courtesy_key_sig, ctx.mut_ldata(courtesy_key_sig), ctx.conf());
    }

    if (courtesy_sig_seg && ((!is_continuation_courtesy && !m->has_courtesy_key_sig()) || !ctx.conf().style_b(Sid::GEN_COURTESY_KEYSIG))) {
        // Whole segment shouldn't be shown, remove any existing courtesy signatures
        if (!is_continuation_courtesy) {
            m->set_has_courtesy_key_sig(false, ctx.mut_layout_data());
        }
        if (courtesy_sig_seg) {
            courtesy_sig_seg->set_enabled(false, ctx.mut_layout_data());
        }
    }

    if (courtesy_sig_seg && courtesy_sig_seg->enabled()) {
        if (courtesy_sig_seg->has_effective_elements()) {
            courtesy_sig_seg->create_shapes(ctx.mut_layout_data());
        } else {
            courtesy_sig_seg->set_enabled(false, ctx.mut_layout_data());
            if (!is_continuation_courtesy) {
                m->set_has_courtesy_key_sig(false, ctx.mut_layout_data());
            }
        }
    }
}

void MeasureLayout::set_courtesy_clef(const Measure *m, const Fraction &ref_clef_tick, const Fraction &courtesy_clef_tick,
                                      const SegmentType courtesy_seg_type, LayoutContext &ctx) {
    // Find original element
    const loia::usize nstaves = ctx.dom().nstaves();
    const Fraction courtesy_clef_r_tick = courtesy_clef_tick - m->tick();
    const Measure *prev_measure = m->prev_measure_mm();

    const bool is_continuation_courtesy = courtesy_seg_type == SegmentType::CLEF_START_REPEAT_ANNOUNCE;

    const Segment *prev_courtesy_segment =
        prev_measure ? prev_measure->rendered().find_segment_r(SegmentType::CLEF_REPEAT_ANNOUNCE, prev_measure->ticks()) : nullptr;
    const Segment *clef_seg_at_courtesy_tick = m->find_segment_r(SegmentType::CLEF | SegmentType::HEADER_CLEF, courtesy_clef_r_tick);
    clef_seg_at_courtesy_tick = !clef_seg_at_courtesy_tick && prev_measure ?
                                    prev_measure->find_segment_r(SegmentType::KEY_SIG, courtesy_clef_tick - prev_measure->tick()) :
                                    clef_seg_at_courtesy_tick;

    bool should_show_cont_courtesy = prev_measure && prev_measure->has_courtesy_clef();

    const Segment *courtesy_clef_seg = m->rendered().find_segment_r(courtesy_seg_type, courtesy_clef_r_tick);
    for (track_idx_t track = 0; track < nstaves * ::engrave::score::voices; track += ::engrave::score::voices) {
        const Staff *staff = ctx.dom().staff(track2staff(track));
        const Fraction ref_clef_element_tick = staff->current_clef_tick(ref_clef_tick);
        const Measure *ref_measure = ctx.dom().tick2measure_mm(ref_clef_element_tick);
        const Segment *actual_clef_seg =
            ref_measure ? (ref_measure->is_mm_rest() ? ref_measure->rendered().find_segment_r(SegmentType::CLEF | SegmentType::HEADER_CLEF,
                                                                                              ref_clef_element_tick - ref_measure->tick()) :
                                                       ref_measure->find_segment_r(SegmentType::CLEF | SegmentType::HEADER_CLEF,
                                                                                   ref_clef_element_tick - ref_measure->tick())) :
                          nullptr;
        if (!actual_clef_seg && ref_measure && ref_measure->prev_measure_mm()) {
            // Check previous measure
            const Measure *ref_prev_measure = ref_measure->prev_measure_mm();
            actual_clef_seg = (ref_prev_measure->is_mm_rest() ?
                                   ref_prev_measure->rendered().find_segment_r(SegmentType::CLEF | SegmentType::HEADER_CLEF,
                                                                               ref_clef_element_tick - ref_prev_measure->tick()) :
                                   ref_prev_measure->find_segment_r(SegmentType::CLEF | SegmentType::HEADER_CLEF,
                                                                    ref_clef_element_tick - ref_prev_measure->tick()));
        }
        const EngravingItem *el = actual_clef_seg ? (actual_clef_seg->measure()->is_mm_rest() ? actual_clef_seg->effective_element(track) :
                                                                                                actual_clef_seg->element(track)) :
                                                    nullptr;
        const Clef *actual_clef = el ? to_clef(el) : nullptr;

        const ClefType ref_clef = staff->rendered_clef(ref_clef_tick);
        // For trailers and pre-repeat courtesies, clefs should be different
        const bool clefs_different = staff->rendered_clef(m->end_tick() - Fraction::eps()) != ref_clef;
        const bool needs_courtesy = is_continuation_courtesy ? should_show_cont_courtesy && prev_courtesy_segment &&
                                                                   prev_courtesy_segment->effective_element(track) :
                                                               clefs_different;
        // If there is a real clef at this tick (in this bar or the previous), don't create a courtesy
        const bool has_clef_at_tick =
            clef_seg_at_courtesy_tick && clef_seg_at_courtesy_tick->enabled() && clef_seg_at_courtesy_tick->element(track);
        // Only show courtesy if its real clef has courtesies enabled
        const bool actual_show_courtesy = actual_clef && actual_clef->show_courtesy();
        const bool show = actual_show_courtesy && needs_courtesy && !has_clef_at_tick && ctx.conf().style_b(Sid::GEN_COURTESY_CLEF);

        if (!courtesy_clef_seg) {
            if (!show) {
                continue;
            }

            // Create a segment if one doesn't already exist
            courtesy_clef_seg = m->get_rendered_segment_r(courtesy_seg_type, courtesy_clef_r_tick, ctx.mut_layout_data());
            courtesy_clef_seg->set_trailer(false, ctx.mut_layout_data());
        }
        if (!is_continuation_courtesy) {
            m->set_has_courtesy_clef(true, ctx.mut_layout_data());
        }
        courtesy_clef_seg->set_enabled(true, ctx.mut_layout_data());

        // Find courtesy element or create if it doesn't exist
        const Clef *courtesy_clef = nullptr;
        const EngravingItem *clef_elem = courtesy_clef_seg->effective_element(track);
        if (clef_elem && clef_elem->is_clef()) {
            courtesy_clef = to_clef(clef_elem);
        }

        // this clef shouldn't be shown, remove from segment
        if (!show) {
            if (courtesy_clef) {
                if (courtesy_clef_seg->owns_generated(courtesy_clef)) {
                    if (auto *gen_clef = to_clef(courtesy_clef_seg->find_generated_mut(track, ctx.mut_layout_data()))) {
                        courtesy_clef_seg->remove_generated(gen_clef, ctx.mut_layout_data());
                        gen_clef->delete_later();
                    }
                } else {
                    ctx.mut_ldata(courtesy_clef)->set_is_skip_draw(true);
                }
            }
            continue;
        }

        if (!courtesy_clef) {
            Clef *gen_clef = nullptr;
            {
                ScopedLayoutAllocation layout_alloc(ctx.mut_layout_data());
                gen_clef = Factory::create_clef(ctx.mut_layout_data().layout_dummy());
            }
            gen_clef->set_track(track);
            gen_clef->set_generated(true);
            gen_clef->set_small(true);
            gen_clef->set_clef_type(actual_clef->clef_type());
            gen_clef->set_is_courtesy(true);
            courtesy_clef_seg->add_generated(gen_clef, ctx.mut_layout_data());
            courtesy_clef = gen_clef;
        }

        // Layout & create shapes
        ctx.mut_ldata(courtesy_clef)->set_is_skip_draw(false);
        TLayout::layout_clef(courtesy_clef, ctx.mut_ldata(courtesy_clef), ctx.conf());
    }

    if (courtesy_clef_seg && (!ctx.conf().style_b(Sid::GEN_COURTESY_CLEF) || (!is_continuation_courtesy && !m->has_courtesy_clef()))) {
        // Whole segment shouldn't be shown, remove any existing courtesy signatures
        if (!is_continuation_courtesy) {
            m->set_has_courtesy_clef(false, ctx.mut_layout_data());
        }
        if (courtesy_clef_seg) {
            courtesy_clef_seg->set_enabled(false, ctx.mut_layout_data());
        }
    }

    if (courtesy_clef_seg && courtesy_clef_seg->enabled()) {
        if (courtesy_clef_seg->has_effective_elements()) {
            courtesy_clef_seg->create_shapes(ctx.mut_layout_data());
        } else {
            courtesy_clef_seg->set_enabled(false, ctx.mut_layout_data());
            if (is_continuation_courtesy) {
                m->set_has_courtesy_clef(false, ctx.mut_layout_data());
            }
        }
    }
}

static bool is_layout_data_valid(const EngravingItem *item) {
    switch (item->type()) {
        case ElementType::ACCIDENTAL: return to_accidental(item)->ldata()->is_valid();
        case ElementType::BEAM:
        case ElementType::TREMOLO_TWOCHORD: return item_cast<const BeamBase *>(item)->ldata()->is_valid();
        default: return item->ldata()->is_valid();
    }
}

static void calc_paren_top_bottom(const Parenthesis *item, double &top, double &bottom, LayoutContext &ctx) {
    const EngravingItem *parent = item->layout_parent();
    const double spatium = item->spatium();
    if (!parent) {
        return;
    }

    if (!is_layout_data_valid(parent)) {
        TLayout::layout_item(parent, ctx);
    }

    RectF bbox = parent->ldata()->bbox();

    top = loia::min(top, bbox.top() + parent->pos().y() + spatium / 4);
    bottom = loia::max(bottom, bbox.bottom() + parent->pos().y() - spatium / 4);
}

void MeasureLayout::add_repeat_courtesy_parentheses(const Measure *m, const bool continuation, LayoutContext &ctx) {
    const SegmentType ts_seg_type = continuation ? SegmentType::TIME_SIG_START_REPEAT_ANNOUNCE : SegmentType::TIME_SIG_REPEAT_ANNOUNCE;
    const SegmentType ks_seg_type = continuation ? SegmentType::KEY_SIG_START_REPEAT_ANNOUNCE : SegmentType::KEY_SIG_REPEAT_ANNOUNCE;
    const SegmentType clef_seg_type = continuation ? SegmentType::CLEF_START_REPEAT_ANNOUNCE : SegmentType::CLEF_REPEAT_ANNOUNCE;

    const Fraction sig_tick = continuation ? Fraction(0, 1) : m->ticks();

    auto el_should_have_parenthesis = [&](const Segment *seg, const track_idx_t track) -> bool {
        if (!seg || !seg->enabled() || track > ctx.dom().ntracks()) {
            return false;
        }

        const Staff *staff = ctx.dom().staff(track2staff(track));
        if (!staff) {
            return false;
        }
        const StaffType *st = staff->staff_type(seg->tick());
        const bool no_timesig = st && seg->is_type(SegmentType::TIME_SIG_TYPES) && !st->gen_timesig();
        const bool no_keysig = st && seg->is_type(SegmentType::KEY_SIG_TYPES) && !st->gen_keysig();
        const bool no_clef = st && seg->is_type(SegmentType::CLEF_TYPES) && !st->gen_clef();
        if (no_timesig || no_keysig || no_clef) {
            return false;
        }

        const EngravingItem *el = seg->effective_element(track);
        return el && el->visible();
    };

    auto time_sig_should_have_own_parentheses = [&](const Segment *seg, const track_idx_t track) -> bool {
        if (!el_should_have_parenthesis(seg, track)) {
            return false;
        }

        const EngravingItem *el = seg ? seg->effective_element(track) : nullptr;
        if (!el || !el->is_time_sig()) {
            return false;
        }

        return ctx.conf().style_v(Sid::TIME_SIG_PLACEMENT).value<TimeSigPlacement>() != TimeSigPlacement::NORMAL;
    };

    auto create_parentheses_for_segments = [&](const Segment *left_seg, const Segment *right_seg, track_idx_t track) -> void {
        double top = loia::max_value<double>();
        double bottom = loia::lowest_value<double>();
        const EngravingItem *left_item = left_seg ? left_seg->effective_element(track) : nullptr;
        const EngravingItem *right_item = right_seg ? right_seg->effective_element(track) : nullptr;
        const Parenthesis *left_paren = nullptr;
        if (left_item) {
            left_paren = left_item->authored_left_paren();
            if (!left_paren) {
                left_paren = ctx.mut_layout_data().ensure_layout_paren(*left_item, DirectionH::LEFT);
            }
        }
        const Parenthesis *right_paren = nullptr;
        if (right_item) {
            right_paren = right_item->authored_right_paren();
            if (!right_paren) {
                right_paren = ctx.mut_layout_data().ensure_layout_paren(*right_item, DirectionH::RIGHT);
            }
        }
        bool needs_big_time_sig_adjust = left_seg && right_seg && left_seg == right_seg && left_seg->is_type(SegmentType::TIME_SIG_TYPES) &&
                                         ctx.conf().style_v(Sid::TIME_SIG_PLACEMENT).value<TimeSigPlacement>() != TimeSigPlacement::NORMAL;
        if ((ctx.conf().style_b(Sid::SMALL_PARENS) || needs_big_time_sig_adjust) && left_paren && right_paren) {
            const double spatium = left_paren->spatium();
            calc_paren_top_bottom(left_paren, top, bottom, ctx);
            calc_paren_top_bottom(right_paren, top, bottom, ctx);

            double height = bottom - top;

            if (!ctx.conf().style_b(Sid::SMALL_PARENS)) {
                top -= 1.25 * spatium;
                height += 2.5 * spatium;
            }

            ctx.mut_ldata(right_paren)->start_y.set_value(top);
            ctx.mut_ldata(right_paren)->height.set_value(height);
            ctx.mut_ldata(right_paren)
                ->mid_point_thickness.set_value(height / 60 * right_paren->ldata()->mag()); // 0.1sp for a height of 6sp
            ctx.mut_ldata(left_paren)->start_y.set_value(top);
            ctx.mut_ldata(left_paren)->height.set_value(height);
            ctx.mut_ldata(left_paren)->mid_point_thickness.set_value(height / 60 * left_paren->ldata()->mag()); // 0.1sp for a height of 6sp

            double mag = loia::max(left_paren->ldata()->mag(), right_paren->ldata()->mag());
            ctx.mut_ldata(left_paren)->set_mag(mag);
            ctx.mut_ldata(right_paren)->set_mag(mag);
        } else if (left_paren || right_paren) {
            const Staff *staff = left_paren ? left_paren->staff() : right_paren->staff();
            const double spatium = left_paren ? left_paren->spatium() : right_paren->spatium();
            const Fraction tick = left_paren ? left_paren->tick() : right_paren->tick();
            if (left_paren) {
                ctx.mut_ldata(left_paren)->start_y.set_value(-spatium);
                ctx.mut_ldata(left_paren)->height.set_value(staff->staff_height(tick) + 2 * spatium * left_paren->mag());
                ctx.mut_ldata(left_paren)
                    ->mid_point_thickness.set_value(left_paren->ldata()->height / 60 *
                                                    left_paren->ldata()->mag()); // 0.1sp for a height of 6sp
            }
            if (right_paren) {
                ctx.mut_ldata(right_paren)->start_y.set_value(-spatium);
                ctx.mut_ldata(right_paren)->height.set_value(staff->staff_height(tick) + 2 * spatium * right_paren->mag());
                ctx.mut_ldata(right_paren)
                    ->mid_point_thickness.set_value(right_paren->ldata()->height / 60 *
                                                    right_paren->ldata()->mag()); // 0.1sp for a height of 6sp
            }
        }

        if (left_paren) {
            ParenthesisLayout::layout_parentheses(left_item, ctx);
        }

        if (right_paren && right_item != left_item) {
            ParenthesisLayout::layout_parentheses(right_item, ctx);
        }
    };

    for (track_idx_t track = 0; track <= ctx.dom().nstaves() * ::engrave::score::voices; track += ::engrave::score::voices) {
        const Segment *clef_seg = m->rendered().find_segment_r(clef_seg_type, sig_tick);
        const Segment *ks_seg = m->rendered().find_segment_r(ks_seg_type, sig_tick);
        const Segment *ts_seg = m->rendered().find_segment_r(ts_seg_type, sig_tick);
        bool separate_ts_parens = time_sig_should_have_own_parentheses(ts_seg, track);

        const Segment *left_most_seg = clef_seg;

        if (!el_should_have_parenthesis(left_most_seg, track)) {
            left_most_seg = ks_seg;
        }

        if (!separate_ts_parens && !el_should_have_parenthesis(left_most_seg, track)) {
            left_most_seg = ts_seg;
        }

        if (!el_should_have_parenthesis(left_most_seg, track)) {
            left_most_seg = nullptr;
        }

        // Remove stale parentheses
        for (const Segment *seg : loia::Array{clef_seg, ks_seg, ts_seg}) {
            if (seg == left_most_seg || !seg || (seg == ts_seg && separate_ts_parens) || !seg->effective_element(track)) {
                continue;
            }
            const EngravingItem *item = seg->effective_element(track);
            remove_repeat_courtesy_parenthesis(item, ctx, DirectionH::LEFT);
        }

        const Segment *right_most_seg = separate_ts_parens ? nullptr : ts_seg;

        if (!el_should_have_parenthesis(right_most_seg, track)) {
            right_most_seg = ks_seg;
        }

        if (!el_should_have_parenthesis(right_most_seg, track)) {
            right_most_seg = clef_seg;
        }

        if (!el_should_have_parenthesis(right_most_seg, track)) {
            right_most_seg = nullptr;
        }

        // Remove stale parentheses
        for (const Segment *seg : loia::Array{clef_seg, ks_seg, ts_seg}) {
            if (seg == right_most_seg || !seg || (seg == ts_seg && separate_ts_parens) || !seg->effective_element(track)) {
                continue;
            }
            const EngravingItem *item = seg->effective_element(track);
            remove_repeat_courtesy_parenthesis(item, ctx, DirectionH::RIGHT);
        }

        create_parentheses_for_segments(left_most_seg, right_most_seg, track);

        if (separate_ts_parens) {
            create_parentheses_for_segments(ts_seg, ts_seg, track);
        }
    }
}

void MeasureLayout::remove_repeat_courtesy_parentheses_measure(const Measure *m, const bool continuation, LayoutContext &ctx) {
    const SegmentType ts_seg_type = continuation ? SegmentType::TIME_SIG_START_REPEAT_ANNOUNCE : SegmentType::TIME_SIG_REPEAT_ANNOUNCE;
    const SegmentType ks_seg_type = continuation ? SegmentType::KEY_SIG_START_REPEAT_ANNOUNCE : SegmentType::KEY_SIG_REPEAT_ANNOUNCE;
    const SegmentType clef_seg_type = continuation ? SegmentType::CLEF_START_REPEAT_ANNOUNCE : SegmentType::CLEF_REPEAT_ANNOUNCE;

    const Fraction sig_tick = continuation ? Fraction(0, 1) : m->ticks();

    const Segment *clef_seg = m->rendered().find_segment_r(clef_seg_type, sig_tick);
    const Segment *ks_seg = m->rendered().find_segment_r(ks_seg_type, sig_tick);
    const Segment *ts_seg = m->rendered().find_segment_r(ts_seg_type, sig_tick);

    for (const Segment *seg : loia::Array{clef_seg, ks_seg, ts_seg}) {
        if (!seg) {
            continue;
        }
        for (track_idx_t track = 0; track <= ctx.dom().nstaves() * ::engrave::score::voices; track += ::engrave::score::voices) {
            const EngravingItem *item = seg->effective_element(track);
            if (!item) {
                continue;
            }
            remove_repeat_courtesy_parenthesis(item, ctx);
        }
    }
}

void MeasureLayout::remove_repeat_courtesy_parenthesis(const EngravingItem *item, LayoutContext &ctx, const DirectionH direction) {
    if (!item) {
        return;
    }
    ctx.mut_layout_data().remove_layout_paren(*item, direction);
}

void MeasureLayout::set_repeat_courtesies_and_parens(const Measure *m, LayoutContext &ctx) {
    const bool show_courtesy_repeats = m->repeat_end() && ctx.conf().style_b(Sid::SHOW_COURTESIES_REPEATS);
    const bool show_courtesy_other_jumps = m->repeat_jump() && ctx.conf().style_b(Sid::SHOW_COURTESIES_OTHER_JUMPS);

    if (show_courtesy_repeats) {
        MeasureLayout::add_repeat_courtesies(m, ctx);
        if (ctx.conf().style_b(Sid::USE_PARENS_REPEAT_COURTESIES)) {
            MeasureLayout::add_repeat_courtesy_parentheses(m, false, ctx);
        } else {
            MeasureLayout::remove_repeat_courtesy_parentheses_measure(m, false, ctx);
        }
    }

    if (show_courtesy_other_jumps) {
        MeasureLayout::add_repeat_courtesies(m, ctx);
        if (ctx.conf().style_b(Sid::USE_PARENS_OTHER_JUMP_COURTESIES)) {
            MeasureLayout::add_repeat_courtesy_parentheses(m, false, ctx);
        } else {
            MeasureLayout::remove_repeat_courtesy_parentheses_measure(m, false, ctx);
        }
    }

    if (!show_courtesy_repeats && !show_courtesy_other_jumps) {
        MeasureLayout::remove_repeat_courtesy_parentheses_measure(m, false, ctx);
        remove_repeat_courtesies(ctx.mut_layout_data(), m);
    }

    const bool courtesies_after_cancelling_repeats = m->prev_measure_mm() && m->prev_measure_mm()->repeat_end() &&
                                                     ctx.conf().style_b(Sid::SHOW_COURTESIES_AFTER_CANCELLING_REPEATS) &&
                                                     ctx.conf().style_b(Sid::SHOW_COURTESIES_REPEATS);
    const bool courtesies_after_cancelling_other_jumps = m->prev_measure_mm() && m->prev_measure_mm()->repeat_jump() &&
                                                         ctx.conf().style_b(Sid::SHOW_COURTESIES_AFTER_CANCELLING_OTHER_JUMPS) &&
                                                         ctx.conf().style_b(Sid::SHOW_COURTESIES_OTHER_JUMPS);
    if (courtesies_after_cancelling_repeats) {
        MeasureLayout::add_repeat_continuation_courtesies(m, ctx);
        if (ctx.conf().style_b(Sid::USE_PARENS_REPEAT_COURTESIES_AFTER_CANCELLING)) {
            MeasureLayout::add_repeat_courtesy_parentheses(m, true, ctx);
        } else {
            MeasureLayout::remove_repeat_courtesy_parentheses_measure(m, true, ctx);
        }
    }

    if (courtesies_after_cancelling_other_jumps) {
        MeasureLayout::add_repeat_continuation_courtesies(m, ctx);
        if (ctx.conf().style_b(Sid::USE_PARENS_OTHER_JUMP_COURTESIES_AFTER_CANCELLING)) {
            MeasureLayout::add_repeat_courtesy_parentheses(m, true, ctx);
        } else {
            MeasureLayout::remove_repeat_courtesy_parentheses_measure(m, true, ctx);
        }
    }

    if (!courtesies_after_cancelling_repeats && !courtesies_after_cancelling_other_jumps) {
        MeasureLayout::remove_repeat_courtesy_parentheses_measure(m, true, ctx);
        remove_repeat_continuation_courtesies(ctx.mut_layout_data(), m);
    }
}

void MeasureLayout::add_repeat_courtesies(const Measure *m, LayoutContext &ctx) {
    const loia::Vec<const Measure *> measures = find_following_repeat_measures(m);
    if (measures.empty()) {
        remove_repeat_courtesies(ctx.mut_layout_data(), m);
        return;
    }

    bool has_courtesies = false;
    for (const Measure *repeat_start_measure : measures) {
        // Follow section break courtesy property
        const Measure *prev_measure = repeat_start_measure->prev_measure_mm();
        const LayoutBreak *section_break = prev_measure ? prev_measure->section_break_element() : nullptr;
        const bool section_break_hide_courtesies = section_break && !section_break->show_courtesy();

        if (repeat_start_measure == m->next_measure_mm() || section_break_hide_courtesies) {
            continue;
        }
        set_courtesy_clef(m, repeat_start_measure->tick(), m->end_tick(), SegmentType::CLEF_REPEAT_ANNOUNCE, ctx);
        set_courtesy_key_sig(m, repeat_start_measure->tick(), m->end_tick(), SegmentType::KEY_SIG_REPEAT_ANNOUNCE, ctx);
        set_courtesy_time_sig(m, repeat_start_measure->tick(), m->end_tick(), SegmentType::TIME_SIG_REPEAT_ANNOUNCE, ctx);

        has_courtesies = true;
    }

    if (!has_courtesies) {
        remove_repeat_courtesies(ctx.mut_layout_data(), m);
    }
}

void MeasureLayout::remove_repeat_courtesies(LayoutDataStore &store, const Measure *m) {
    for (const auto *seg : m->rendered().reversed().from(1)) {
        if (seg->is_chord_rest_type()) {
            break;
        }
        if (!seg->is_type(SegmentType::CLEF_REPEAT_ANNOUNCE | SegmentType::TIME_SIG_REPEAT_ANNOUNCE |
                          SegmentType::KEY_SIG_REPEAT_ANNOUNCE)) {
            continue;
        }
        store.mut_data(*seg)->reset();

        if (seg->enabled()) {
            seg->set_enabled(false, store);
        }
    }
    m->set_has_courtesy_clef(false, store);
    m->set_has_courtesy_key_sig(false, store);
    m->set_has_courtesy_time_sig(false, store);
}

void MeasureLayout::add_repeat_continuation_courtesies(const Measure *m, LayoutContext &ctx) {
    set_courtesy_time_sig(m, m->tick(), m->tick(), SegmentType::TIME_SIG_START_REPEAT_ANNOUNCE, ctx);
    set_courtesy_key_sig(m, m->tick(), m->tick(), SegmentType::KEY_SIG_START_REPEAT_ANNOUNCE, ctx);
    set_courtesy_clef(m, m->tick(), m->tick(), SegmentType::CLEF_START_REPEAT_ANNOUNCE, ctx);
}

void MeasureLayout::remove_repeat_continuation_courtesies(LayoutDataStore &store, const Measure *m) {
    for (auto view = m->rendered(); const auto *seg : view) {
        if (seg == view.last()) break;
        if (seg->is_chord_rest_type()) {
            break;
        }
        if (!seg->is_type(SegmentType::CLEF_START_REPEAT_ANNOUNCE | SegmentType::TIME_SIG_START_REPEAT_ANNOUNCE |
                          SegmentType::KEY_SIG_START_REPEAT_ANNOUNCE)) {
            continue;
        }

        store.mut_data(*seg)->reset();

        if (seg->enabled()) {
            seg->set_enabled(false, store);
        }
    }
}

const Segment *MeasureLayout::add_header_clef(const Measure *m, bool is_first_clef, const Staff *staff, LayoutContext &ctx) {
    const staff_idx_t staff_idx = staff->idx();
    const track_idx_t track = staff_idx * ::engrave::score::voices;
    const Segment *c_segment = m->rendered().find_first_r(SegmentType::HEADER_CLEF, Fraction(0, 1));
    const StaffType *staff_type = staff->staff_type(m->tick());

    const bool hide_clef =
        staff_type->is_tab_staff() ? ctx.conf().style_b(Sid::HIDE_TAB_CLEF_AFTER_FIRST) : !ctx.conf().style_b(Sid::GEN_CLEF);

    // find the clef type at the previous tick
    ClefTypeList cl = staff->rendered_clef_type(m->tick() - Fraction::eps());
    bool show_courtesy = true;
    const Segment *s = nullptr;
    if (m->prev_measure()) {
        // look for a clef change at the end of the previous measure
        s = m->prev_measure()->rendered().find_segment(SegmentType::CLEF, m->tick());
    } else if (m->is_mm_rest()) {
        // look for a header clef at the beginning of the first underlying measure
        s = m->mm_rest_first()->rendered().find_first_r(SegmentType::HEADER_CLEF, Fraction(0, 1));
    }
    if (s) {
        const Clef *c = to_clef(s->effective_element(track));
        if (c) {
            cl = c->clef_type_list();
            show_courtesy = c->show_courtesy();
        }
    }
    const Clef *clef = nullptr;
    if (c_segment) {
        clef = to_clef(c_segment->effective_element(track));
    }
    if (staff->staff_type_for_element(m)->gen_clef() && (is_first_clef || !hide_clef)) {
        if (!c_segment) {
            c_segment = m->get_rendered_segment_r(SegmentType::HEADER_CLEF, Fraction(0, 1), ctx.mut_layout_data());
        }
        c_segment->set_header(true, ctx.mut_layout_data());
        if (!clef) {
            //
            // create missing clef
            //
            Clef *gen_clef = nullptr;
            {
                ScopedLayoutAllocation layout_alloc(ctx.mut_layout_data());
                gen_clef = Factory::create_clef(ctx.mut_layout_data().layout_dummy());
            }
            gen_clef->set_track(track);
            gen_clef->set_generated(true);
            gen_clef->set_show_courtesy(show_courtesy);
            c_segment->add_generated(gen_clef, ctx.mut_layout_data());
            clef = gen_clef;
        }
        if (c_segment->owns_generated(clef)) {
            if (auto *gen_clef = to_clef(c_segment->find_generated_mut(track, ctx.mut_layout_data()))) {
                if (gen_clef->generated()) {
                    gen_clef->set_clef_type(cl);
                }
                gen_clef->set_small(false);
            }
        }
        auto *clef_ldata = ctx.mut_ldata(clef);
        clef_ldata->set_is_skip_draw(false);
        clef_ldata->reset();
        clef_ldata->effective_small = false;
        TLayout::layout_clef(clef, clef_ldata, ctx.conf());
        c_segment->set_enabled(true, ctx.mut_layout_data());
    } else if (clef) {
        if (c_segment->owns_generated(clef)) {
            if (auto *gen_clef = to_clef(c_segment->find_generated_mut(track, ctx.mut_layout_data()))) {
                c_segment->remove_generated(gen_clef, ctx.mut_layout_data());
                gen_clef->delete_later();
            }
        } else {
            ctx.mut_ldata(clef)->set_is_skip_draw(true);
        }
    }

    return c_segment;
}

const Segment *MeasureLayout::add_header_key_sig(const Measure *m, bool is_first_keysig, const Staff *staff, LayoutContext &ctx) {
    const staff_idx_t staff_idx = staff->idx();
    const track_idx_t track = staff_idx * ::engrave::score::voices;
    const Segment *k_segment = m->rendered().find_first_r(SegmentType::KEY_SIG, Fraction(0, 1));
    // If we need a Key::C KeySig (which would be invisible) and there is
    // a courtesy key sig, don’t create it and switch generated flags.
    // This avoids creating an invisible KeySig which can distort layout.

    KeySigEvent key_idx = staff->rendered_key_sig_event(m->tick());
    const KeySig *ks_announce = nullptr;
    if ((is_first_keysig || ctx.conf().style_b(Sid::GEN_KEYSIG)) && (key_idx.key() == Key::C)) {
        const Measure *pm = m->prev_measure_mm();
        if (pm && pm->has_courtesy_key_sig()) {
            const Segment *ks = pm->rendered().first(SegmentType::KEY_SIG_ANNOUNCE);
            if (ks) {
                ks_announce = to_key_sig(ks->effective_element(track));
                if (ks_announce) {
                    is_first_keysig = false;
                    //                                    if (keysig) {
                    //                                          ksAnnounce->setGenerated(false);
                    //TODO                                      keysig->setGenerated(true);
                    //                                          }
                }
            }
        }
    }

    bool is_pitched_staff = staff->is_pitched_staff(m->tick());

    const KeySig *keysig = nullptr;
    if (k_segment) {
        keysig = to_key_sig(k_segment->effective_element(track));
    }
    // keep key sigs in TABs: TABs themselves should hide them
    if ((is_first_keysig || ctx.conf().style_b(Sid::GEN_KEYSIG)) && is_pitched_staff) {
        if (!k_segment) {
            k_segment = m->get_rendered_segment_r(SegmentType::KEY_SIG, Fraction(0, 1), ctx.mut_layout_data());
        }
        k_segment->set_header(true, ctx.mut_layout_data());
        if (!keysig) {
            //
            // create missing key signature
            //
            KeySig *gen_ks = nullptr;
            {
                ScopedLayoutAllocation layout_alloc(ctx.mut_layout_data());
                gen_ks = Factory::create_key_sig(ctx.mut_layout_data().layout_dummy());
            }
            gen_ks->set_track(track);
            gen_ks->set_generated(true);
            k_segment->add_generated(gen_ks, ctx.mut_layout_data());
            keysig = gen_ks;
        }
        if (k_segment->owns_generated(keysig)) {
            if (auto *gen_ks = to_key_sig(k_segment->find_generated_mut(track, ctx.mut_layout_data()))) {
                gen_ks->set_key_sig_event(key_idx);
            }
        }
        ctx.mut_ldata(keysig)->set_is_skip_draw(false);
        ctx.mut_ldata(keysig)->reset();
        TLayout::layout_key_sig(keysig, ctx.mut_ldata(keysig), ctx.conf());
        k_segment->set_enabled(true, ctx.mut_layout_data());
    } else if (keysig && is_pitched_staff) {
        // do not remove user modified keysigs
        bool remove = true;
        const EngravingItem *e = k_segment->effective_element(staff_idx * ::engrave::score::voices);
        Key key = staff->rendered_key(m->tick());
        if ((e && !e->generated()) || (key != key_idx.key())) {
            remove = false;
        }

        if (remove) {
            k_segment->clear_shapes(ctx.mut_layout_data());
            if (k_segment->owns_generated(keysig)) {
                if (auto *gen_ks = to_key_sig(k_segment->find_generated_mut(track, ctx.mut_layout_data()))) {
                    k_segment->remove_generated(gen_ks, ctx.mut_layout_data());
                    gen_ks->delete_later();
                }
            } else {
                ctx.mut_ldata(keysig)->set_is_skip_draw(true);
            }
        }
    }

    return k_segment;
}

//-------------------------------------------------------------------
//   addSystemHeader
///   Add elements to make this measure suitable as the first measure
///   of a system.
//    The system header can contain a starting BarLine, a Clef,
//    and a KeySig
//-------------------------------------------------------------------

void MeasureLayout::add_system_header(const Measure *m, bool is_first_system, LayoutContext &ctx) {
    int staff_idx = 0;
    const Segment *k_segment = nullptr;
    const Segment *c_segment = nullptr;

    for (const Staff *staff : ctx.dom().staves()) {
        const int track = staff_idx * ::engrave::score::voices;

        // Check if this is the first VISIBLE appearance
        bool is_first_clef = true;
        bool is_first_key_sig = true;
        if (!is_first_system) {
            const Fraction clef_tick = staff->current_clef_tick(m->tick());
            const Fraction key_sig_tick = staff->current_key_tick(m->tick());
            // Get first measure whether MMR or not
            const Measure *search_measure = ctx.dom().tick2measure(loia::min(clef_tick, key_sig_tick));
            search_measure = search_measure->has_mm_rest() && ctx.conf().style_b(Sid::CREATE_MULTI_MEASURE_RESTS) ?
                                 search_measure->mm_rest() :
                                 search_measure;
            while (search_measure->tick() < m->tick() && (is_first_clef || is_first_key_sig)) {
                const System *sys = search_measure->system();
                if (is_first_clef && search_measure->tick() >= clef_tick) {
                    // Need to check previous measure for clef change if one not found in this measure
                    const Segment *clef_seg =
                        search_measure->rendered().find_first_r(SegmentType::CLEF | SegmentType::HEADER_CLEF, Fraction(0, 1));
                    const Measure *prev_meas = search_measure->prev_measure();
                    if (prev_meas && !clef_seg) {
                        clef_seg = prev_meas->rendered().find_segment(SegmentType::CLEF, m->tick());
                    }
                    if (clef_seg && clef_seg->enabled()) {
                        const Clef *c = to_clef(clef_seg->effective_element(track));
                        if (c && sys && sys->staff(staff_idx)->show()) {
                            is_first_clef = false;
                        }
                    }
                }
                if (is_first_key_sig && search_measure->tick() >= key_sig_tick) {
                    const Segment *ks_seg = search_measure->rendered().find_segment(SegmentType::KEY_SIG, search_measure->tick());
                    if (ks_seg && ks_seg->enabled()) {
                        const KeySig *ks = to_key_sig(ks_seg->effective_element(track));
                        if (ks && sys && sys->staff(staff_idx)->show()) {
                            is_first_key_sig = false;
                        }
                    }
                }
                search_measure = search_measure->next_measure_mm();
            }
        }

        c_segment = add_header_clef(m, is_first_system || is_first_clef, staff, ctx);

        k_segment = add_header_key_sig(m, is_first_system || is_first_key_sig, staff, ctx);

        ++staff_idx;
    }
    if (c_segment) {
        c_segment->create_shapes(ctx.mut_layout_data());
    }
    if (k_segment) {
        k_segment->create_shapes(ctx.mut_layout_data());
    }

    MeasureLayout::create_system_begin_bar_line(m, ctx);

    m->check_header(ctx.mut_layout_data());
}

void MeasureLayout::remove_system_header(const Measure *m, LayoutDataStore &store) {
    if (!m->header()) {
        return;
    }
    for (const auto *seg : m->rendered()) {
        if (seg->is_key_sig_type()) {
            bool key_sig_change_happens_here = false;
            for (const Staff *staff : m->score()->staves()) {
                if (staff->key_list()->count(m->tick().ticks()) > 0) {
                    key_sig_change_happens_here = true;
                    break;
                }
            }
            if (seg->header() && !key_sig_change_happens_here) {
                seg->set_enabled(false, store);
            }
        }
        if (!seg->header()) {
            break;
        }
        if (!seg->is_key_sig_type()) {
            seg->set_enabled(false, store);
        }
    }
    m->set_header(false, store);
}

void MeasureLayout::remove_system_header(const Measure *m, LayoutContext &ctx) { remove_system_header(m, ctx.mut_layout_data()); }

void MeasureLayout::add_system_trailer(const Measure *m, const Measure *nm, LayoutContext &ctx) {
    const loia::usize nstaves = ctx.dom().nstaves();
    bool system_break_hide_courtesy = false;
    if (const LayoutBreak *section_break_element = m->section_break_element()) {
        system_break_hide_courtesy = !section_break_element->show_courtesy();
    }

    // locate a time sig. in the next measure and, if found,
    // check if it has court. sig. turned off
    if (nm && ctx.conf().style_b(Sid::GEN_COURTESY_TIMESIG) && !system_break_hide_courtesy && !ctx.conf().is_float_mode()) {
        set_courtesy_time_sig(m, nm->tick(), m->end_tick(), SegmentType::TIME_SIG_ANNOUNCE, ctx);
    }

    // courtesy key signatures, clefs
    if (nm && ctx.conf().style_b(Sid::GEN_COURTESY_KEYSIG) && !system_break_hide_courtesy) {
        set_courtesy_key_sig(m, nm->tick(), m->end_tick(), SegmentType::KEY_SIG_ANNOUNCE, ctx);
    }

    const Segment *courtesy_clef_seg = m->rendered().find_segment_r(SegmentType::CLEF, m->ticks());
    if (courtesy_clef_seg) {
        for (staff_idx_t staff_idx = 0; staff_idx < nstaves; ++staff_idx) {
            const track_idx_t track = staff_idx * ::engrave::score::voices;

            const Clef *courtesy_clef = to_clef(courtesy_clef_seg->effective_element(track));
            if (courtesy_clef) {
                auto *clef_ldata = ctx.mut_ldata(courtesy_clef);
                clef_ldata->effective_small = true;
                clef_ldata->is_trailer = true;
            }
        }
    }
    if (courtesy_clef_seg) {
        courtesy_clef_seg->create_shapes(ctx.mut_layout_data());
    }

    m->check_trailer(ctx.mut_layout_data());
}

void MeasureLayout::remove_system_trailer(const Measure *m, LayoutContext &ctx) {
    for (const auto *seg : m->rendered().reversed().from(1)) {
        if (seg->is_chord_rest_type()) {
            break;
        }

        if (seg->is_clef_type()) {
            for (const EngravingItem *el : seg->effective_elements()) {
                if (!el) {
                    continue;
                }
                const Clef *clef = to_clef(el);
                auto *clef_ldata = ctx.mut_ldata(clef);
                clef_ldata->is_trailer = false;
                clef_ldata->effective_small.reset();
                TLayout::layout_clef(clef, clef_ldata, ctx.conf());
            }
            seg->create_shapes(ctx.mut_layout_data());
        }

        if (seg->is_time_tick_type() || !seg->trailer()) {
            continue;
        }

        if (seg->enabled()) {
            seg->set_enabled(false, ctx.mut_layout_data());
            seg->set_trailer(false, ctx.mut_layout_data());
        }
    }
    m->set_trailer(false, ctx.mut_layout_data());
}

void MeasureLayout::create_system_begin_bar_line(const Measure *m, LayoutContext &ctx) {
    if (!m->system()) {
        return;
    }
    const Segment *s = m->rendered().find_segment(SegmentType::BEGIN_BAR_LINE, m->tick());
    loia::usize n = 0;
    if (m->system()) {
        for (const SysStaff *sys_staff : m->system()->staves()) {
            if (sys_staff->show()) {
                ++n;
            }
        }
    }
    if ((n > 1 && ctx.conf().style_b(Sid::START_BARLINE_MULTIPLE)) ||
        (n == 1 && (ctx.conf().style_b(Sid::START_BARLINE_SINGLE) || m->system()->brackets().size()))) {
        if (!s) {
            s = m->get_rendered_segment_r(SegmentType::BEGIN_BAR_LINE, Fraction(0, 1), ctx.mut_layout_data());
        }
        for (track_idx_t track = 0; track < ctx.dom().ntracks(); track += ::engrave::score::voices) {
            const BarLine *bl = to_bar_line(s->effective_element(track));
            if (!bl) {
                BarLine *gen_bl = nullptr;
                {
                    ScopedLayoutAllocation layout_alloc(ctx.mut_layout_data());
                    gen_bl = Factory::create_bar_line(ctx.mut_layout_data().layout_dummy());
                }
                gen_bl->set_track(track);
                gen_bl->set_generated(true);
                gen_bl->set_bar_line_type(BarLineType::NORMAL);
                gen_bl->set_span_staff(true);
                s->add_generated(gen_bl, ctx.mut_layout_data());
                bl = gen_bl;
            }

            TLayout::layout_bar_line(bl, ctx.mut_ldata(bl), ctx);
        }
        s->create_shapes(ctx.mut_layout_data());
        s->set_enabled(true, ctx.mut_layout_data());
        s->set_header(true, ctx.mut_layout_data());
        m->set_header(true, ctx.mut_layout_data());
    } else if (s) {
        s->set_enabled(false, ctx.mut_layout_data());
    }
}

void MeasureLayout::stretch_measure_in_practice_mode(const Measure *m, double target_width, LayoutContext &ctx) {
    Measure::LayoutData *ldata = ctx.mut_ldata(m);
    ldata->set_width(target_width);

    //---------------------------------------------------
    //    compute stretch
    //---------------------------------------------------

    loia::BTreeMultiMap<double, const Segment *> springs;

    const auto *seg = m->rendered().enabled().first();
    double minimum_width = seg ? seg->x() : 0.0;
    for (const auto *rendered : m->rendered()) {
        const Segment &s = *rendered;
        s.set_stretch(1, ctx.mut_layout_data());

        //        if (!s.enabled() || !s.visible())
        //            ;continue;
        Fraction t = s.effective_ticks();
        if (t.is_not_zero()) {
            springs.emplace(0.0, &s);
        }
        minimum_width += s.width() + s.spacing();
    }

    //---------------------------------------------------
    //    compute 1/Force for a given Extend
    //---------------------------------------------------

    if (target_width > minimum_width) {
        double chord_rest_segments_width{0};
        for (auto i = springs.begin(); i != springs.end(); i++) {
            chord_rest_segments_width += i->second->width() + i->second->spacing();
        }

        double stretch = 1 + (target_width - minimum_width) / chord_rest_segments_width;

        //---------------------------------------------------
        //    distribute stretch to segments
        //---------------------------------------------------

        for (auto &i : springs) {
            i.second->set_stretch(stretch, ctx.mut_layout_data());
        }

        //---------------------------------------------------
        //    move segments to final position
        //---------------------------------------------------

        double x = seg ? seg->pos().x() : 0.0;
        for (const auto *s : m->rendered().enabled()) {
            double spacing = s->spacing();
            double width_without_spacing = s->width() - spacing;
            double segment_stretch = s->stretch();
            x += spacing * (engrave::base::real_is_null(segment_stretch) ? 1 : segment_stretch);
            ctx.mut_ldata(s)->set_pos_x(x);
            x += width_without_spacing * (engrave::base::real_is_null(segment_stretch) ? 1 : segment_stretch);
        }
    }

    //---------------------------------------------------
    //    layout individual elements
    //---------------------------------------------------

    for (const auto *rendered : m->rendered()) {
        const Segment &s = *rendered;
        if (!s.enabled()) {
            continue;
        }
        // After the rest of the spacing is calculated we position grace-notes-after.
        ChordLayout::reposition_grace_notes_after(&s, ctx.dom().ntracks(), ctx);
        for (const EngravingItem *e : s.effective_elements()) {
            if (!e) {
                continue;
            }
            ElementType t = e->type();
            staff_idx_t staff_idx = e->staff_idx();
            if (t == ElementType::MEASURE_REPEAT || (t == ElementType::REST && (m->is_mm_rest() || to_rest(e)->is_full_measure_rest()))) {
                //
                // element has to be centered in free space
                //    x1 - left measure position of free space
                //    x2 - right measure position of free space

                const auto *s1 = rendered_before(s).where([](const Segment &seg) { return seg.enabled(); }).first();
                const auto *s2 = rendered_after(s)
                                     .where([staff_idx](const Segment &seg) {
                                         return seg.enabled() && !seg.is_chord_rest_type() &&
                                                seg.effective_element(staff_idx * ::engrave::score::voices);
                                     })
                                     .first();
                double x1 = s1 ? s1->x() + s1->min_right() : 0;
                double x2 = s2 ? s2->x() - s2->min_left() : target_width;

                if (m->is_mm_rest()) {
                    const MMRest *mmrest = to_mm_rest(e);
                    //
                    // center multi measure rest
                    //
                    double d = ctx.conf().style_absolute(Sid::MULTI_MEASURE_REST_MARGIN);
                    double w = x2 - x1 - 2 * d;

                    ctx.mut_ldata(mmrest)->rest_width = w;
                    TLayout::layout_mm_rest(mmrest, ctx.mut_ldata(mmrest), ctx);
                    ctx.mut_ldata(e)->set_pos(x1 - s.x() + d, e->staff()->staff_height() * .5); // center vertically in measure
                    s.create_shape(staff_idx, ctx.mut_layout_data());
                } else { // if (rest->isFullMeasureRest()) {
                    //
                    // center full measure rest
                    //
                    ctx.mut_ldata(e)->set_pos_x((x2 - x1 - e->width()) * .5 + x1 - s.x() - e->ldata()->bbox().x());
                    s.create_shape(staff_idx, ctx.mut_layout_data()); // DEBUG
                }
            } else if (t == ElementType::REST) {
                ctx.mut_ldata(e)->set_pos_x(0);
            } else if (t == ElementType::CHORD) {
                const Chord *c = to_chord(e);
                if (c->tremolo_single_chord()) {
                    TremoloLayout::layout(c->tremolo_single_chord(), ctx);
                } else if (c->tremolo_two_chord()) {
                    const TremoloTwoChord *tr = c->tremolo_two_chord();
                    const Chord *c1 = tr->chord1();
                    const Chord *c2 = tr->chord2();
                    if (c1 && !c1->staff_move() && c2 && !c2->staff_move()) {
                        TremoloLayout::layout(tr, ctx);
                    }
                }
            } else if (t == ElementType::BAR_LINE) {
                ctx.mut_ldata(e)->set_pos_y(0.0);
                // for end barlines, x position was set in createEndBarLines
                if (s.segment_type() != SegmentType::END_BAR_LINE) {
                    ctx.mut_ldata(e)->set_pos_x(0.0);
                }
            }
        }
    }
}

void MeasureLayout::layout_time_tick_anchors(const Measure *m, LayoutContext &ctx) {
    bool darker = true;
    for (const auto *rendered : m->rendered()) {
        const Segment &segment = *rendered;
        if (!segment.is_time_tick_type()) {
            continue;
        }

        const Segment *ref_cr_seg = m->find_segment_r(SegmentType::CHORD_REST, segment.rtick());
        if (!(ref_cr_seg && ref_cr_seg->is_active())) {
            ref_cr_seg = rendered_before(segment, SegmentType::CHORD_REST).where([](const Segment &s) { return s.is_active(); }).first();
        }

        if (!ref_cr_seg || ref_cr_seg->effective_ticks().is_zero()) {
            continue;
        }

        Fraction ref_seg_duration = ref_cr_seg->effective_ticks();
        Fraction this_duration = segment.effective_ticks();
        Fraction relative_tick = segment.rtick() - ref_cr_seg->rtick();

        const Segment *next_seg = m->find_segment_r(SegmentType::CHORD_REST, ref_cr_seg->rtick() + ref_cr_seg->effective_ticks());
        if (!(next_seg && next_seg->is_active())) {
            next_seg = m->rendered().find_segment_r(SegmentType::BAR_LINE_TYPES, ref_cr_seg->rtick() + ref_cr_seg->effective_ticks());
        }
        double width = next_seg ? next_seg->x() - ref_cr_seg->x() : ref_cr_seg->width();

        double relative_x = width * (relative_tick.to_double() / ref_cr_seg->effective_ticks().to_double());
        double relative_width = width * (this_duration.to_double() / ref_seg_duration.to_double());

        ctx.mut_ldata(&segment)->set_pos_x(ref_cr_seg->x() + relative_x);
        ctx.mut_ldata(&segment)->set_width(relative_width);

        for (const EngravingItem *item : segment.effective_elements()) {
            if (item) {
                TLayout::layout_item(item, ctx);
                ctx.mut_ldata(to_time_tick_anchor(item))->set_darker(darker);
            }
        }
        darker = !darker;
    }
}

//---------------------------------------------------------
//   layoutPartialWidth
///   Layout staff lines for the specified width only, aligned
///   to the left or right of the measure
//---------------------------------------------------------

void MeasureLayout::layout_partial_width(const Measure *m, staff_idx_t staff_idx, StaffLinesData &data, LayoutContext &ctx, double w,
                                         double w_partial, bool align_right) {
    const Staff *s = m->score()->staff(staff_idx);
    const double spatium_value = s ? s->spatium(m->tick()) : m->style().spatium();
    w_partial *= spatium_value;
    double dist = spatium_value;
    data.pos = PointF(0.0, 0.0);
    data.mask.clear();
    data.track = staff_idx * ::engrave::score::voices;
    data.spatium = spatium_value;
    int lines_value;
    if (s) {
        data.mag = s->staff_mag(m->tick());
        data.visible = !s->is_lines_invisible(m->tick());
        data.color = s->color(m->tick());
        const StaffType *st = s->staff_type(m->tick());
        dist *= st->line_distance().val();
        lines_value = st->lines();
        data.pos.set_y(st->yoffset().val() * spatium_value);
    } else {
        data.mag = 1.0;
        data.visible = true;
        lines_value = 5;
        data.color = m->configuration()->default_color();
    }
    data.lw = ctx.conf().style_s(Sid::STAFF_LINE_WIDTH).val() * spatium_value;
    double x1 = data.pos.x();
    double x2 = x1 + w;
    double y = data.pos.y();
    data.bbox = RectF(x1, -data.lw * .5 + y, w, (lines_value - 1) * dist + data.lw);

    if (lines_value == 1) {
        double extra_size = spatium_value;
        data.bbox = data.bbox.adjusted(0, -extra_size, 0, extra_size);
    }

    data.lines.clear();
    data.lines.reserve(lines_value);
    for (int i = 0; i < lines_value; ++i) {
        if (align_right) {
            data.lines.push_back(LineF(x2 - w_partial, y, x2, y));
        } else {
            data.lines.push_back(LineF(x1, y, x1 + w_partial, y));
        }
        y += dist;
    }
}

void MeasureLayout::update_key_signatures(const Measure *measure, LayoutContext &ctx) {
    const Measure *prev_measure = measure->prev_measure();
    if (!prev_measure || !prev_measure->repeat_end()) {
        return;
    }
    for (const auto *rendered : measure->rendered()) {
        const Segment &seg = *rendered;
        if (!seg.is_type(SegmentType::KEY_SIG_TYPES)) {
            continue;
        }

        for (const EngravingItem *el : seg.effective_elements()) {
            if (!el) {
                continue;
            }

            const KeySig *ks = to_key_sig(el);

            TLayout::layout_key_sig(ks, ctx.mut_ldata(ks), ctx.conf());
        }
    }
}
