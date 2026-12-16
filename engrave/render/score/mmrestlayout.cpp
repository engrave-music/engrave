module;
#include "engrave/base/macros/global.h"
#include "engrave/score/macros.h"

module engrave.render;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;
import engrave.score.editing;
import :system;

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

using namespace engrave::score;
using namespace engrave::score::rendering::score;

// MMR measures are display overlays. Authored items stay on real measures;
// visible overlays own copies with no source identity or semantic registration.
static EngravingItem *display_copy(LayoutDataStore &store, const EngravingItem &source, EngravingItem &parent) {
    EngravingItem *copy = source.clone_layout();
    copy->set_ownership_parent(&parent);
    store.register_layout_copy(source, *copy);
    return copy;
}

void MMRestLayout::clear_display_copies(Measure *measure, LayoutDataStore &store) {
    store.retire_measure_borrowers(*measure);
    store.clear_layout_copies(*measure);
    const auto items = measure->el().to_vec();
    for (auto *item : items) {
        if (!item->is_layout_copy()) continue;
        measure->remove_layout_element(item);
        delete item;
    }
    for (Segment &segment : measure->segments()) {
        const auto annotations = segment.annotations().to_vec();
        for (auto *item : annotations) {
            if (item->is_layout_copy()) segment.remove_layout_copy(item);
        }
        loia::SmallVec<EngravingItem *, 8> elements;
        for (EngravingItem *el : segment.elist()) elements.push_back(el);
        for (auto *item : elements) {
            if (item && item->is_layout_copy()) segment.remove_layout_copy(item);
        }
    }
}

void MMRestLayout::reuse_existing_mm_rest(LayoutContext &ctx, Measure *measure, Fraction len) {
    const Fraction old_len = measure->ticks();
    if (old_len != len) {
        for (const auto type : loia::Array{SegmentType::END_BAR_LINE, SegmentType::CLEF, SegmentType::BREATH}) {
            if (Segment *segment = measure->find_rendered_segment_r_mut(type, old_len)) segment->set_rtick(len);
        }
        measure->set_ticks(len);
    }
    MeasureLayout::remove_system_trailer(measure, ctx);
}

//---------------------------------------------------------
//   createMMRest
//    create a multimeasure rest
//    from firstMeasure to lastMeasure (inclusive)
//---------------------------------------------------------

void MMRestLayout::create_mm_rest(LayoutContext &ctx, const Measure *first_measure, const Measure *last_measure, const Fraction &len) {
    int num_measures_in_mm_rest = 1;
    if (first_measure != last_measure) {
        for (const auto *m : first_measure->score()->measures_view().from(first_measure->list_index() + 1)) {
            ++num_measures_in_mm_rest;
            if (m->mm_rest()) {
                apply_change_mmrest(m, nullptr, ctx.mut_layout_data());
            }
            if (m == last_measure) {
                break;
            }
        }
    }

    // mmrMeasure coexists with n undisplayed measures of rests
    Measure *mmr_measure = first_measure->mm_rest();
    if (mmr_measure && mmr_measure->mstaves().size() != first_measure->mstaves().size()) {
        apply_change_mmrest(first_measure, nullptr, ctx.mut_layout_data());
        mmr_measure = nullptr;
    }
    if (mmr_measure) {
        reuse_existing_mm_rest(ctx, mmr_measure, len);
    } else {
        mmr_measure = ctx.mut_layout_data().create_mm_rest();
        mmr_measure->set_ticks(len);
        mmr_measure->set_tick(first_measure->tick());
        apply_change_mmrest(first_measure, mmr_measure, ctx.mut_layout_data());
    }
    mmr_measure->set_tick(first_measure->tick());
    mmr_measure->set_timesig(first_measure->timesig());
    mmr_measure->set_repeat_count(last_measure->repeat_count());
    mmr_measure->set_mm_rest_count(num_measures_in_mm_rest);
    mmr_measure->set_measure_number(first_measure->measure_number());

    ctx.mut_ldata(mmr_measure)->mm_rest_first = first_measure;
    ctx.mut_ldata(mmr_measure)->mm_rest_last = last_measure;

    mmr_measure->set_repeat_start(first_measure->repeat_start() || last_measure->repeat_start());
    mmr_measure->set_repeat_end(first_measure->repeat_end() || last_measure->repeat_end());

    Segment *chord_rest_seg = mmr_measure->ensure_segment_r(SegmentType::CHORD_REST, Fraction(0, 1));
    for (loia::usize staff_idx = 0; staff_idx < ctx.dom().nstaves(); ++staff_idx) {
        track_idx_t track = staff_idx * ::engrave::score::voices;
        EngravingItem *existing = chord_rest_seg->effective_element(track);
        if (!existing) {
            MMRest *mmr = Factory::create_mm_rest(chord_rest_seg);
            mmr->set_duration_type(DurationType::V_MEASURE);
            mmr->set_ticks(mmr_measure->ticks());
            mmr->set_track(track);
            chord_rest_seg->add(mmr);
        } else if (existing->is_mm_rest()) {
            // a reused mmrMeasure may have changed length, so keep its MM rests in sync
            to_mm_rest(existing)->set_ticks(mmr_measure->ticks());
        }
    }

    populate_display_copies(first_measure, last_measure, mmr_measure, ctx);
}

void MMRestLayout::populate_display_copies(const Measure *first_measure, const Measure *last_measure, Measure *mmr_measure,
                                           LayoutContext &ctx) {
    clear_display_copies(mmr_measure, ctx.mut_layout_data());
    // Jumps and breaks belong to the last real measure; left markers to the first.
    loia::Vec<const EngravingItem *> items;
    for (const EngravingItem *item : last_measure->el()) {
        items.push_back(item);
    }
    for (const EngravingItem *item : first_measure->el()) {
        if (item->is_marker() && first_measure != last_measure) items.push_back(item);
    }
    for (const EngravingItem *item : items) mmr_measure->add_layout_element(display_copy(ctx.mut_layout_data(), *item, *mmr_measure));
    mmr_measure->set_repeat_jump(last_measure->repeat_jump());
    mmr_measure->set_page_break(last_measure->page_break());
    mmr_measure->set_line_break(last_measure->line_break());
    mmr_measure->set_section_break(last_measure->section_break());
    mmr_measure->set_no_break(last_measure->no_break());

    for (staff_idx_t staff = 0; staff < first_measure->mstaves().size(); ++staff) {
        const auto &source = first_measure->mstaves()[staff];
        auto &target = mmr_measure->mstaves()[staff];
        const MMRestDecoration *record = nullptr;
        const MeasureId last_id = EngravingObject::dom_handle(last_measure);
        for (const auto &entry : source.decorations) {
            if (entry.last == last_id) {
                record = &entry;
                break;
            }
        }
        auto *slot = mmr_measure->first(SegmentType::CHORD_REST)->effective_element(staff2track(staff));
        if (slot && slot->is_mm_rest()) {
            auto *rest = to_mm_rest(slot);
            for (auto *child : rest->el().to_vec()) {
                rest->remove(child);
                delete child;
            }
            static const MMRestDecoration defaults;
            (record ? *record : defaults).apply(*rest);
            if (record)
                for (auto id : record->children)
                    rest->add(display_copy(ctx.mut_layout_data(), *first_measure->score()->resolve(id), *rest));
        }
        delete target.vspacer_up();
        delete target.vspacer_down();
        target.set_vspacer_up(nullptr);
        target.set_vspacer_down(nullptr);
        if (record) {
            auto add_spacer = [&](SpacerType type, Spatium gap) {
                ScopedLayoutAllocation allocation(ctx.mut_layout_data());
                auto *spacer = Factory::create_spacer(mmr_measure);
                spacer->set_track(staff2track(staff));
                spacer->set_spacer_type(type);
                spacer->set_gap(gap);
                mmr_measure->add(spacer);
            };
            if (record->up) add_spacer(SpacerType::UP, *record->up);
            if (record->down) add_spacer(record->fixed ? SpacerType::FIXED : SpacerType::DOWN, *record->down);
        }
        delete target.measure_number();
        target.set_measure_number(nullptr);
        if (const auto *number = source.measure_number(); number && !number->generated())
            mmr_measure->add(display_copy(ctx.mut_layout_data(), *number, *mmr_measure));
        delete target.mm_range_text();
        target.set_mm_range_text(nullptr);
        if (const auto *range = source.mm_range_text(); range && !range->generated())
            mmr_measure->add(display_copy(ctx.mut_layout_data(), *range, *mmr_measure));
    }
    for (const auto type : loia::Array{SegmentType::HEADER_CLEF, SegmentType::CLEF})
        copy_elements(first_measure->find_segment_r(type, Fraction(0, 1)), mmr_measure, Fraction(0, 1), ctx, false);
    if (const auto *source = last_measure->find_segment_r(SegmentType::KEY_SIG, last_measure->ticks())) {
        auto *target = copy_elements(source, mmr_measure, mmr_measure->ticks(), ctx, false);
        target->set_end_of_measure_change(source->end_of_measure_change());
    }

    // set mmrMeasure with same barline as last underlying measure
    const Segment *last_measure_end_barline_seg = last_measure->rendered().find_segment_r(SegmentType::END_BAR_LINE, last_measure->ticks());
    copy_elements(last_measure_end_barline_seg, mmr_measure, mmr_measure->ticks(), ctx, false, true);

    // if last underlying measure ends with clef change, show same at end of mmrest
    const Segment *last_measure_clef_seg =
        last_measure->find_segment_r(SegmentType::CLEF | SegmentType::HEADER_CLEF, last_measure->ticks());
    copy_elements(last_measure_clef_seg, mmr_measure, mmr_measure->ticks(), ctx, false);

    // further check for clefs
    const Segment *underlying_clef_seg = last_measure->find_segment_r(SegmentType::CLEF, last_measure->ticks());
    Segment *mmr_clef_seg = copy_elements(underlying_clef_seg, mmr_measure, mmr_measure->ticks(), ctx, false);

    if (underlying_clef_seg && mmr_clef_seg) {
        mmr_clef_seg->set_enabled(underlying_clef_seg->enabled());
        mmr_clef_seg->set_trailer(underlying_clef_seg->trailer());
    }

    // check for time signature
    const Segment *underlying_time_sig_seg = first_measure->find_segment_r(SegmentType::TIME_SIG, Fraction(0, 1));
    Segment *mmr_time_sig_seg = copy_elements(underlying_time_sig_seg, mmr_measure, Fraction(0, 1), ctx, false);

    if (underlying_time_sig_seg && mmr_time_sig_seg) {
        mmr_time_sig_seg->set_enabled(underlying_time_sig_seg->enabled());
        mmr_time_sig_seg->set_header(underlying_time_sig_seg->header());
    }

    // check for end of measure time signature
    const Segment *underlying_end_time_sig_seg = last_measure->find_segment_r(SegmentType::TIME_SIG, last_measure->ticks());
    Segment *mmr_end_time_sig_seg = copy_elements(underlying_end_time_sig_seg, mmr_measure, mmr_measure->ticks(), ctx, false);

    if (underlying_end_time_sig_seg && mmr_end_time_sig_seg) {
        mmr_end_time_sig_seg->set_enabled(underlying_end_time_sig_seg->enabled());
        mmr_end_time_sig_seg->set_header(underlying_end_time_sig_seg->header());
        mmr_end_time_sig_seg->set_end_of_measure_change(underlying_end_time_sig_seg->end_of_measure_change());
    }

    // check for end of measure breaths
    const Segment *underlying_breath_seg = last_measure->find_segment_r(SegmentType::BREATH, last_measure->ticks());
    copy_elements(underlying_breath_seg, mmr_measure, mmr_measure->ticks(), ctx, false);

    // check for ambitus
    const Segment *underlying_ambitus_seg = first_measure->find_segment_r(SegmentType::AMBITUS, Fraction(0, 1));
    copy_elements(underlying_ambitus_seg, mmr_measure, Fraction(0, 1), ctx, false);

    // check for key signature
    const Segment *underlying_key_sig_seg = first_measure->find_segment_r(SegmentType::KEY_SIG, Fraction(0, 1));
    Segment *mmr_key_sig_seg = copy_elements(underlying_key_sig_seg, mmr_measure, Fraction(0, 1), ctx, false);

    if (underlying_key_sig_seg && mmr_key_sig_seg) {
        mmr_key_sig_seg->set_enabled(underlying_key_sig_seg->enabled());
        mmr_key_sig_seg->set_header(underlying_key_sig_seg->header());
    }

    mmr_measure->check_header(ctx.mut_layout_data());
    mmr_measure->check_trailer(ctx.mut_layout_data());

    // check for rehearsal mark etc.
    Segment *mmr_chord_rest_seg = mmr_measure->ensure_segment_r(SegmentType::CHORD_REST, Fraction(0, 1));
    const Segment *underlying_cr_seg = first_measure->find_segment_r(SegmentType::CHORD_REST, Fraction(0, 1));
    copy_annotations(underlying_cr_seg, mmr_chord_rest_seg, ctx, false);
}

void MMRestLayout::copy_annotations(const Segment *source, Segment *display, const LayoutContext &ctx, bool check_visibility) {
    if (!source || !display) return;
    for (const EngravingItem *item : source->effective_annotations()) {
        if (!mm_rest_annotation(item->type())) continue;
        if (const auto *existing = ctx.mut_layout_data().layout_copy(*item); existing && existing->ownership_parent() == display) continue;
        if (check_visibility && (!item->visible() || !ctx.dom().staff(item->staff_idx())->layout_show())) continue;
        display->add_layout_annotation(display_copy(ctx.mut_layout_data(), *item, *display));
    }
}

Segment *MMRestLayout::copy_elements(const Segment *source, Measure *measure, const Fraction &tick, LayoutContext &ctx,
                                     bool check_visibility, bool rendered_source) {
    if (!source) return nullptr;
    Segment *display = measure->get_segment_r(source->segment_type(), tick);
    for (staff_idx_t staff = 0; staff < ctx.dom().nstaves(); ++staff) {
        const auto track = staff2track(staff);
        const EngravingItem *item = rendered_source ? source->effective_element(track) : source->element(track);
        if (!item || !item->visible() || (check_visibility && !ctx.dom().staff(staff)->layout_show())) continue;
        if (auto *old = display->element(track)) {
            ctx.mut_layout_data().retire_measure_borrowers(*measure);
            ctx.mut_layout_data().retire_layout_copy(*old);
            display->set_element(track, nullptr);
            delete old;
        }
        display->set_element(track, display_copy(ctx.mut_layout_data(), *item, *display));
    }
    copy_annotations(source, display, ctx, check_visibility);
    return display;
}

void MMRestLayout::create_multi_measure_rests_if_need(const Measure *first_measure, LayoutContext &ctx) {

    if (ctx.dom().nstaves() == 0) {
        return;
    }

    if (ctx.conf().style_b(Sid::CREATE_MULTI_MEASURE_RESTS)) {
        const auto run = mm_rest_run(*first_measure->score(), first_measure->style(), first_measure);
        if (const auto *last_measure = run.last) {
            create_mm_rest(ctx, first_measure, last_measure, run.duration);
            ctx.mut_state().set_cur_measure(first_measure->mm_rest());
            ctx.mut_state().set_next_measure(ctx.conf().is_show_v_box() ? last_measure->next() : last_measure->next_measure());
            return;
        }
    }
    if (auto *old = first_measure->mm_rest()) {
        remove_mm_rest_elements(old, ctx);
        apply_change_mmrest(first_measure, nullptr, ctx.mut_layout_data());
    }
}

void MMRestLayout::remove_mm_rest_elements(Measure *measure, LayoutContext &ctx) { clear_display_copies(measure, ctx.mut_layout_data()); }

void MMRestLayout::layout_mm_rest_range(const Measure *m, LayoutContext &ctx) {
    if (!m->is_mm_rest() || !ctx.conf().style_b(Sid::MM_REST_SHOW_MEASURE_NUMBER_RANGE)) {
        // Remove existing
        for (unsigned staff_idx = 0; staff_idx < m->mstaves().size(); ++staff_idx) {
            const MStaff &ms = m->mstaves()[staff_idx];
            MMRestRange *rr = ms.mm_range_text();
            if (rr && (m->is_mm_rest() || rr->generated())) {
                if (Measure *mut_m = ctx.mut_layout_data().dom_pool().get(MeasureId{m->dom_id()})) {
                    mut_m->remove(rr);
                    delete rr;
                }
            }
        }

        return;
    }

    loia::String s;
    if (m->mm_rest_count() > 1) {
        // middle char is an en dash (not em)
        s = engrave::base::text_ops::arg("%1–%2", m->measure_number() + 1, m->measure_number() + m->mm_rest_count());
    } else {
        // If the minimum range to create a mmrest is set to 1,
        // then simply show the measure number as there is no range
        s = engrave::base::text_ops::number(m->measure_number() + 1);
    }

    for (unsigned staff_idx = 0; staff_idx < m->mstaves().size(); ++staff_idx) {
        const MStaff &ms = m->mstaves()[staff_idx];
        MMRestRange *rr = ms.mm_range_text();
        if (!rr) {
            Measure *mut_m = ctx.mut_layout_data().dom_pool().get(MeasureId{m->dom_id()});
            if (!mut_m) continue;
            rr = Factory::create_mm_rest_range(mut_m);
            rr->set_track(staff_idx * ::engrave::score::voices);
            rr->set_generated(true);
            mut_m->add(rr);
        }
        // setXmlText is reimplemented to take care of brackets
        rr->set_plain_text(s);
        TLayout::layout_mm_rest_range(rr, ctx.mut_ldata(rr), ctx);
    }
}
