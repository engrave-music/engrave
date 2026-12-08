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
#include "mmrestlayout.h"

#include <loia/array.h>
#include <loia/flat_set.h>
#include <loia/hash_map.h>
#include <loia/types.h>

#include "dom/barline.h"
#include "dom/factory.h"
#include "dom/layoutbreak.h"
#include "dom/marker.h"
#include "dom/measure.h"
#include "dom/measurenumber.h"
#include "dom/mmrest.h"
#include "dom/mmrestrange.h"
#include "dom/score.h"
#include "dom/segment.h"
#include "dom/sharedpart.h"
#include "dom/staff.h"
#include "editing/editmeasures.h"
#include "engraving/dom/dummyparent.h"
#include "global/types/text_ops.h"
#include "layoutdatastore.h"
#include "log.h"
#include "measurelayout.h"
#include "tlayout.h"

using namespace mu::engraving;
using namespace mu::engraving::rendering::score;

static const auto break_types = [] {
    constexpr ElementType entries[] = {
        ElementType::TEMPO_TEXT,
        ElementType::REHEARSAL_MARK,
        ElementType::HARMONY,
        ElementType::STAFF_TEXT,
        ElementType::EXPRESSION,
        ElementType::DYNAMIC,
        ElementType::SYSTEM_TEXT,
        ElementType::TRIPLET_FEEL,
        ElementType::PLAYTECH_ANNOTATION,
        ElementType::CAPO,
        ElementType::INSTRUMENT_CHANGE,
        ElementType::STRING_TUNINGS,
        ElementType::SYMBOL,
        ElementType::FRET_DIAGRAM,
        ElementType::HARP_DIAGRAM,
        ElementType::PLAY_COUNT_TEXT,
        ElementType::FERMATA,
    };
    return loia::HashSet<ElementType>::from_span(entries);
}();

static const auto always_break_types = [] {
    constexpr ElementType entries[] = {ElementType::TEMPO_TEXT, ElementType::REHEARSAL_MARK};
    return loia::HashSet<ElementType>::from_span(entries);
}();

static const auto conditional_break_types = [] {
    constexpr ElementType entries[] = {
        ElementType::HARMONY,
        ElementType::STAFF_TEXT,
        ElementType::EXPRESSION,
        ElementType::DYNAMIC,
        ElementType::SYSTEM_TEXT,
        ElementType::TRIPLET_FEEL,
        ElementType::PLAYTECH_ANNOTATION,
        ElementType::CAPO,
        ElementType::INSTRUMENT_CHANGE,
        ElementType::STRING_TUNINGS,
        ElementType::SYMBOL,
        ElementType::FRET_DIAGRAM,
        ElementType::HARP_DIAGRAM,
    };
    return loia::HashSet<ElementType>::from_span(entries);
}();

// MMR measures are display overlays. Authored items stay on real measures;
// visible overlays own copies with no source identity or semantic registration.
static EngravingItem *display_copy(const EngravingItem &source, EngravingItem &parent) {
    EngravingItem *copy = source.clone_layout();
    copy->set_ownership_parent(&parent);
    parent.score()->register_layout_copy(source, *copy);
    return copy;
}

void MMRestLayout::clear_display_copies(Measure *measure) {
    if (auto *store = measure->score()->layout_data_store()) store->retire_measure_borrowers(*measure);
    measure->score()->clear_layout_copies(*measure);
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
            if (Segment *segment = measure->find_rendered_segment_r(type, old_len)) segment->set_rtick(len);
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

void MMRestLayout::create_mm_rest(LayoutContext &ctx, Measure *first_measure, Measure *last_measure, const Fraction &len) {
    int num_measures_in_mm_rest = 1;
    if (first_measure != last_measure) {
        for (Measure *m = first_measure->next_measure(); m; m = m->next_measure()) {
            ++num_measures_in_mm_rest;
            if (m->mm_rest()) {
                apply_change_mmrest(m, nullptr);
            }
            if (m == last_measure) {
                break;
            }
        }
    }

    // mmrMeasure coexists with n undisplayed measures of rests
    Measure *mmr_measure = first_measure->mm_rest();
    if (mmr_measure) {
        reuse_existing_mm_rest(ctx, mmr_measure, len);
    } else {
        {
            ScopedLayoutAllocation layout_alloc(ctx.mut_dom().score());
            mmr_measure = Factory::create_measure(ctx.mut_dom().score());
        }
        mmr_measure->set_ticks(len);
        mmr_measure->set_tick(first_measure->tick());
        apply_change_mmrest(first_measure, mmr_measure);
    }
    mmr_measure->set_tick(first_measure->tick());
    mmr_measure->set_timesig(first_measure->timesig());
    mmr_measure->set_repeat_count(last_measure->repeat_count());
    mmr_measure->set_mm_rest_count(num_measures_in_mm_rest);
    mmr_measure->set_measure_number(first_measure->measure_number());

    mmr_measure->mutldata()->mm_rest_first = first_measure;
    mmr_measure->mutldata()->mm_rest_last = last_measure;

    mmr_measure->set_repeat_start(first_measure->repeat_start() || last_measure->repeat_start());
    mmr_measure->set_repeat_end(first_measure->repeat_end() || last_measure->repeat_end());

    Segment *chord_rest_seg = mmr_measure->ensure_segment_r(SegmentType::CHORD_REST, Fraction(0, 1));
    for (loia::usize staff_idx = 0; staff_idx < ctx.dom().nstaves(); ++staff_idx) {
        track_idx_t track = staff_idx * ::mu::engraving::voices;
        EngravingItem *existing = chord_rest_seg->effective_element(track);
        if (!existing) {
            MMRest *mmr = Factory::create_mm_rest(chord_rest_seg);
            mmr->set_duration_type(DurationType::V_MEASURE);
            mmr->set_ticks(mmr_measure->ticks());
            mmr->set_track(track);
            ctx.mut_dom().add_element_tracked(mmr);
        } else if (existing->is_mm_rest()) {
            // a reused mmrMeasure may have changed length, so keep its MM rests in sync
            to_mm_rest(existing)->set_ticks(mmr_measure->ticks());
        }
    }

    populate_display_copies(first_measure, last_measure, mmr_measure, ctx);
}

void MMRestLayout::populate_display_copies(Measure *first_measure, Measure *last_measure, Measure *mmr_measure, LayoutContext &ctx) {
    clear_display_copies(mmr_measure);
    // Jumps and breaks belong to the last real measure; left markers to the first.
    loia::Vec<EngravingItem *> items = last_measure->el().to_vec();
    for (EngravingItem *item : first_measure->el()) {
        if (item->is_marker() && first_measure != last_measure) items.push_back(item);
    }
    for (const auto *item : items) mmr_measure->add_layout_element(display_copy(*item, *mmr_measure));
    mmr_measure->set_repeat_jump(last_measure->repeat_jump());
    mmr_measure->set_page_break(last_measure->page_break());
    mmr_measure->set_line_break(last_measure->line_break());
    mmr_measure->set_section_break(last_measure->section_break());
    mmr_measure->set_no_break(last_measure->no_break());

    for (staff_idx_t staff = 0; staff < first_measure->mstaves().size(); ++staff) {
        const auto &source = first_measure->mstaves()[staff];
        auto &target = mmr_measure->mstaves()[staff];
        if (auto *number = source.measure_number(); number && !number->generated()) {
            delete target.measure_number();
            target.set_measure_number(nullptr);
            mmr_measure->add(display_copy(*number, *mmr_measure));
        }
        if (auto *range = source.mm_range_text(); range && !range->generated()) {
            delete target.mm_range_text();
            target.set_mm_range_text(nullptr);
            mmr_measure->add(display_copy(*range, *mmr_measure));
        }
    }
    for (const auto type : loia::Array{SegmentType::HEADER_CLEF, SegmentType::CLEF})
        copy_elements(first_measure->find_segment_r(type, Fraction(0, 1)), mmr_measure, Fraction(0, 1), ctx, false);
    if (auto *source = last_measure->find_segment_r(SegmentType::KEY_SIG, last_measure->ticks())) {
        auto *target = copy_elements(source, mmr_measure, mmr_measure->ticks(), ctx, false);
        target->set_end_of_measure_change(source->end_of_measure_change());
    }

    // set mmrMeasure with same barline as last underlying measure
    Segment *last_measure_end_barline_seg = last_measure->find_rendered_segment_r(SegmentType::END_BAR_LINE, last_measure->ticks());
    copy_elements(last_measure_end_barline_seg, mmr_measure, mmr_measure->ticks(), ctx, false, true);

    // if last underlying measure ends with clef change, show same at end of mmrest
    Segment *last_measure_clef_seg = last_measure->find_segment_r(SegmentType::CLEF | SegmentType::HEADER_CLEF, last_measure->ticks());
    copy_elements(last_measure_clef_seg, mmr_measure, mmr_measure->ticks(), ctx, false);

    // further check for clefs
    Segment *underlying_clef_seg = last_measure->find_segment_r(SegmentType::CLEF, last_measure->ticks());
    Segment *mmr_clef_seg = copy_elements(underlying_clef_seg, mmr_measure, mmr_measure->ticks(), ctx, false);

    if (underlying_clef_seg && mmr_clef_seg) {
        mmr_clef_seg->set_enabled(underlying_clef_seg->enabled());
        mmr_clef_seg->set_trailer(underlying_clef_seg->trailer());
    }

    // check for time signature
    Segment *underlying_time_sig_seg = first_measure->find_segment_r(SegmentType::TIME_SIG, Fraction(0, 1));
    Segment *mmr_time_sig_seg = copy_elements(underlying_time_sig_seg, mmr_measure, Fraction(0, 1), ctx, false);

    if (underlying_time_sig_seg && mmr_time_sig_seg) {
        mmr_time_sig_seg->set_enabled(underlying_time_sig_seg->enabled());
        mmr_time_sig_seg->set_header(underlying_time_sig_seg->header());
    }

    // check for end of measure time signature
    Segment *underlying_end_time_sig_seg = last_measure->find_segment_r(SegmentType::TIME_SIG, last_measure->ticks());
    Segment *mmr_end_time_sig_seg = copy_elements(underlying_end_time_sig_seg, mmr_measure, mmr_measure->ticks(), ctx, false);

    if (underlying_end_time_sig_seg && mmr_end_time_sig_seg) {
        mmr_end_time_sig_seg->set_enabled(underlying_end_time_sig_seg->enabled());
        mmr_end_time_sig_seg->set_header(underlying_end_time_sig_seg->header());
        mmr_end_time_sig_seg->set_end_of_measure_change(underlying_end_time_sig_seg->end_of_measure_change());
    }

    // check for end of measure breaths
    Segment *underlying_breath_seg = last_measure->find_segment_r(SegmentType::BREATH, last_measure->ticks());
    copy_elements(underlying_breath_seg, mmr_measure, mmr_measure->ticks(), ctx, false);

    // check for ambitus
    Segment *underlying_ambitus_seg = first_measure->find_segment_r(SegmentType::AMBITUS, Fraction(0, 1));
    copy_elements(underlying_ambitus_seg, mmr_measure, Fraction(0, 1), ctx, false);

    // check for key signature
    Segment *underlying_key_sig_seg = first_measure->find_segment_r(SegmentType::KEY_SIG, Fraction(0, 1));
    Segment *mmr_key_sig_seg = copy_elements(underlying_key_sig_seg, mmr_measure, Fraction(0, 1), ctx, false);

    if (underlying_key_sig_seg && mmr_key_sig_seg) {
        mmr_key_sig_seg->set_enabled(underlying_key_sig_seg->enabled());
        mmr_key_sig_seg->set_header(underlying_key_sig_seg->header());
    }

    mmr_measure->check_header();
    mmr_measure->check_trailer();

    // check for rehearsal mark etc.
    Segment *mmr_chord_rest_seg = mmr_measure->ensure_segment_r(SegmentType::CHORD_REST, Fraction(0, 1));
    Segment *underlying_cr_seg = first_measure->find_segment_r(SegmentType::CHORD_REST, Fraction(0, 1));
    copy_annotations(underlying_cr_seg, mmr_chord_rest_seg, ctx, false);
}

void MMRestLayout::copy_annotations(const Segment *source, Segment *display, const LayoutContext &ctx, bool check_visibility) {
    if (!source || !display) return;
    for (const EngravingItem *item : source->rendered_annotations()) {
        if (!muse::contains(::break_types, item->type())) continue;
        if (const auto *existing = display->score()->layout_copy(*item); existing && existing->ownership_parent() == display) continue;
        if (check_visibility && (!item->visible() || !ctx.dom().staff(item->staff_idx())->layout_show())) continue;
        display->add_layout_annotation(display_copy(*item, *display));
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
            if (auto *store = display->score()->layout_data_store()) {
                store->retire_measure_borrowers(*measure);
                store->retire_layout_copy(*old);
            }
            display->set_element(track, nullptr);
            delete old;
        }
        display->set_element(track, display_copy(*item, *display));
    }
    copy_annotations(source, display, ctx, check_visibility);
    return display;
}

// MMRs are chosen before stave sharing can expose music on the shared or origin staves.
static bool staff_contributes_to_mm_rest(const Staff *staff) {
    const auto *shared = staff->part()->shared_part();
    return staff->layout_show() || (shared && shared->layout_show() && shared->layout_visible_staves_count() > 0);
}

bool MMRestLayout::valid_mm_rest_measure(const LayoutContext &ctx, const Measure *m) {
    if (m->exclude_from_numbering()) {
        return false;
    }

    const loia::usize nstaves = ctx.dom().nstaves();
    for (staff_idx_t staff_idx = 0; staff_idx < nstaves; ++staff_idx) {
        if (staff_contributes_to_mm_rest(ctx.dom().staff(staff_idx)) && m->is_measure_repeat_group(staff_idx)) {
            return false;
        }
    }

    int n = 0;
    for (const Segment *s = m->first(); s; s = s->next()) {
        for (const EngravingItem *e : s->rendered_annotations()) {
            if (e->staff_idx() >= nstaves || !staff_contributes_to_mm_rest(e->staff()) || !e->visible()) {
                continue;
            }
            if (muse::contains(::break_types, e->type()) && !s->rtick().is_zero()) {
                // play count text and fermatas are permitted at the end of a measure
                if (!e->is_play_count_text() && !e->is_fermata()) {
                    return false;
                }
            }
        }
        loia::usize tracks = ctx.dom().ntracks();
        if (!s->is_chord_rest_type()) {
            continue;
        }
        bool rest_found = false;
        for (track_idx_t track = 0; track < tracks; ++track) {
            if ((track % ::mu::engraving::voices) == 0 && !staff_contributes_to_mm_rest(ctx.dom().staff(track2staff(track)))) {
                track += ::mu::engraving::voices - 1;
                continue;
            }
            if (!s->element(track)) {
                continue;
            }
            if (!s->element(track)->is_rest()) {
                return false;
            } else {
                bool is_non_empty_irregular = m->is_irregular() && !to_rest(s->element(track))->is_full_measure_rest();
                if (is_non_empty_irregular) {
                    return false;
                }
            }
            rest_found = true;
        }
        for (const EngravingItem *e : s->rendered_annotations()) {
            if (e->is_fermata()) {
                return false;
            }
        }
        if (rest_found) {
            ++n;
        }
        // measure is not empty if there is more than one rest
        if (n > 1) {
            return false;
        }
    }
    return true;
}

bool MMRestLayout::break_mmr_for_element(Measure *measure, Measure *prev_measure, const LayoutContext &ctx) {
    auto break_for_annotation = [&](EngravingItem *e) {
        if (muse::contains(::always_break_types, e->type())) {
            return true;
        }
        bool break_for_element = e->system_flag() || (e->staff_idx() < ctx.dom().nstaves() && staff_contributes_to_mm_rest(e->staff()));
        if (muse::contains(::conditional_break_types, e->type()) && break_for_element) {
            return true;
        }
        return false;
    };

    // break for marker in this measure
    for (EngravingItem *e : measure->el()) {
        if (e->is_marker()) {
            Marker *mark = to_marker(e);
            if (!(mark->align() == AlignH::RIGHT)) {
                return true;
            }
        }
    }

    for (Segment *s = measure->first(); s; s = s->next()) {
        for (EngravingItem *e : s->rendered_annotations()) {
            if (!e->visible()) {
                continue;
            }
            if (break_for_annotation(e)) {
                return true;
            }
        }
        for (loia::usize staff_idx = 0; staff_idx < ctx.dom().nstaves(); ++staff_idx) {
            if (!staff_contributes_to_mm_rest(ctx.dom().staff(staff_idx))) {
                continue;
            }
            EngravingItem *e = s->element(staff_idx * ::mu::engraving::voices);
            if (!e || e->generated()) {
                continue;
            }
            if (s->is_start_repeat_bar_line_type()) {
                return true;
            }
            if (s->is_type(SegmentType::KEY_SIG | SegmentType::TIME_SIG) && measure->tick().is_not_zero()) {
                return true;
            }
            if (s->is_clef_type()) {
                if (s->tick() != measure->end_tick() && measure->tick().is_not_zero()) {
                    return true;
                }
            }
        }
    }

    if (!prev_measure) {
        return false;
    }

    // break for marker & jump in previous measure
    for (EngravingItem *e : prev_measure->el()) {
        if (e->is_jump()) {
            return true;
        } else if (e->is_marker()) {
            Marker *mark = to_marker(e);
            if (mark->align() == AlignH::RIGHT) {
                return true;
            }
        }
    }

    // Break for breaths and annotations found mid-way into the previous measure
    for (Segment *s = prev_measure->first(); s; s = s->next()) {
        for (loia::usize staff_idx = 0; staff_idx < ctx.dom().nstaves(); ++staff_idx) {
            if (!staff_contributes_to_mm_rest(ctx.dom().staff(staff_idx))) {
                continue;
            }
            EngravingItem *e = s->element(staff_idx * ::mu::engraving::voices);
            if (!e || e->generated()) {
                continue;
            }
            if (s->is_breath_type()) {
                return true;
            }
        }

        for (EngravingItem *e : s->rendered_annotations()) {
            if (!e->visible()) {
                continue;
            }
            if (e->rtick() == Fraction(0, 1)) {
                continue;
            }
            if (break_for_annotation(e) || e->is_fermata()) {
                return true;
            }
        }
    }

    // Break for non-normal end barline in previous measure
    Segment *end_bar_seg = prev_measure->find_segment_r(SegmentType::END_BAR_LINE, prev_measure->ticks());
    if (end_bar_seg) {
        for (loia::usize staff_idx = 0; staff_idx < ctx.dom().nstaves(); ++staff_idx) {
            BarLine *bl = to_bar_line(end_bar_seg->element(staff_idx * ::mu::engraving::voices));
            if (!bl) {
                continue;
            }
            BarLineType t = bl->display_bar_line_type();
            if (t != BarLineType::NORMAL && t != BarLineType::BROKEN && t != BarLineType::DOTTED && !bl->generated()) {
                return true;
            } else {
                break;
            }
        }
    }

    // Break for courtesy clefs/sigs at the end of the previous measure,
    // only if the element is on a visible staff
    auto has_visible_element = [&ctx](Segment *seg) -> bool {
        for (loia::usize staff_idx = 0; staff_idx < ctx.dom().nstaves(); ++staff_idx) {
            if (!staff_contributes_to_mm_rest(ctx.dom().staff(staff_idx))) {
                continue;
            }
            EngravingItem *e = seg->element(staff_idx * ::mu::engraving::voices);
            if (e && !e->generated()) {
                return true;
            }
        }
        return false;
    };

    if (Segment *clef_seg = prev_measure->find_segment(SegmentType::CLEF, measure->tick())) {
        if (has_visible_element(clef_seg)) {
            return true;
        }
    }
    if (Segment *ts_seg = prev_measure->find_segment(SegmentType::TIME_SIG_TYPES, measure->tick())) {
        if (has_visible_element(ts_seg)) {
            return true;
        }
    }
    if (Segment *ks_seg = prev_measure->find_segment(SegmentType::KEY_SIG_TYPES, measure->tick())) {
        if (has_visible_element(ks_seg)) {
            return true;
        }
    }

    return false;
}

//---------------------------------------------------------
//  breakMultiMeasureRest
//    return true if this measure should start a new
//    multi measure rest
//---------------------------------------------------------

bool MMRestLayout::break_multi_measure_rest(const LayoutContext &ctx, Measure *m) {
    if (m->break_multi_measure_rest()) {
        return true;
    }

    if (m->repeat_start() || (m->prev_measure() && m->prev_measure()->repeat_end()) || (m->is_irregular()) ||
        (m->prev_measure() && m->prev_measure()->is_irregular()) || (m->prev_measure() && (m->prev_measure()->section_break()))) {
        return true;
    }

    static const auto break_spanner_types = [] {
        constexpr ElementType entries[] = {
            ElementType::VOLTA,
            ElementType::GRADUAL_TEMPO_CHANGE,
            ElementType::TEXTLINE,
        };
        return loia::FlatSet<ElementType>::from_span(entries);
    }();
    // Break for spanners/textLines in this measure
    auto sl = ctx.dom().spanner_map().find_overlapping(m->tick().ticks(), m->end_tick().ticks());
    for (auto i : sl) {
        Spanner *s = i.value;
        if (!s->visible()) {
            continue;
        }
        Fraction spanner_start = s->tick();
        Fraction spanner_end = s->tick2();
        Fraction measure_start = m->tick();
        Fraction measure_end = m->end_tick();
        bool spanner_starts_inside = spanner_start >= measure_start && spanner_start < measure_end;
        bool spanner_ends_inside = spanner_end >= measure_start && spanner_end < measure_end;
        if (muse::contains(break_spanner_types, s->type()) && (spanner_starts_inside || spanner_ends_inside)) {
            return true;
        }
    }
    // Break for spanners/textLines starting or ending mid-way inside the *previous* measure
    Measure *prev_meas = m->prev_measure();
    if (prev_meas) {
        auto prev_meas_spanners = ctx.dom().spanner_map().find_overlapping(prev_meas->tick().ticks(), prev_meas->end_tick().ticks());
        for (auto i : prev_meas_spanners) {
            Spanner *s = i.value;
            if (!s->visible()) {
                continue;
            }
            Fraction spanner_start = s->tick();
            Fraction spanner_end = s->tick2();
            Fraction measure_start = prev_meas->tick();
            Fraction measure_end = prev_meas->end_tick();
            bool spanner_starts_inside = spanner_start > measure_start && spanner_start < measure_end;
            bool spanner_ends_inside = spanner_end > measure_start && spanner_end < measure_end;
            if (muse::contains(break_spanner_types, s->type()) && (spanner_starts_inside || spanner_ends_inside)) {
                return true;
            }
        }
    }

    return break_mmr_for_element(m, prev_meas, ctx);
}

void MMRestLayout::create_multi_measure_rests_if_need(Measure *first_measure, LayoutContext &ctx) {
    LAYOUT_CALL() << LAYOUT_ITEM_INFO(first_measure);

    if (ctx.dom().nstaves() == 0) {
        return;
    }

    int mn = ctx.state().measure_number();

    if (ctx.conf().style_b(Sid::CREATE_MULTI_MEASURE_RESTS)) {
        Measure *measure_to_be_checked = first_measure;
        Measure *last_measure = measure_to_be_checked;
        int n = 0;
        Fraction len;

        while (valid_mm_rest_measure(ctx, measure_to_be_checked)) {
            if (n && break_multi_measure_rest(ctx, measure_to_be_checked)) {
                break;
            }
            if (measure_to_be_checked != first_measure) {
                int measure_number = MeasureLayout::adjust_measure_number(measure_to_be_checked, ctx.state().measure_number());
                ctx.mut_state().set_measure_number(measure_number);
            }
            ++n;
            len += measure_to_be_checked->ticks();
            last_measure = measure_to_be_checked;
            MeasureBase *next_measure_base =
                ctx.conf().is_show_v_box() ? measure_to_be_checked->next() : measure_to_be_checked->next_measure();
            if (!(next_measure_base && next_measure_base->is_measure())) {
                break;
            }
            measure_to_be_checked = to_measure(next_measure_base);
        }

        if (n >= ctx.conf().style_i(Sid::MIN_EMPTY_MEASURES)) {
            create_mm_rest(ctx, first_measure, last_measure, len);
            ctx.mut_state().set_cur_measure(first_measure->mm_rest());
            ctx.mut_state().set_next_measure(ctx.conf().is_show_v_box() ? last_measure->next() : last_measure->next_measure());
        } else {
            if (first_measure->mm_rest()) {
                remove_mm_rest_elements(first_measure->mm_rest(), ctx);
                apply_change_mmrest(first_measure, nullptr);
            }
            ctx.mut_state().set_measure_number(mn);
        }
    } else if (first_measure->mm_rest()) {
        apply_change_mmrest(first_measure, nullptr);

        if (first_measure->mm_rest_count() > 0) {
            LOGD("mmrest: measureNumber %d += %d", ctx.state().measure_number(), first_measure->mm_rest_count());
            int measure_number = ctx.state().measure_number() + first_measure->mm_rest_count() - 1;
            ctx.mut_state().set_measure_number(measure_number);
        }
    }
}

void MMRestLayout::remove_mm_rest_elements(Measure *measure, LayoutContext &) { clear_display_copies(measure); }

void MMRestLayout::layout_mm_rest_range(Measure *m, LayoutContext &ctx) {
    if (!m->is_mm_rest() || !ctx.conf().style_b(Sid::MM_REST_SHOW_MEASURE_NUMBER_RANGE)) {
        // Remove existing
        for (unsigned staff_idx = 0; staff_idx < m->mstaves().size(); ++staff_idx) {
            const MStaff &ms = m->mstaves()[staff_idx];
            MMRestRange *rr = ms.mm_range_text();
            if (rr && (m->is_mm_rest() || rr->generated())) {
                ctx.mut_dom().remove_element_tracked(rr);
            }
        }

        return;
    }

    loia::String s;
    if (m->mm_rest_count() > 1) {
        // middle char is an en dash (not em)
        s = muse::text_ops::arg("%1–%2", m->measure_number() + 1, m->measure_number() + m->mm_rest_count());
    } else {
        // If the minimum range to create a mmrest is set to 1,
        // then simply show the measure number as there is no range
        s = muse::text_ops::number(m->measure_number() + 1);
    }

    for (unsigned staff_idx = 0; staff_idx < m->mstaves().size(); ++staff_idx) {
        const MStaff &ms = m->mstaves()[staff_idx];
        MMRestRange *rr = ms.mm_range_text();
        if (!rr) {
            rr = Factory::create_mm_rest_range(m);
            rr->set_track(staff_idx * ::mu::engraving::voices);
            rr->set_generated(true);
            m->add(rr);
        }
        // setXmlText is reimplemented to take care of brackets
        rr->set_xml_text(s);
        TLayout::layout_mm_rest_range(rr, rr->mutldata(), ctx);
    }
}
