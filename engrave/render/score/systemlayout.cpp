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
import :spacing;
import :items;
import :text;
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
using namespace engrave::score::rendering::score;

//---------------------------------------------------------
//   collectSystem
//---------------------------------------------------------

System *SystemLayout::collect_system(LayoutContext &ctx) {

    if (!ctx.state().cur_measure()) {
        return nullptr;
    }

    const MeasureBase *measure = ctx.dom().systems().empty() ? 0 : ctx.dom().systems().back()->measures().back();
    if (measure) {
        measure = measure->mb_with_preceding_section_break();
    }

    bool first_sys_long_name = static_cast<InstrumentLabelVisibility>(
                                   ctx.conf().style_v(Sid::FIRST_SYSTEM_INST_NAME_VISIBILITY).to_int()) == InstrumentLabelVisibility::LONG;
    if (measure) {
        ctx.mut_state().set_first_system(measure->section_break() && !ctx.conf().is_float_mode());
        if (const LayoutBreak *layout_break = measure->section_break_element()) {
            ctx.mut_state().set_first_system_indent(ctx.state().first_system() && ctx.conf().first_system_indent() &&
                                                    layout_break->first_system_indentation());
            ctx.mut_state().set_start_with_long_names(ctx.state().first_system() && first_sys_long_name &&
                                                      layout_break->start_with_long_names());
        }
    } else {
        ctx.mut_state().set_start_with_long_names(ctx.state().first_system() && first_sys_long_name);
    }

    System *system = get_next_system(ctx);
    for (SysStaff *staff : system->staves()) {
        staff->skyline().clear();
    }

    double cur_sys_width = 0.0;
    double leading_h_boxes_width = 0.0;
    double target_system_width = ctx.conf().style_d(Sid::PAGE_PRINTABLE_WIDTH) * ::engrave::score::dpi;
    system->set_width(target_system_width);

    // save state of measure
    const MeasureBase *break_measure = nullptr;

    System *old_system = nullptr;

    MeasureState prev_measure_state;
    prev_measure_state.cur_header = ctx.state().cur_measure()->header();
    prev_measure_state.cur_trailer = ctx.state().cur_measure()->trailer();

    const RangeLock *system_lock =
        ctx.conf().view_mode() == LayoutMode::PAGE || ctx.conf().view_mode() == LayoutMode::SYSTEM ?
            (ctx.state().cur_measure()->is_start_of_system_lock() ? ctx.state().cur_measure()->system_lock() : nullptr) :
            nullptr;

    if (system_lock) {
        StaveSharingLayout::update_stave_sharing_for_full_system(system_lock->start_mb(), system_lock->end_mb(), ctx, false);
    }

    while (ctx.state().cur_measure()) { // collect measure for system
        old_system = ctx.state().cur_measure()->system();
        system->append_measure(ctx.state().cur_measure());

        bool shared_track_map_changed = false;
        if (!system_lock) {
            prev_measure_state.stave_sharing_states.clear();
            if (const auto *mb = ctx.state().cur_measure(); mb->is_measure()) {
                const auto start = mb->tick();
                const auto end = to_measure(mb)->end_tick();
                for (const Part *p : ctx.dom().parts()) {
                    if (!p->is_shared_part()) continue;
                    const auto *part = to_shared_part(p);
                    const auto &states = part->rendered_states();
                    const auto first = states.lower_bound(start);
                    const auto last = states.lower_bound(end);
                    prev_measure_state.stave_sharing_states.push_back({part, RenderedStaveSharingStates(first, last)});
                }
            }

            shared_track_map_changed = StaveSharingLayout::update_stave_sharing_for_last_added_measure(system, ctx);
        }

        MeasureLayout::layout_measure(ctx.state().cur_measure(), ctx);

        if (ctx.state().cur_measure()->is_measure()) {
            const Measure *m = to_measure(ctx.state().cur_measure());
            if (!(old_system && old_system->page() && old_system->page() != ctx.state().page())) {
                MeasureLayout::compute_pre_spacing_items(m, ctx);
            }

            if (measure_has_cross_stuff_or_modified_beams(m)) {
                update_cross_beams(system, ctx);
            }

            if (m->is_first_in_system()) {
                leading_h_boxes_width = cur_sys_width;
                SystemLayout::layout_system(system, ctx, cur_sys_width);
                MeasureLayout::add_system_header(m, ctx.state().first_system(), ctx);
            } else {
                bool create_header = ctx.state().prev_measure()->is_h_box() && to_h_box(ctx.state().prev_measure())->create_system_header();
                if (create_header) {
                    MeasureLayout::add_system_header(m, false, ctx);
                } else if (m->header()) {
                    MeasureLayout::remove_system_header(m, ctx);
                }
            }

            MeasureLayout::create_end_bar_lines(m, true, ctx);

            if (m->no_break() || system_lock) {
                MeasureLayout::remove_system_trailer(m, ctx);
            } else {
                MeasureLayout::add_system_trailer(m, m->next_measure(), ctx);
            }

            MeasureLayout::set_repeat_courtesies_and_parens(m, ctx);

            MeasureLayout::update_grace_notes(m, ctx);

            if (!system_lock) {
                cur_sys_width = HorizontalSpacing::update_spacing_for_last_added_measure(ctx.mut_layout_data(), system);
            }
        } else if (ctx.state().cur_measure()->is_h_box()) {
            if (!system_lock) {
                cur_sys_width = HorizontalSpacing::update_spacing_for_last_added_measure(ctx.mut_layout_data(), system);
            }
        } else {
            // vbox:
            MeasureLayout::get_next_measure(ctx);
            SystemLayout::layout2(system, ctx); // compute staff distances
            return system;
        }

        bool do_break =
            !system_lock && system->measures().size() > 1 && cur_sys_width > target_system_width && !ctx.state().prev_measure()->no_break();
        if (do_break) {
            break_measure = ctx.state().cur_measure();
            system->remove_last_measure();
            ctx.state().cur_measure()->set_system(old_system, ctx.mut_layout_data());
            loia::Vec<const MeasureBase *> evicted = loia::Vec<const MeasureBase *>::of(ctx.state().cur_measure());
            while (ctx.state().prev_measure() && ctx.state().prev_measure()->no_break() && system->measures().size() > 1) {
                ctx.mut_state().set_tick(ctx.state().tick() - ctx.state().cur_measure()->ticks());

                ctx.mut_state().set_next_measure(ctx.state().cur_measure());
                ctx.mut_state().set_cur_measure(ctx.state().prev_measure());
                ctx.mut_state().set_prev_measure(ctx.state().cur_measure()->prev());

                system->remove_last_measure();
                ctx.state().cur_measure()->set_system(old_system, ctx.mut_layout_data());
                evicted.push_back(ctx.state().cur_measure());
            }
            // The evicted measures' own system may not be rebuilt in this pass; re-align its Jianpu voices.
            for (staff_idx_t staff_idx = 0; staff_idx < ctx.dom().nstaves(); ++staff_idx) {
                ChordLayout::layout_voice_offsets(old_system, staff_idx, ctx, evicted);
            }

            if (shared_track_map_changed) {
                // The last added measure caused sharedTrackMap to change. Now we are removing that measure so we must restore it.
                if (StaveSharingLayout::update_stave_sharing_for_full_system(system->first(), system->last(), ctx, true)) {
                    StaveSharingLayout::relayout_measures_on_track_map_changed(system, ctx);
                }
            }

            break;
        }

        if (old_system && system != old_system && engrave::base::contains(ctx.state().system_list(), old_system)) {
            old_system->clear();
        }

        if (ctx.state().prev_measure() && ctx.state().prev_measure()->is_measure() && ctx.state().prev_measure()->system() == system) {
            const Measure *m = to_measure(ctx.state().prev_measure());

            MeasureLayout::create_end_bar_lines(m, false, ctx);

            if (m->trailer()) {
                MeasureLayout::remove_system_trailer(m, ctx);
            }

            MeasureLayout::set_repeat_courtesies_and_parens(m, ctx);

            MeasureLayout::update_grace_notes(m, ctx);

            if (!system_lock) {
                cur_sys_width = HorizontalSpacing::update_spacing_for_last_added_measure(ctx.mut_layout_data(), system);
            }

            if (ctx.state().cur_measure()->is_measure()) {
                MeasureLayout::update_key_signatures(to_measure(ctx.state().cur_measure()), ctx);
            }
        }

        const MeasureBase *mb = ctx.state().cur_measure();
        const MeasureBase *next = mb->next_mm();
        bool line_break = false;
        switch (ctx.conf().view_mode()) {
            case LayoutMode::PAGE:
            case LayoutMode::SYSTEM:
                line_break = mb->page_break() || mb->line_break() || mb->section_break() || mb->is_end_of_system_lock() ||
                             mb->is_end_of_page_lock() || (next && next->is_start_of_system_lock()) ||
                             (next && next->is_start_of_page_lock());
                break;
            case LayoutMode::FLOAT:
            case LayoutMode::LINE:
            case LayoutMode::HORIZONTAL_FIXED: line_break = false; break;
        }

        // preserve state of next measure (which is about to become current measure)
        if (ctx.state().next_measure()) {
            const MeasureBase *nmb = ctx.state().next_measure();
            if (nmb->is_measure() && ctx.conf().style_b(Sid::CREATE_MULTI_MEASURE_RESTS)) {
                const Measure *nm = to_measure(nmb);
                if (nm->has_mm_rest()) {
                    nmb = nm->mm_rest();
                }
            }
            if (nmb->is_measure()) {
                prev_measure_state.clear();
                prev_measure_state.measure = to_measure(nmb);
                prev_measure_state.measure_pos = nmb->x();
                prev_measure_state.measure_width = nmb->width();
                for (const auto *rendered : to_measure(nmb)->rendered()) {
                    const Segment &seg = *rendered;
                    prev_measure_state.element_positions.emplace(&seg, seg.ldata()->pos());
                    prev_measure_state.element_widths.emplace(&seg, seg.width());
                    for (const EngravingItem *item : seg.effective_annotations()) {
                        if (item->is_harmony() || item->is_fret_diagram()) {
                            prev_measure_state.element_positions.emplace(item, item->ldata()->pos());
                        }
                    }
                }
            }
            if (!ctx.state().cur_measure()->no_break()) {
                // current measure is not a nobreak,
                // so next measure could possibly start a system
                prev_measure_state.cur_header = nmb->header();
            }
            if (!nmb->no_break()) {
                // next measure is not a nobreak
                // so it could possibly end a system
                prev_measure_state.cur_trailer = nmb->trailer();
            }
        }

        MeasureLayout::get_next_measure(ctx);

        // ElementType nt = lc.curMeasure ? lc.curMeasure->type() : ElementType::INVALID;
        mb = ctx.state().cur_measure();
        if (line_break || !mb || mb->is_v_box_base()) {
            break;
        }
    }

    LOIA_DEBUG_ASSERT(ctx.state().prev_measure());

    if (ctx.state().end_tick() < ctx.state().prev_measure()->tick()) {
        // we've processed the entire range
        // but we need to continue layout until we reach a system whose last measure is the same as previous layout
        const MeasureBase *cur_mb = ctx.state().cur_measure();
        const Measure *m = cur_mb && cur_mb->is_measure() ? to_measure(cur_mb) : nullptr;
        bool cur_measure_may_have_joined_beams = m && BeamLayout::measure_may_have_beams_joined_into_next(m);
        if (ctx.state().prev_measure() == ctx.state().system_old_measure() && !cur_measure_may_have_joined_beams) {
            // If current measure has possible beams joining to the next, we need to continue layout. This needs a better solution in future. [M.S.]
            // this system ends in the same place as the previous layout
            // ok to stop
            if (m) {
                // we may have previously processed first measure(s) of next system
                // so now we must restore to original state
                if (m->repeat_start()) {
                    const Segment *s = m->rendered().find_segment_r(SegmentType::START_REPEAT_BAR_LINE, Fraction(0, 1));
                    if (!s->enabled()) {
                        s->set_enabled(true, ctx.mut_layout_data());
                    }
                }
                const MeasureBase *pbmb = ctx.state().prev_measure()->mb_with_preceding_section_break();
                bool local_first_system = pbmb->section_break() && !ctx.conf().is_mode(LayoutMode::FLOAT);
                const MeasureBase *nm = break_measure ? break_measure : m;
                if (prev_measure_state.cur_header) {
                    MeasureLayout::add_system_header(m, local_first_system, ctx);
                } else {
                    MeasureLayout::remove_system_header(m, ctx);
                }
                for (;;) {
                    // TODO: what if the nobreak group takes the entire system - is this correct?
                    if (prev_measure_state.cur_trailer && !m->no_break()) {
                        MeasureLayout::add_system_trailer(m, m->next_measure(), ctx);
                    } else {
                        MeasureLayout::remove_system_trailer(m, ctx);
                    }

                    MeasureLayout::set_repeat_courtesies_and_parens(m, ctx);

                    MeasureLayout::update_grace_notes(m, ctx);

                    prev_measure_state.restore_measure(ctx);
                    MeasureLayout::layout_measure_elements(m, ctx);
                    BeamLayout::restore_beams(m, ctx);
                    SystemLayout::restore_old_system_layout(m->system(), ctx);

                    if (m == nm || !m->no_break()) {
                        break;
                    }
                    m = m->next_measure();
                }
            }
            ctx.mut_state().set_range_done(true);
        }
    }

    if (ctx.dom().all_staves_invisible()) {
        // Edge case. Can only happen if all instruments have been deleted.
        return system;
    }

    /*************************************************************
     * SYSTEM NOW HAS A COMPLETE SET OF MEASURES
     * Now perform all operation to finalize system.
     * **********************************************************/

    // Break cross-measure beams
    if (ctx.state().prev_measure() && ctx.state().prev_measure()->is_measure()) {
        const Measure *pm = to_measure(ctx.state().prev_measure());
        BeamLayout::break_cross_measure_beams(pm, ctx);
    }

    // Hide empty staves
    hide_empty_staves(system, ctx, ctx.state().first_system());

    // Re-create shapes to account for newly hidden/unhidden staves
    // (and for potential forgotten shape updates, for example in MeasureLayout::setRepeatCourtesiesAndParens)
    for (const MeasureBase *mb : system->measures()) {
        if (mb->is_measure()) {
            for (const auto *rendered : to_measure(mb)->rendered()) {
                rendered->create_shapes(ctx.mut_layout_data());
            }
        }
    }

    // Relayout system to account for newly hidden/unhidden staves
    SystemLayout::layout_system(system, ctx, leading_h_boxes_width);

    // Create end barlines and system trailer if needed (cautionary time/key signatures etc)
    const Measure *lm = system->last_measure();
    if (lm) {
        MeasureLayout::create_end_bar_lines(lm, true, ctx);
        const Measure *nm = lm->next_measure();
        if (nm) {
            MeasureLayout::add_system_trailer(lm, nm, ctx);
        }
    }

    update_time_sig_above_staves_x_pos(system, ctx);

    // Recompute spacing to account for the last changes (barlines, hidden staves, etc)
    cur_sys_width = HorizontalSpacing::compute_spacing_for_full_system(ctx.mut_layout_data(), system);

    if (cur_sys_width > target_system_width) {
        HorizontalSpacing::squeeze_system_to_fit(ctx.mut_layout_data(), system, cur_sys_width, target_system_width);
    }

    if (should_be_justified(system, cur_sys_width, target_system_width, ctx)) {
        HorizontalSpacing::justify_system(ctx.mut_layout_data(), system, cur_sys_width, target_system_width);
    }

    clear_big_time_sig_not_shown(system, ctx);

    // LAYOUT MEASURES
    bool create_brackets = false;
    for (const MeasureBase *mb : system->measures()) {
        if (mb->is_measure()) {
            mb->set_system(system, ctx.mut_layout_data());
            const Measure *m = to_measure(mb);
            MeasureLayout::layout_measure_elements(m, ctx);
            MeasureLayout::layout_staff_lines(m, ctx);
            if (create_brackets) {
                SystemHeaderLayout::add_brackets(system, to_measure(mb), ctx);
                create_brackets = false;
            }
        } else if (mb->is_h_box()) {
            const HBox *cur_h_box = to_h_box(mb);
            TLayout::layout_measure_base(cur_h_box, ctx);
            create_brackets = cur_h_box->create_system_header();
        }
    }

    // The system's measure set is final now: align its Jianpu voices.
    for (staff_idx_t staff_idx = 0; staff_idx < ctx.dom().nstaves(); ++staff_idx) {
        ChordLayout::layout_voice_offsets(system, staff_idx, ctx);
    }

    layout_system_elements(system, ctx);
    SystemLayout::layout2(system, ctx); // compute staff distances

    if (ctx.state().range_done() && old_system && !old_system->measures().empty() &&
        old_system->measures().front()->tick() >= system->end_tick() && !(old_system->page() && old_system->page() != ctx.state().page())) {
        // We may have unfinished layouts of certain elements in the next system
        // - ties & bends (in LayoutChords::updateLineAttachPoints())
        // - fret diagrams & harmony (in layoutMeasure)
        // Restore them to the correct state.
        SystemLayout::restore_old_system_layout(old_system, ctx);
    }

    return system;
}

bool SystemLayout::should_be_justified(System *system, double cur_sys_width, double target_system_width, LayoutContext &ctx) {
    bool should_justify = true;

    const MeasureBase *lm = system->measures().back();
    if ((cur_sys_width / target_system_width) < ctx.conf().style_d(Sid::LAST_SYSTEM_FILL_LIMIT)) {
        should_justify = false;
        const MeasureBase *last_mb = ctx.state().cur_measure();

        // For systems with a section break, don't justify
        if (lm && lm->section_break()) {
            last_mb = nullptr;
        }

        // Justify if system is followed by a measure or HBox
        while (last_mb) {
            if (last_mb->is_measure() || last_mb->is_h_box()) {
                should_justify = true;
                break;
            }
            // Frames can contain section breaks too, account for that here
            if (last_mb->section_break()) {
                should_justify = false;
                break;
            }
            last_mb = last_mb->next_measure();
        }
    }

    return should_justify;
}

//---------------------------------------------------------
//   getNextSystem
//---------------------------------------------------------

System *SystemLayout::get_next_system(LayoutContext &ctx) {
    bool is_v_box = ctx.state().cur_measure()->is_v_box();
    System *system = nullptr;
    if (ctx.state().system_list().empty()) {
        system = ctx.mut_layout_data().create_system();
        ctx.mut_state().set_system_old_measure(nullptr);
    } else {
        system = engrave::base::take_first(ctx.mut_state().system_list());
        ctx.mut_state().set_system_old_measure(system->measures().empty() ? 0 : system->measures().back());
        system->clear(); // remove measures from system
    }
    ctx.mut_layout_data().score_output().systems.push_back(system);
    if (!is_v_box) {
        loia::usize nstaves = ctx.dom().nstaves();
        system->adjust_staves_number(nstaves);
        for (staff_idx_t i = 0; i < nstaves; ++i) {
            system->staff(i)->set_show(ctx.dom().staff(i)->layout_show());
        }
    }
    return system;
}

enum struct StaffHideMode { HIDE_WHEN_STAFF_EMPTY, HIDE_WHEN_INSTRUMENT_EMPTY, ALWAYS_SHOW };

static StaffHideMode compute_hide_mode(const System *system, const Staff *staff, const staff_idx_t staff_idx,
                                       const bool global_hide_if_empty) {
    if (const Part *part = staff->part(); part && part->is_shared_part() && staff != part->staves().front()) {
        return StaffHideMode::HIDE_WHEN_STAFF_EMPTY;
    }

    // Check for system-specific overrides
    bool has_system_specific_override_hide = false;
    bool has_system_specific_override_dont_hide = false;

    for (const MeasureBase *mb : system->measures()) {
        if (!mb->is_measure()) {
            continue;
        }

        const Measure *measure = to_measure(mb);
        const AutoOnOff hide_if_empty = measure->hide_staff_if_empty(staff_idx);

        has_system_specific_override_hide |= (hide_if_empty == AutoOnOff::ON);
        has_system_specific_override_dont_hide |= (hide_if_empty == AutoOnOff::OFF);
    }

    if (has_system_specific_override_dont_hide) {
        return StaffHideMode::ALWAYS_SHOW;
    } else if (has_system_specific_override_hide) {
        return StaffHideMode::HIDE_WHEN_STAFF_EMPTY;
    }

    // Consider staff setting
    AutoOnOff staff_hide_mode = staff->hide_when_empty();
    switch (staff_hide_mode) {
        case AutoOnOff::ON: return StaffHideMode::HIDE_WHEN_STAFF_EMPTY;
        case AutoOnOff::OFF: return StaffHideMode::ALWAYS_SHOW;
        case AutoOnOff::AUTO: break;
    }

    // Consider part setting
    AutoOnOff part_hide_mode = staff->part()->hide_when_empty();
    switch (part_hide_mode) {
        case AutoOnOff::ON: break;
        case AutoOnOff::OFF: return StaffHideMode::ALWAYS_SHOW;
        case AutoOnOff::AUTO:
            // Consider global setting
            if (!global_hide_if_empty) {
                return StaffHideMode::ALWAYS_SHOW;
            }
    }

    return staff->part()->hide_staves_when_individually_empty() ? StaffHideMode::HIDE_WHEN_STAFF_EMPTY :
                                                                  StaffHideMode::HIDE_WHEN_INSTRUMENT_EMPTY;
}

static bool compute_show_sys_staff(const System *system, const Staff *staff, const staff_idx_t staff_idx, const Fraction &stick,
                                   loia::Span<const Spanner *const> spanners, const StaffHideMode hide_mode) {
    if (hide_mode == StaffHideMode::ALWAYS_SHOW) {
        return true;
    }

    // Check if there are spanners
    for (const auto &spanner : spanners) {
        if (spanner->staff() == staff && !spanner->system_flag() && !(spanner->tick2() == stick && !spanner->is_slur())) {
            return true;
        }
    }

    // Check if the staff is empty in the system
    for (const MeasureBase *m : system->measures()) {
        if (!m->is_measure()) {
            continue;
        }
        const Measure *measure = to_measure(m);
        if (!measure->rendered().is_empty(staff_idx)) {
            return true;
        }
    }

    // check if notes moved into this staff
    const Part *part = staff->part();
    const loia::usize n = part->nstaves();
    if (n > 1) {
        staff_idx_t idx = part->staves().front()->idx();
        for (staff_idx_t i = 0; i < n; ++i) {
            staff_idx_t st = idx + i;

            for (const MeasureBase *mb : system->measures()) {
                if (!mb->is_measure()) {
                    continue;
                }

                const Measure *m = to_measure(mb);
                bool empty = m->rendered().is_empty(st);
                if (hide_mode == StaffHideMode::HIDE_WHEN_INSTRUMENT_EMPTY && !empty) {
                    return true;
                } else if (empty) {
                    continue;
                }

                for (const auto *s : m->segments_view(SegmentType::CHORD_REST)) {
                    for (voice_idx_t voice = 0; voice < ::engrave::score::voices; ++voice) {
                        const ChordRest *cr = to_chord_rest(s->effective_element(st * ::engrave::score::voices + voice));
                        int staff_move = cr ? cr->staff_move() : 0;
                        if (!cr || cr->is_rest() || cr->staff_move() == 0) {
                            // The case staffMove == 0 has already been checked by measure->isEmpty()
                            continue;
                        }
                        if (staff_idx == st + staff_move) {
                            return true;
                        }
                    }
                }
            }
        }
    }

    return false;
}

void SystemLayout::hide_empty_staves(System *system, LayoutContext &ctx, bool is_first_system) {
    if (ctx.dom().nstaves() == 0) {
        // No staves, nothing to hide
        return;
    }

    if (ctx.dom().nstaves() == 1) {
        // One staff, show if not manually hidden score-wide
        const bool show = ctx.dom().staves().front()->layout_show();
        system->staves().front()->set_show(show);
        return;
    }

    const Fraction stick = system->first()->tick();
    const Fraction etick = system->last()->end_tick();
    const auto &spanners = ctx.mut_layout_data().rendered_spanners(stick.ticks(), etick.ticks() - 1);

    const bool global_hide_if_empty =
        ctx.conf().style_b(Sid::HIDE_EMPTY_STAVES) && !(is_first_system && ctx.conf().style_b(Sid::DONT_HIDE_STAVES_IN_FIRST_SYSTEM));

    bool system_is_empty = true;
    staff_idx_t staff_idx = 0;

    for (const Staff *staff : ctx.dom().staves()) {
        SysStaff *ss = system->staff(staff_idx);

        const auto advance_staff = loia::make_defer([&] { ++staff_idx; });

        if (!staff->layout_show()) {
            ss->set_show(false);
            continue;
        }

        const StaffHideMode hide_mode = compute_hide_mode(system, staff, staff_idx, global_hide_if_empty);
        const bool show = compute_show_sys_staff(system, staff, staff_idx, stick, spanners, hide_mode);
        ss->set_show(show);
        if (show) {
            system_is_empty = false;
        }
    }

    // If the system is empty, unhide the staves with `showIfEntireSystemEmpty` set to true, if any
    const Staff *first_visible = nullptr;
    if (system_is_empty) {
        for (const Staff *staff : ctx.dom().staves()) {
            SysStaff *ss = system->staff(staff->idx());
            if (staff->show_if_entire_system_empty() && !ss->show()) {
                ss->set_show(true);
                system_is_empty = false;
            } else if (!first_visible && staff->layout_show()) {
                first_visible = staff;
            }
        }
    }

    // If there are no such staves, unhide the first one
    if (system_is_empty) {
        const Staff *staff = first_visible ? first_visible : ctx.dom().staves().front();
        SysStaff *ss = system->staff(staff->idx());
        ss->set_show(true);
    }
}

bool SystemLayout::can_change_sys_staff_visibility(const System *system, const staff_idx_t staff_idx) {
    if (system->staves().size() <= 1) {
        // Only one staff; always visible
        return false;
    }

    const Staff *staff = system->score()->staff(staff_idx);

    if (system->staff(staff_idx)->show()) {
        // SysStaff is visible; check if can hide
        const Fraction stick = system->first()->tick();
        const Fraction etick = system->last()->end_tick();
        const auto &spanners = system->score()->layout_data_store()->rendered_spanners(stick.ticks(), etick.ticks() - 1);

        return !compute_show_sys_staff(system, staff, staff_idx, system->first()->tick(), spanners, StaffHideMode::HIDE_WHEN_STAFF_EMPTY);
    }

    // SysStaff is hidden; check if can show
    if (!staff->layout_show()) {
        return false;
    }

    return true;
}

void SystemLayout::update_time_sig_above_staves_x_pos(System *system, LayoutContext &ctx) {
    if (ctx.conf().style_v(Sid::TIME_SIG_PLACEMENT).value<TimeSigPlacement>() != TimeSigPlacement::ABOVE_STAVES) {
        return;
    }

    staff_idx_t nstaves = ctx.dom().nstaves();
    bool center_on_barline = ctx.conf().style_b(Sid::TIME_SIG_CENTER_ON_BARLINE);

    for (const MeasureBase *mb : system->measures()) {
        if (!mb->is_measure()) {
            continue;
        }
        const Measure *measure = to_measure(mb);
        for (const auto *rendered : measure->rendered()) {
            const Segment &seg = *rendered;
            if (!seg.is_type(SegmentType::TIME_SIG_TYPES)) {
                continue;
            }

            loia::HashSet<const TimeSig *> time_sig_to_keep;
            for (staff_idx_t staff_idx = 0; staff_idx < nstaves; ++staff_idx) {
                const TimeSig *time_sig = to_time_sig(seg.effective_element(staff2track(staff_idx)));
                if (!time_sig || !time_sig->show_on_this_staff()) {
                    continue;
                }

                time_sig_to_keep.insert(time_sig);
                if (system->staff(staff_idx)->show()) {
                    continue;
                }

                staff_idx_t next_vis_staff = system->next_visible_staff(staff_idx);
                if (next_vis_staff == engrave::base::nidx) {
                    continue;
                }

                const TimeSig *next_vis_time_sig = to_time_sig(seg.effective_element(staff2track(next_vis_staff)));
                if (next_vis_time_sig) {
                    time_sig_to_keep.insert(next_vis_time_sig);
                }
            }

            const Segment *prev_barline_seg = nullptr;
            const Segment *prev_repeat_announce_time_sig_seg = nullptr;
            if (center_on_barline) {
                for (const Segment *prev_seg = rendered_prev1(seg); prev_seg && prev_seg->tick() == seg.tick();
                     prev_seg = rendered_prev1(*prev_seg)) {
                    if (prev_seg->is_end_bar_line_type()) {
                        prev_barline_seg = prev_seg;
                    } else if (prev_seg->is_time_sig_repeat_announce_type()) {
                        prev_repeat_announce_time_sig_seg = prev_seg;
                    }
                }
            }

            for (staff_idx_t staff_idx = 0; staff_idx < nstaves; ++staff_idx) {
                const TimeSig *time_sig = to_time_sig(seg.effective_element(staff2track(staff_idx)));
                if (!time_sig) {
                    continue;
                }
                const Parenthesis *left_paren = time_sig->left_paren();
                const Parenthesis *right_paren = time_sig->right_paren();
                if (!engrave::base::contains(time_sig_to_keep, time_sig)) {
                    ctx.mut_ldata(time_sig)->reset(); // Eliminates the shape
                    if (left_paren) {
                        ctx.mut_ldata(left_paren)->reset();
                    }
                    if (right_paren) {
                        ctx.mut_ldata(right_paren)->reset();
                    }
                    continue;
                }

                if (prev_barline_seg && prev_barline_seg->system() == system && !prev_repeat_announce_time_sig_seg) {
                    // Center timeSig on its segment
                    RectF bbox = time_sig->ldata()->bbox();
                    double new_x_pos = -0.5 * (bbox.right() + bbox.left());
                    ctx.mut_ldata(time_sig)->set_pos_x(new_x_pos);
                } else if (!seg.is_time_sig_repeat_announce_type()) {
                    // Left-align to parenthesis if present
                    double x_left_parens = loia::max_value<double>();
                    if (left_paren) {
                        x_left_parens = left_paren->x() + left_paren->ldata()->bbox().left();
                    }
                    if (x_left_parens != loia::max_value<double>()) {
                        ctx.mut_ldata(time_sig)->move_x(-x_left_parens);
                    }
                } else {
                    // TimeSigRepeatAnnounce: right-align to segment
                    double x_right = loia::lowest_value<double>();
                    x_right = loia::max(x_right, time_sig->shape().right() + time_sig->x());
                    if (left_paren) {
                        x_right = loia::max(x_right, left_paren->ldata()->bbox().right() + left_paren->x());
                    }
                    if (right_paren) {
                        x_right = loia::max(x_right, right_paren->ldata()->bbox().right() + right_paren->x());
                    }
                    if (x_right != loia::lowest_value<double>()) {
                        ctx.mut_ldata(time_sig)->move_x(-x_right);
                    }
                }
            }

            seg.create_shapes(ctx.mut_layout_data());
        }
    }
}

void SystemLayout::clear_big_time_sig_not_shown(System *system, LayoutContext &ctx) {
    if (ctx.conf().style_v(Sid::TIME_SIG_PLACEMENT).value<TimeSigPlacement>() == TimeSigPlacement::NORMAL) {
        return;
    }

    for (const MeasureBase *mb : system->measures()) {
        if (!mb->is_measure()) {
            continue;
        }
        for (const auto *rendered : to_measure(mb)->rendered()) {
            const Segment &seg = *rendered;
            if (!seg.is_type(SegmentType::TIME_SIG_TYPES)) {
                continue;
            }
            for (staff_idx_t staff_idx = 0; staff_idx < ctx.dom().nstaves(); ++staff_idx) {
                const TimeSig *ts = to_time_sig(seg.effective_element(staff2track(staff_idx)));
                if (!ts) {
                    continue;
                }
                if (!ts->show_on_this_staff() || ts->effective_staff_idx() == engrave::base::nidx) {
                    ctx.mut_ldata(ts)->reset(); // Deletes shape
                }
            }
        }
    }
}

void SystemLayout::layout_sticking(loia::Span<const Sticking *const> stickings, System *system, LayoutContext &ctx) {
    if (stickings.empty()) {
        return;
    }

    for (const Sticking *sticking : stickings) {
        TLayout::layout_sticking(sticking, ctx.mut_ldata(sticking));
    }

    loia::Vec<const EngravingItem *> sticking_items;
    sticking_items.reserve(stickings.size());
    for (const Sticking *sticking : stickings) {
        sticking_items.push_back(sticking);
    }
    AlignmentLayout::align_items_for_system(ctx.mut_layout_data(), sticking_items, system);
}

void SystemLayout::layout_lyrics(const ElementsToLayout &elements, LayoutContext &ctx) {
    System *system = elements.system;
    // NOTE: in continuous view, this means we layout spanners for the entire score.
    // TODO: find way to optimize this and only layout where necessary.
    Fraction stick = system->measures().front()->tick();
    Fraction etick = system->measures().back()->end_tick();

    for (const Spanner *sp : elements.partial_lyrics_lines) {
        TLayout::layout_system_lyrics_line(to_lyrics_line(sp), system, ctx);
    }

    //-------------------------------------------------------------
    // Lyric
    //-------------------------------------------------------------
    // Layout lyrics dashes and melisma
    bool dash_on_first_note_syllable = ctx.conf().style().style_b(Sid::LYRICS_SHOW_DASH_IF_SYLLABLE_ON_FIRST_NOTE);
    const auto lines = ctx.mut_layout_data().score_output().lyrics_lines;
    for (LyricsLine *sp : lines) {
        if (!sp->system_flag() && sp->staff() && !sp->staff()->layout_show()) {
            continue;
        }
        bool dash_on_first = dash_on_first_note_syllable && !sp->is_end_melisma();
        if (sp->tick() >= etick || sp->tick2() < stick || (sp->tick2() == stick && !dash_on_first)) {
            continue;
        }
        if (sp->tick() >= stick && sp->is_layout_owned()) {
            if (!sp->is_partial_lyrics_line()) {
                TLayout::layout_lyrics_line(sp);
            }
            if (sp->ticks().is_zero() && sp->is_end_melisma()) {
                continue;
            }
            sp->compute_start_element();
            sp->compute_end_element();
        }
        TLayout::layout_system_lyrics_line(sp, system, ctx);
    }
    LyricsLayout::compute_vertical_positions(system, ctx);
}

void SystemLayout::layout_voltas(const ElementsToLayout &elements_to_layout, LayoutContext &ctx) {
    System *system = elements_to_layout.system;

    process_lines(system, ctx, elements_to_layout.voltas);

    loia::HashSet<const Volta *> aligned_voltas;
    for (loia::usize i = 0; i < elements_to_layout.voltas.size(); ++i) {
        const Volta *volta1 = to_volta(elements_to_layout.voltas[i]);
        if (aligned_voltas.count(volta1)) {
            continue;
        }

        loia::Vec<SnapNode> voltas_to_align;
        const loia::usize n1 = volta1->text_line_segments().size();
        if (n1 == 0) {
            continue;
        }
        voltas_to_align.push_back(SnapNode{volta1, static_cast<loia::u32>(n1 - 1)});

        for (loia::usize j = i + 1; j < elements_to_layout.voltas.size(); ++j) {
            const Volta *volta2 = to_volta(elements_to_layout.voltas[j]);
            if (volta2->staff_idx() == volta1->staff_idx() && volta2->tick() == volta1->tick2() && !volta2->text_line_segments().empty()) {
                voltas_to_align.push_back(SnapNode{volta2, 0});
                volta1 = volta2;
            }
        }

        if (voltas_to_align.size() > 1) {
            AlignmentLayout::align_items_group(ctx.mut_layout_data(), voltas_to_align, system);
            for (SnapNode vs : voltas_to_align) {
                aligned_voltas.insert(to_volta(vs.item));
            }
        }
    }
}

void SystemLayout::layout_dynamic_expression_and_hairpins(const ElementsToLayout &elements_to_layout, LayoutContext &ctx) {
    System *system = elements_to_layout.system;

    loia::Vec<SnapNode> dynamics_expr_and_hairpins_to_align;

    for (const Dynamic *dynamic : elements_to_layout.dynamics) {
        TLayout::layout_dynamic(dynamic, ctx.mut_ldata(dynamic), ctx.conf());
        if (dynamic->autoplace()) {
            Autoplace::autoplace_segment_element(dynamic, ctx.mut_ldata(dynamic));
            dynamics_expr_and_hairpins_to_align.push_back(SnapNode{dynamic});
        }
    }

    for (const Expression *e : elements_to_layout.expressions) {
        TLayout::layout_expression(e, ctx.mut_ldata(e));
        if (e->add_to_skyline()) {
            dynamics_expr_and_hairpins_to_align.push_back(SnapNode{e});
        }
    }

    process_lines(system, ctx, elements_to_layout.hairpins);

    for (const System::SpannerSegmentRef &ref : system->segment_refs()) {
        if (ref.spanner && ref.spanner->is_hairpin()) {
            dynamics_expr_and_hairpins_to_align.push_back(SnapNode{ref.spanner, ref.seg_idx});
        }
    }

    AlignmentLayout::align_items_with_their_snapping_chain(ctx.mut_layout_data(), dynamics_expr_and_hairpins_to_align, system);
}

void SystemLayout::layout_parenthesis_and_big_time_sigs(LayoutDataStore &store, const ElementsToLayout &elements_to_layout) {
    System *system = elements_to_layout.system;

    for (const Parenthesis *e : elements_to_layout.parenthesis) {
        const Segment *s = e->segment();
        if (s->is_type(SegmentType::TIME_SIG_TYPES)) {
            const EngravingItem *el = s->effective_element(e->track());
            const TimeSig *time_sig = el ? to_time_sig(el) : nullptr;
            if (!time_sig) {
                continue;
            }
            TimeSigPlacement time_sig_placement = time_sig->style().style_v(Sid::TIME_SIG_PLACEMENT).value<TimeSigPlacement>();
            if (time_sig_placement == TimeSigPlacement::ACROSS_STAVES) {
                if (!time_sig->show_on_this_staff()) {
                    store.mut_data(*e)->reset();
                }
                continue;
            }
        }

        staff_idx_t si = e->staff_idx();
        const Measure *m = s->measure();
        system->staff(si)->skyline().add(e->shape().translate(e->pos() + s->pos() + m->pos() + e->staff_offset()));
    }

    for (const TimeSig *time_sig : elements_to_layout.time_sig_above_staves) {
        Autoplace::autoplace_segment_element(time_sig, store.mut_data(*time_sig));
    }
}

static void autoplace_harmony(LayoutDataStore &store, const EngravingItem *harmony) {
    const FretDiagram *fd_parent = harmony->parent()->is_fret_diagram() ? to_fret_diagram(harmony->parent()) : nullptr;
    if (fd_parent && !fd_parent->visible()) {
        store.mut_data(*harmony)->move_y(-fd_parent->pos().y());
    }
    Autoplace::autoplace_segment_element(harmony, store.mut_data(*harmony));
}

void SystemLayout::layout_harmonies(loia::Span<const Harmony *const> harmonies, System *system, LayoutContext &ctx) {
    if (!ctx.conf().style_b(Sid::VERTICALLY_ALIGN_CHORD_SYMBOLS)) {
        for (const Harmony *harmony : harmonies) {
            autoplace_harmony(ctx.mut_layout_data(), harmony);
        }
        return;
    }

    // Only vertically align one chord symbol per tick & staff
    loia::BTreeSet<loia::Pair<Fraction, staff_idx_t>> harmony_positions;
    loia::Vec<const EngravingItem *> harmony_items_align;
    loia::Vec<const EngravingItem *> harmony_items_no_align;

    for (const Harmony *h : harmonies) {
        if (harmony_positions.contains(loia::Pair{h->tick(), h->staff_idx()})) {
            harmony_items_no_align.push_back(h);
            continue;
        }

        TLayout::layout_harmony(h, ctx.mut_ldata(h), ctx);
        autoplace_harmony(ctx.mut_layout_data(), h);
        harmony_items_align.push_back(h);
        harmony_positions.insert({h->tick(), h->staff_idx()});
    }

    AlignmentLayout::align_items_for_system(ctx.mut_layout_data(), harmony_items_align, system);

    for (const EngravingItem *harmony : harmony_items_no_align) {
        autoplace_harmony(ctx.mut_layout_data(), harmony);
    }
}

void SystemLayout::layout_fret_diagrams(const ElementsToLayout &elements, System *system, LayoutContext &ctx) {
    if (!ctx.conf().style_b(Sid::VERTICALLY_ALIGN_CHORD_SYMBOLS)) {
        for (const FretDiagram *fret_diag : elements.fret_diagrams) {
            Autoplace::autoplace_segment_element(fret_diag, ctx.mut_ldata(fret_diag));
        }

        for (const Harmony *harmony : elements.harmonies) {
            autoplace_harmony(ctx.mut_layout_data(), harmony);
        }

        for (const FretDiagram *fret_diag : elements.fret_diagrams) {
            if (const Harmony *harmony = fret_diag->harmony()) {
                SkylineLine &skl = system->staff(fret_diag->staff_idx())->skyline().north();
                const Segment *s = fret_diag->segment();
                Shape harm_shape = harmony->ldata()->shape().translated(harmony->pos() + fret_diag->pos() + s->pos() + s->measure()->pos());
                skl.add(harm_shape);
            }
        }

        return;
    }

    // Only vertically align one fd per tick & staff
    loia::BTreeSet<loia::Pair<Fraction, staff_idx_t>> fret_harmony_positions;
    loia::Vec<const EngravingItem *> fret_items_align;
    loia::Vec<const EngravingItem *> fret_or_harmony_items_no_align;
    loia::Vec<const Harmony *> harmony_items_align = elements.harmonies;

    for (const FretDiagram *fd : elements.fret_diagrams) {
        if (fret_harmony_positions.contains(loia::Pair{fd->tick(), fd->staff_idx()})) {
            fret_or_harmony_items_no_align.push_back(fd);
            if (fd->harmony()) {
                harmony_items_align.erase_if([target = fd->harmony()](const Harmony *item) noexcept { return item == target; });
                fret_or_harmony_items_no_align.push_back(fd->harmony());
            }
            continue;
        }

        TLayout::layout_fret_diagram(fd, ctx.mut_ldata(fd), ctx);
        Autoplace::autoplace_segment_element(fd, ctx.mut_ldata(fd));
        fret_items_align.push_back(fd);
        fret_harmony_positions.insert({fd->tick(), fd->staff_idx()});
    }

    // Find harmony with no fret diagram at the same tick as a fret diagram
    for (const Harmony *h : elements.harmonies) {
        if (h->get_parent_fret_diagram()) {
            continue;
        }
        if (fret_harmony_positions.contains(loia::Pair{h->tick(), h->staff_idx()})) {
            harmony_items_align.erase_if([h](const Harmony *item) noexcept { return item == h; });
            fret_or_harmony_items_no_align.push_back(h);
            continue;
        }

        Autoplace::autoplace_segment_element(h, ctx.mut_ldata(h));
        fret_harmony_positions.insert({h->tick(), h->staff_idx()});
    }

    // align 1 fret diagram per tick & staff
    AlignmentLayout::align_items_for_system(ctx.mut_layout_data(), fret_items_align, system);

    layout_harmonies(harmony_items_align, system, ctx);

    // autoplace everything else
    for (const EngravingItem *item : fret_or_harmony_items_no_align) {
        if (item->is_fret_diagram()) {
            Autoplace::autoplace_segment_element(item, ctx.mut_ldata(item));
            const Harmony *harmony = to_fret_diagram(item)->harmony();
            if (harmony) {
                autoplace_harmony(ctx.mut_layout_data(), harmony);
            }
        } else if (item->is_harmony()) {
            autoplace_harmony(ctx.mut_layout_data(), item);
        }
    }
}

void SystemLayout::layout_system_elements(System *system, LayoutContext &ctx) {

    if (ctx.dom().nstaves() == 0) {
        return;
    }

    // Continuous view does not center items between staves (it collects no pages and doesn't call centerPendingSystems)
    if (!ctx.conf().is_linear_mode()) {
        ctx.mut_state().add_system_needing_centering(system);
    }

    ElementsToLayout elements_to_layout(system);

    for (const MeasureBase *mb : system->measures()) {
        if (!mb->is_measure()) {
            continue;
        }
        if (ctx.conf().is_linear_mode() && (mb->tick() < ctx.state().start_tick() || mb->tick() > ctx.state().end_tick())) {
            // in continuous view, entire score is one system but we only need to process the range
            continue;
        }

        const Measure *measure = to_measure(mb);

        MeasureLayout::layout_measure_number(measure, ctx);
        MMRestLayout::layout_mm_rest_range(measure, ctx);
        MeasureLayout::layout_play_count_text(measure, ctx);
        MeasureLayout::layout_time_tick_anchors(measure, ctx);

        collect_elements_to_layout(measure, elements_to_layout, ctx);
    }

    const loia::Vec<const Segment *> &sl = elements_to_layout.segments;
    if (sl.empty()) {
        return;
    }

    for (const Chord *chord : elements_to_layout.chords) {
        if (auto &symbol = ctx.mut_ldata(chord)->tab_dur) {
            TLayout::layout_tab_duration_symbol2(chord, *symbol);
            ChordLayout::fill_shape(chord, ctx.mut_ldata(chord));
        }
    }

    for (const ChordRest *cr : elements_to_layout.chord_rests) {
        BeamLayout::layout_non_cross_beams(cr, ctx);
        ChordLayout::fill_shape(cr, ctx.mut_ldata(cr), ctx.conf());
    }

    // Beam layout changes grace stem lengths after horizontal spacing. Refresh
    // the chord/group shapes before skyline collection, including on first layout.
    for (const Chord *chord : elements_to_layout.chords) {
        for (const Chord *grace : chord->grace_notes()) ChordLayout::fill_shape(grace, ctx.mut_ldata(grace), ctx.conf());
        if (!chord->grace_notes().empty()) {
            GraceNotesGroup &grace_before = ctx.update_grace_group(chord, false);
            GraceNotesGroup &grace_after = ctx.update_grace_group(chord, true);
            TLayout::layout_grace_notes_group2(&grace_before);
            TLayout::layout_grace_notes_group2(&grace_after);
        }
    }

    RestLayout::align_rests(elements_to_layout.system, ctx);
    RestLayout::check_full_measure_rest_collisions(elements_to_layout.system, ctx);

    for (const BarLine *bl : elements_to_layout.barlines) {
        TLayout::update_barline_shape(bl, ctx.mut_ldata(bl), ctx);
    }

    create_skylines(elements_to_layout, ctx);

    /* The skyline grows as elements are laid out, so whatever is laid out first ends up closest to the
     * staff. We changed the stacking order of lyrics, from after pedals to before dynamics, so we use
     * this style to keep compatibility for <5.0 scores. This will no longer be necessary if we implement
     * a proper customisable stacking order. */
    const LyricsStackingOrder lyrics_stacking_order =
        static_cast<LyricsStackingOrder>(ctx.conf().style_v(Sid::LYRICS_STACKING_ORDER).to_int());

    layout_ties_and_bends(elements_to_layout, ctx);

    if (ctx.conf().is_linear_mode()) {
        // TODO: get rid of this
        do_layout_note_spanners_linear(system, ctx);
    }

    for (const Chord *c : elements_to_layout.chords) {
        ChordLayout::layout_articulations(c, ctx);
        ChordLayout::layout_articulations2(c, ctx);
        ChordLayout::layout_chord_base_fingering(c, system, ctx);
    }

    layout_tuplets(elements_to_layout.chord_rests, ctx);

    collect_spanners_to_layout(elements_to_layout, ctx);

    process_slurs(system, ctx, elements_to_layout.slurs);

    for (const Spanner *sp : elements_to_layout.slurs) {
        const Slur *slur = to_slur(sp);
        const ChordRest *scr = to_chord_rest(slur->start_element());
        const ChordRest *ecr = to_chord_rest(slur->end_element());
        if (scr && scr->is_chord()) {
            ChordLayout::layout_articulations3(to_chord(scr), slur, ctx);
        }
        if (ecr && ecr->is_chord()) {
            ChordLayout::layout_articulations3(to_chord(ecr), slur, ctx);
        }
        if (slur->is_hammer_on_pull_off()) {
            const StaffType *staff_type = slur->staff()->staff_type(slur->tick());
            if ((staff_type->is_tab_staff() && ctx.conf().style_b(Sid::HOPO_ALIGN_LETTERS_TAB_STAVES)) ||
                (!staff_type->is_tab_staff() && ctx.conf().style_b(Sid::HOPO_ALIGN_LETTERS_STANDARD_STAVES))) {
                AlignmentLayout::align_hopo_letters(ctx.mut_layout_data(), to_hammer_on_pull_off(slur), system);
            }
        }
    }

    process_lines(system, ctx, elements_to_layout.trills);

    layout_sticking(elements_to_layout.stickings, system, ctx);

    for (const EngravingItem *item : elements_to_layout.fermatas_and_tremolo_bars) {
        if (item->is_fermata()) {
            const Fermata *f = to_fermata(item);
            TLayout::layout_fermata(f, ctx.mut_ldata(f));
        } else if (item->is_tremolo_bar()) {
            const TremoloBar *tb = to_tremolo_bar(item);
            TLayout::layout_tremolo_bar(tb, ctx.mut_ldata(tb));
        }
    }

    for (const FiguredBass *item : elements_to_layout.figured_bass) {
        TLayout::layout_figured_bass(item, ctx.mut_ldata(item), ctx);
        if (item->autoplace()) {
            Autoplace::autoplace_segment_element(item, ctx.mut_ldata(item), true);
        }
    }

    if (lyrics_stacking_order == LyricsStackingOrder::LYRICS_BEFORE_DYNAMICS) {
        layout_lyrics(elements_to_layout, ctx);
    }

    layout_dynamic_expression_and_hairpins(elements_to_layout, ctx);

    process_lines(system, ctx, elements_to_layout.all_other_spanners);

    for (const MeasureNumber *mno : elements_to_layout.measure_numbers) {
        if (!mno->visible()) {
            continue;
        }
        const bool above = MeasureNumberLayout::effective_placement(mno, ctx) == PlacementV::ABOVE;
        Autoplace::autoplace_measure_element(mno, ctx.mut_ldata(mno), above, true);
        system->staff(mno->staff_idx())
            ->skyline()
            .add(mno->ldata()->bbox().translated(mno->measure()->pos() + mno->pos() + mno->staff_offset()), mno);
    }

    for (const MMRestRange *mmrr : elements_to_layout.mmr_ranges) {
        Autoplace::autoplace_measure_element(mmrr, ctx.mut_ldata(mmrr));
        system->staff(mmrr->staff_idx())->skyline().add(mmrr->ldata()->bbox().translated(mmrr->measure()->pos() + mmrr->pos()), mmrr);
    }

    process_lines(system, ctx, elements_to_layout.ottavas);
    process_lines(system, ctx, elements_to_layout.pedal, /*align=*/true);

    if (lyrics_stacking_order == LyricsStackingOrder::LYRICS_AFTER_PEDALS) {
        layout_lyrics(elements_to_layout, ctx);
    }

    for (const HarpPedalDiagram *hpd : elements_to_layout.harp_diagrams) {
        TLayout::layout_harp_pedal_diagram(hpd, ctx.mut_ldata(hpd));
    }

    bool has_fret_diagram = elements_to_layout.fret_diagrams.size() > 0;
    if (!has_fret_diagram) {
        layout_harmonies(elements_to_layout.harmonies, system, ctx);
    }

    for (const StaffTextBase *st : elements_to_layout.staff_text) {
        if (st->is_stave_sharing_label()) {
            const StaveSharingLabel *ssl = to_stave_sharing_label(st);
            TLayout::layout_stave_sharing_label(ssl, ctx.mut_ldata(ssl));
        } else {
            const StaffText *s = to_staff_text(st);
            TLayout::layout_staff_text(s, ctx.mut_ldata(s));
        }
    }

    for (const InstrumentChange *ic : elements_to_layout.instr_changes) {
        TLayout::layout_instrument_change(ic, ctx.mut_ldata(ic));
    }

    for (const EngravingItem *item : elements_to_layout.play_tech_capo_string_tun_triplet_feel) {
        switch (item->type()) {
            case ElementType::PLAYTECH_ANNOTATION: {
                const PlayTechAnnotation *pt = to_play_tech_annotation(item);
                TLayout::layout_play_tech_annotation(pt, ctx.mut_ldata(pt));
            } break;
            case ElementType::CAPO: {
                const Capo *c = to_capo(item);
                TLayout::layout_capo(c, ctx.mut_ldata(c), ctx);
            } break;
            case ElementType::STRING_TUNINGS: TLayout::layout_string_tunings(to_string_tunings(item), ctx); break;
            case ElementType::TRIPLET_FEEL: {
                const TripletFeel *tf = to_triplet_feel(item);
                TLayout::layout_triplet_feel(tf, ctx.mut_ldata(tf));
            } break;
            default: break;
        }
    }

    if (has_fret_diagram) {
        layout_fret_diagrams(elements_to_layout, system, ctx);
    }

    for (const SystemText *system_text : elements_to_layout.system_text) {
        TLayout::layout_system_text(system_text, ctx.mut_ldata(system_text));
    }

    layout_voltas(elements_to_layout, ctx);

    for (const RehearsalMark *rm : elements_to_layout.reh_marks) {
        TLayout::layout_rehearsal_mark(rm, ctx.mut_ldata(rm));
    }

    loia::Vec<SnapNode> tempo_elements_to_align;
    for (const TempoText *tt : elements_to_layout.tempo_text) {
        TLayout::layout_tempo_text(tt, ctx.mut_ldata(tt));
        tempo_elements_to_align.push_back(SnapNode{tt});
    }

    process_lines(system, ctx, elements_to_layout.tempo_change_lines);
    for (const System::SpannerSegmentRef &ref : system->segment_refs()) {
        if (ref.spanner && ref.spanner->is_gradual_tempo_change()) {
            tempo_elements_to_align.push_back(SnapNode{ref.spanner, ref.seg_idx});
        }
    }

    for (const PlayCountText *pt : elements_to_layout.play_count_text) {
        TLayout::layout_play_count_text(pt, ctx.mut_ldata(pt));
        if (pt->autoplace()) {
            Autoplace::autoplace_segment_element(pt, ctx.mut_ldata(pt));
        }
    }

    AlignmentLayout::align_items_with_their_snapping_chain(ctx.mut_layout_data(), tempo_elements_to_align, system);

    for (const RehearsalMark *rehears_mark : elements_to_layout.reh_marks) {
        Autoplace::autoplace_segment_element(rehears_mark, ctx.mut_ldata(rehears_mark));
    }

    for (const EngravingItem *item : elements_to_layout.markers_and_jumps) {
        if (item->is_marker()) {
            const Marker *m = to_marker(item);
            TLayout::layout_marker(m, ctx.mut_ldata(m), ctx);
        } else if (item->is_jump()) {
            const Jump *j = to_jump(item);
            TLayout::layout_jump(j, ctx.mut_ldata(j));
        }
    }

    for (const Image *image : elements_to_layout.images) {
        TLayout::layout_image(image, ctx.mut_ldata(image));
    }

    layout_parenthesis_and_big_time_sigs(ctx.mut_layout_data(), elements_to_layout);
}

void SystemLayout::collect_elements_to_layout(const Measure *measure, ElementsToLayout &elements, const LayoutContext &ctx) {
    elements.measures.push_back(measure);

    System *system = elements.system;
    for (loia::usize staff_idx = 0; staff_idx < ctx.dom().nstaves(); ++staff_idx) {
        if (measure->show_measure_number_on_staff(staff_idx)) {
            if (const MeasureNumber *mno = measure->rendered().measure_number(staff_idx)) {
                elements.measure_numbers.push_back(mno);
            }
        }

        if (!system->staff(staff_idx)->show()) {
            continue;
        }

        const MMRestRange *mmrr = measure->mm_range_text(staff_idx);
        if (mmrr && mmrr->add_to_skyline()) {
            elements.mmr_ranges.push_back(mmrr);
        }

        for (const EngravingItem *item : measure->el()) {
            if (item->effective_staff_idx() == staff_idx && (item->is_marker() || item->is_jump())) {
                elements.markers_and_jumps.push_back(item);
            }
        }
    }

    track_idx_t n_tracks = ctx.dom().ntracks();
    for (const auto *s : measure->rendered()) {
        if (s->is_chord_rest_type() || !s->effective_annotations().empty()) {
            elements.segments.push_back(s);
        }

        for (track_idx_t track = 0; track < n_tracks; /* intentionally empty*/) {
            if (s->has_time_sig_above_staves()) {
                const TimeSig *time_sig = to_time_sig(s->effective_element(track));
                if (time_sig && time_sig->show_on_this_staff()) {
                    elements.time_sig_above_staves.push_back(time_sig);
                }
                track += ::engrave::score::voices;
                continue;
            }

            if (!system->staff(track2staff(track))->show()) {
                track += ::engrave::score::voices;
                continue;
            }

            if (s->is_type(SegmentType::BAR_LINE_TYPES)) {
                if (const BarLine *bl = to_bar_line(s->effective_element(track))) {
                    elements.barlines.push_back(bl);
                }
                track += ::engrave::score::voices;
                continue;
            }

            if (s->is_chord_rest_type()) {
                if (const ChordRest *cr = to_chord_rest(s->effective_element(track))) {
                    elements.chord_rests.push_back(cr);
                    if (cr->is_chord()) {
                        const Chord *chord = to_chord(cr);
                        elements.chords.push_back(chord);

                        auto collect_bends = [&elements, system](const Chord *chord) {
                            for (const Note *note : chord->notes()) {
                                for (const Spanner *sp : note->spanner_back()) {
                                    if (sp->is_guitar_bend()) {
                                        elements.guitar_bends.push_back(to_guitar_bend(sp));
                                    }
                                }

                                for (const Spanner *sp : note->spanner_for()) {
                                    if (sp->is_guitar_bend()) {
                                        const GuitarBend *bend = to_guitar_bend(sp);
                                        const Note *end_note = bend->end_note();
                                        if (bend->bend_type() == GuitarBendType::SLIGHT_BEND ||
                                            (end_note && end_note->tick() >= system->end_tick())) {
                                            elements.guitar_bends.push_back(bend);
                                        }
                                    }
                                }
                            }
                        };

                        for (const Chord *grace : chord->grace_notes_before()) {
                            collect_bends(grace);
                        }
                        collect_bends(chord);
                        for (const Chord *grace : chord->grace_notes_after()) {
                            collect_bends(grace);
                        }
                    }
                }
                ++track;
                continue;
            }

            ++track;
        }

        for (const EngravingItem *item : s->effective_annotations()) {
            if (!item->system_flag() && !system->staff(item->staff_idx())->show()) {
                continue;
            }
            switch (item->type()) {
                case ElementType::STICKING: elements.stickings.push_back(to_sticking(item)); break;
                case ElementType::FERMATA:
                case ElementType::TREMOLOBAR: elements.fermatas_and_tremolo_bars.push_back(item); break;
                case ElementType::FIGURED_BASS: elements.figured_bass.push_back(to_figured_bass(item)); break;
                case ElementType::DYNAMIC: elements.dynamics.push_back(to_dynamic(item)); break;
                case ElementType::EXPRESSION: elements.expressions.push_back(to_expression(item)); break;
                case ElementType::HARP_DIAGRAM: elements.harp_diagrams.push_back(to_harp_pedal_diagram(item)); break;
                case ElementType::FRET_DIAGRAM:
                    elements.fret_diagrams.push_back(to_fret_diagram(item));
                    if (const Harmony *h = to_fret_diagram(item)->harmony()) {
                        elements.harmonies.push_back(h);
                    }
                    break;
                case ElementType::STAFF_TEXT:
                case ElementType::STAVE_SHARING_LABEL: elements.staff_text.push_back(to_staff_text_base(item)); break;
                case ElementType::INSTRUMENT_CHANGE: elements.instr_changes.push_back(to_instrument_change(item)); break;
                case ElementType::PLAYTECH_ANNOTATION:
                case ElementType::CAPO:
                case ElementType::STRING_TUNINGS:
                case ElementType::TRIPLET_FEEL: elements.play_tech_capo_string_tun_triplet_feel.push_back(item); break;
                case ElementType::SYSTEM_TEXT: elements.system_text.push_back(to_system_text(item)); break;
                case ElementType::REHEARSAL_MARK: elements.reh_marks.push_back(to_rehearsal_mark(item)); break;
                case ElementType::TEMPO_TEXT: elements.tempo_text.push_back(to_tempo_text(item)); break;
                case ElementType::IMAGE: elements.images.push_back(to_image(item)); break;
                case ElementType::PARENTHESIS: elements.parenthesis.push_back(to_parenthesis(item)); break;
                case ElementType::HARMONY: elements.harmonies.push_back(to_harmony(item)); break;
                case ElementType::PLAY_COUNT_TEXT: elements.play_count_text.push_back(to_play_count_text(item)); break;
                default: break;
            }
        }
    }
}

void SystemLayout::collect_spanners_to_layout(ElementsToLayout &elements, const LayoutContext &ctx) {
    const System *system = elements.system;

    // NOTE: in continuous view, this means we layout spanners for the entire score.
    // TODO: find way to optimize this and only layout where necessary.
    Fraction stick = system->measures().front()->tick();
    Fraction etick = system->measures().back()->end_tick();

    // Resolve anchors for layout-owned stave-sharing spanners before const SLine layout.
    for (Spanner *sp : ctx.mut_layout_data().score_output().shared_spanners) {
        if (!sp || !sp->is_s_line() || sp->anchor() == Spanner::Anchor::NOTE) continue;
        if (!sp->system_flag() && !system->staff(sp->staff_idx())->show()) continue;
        if (sp->tick() >= etick || sp->tick2() < stick) continue;
        if (sp->is_lyrics_line()) {
            if (sp->tick() >= stick) {
                auto *ll = to_lyrics_line(sp);
                if (!ll->is_partial_lyrics_line()) {
                    TLayout::layout_lyrics_line(ll);
                }
                if (!ll->ticks().is_zero() || !ll->is_end_melisma()) {
                    ll->compute_start_element();
                    ll->compute_end_element();
                }
            }
            continue;
        }
        if (sp->tick() >= stick) {
            sp->compute_start_element();
            if (!sp->is_layout_copy()) sp->compute_end_element();
        }
        if (sp->is_layout_copy() && sp->tick2() >= stick && sp->tick2() <= etick) {
            sp->compute_end_element();
        }
    }

    auto all_spanners = ctx.mut_layout_data().rendered_spanners(stick.ticks(), etick.ticks());
    loia::sort(all_spanners.begin(), all_spanners.end(),
               [](const auto *first, const auto *second) noexcept { return first->tick() < second->tick(); });

    for (const Spanner *spanner : all_spanners) {
        if (!spanner->system_flag() && !system->staff(spanner->staff_idx())->show()) {
            continue;
        }
        if (spanner->tick() >= etick || spanner->tick2() < stick) {
            continue;
        }

        if (spanner->tick2() == stick) {
            // Only these two spanner types are laid out if at the end of the previous system
            // TODO: pedal makes sense, but slur doesn't... to figure out
            if (spanner->is_slur() && !to_slur(spanner)->is_cross_staff() && !to_slur(spanner)->has_cross_beams()) {
                elements.slurs.push_back(spanner);
            } else if (spanner->is_pedal() && to_pedal(spanner)->connect45_hook_to_next()) {
                elements.pedal.push_back(spanner);
            }
        } else {
            switch (spanner->type()) {
                case ElementType::SLUR:
                case ElementType::HAMMER_ON_PULL_OFF:
                    if (!to_slur(spanner)->is_cross_staff() && !to_slur(spanner)->has_cross_beams()) {
                        elements.slurs.push_back(spanner);
                    }
                    break;
                case ElementType::PEDAL: elements.pedal.push_back(spanner); break;
                case ElementType::TRILL: elements.trills.push_back(spanner); break;
                case ElementType::VOLTA: elements.voltas.push_back(spanner); break;
                case ElementType::HAIRPIN: elements.hairpins.push_back(spanner); break;
                case ElementType::GRADUAL_TEMPO_CHANGE: elements.tempo_change_lines.push_back(spanner); break;
                case ElementType::PARTIAL_LYRICSLINE: elements.partial_lyrics_lines.push_back(spanner); break;
                case ElementType::OTTAVA:
                    if (!spanner->staff()->staff_type()->is_tab_staff()) {
                        elements.ottavas.push_back(spanner);
                    }
                    break;
                default: elements.all_other_spanners.push_back(spanner); break;
            }
        }
    }
}

void SystemLayout::create_skylines(const ElementsToLayout &elements_to_layout, LayoutContext &ctx) {
    Shape element_shape;
    System *system = elements_to_layout.system;
    for (loia::usize staff_idx = 0; staff_idx < ctx.dom().nstaves(); ++staff_idx) {
        SysStaff *ss = system->staff(staff_idx);
        Skyline &skyline = ss->skyline();
        skyline.clear();
        for (const Measure *m : elements_to_layout.measures) {
            if (const Measure::StaffLinesData *sl = m->staff_lines(staff_idx); sl && sl->visible) {
                ss->skyline().add(sl->bbox.translated(m->pos()), m, ElementType::STAFF_LINES, false, true);
            }
            for (const auto *rendered : m->rendered()) {
                const Segment &s = *rendered;
                if (!s.enabled()) {
                    continue;
                }
                PointF p(s.pos() + m->pos());
                if (s.is_type(SegmentType::BAR_LINE_TYPES)) {
                    const BarLine *bl = to_bar_line(s.effective_element(staff_idx * ::engrave::score::voices));
                    if (bl && bl->add_to_skyline()) {
                        skyline.add(bl->shape().translated(bl->pos() + p + bl->staff_offset()));
                    }
                } else if (s.is_type(SegmentType::TIME_SIG_TYPES)) {
                    const TimeSig *ts = to_time_sig(s.effective_element(staff_idx * ::engrave::score::voices));
                    if (ts && ts->add_to_skyline() && ts->show_on_this_staff()) {
                        TimeSigPlacement time_sig_placement = ts->style().style_v(Sid::TIME_SIG_PLACEMENT).value<TimeSigPlacement>();
                        if (time_sig_placement != TimeSigPlacement::ACROSS_STAVES) {
                            skyline.add(ts->shape().translate(ts->pos() + p + ts->staff_offset()));
                        }
                    }
                } else {
                    track_idx_t strack = staff_idx * ::engrave::score::voices;
                    track_idx_t etrack = strack + ::engrave::score::voices;
                    s.for_each_effective_element([&](const EngravingItem *e) {
                        track_idx_t effective_track = e->v_staff_idx() * ::engrave::score::voices + e->voice();
                        if (effective_track < strack || effective_track >= etrack) {
                            return;
                        }

                        // add element to skyline
                        if (e->add_to_skyline()) {
                            const PointF offset = e->staff_offset();
                            const PointF pos = e->pos() + p + offset;
                            element_shape.clear();
                            e->append_shape(element_shape, pos);
                            // add grace notes to skyline
                            if (e->is_chord()) {
                                const Chord *chord = to_chord(e);
                                const GraceNotesGroup *grace_before = ctx.grace_group(chord, false);
                                const GraceNotesGroup *grace_after = ctx.grace_group(chord, true);
                                if (grace_before && !grace_before->empty()) {
                                    skyline.add(grace_before->shape().translated(grace_before->pos() + p + offset));
                                }
                                if (grace_after && !grace_after->empty()) {
                                    skyline.add(grace_after->shape().translated(grace_after->pos() + p + offset));
                                }

                                // If present, add ornament cue note to skyline
                                const Ornament *ornament = chord->find_ornament();
                                if (ornament) {
                                    const Chord *cue = ornament->cue_note_chord();
                                    if (cue && cue->up_note()->visible()) {
                                        skyline.add(cue->shape().translate(cue->pos() + p + cue->staff_offset()));
                                    }
                                }

                                if (const Arpeggio *arp = chord->span_arpeggio()) {
                                    // Only the part within this staff belongs in its skyline.
                                    element_shape.remove_if([arp](const ShapeElement &s) { return s.item() == arp; });
                                    RectF staff_bbox = ss->bbox();
                                    RectF arp_bbox = arp->ldata()->bbox().translated(e->pos() + p + offset);
                                    if (chord->track() == arp->track()) {
                                        staff_bbox.set_top(arp_bbox.top());
                                    } else if (chord->track() == arp->end_track()) {
                                        staff_bbox.set_bottom(arp_bbox.bottom());
                                    }
                                    // Preserve legacy double-translation parity for clipped spanning arpeggios.
                                    element_shape.add((arp_bbox & staff_bbox).translated(pos), arp);
                                }
                            }
                            skyline.add(element_shape);
                        }

                        // add tremolo to skyline
                        if (e->is_chord()) {
                            const Chord *ch = item_cast<const Chord *>(e);
                            // tremoloSingleChord is added directly to chord shape
                            if (ch->tremolo_two_chord()) {
                                const TremoloTwoChord *t = ch->tremolo_two_chord();
                                const Chord *c1 = t->chord1();
                                const Chord *c2 = t->chord2();
                                if (c1 && !c1->staff_move() && c2 && !c2->staff_move()) {
                                    if (t->chord() == e && t->add_to_skyline()) {
                                        skyline.add(t->shape().translate(t->pos() + e->pos() + p));
                                    }
                                }
                            }
                        }

                        // add beams to skline
                        if (e->is_chord_rest()) {
                            const ChordRest *cr = to_chord_rest(e);
                            if (BeamLayout::is_start_of_non_cross_beam(cr)) {
                                const Beam *b = cr->beam();
                                b->add_skyline(skyline);
                            }
                        }
                    });
                }
            }
        }
    }
}

void SystemLayout::do_layout_ties(System *system, loia::Span<const Segment *const> sl, const Fraction &stick,
                                  [[maybe_unused]] const Fraction &etick, LayoutContext &ctx) {

    for (const Segment *s : sl) {
        for (const EngravingItem *e : s->effective_elements()) {
            if (!e || !e->is_chord()) {
                continue;
            }
            const Chord *c = to_chord(e);
            for (const Chord *ch : c->grace_notes()) {
                layout_ties(ch, system, stick, ctx);
            }
            layout_ties(c, system, stick, ctx);
        }
    }
}

void SystemLayout::layout_tuplets(loia::Span<const ChordRest *const> chord_rests, LayoutContext &ctx) {
    loia::HashSet<const Tuplet *> laidout_tuplets;
    for (loia::usize i = chord_rests.size(); i-- > 0;) {
        const ChordRest *cr = chord_rests[i];
        const Tuplet *tuplet = cr->top_tuplet();

        if (!tuplet || engrave::base::contains(laidout_tuplets, tuplet)) {
            continue;
        }

        TupletLayout::layout_tuplet_and_nested_tuplets(tuplet, ctx); // this lays out also the inner tuplets
        laidout_tuplets.insert(tuplet);
    }
}

void SystemLayout::layout_ties_and_bends(const ElementsToLayout &elements_to_layout, LayoutContext &ctx) {
    System *system = elements_to_layout.system;
    if (elements_to_layout.measures.empty()) {
        return;
    }
    Fraction stick = elements_to_layout.measures.front()->tick();

    for (const Chord *chord : elements_to_layout.chords) {
        for (const Chord *grace : chord->grace_notes_before()) {
            layout_ties(grace, system, stick, ctx);
        }
        layout_ties(chord, system, stick, ctx);
        for (const Chord *grace : chord->grace_notes_after()) {
            layout_ties(grace, system, stick, ctx);
        }
    }

    GuitarDiveLayout::update_dive_sequences(elements_to_layout.guitar_bends, ctx);

    for (const GuitarBend *bend : elements_to_layout.guitar_bends) {
        /* Bends which cross a system break are collected by both systems they touch, so we
         * lay out only the segment which belongs to this one: */
        TLayout::layout_guitar_bend(bend, ctx, system);
    }
}

void SystemLayout::layout_note_anchored_spanners(System *system, const Chord *chord, LayoutDataStore &store) {
    // Add all spanners attached to notes, otherwise these will be removed if outside of the layout range
    for (const Note *note : chord->notes()) {
        for (const Spanner *spanner : note->spanner_for()) {
            if (spanner->is_slur_tie()) {
                const SlurTie *st = to_slur_tie(spanner);
                for (loia::u32 i = 0; i < static_cast<loia::u32>(st->slur_segments().size()); ++i) {
                    st->move_segment_to_system(i, system, store);
                }
            } else {
                const SLine *line = static_cast<const SLine *>(spanner);
                for (loia::u32 i = 0; i < static_cast<loia::u32>(line->value_line_segment_count()); ++i) {
                    line->move_value_line_segment_to_system(i, system, store);
                }
                if (spanner->is_guitar_bend()) {
                    const GuitarBend *bend = to_guitar_bend(spanner);
                    for (loia::u32 i = 0; i < static_cast<loia::u32>(bend->hold_segments().size()); ++i) {
                        bend->move_hold_segment_to_system(i, system, store);
                    }
                }
            }
        }
    }
}

void SystemLayout::do_layout_note_spanners_linear(System *system, LayoutContext &ctx) {
    constexpr Fraction start = Fraction(0, 1);
    for (const Measure *measure = system->first_measure(); measure; measure = measure->next_measure()) {
        for (const auto *segment : measure->segments_view()) {
            if (!segment->is_chord_rest_type()) {
                continue;
            }
            for (const EngravingItem *e : segment->effective_elements()) {
                if (!e || !e->is_chord()) {
                    continue;
                }
                const Chord *c = to_chord(e);
                for (const Chord *ch : c->grace_notes()) {
                    layout_ties(ch, system, start, ctx);
                    layout_note_anchored_spanners(system, ch, ctx.mut_layout_data());
                }
                layout_ties(c, system, start, ctx);
                layout_note_anchored_spanners(system, c, ctx.mut_layout_data());
            }
        }
    }
}

void SystemLayout::process_slurs(System *system, LayoutContext &ctx, loia::Span<const Spanner *const> slurs) {
    struct SlurSegEntry {
        const Slur *slur = nullptr;
        loia::u32 seg_idx = 0;
    };

    loia::Vec<SlurSegEntry> segments;
    for (const Spanner *sp : slurs) {
        const Slur *slur = to_slur(sp);
        loia::u32 seg_idx = SlurTieLayout::layout_system(slur, system, ctx);
        const SlurTieSegmentData *ss = slur->slur_segment_at(seg_idx);
        if (ss && ss->autoplace) {
            segments.push_back({slur, seg_idx});
        }
    }

    if (!segments.empty()) {
        SlurTieLayout::adjust_overlapping_slurs(system->segment_refs(), &ctx);
    }

    for (const SlurSegEntry &entry : segments) {
        SlurTieSegmentData *ss = entry.slur->slur_segment_at(entry.seg_idx, ctx.mut_layout_data());
        if (ss && ss->add_to_skyline()) {
            staff_idx_t stf_idx = ss->v_staff_idx();
            if (stf_idx == engrave::base::nidx) {
                continue;
            }
            system->staff(stf_idx)->skyline().add(ss->shape.translated(ss->effective_pos()));
            if (entry.slur->is_hammer_on_pull_off()) {
                TLayout::layout_hammer_on_pull_off_segment(to_hammer_on_pull_off(entry.slur), *ss, ctx);
            }
        }
    }
}

void SystemLayout::process_lines(System *system, LayoutContext &ctx, loia::Span<const Spanner *const> lines, bool align) {
    auto &store = ctx.mut_layout_data();

    struct LineSegEntry {
        const SLine *value_line = nullptr;
        loia::u32 value_seg_idx = 0;
        LayoutDataStore *store = nullptr;

        LineSegmentDataBase *val_seg() const { return value_line ? value_line->value_line_segment_at(value_seg_idx, *store) : nullptr; }

        bool is_visible() const { return val_seg()->visible; }

        bool place_above() const { return value_line->place_above(); }

        staff_idx_t staff_idx() const { return val_seg()->staff_idx(); }

        double pos_y() const { return val_seg()->pos.y(); }

        void set_pos_y(double y) const { val_seg()->pos.set_y(y); }

        void move_y(double dy) const { val_seg()->pos.ry() += dy; }

        double x() const { return val_seg()->effective_pos().x(); }

        RectF bbox() const { return val_seg()->bbox; }

        bool is_harmonic_mark() const { return value_line && value_line->is_harmonic_mark(); }

        bool is_vibrato() const { return value_line && value_line->is_vibrato(); }
    };

    loia::Vec<LineSegEntry> segments;
    for (const Spanner *sp : lines) {
        const SLine *line = static_cast<const SLine *>(sp);
        const loia::u32 seg_idx = TLayout::layout_system_value_s_line(line, system, ctx);
        if (const LineSegmentDataBase *seg = line->value_line_segment_at(seg_idx);
            seg && seg->autoplace && line->style().style_b(Sid::AUTOPLACE_ENABLED)) {
            segments.push_back({line, seg_idx, &store});
        }
    }

    if (align && segments.size() > 1) {
        const loia::usize nstaves = system->staves().size();
        const double default_y = segments[0].pos_y();
        loia::Vec<double> y_above = loia::Vec<double>::filled(nstaves, loia::lowest_value<double>());
        loia::Vec<double> y_below = loia::Vec<double>::filled(nstaves, loia::lowest_value<double>());

        for (const LineSegEntry &ss : segments) {
            if (ss.is_visible()) {
                double &staff_y = ss.place_above() ? y_above[ss.staff_idx()] : y_below[ss.staff_idx()];
                staff_y = loia::max(staff_y, ss.pos_y());
            }
        }
        for (const LineSegEntry &ss : segments) {
            const double &staff_y = ss.place_above() ? y_above[ss.staff_idx()] : y_below[ss.staff_idx()];
            if (staff_y > loia::lowest_value<double>()) {
                ss.set_pos_y(staff_y);
            } else {
                ss.set_pos_y(default_y);
            }
        }
    }

    //
    // Fix harmonic marks and vibrato overlaps
    //
    const LineSegEntry *prev_segment = nullptr;
    bool fixed = false;

    for (const LineSegEntry &ss : segments) {
        if (fixed) {
            fixed = false;
            prev_segment = &ss;
            continue;
        }
        if (prev_segment) {
            if (prev_segment->is_visible() && ss.is_visible() && prev_segment->is_harmonic_mark() && ss.is_vibrato() &&
                engrave::base::real_is_equal(prev_segment->x(), ss.x())) {
                double diff = ss.bbox().bottom() - prev_segment->bbox().bottom() + prev_segment->bbox().top();
                prev_segment->move_y(diff);
                fixed = true;
            }
            if (prev_segment->is_visible() && ss.is_visible() && prev_segment->is_vibrato() && ss.is_harmonic_mark() &&
                engrave::base::real_is_equal(prev_segment->x(), ss.x())) {
                double diff = prev_segment->bbox().bottom() - ss.bbox().bottom() + ss.bbox().top();
                ss.move_y(diff);
                fixed = true;
            }
        }

        prev_segment = &ss;
    }

    //
    // add shapes to skyline
    //
    for (const LineSegEntry &ss : segments) {
        if (const LineSegmentDataBase *seg = ss.val_seg(); seg && seg->add_to_skyline()) {
            const staff_idx_t stf_idx = seg->effective_staff_idx(ss.value_line);
            if (stf_idx == engrave::base::nidx) {
                continue;
            }
            system->staff(stf_idx)->skyline().add(seg->shape.translated(seg->effective_pos()));
        }
    }
}

void SystemLayout::layout_ties(const Chord *ch, System *system, const Fraction &stick, LayoutContext &ctx) {
    SysStaff *staff = system->staff(ch->staff_idx());
    if (!staff->show()) {
        return;
    }
    loia::Vec<SlurTieLayout::TieSegRef> stacked_forward_ties;
    loia::Vec<SlurTieLayout::TieSegRef> stacked_backward_ties;
    for (const Note *note : ch->notes()) {
        const Tie *t = note->tie_for();
        if (t && !t->is_laissez_vib()) {
            SlurTieSegmentData *ts = SlurTieLayout::layout_tie_for(t, system, ctx);
            if (ts && ts->add_to_skyline()) {
                staff->skyline().add(ts->shape.translated(ts->effective_pos()));
                stacked_forward_ties.push_back({t, ts});
            }
        }
        t = note->tie_back();
        if (t) {
            if (note->incoming_partial_tie() || (t->start_note() && t->start_note()->tick() < stick)) {
                // A shared tie is created when its end note becomes available.
                if (t->is_layout_copy() && t->start_note() && (t->segments_empty() || !t->slur_segment_at(0)->system)) {
                    auto *start_system = t->start_note()->chord()->measure()->system();
                    if (start_system && start_system != system) {
                        auto *start = SlurTieLayout::layout_tie_for(t, start_system, ctx);
                        if (start && start->add_to_skyline()) {
                            start_system->staff(start->staff_idx())->skyline().add(start->shape.translated(start->effective_pos()));
                        }
                    }
                }
                SlurTieSegmentData *ts = SlurTieLayout::layout_tie_back(t, system, ctx);
                if (ts && ts->add_to_skyline()) {
                    staff->skyline().add(ts->shape.translated(ts->effective_pos()));
                    stacked_backward_ties.push_back({t, ts});
                }
            }
        }
    }

    SlurTieLayout::layout_laissez_vib_chord(ch, ctx);

    if (!ch->staff_type()->is_tab_staff()) {
        SlurTieLayout::resolve_vertical_tie_collisions(stacked_forward_ties);
        SlurTieLayout::resolve_vertical_tie_collisions(stacked_backward_ties);
    }
}

bool SystemLayout::measure_has_cross_stuff_or_modified_beams(const Measure *measure) {
    for (const Segment &seg : measure->segments()) {
        if (!seg.is_chord_rest_type()) {
            continue;
        }
        for (const EngravingItem *e : seg.effective_elements()) {
            if (!e || !e->is_chord_rest()) {
                continue;
            }
            const Beam *beam = to_chord_rest(e)->beam();
            if (beam && (beam->cross() || beam->has_manual_beam_position())) {
                return true;
            }
            const Chord *c = e->is_chord() ? to_chord(e) : nullptr;
            if (c && c->tremolo_two_chord()) {
                const TremoloTwoChord *trem = c->tremolo_two_chord();
                const Chord *c1 = trem->chord1();
                const Chord *c2 = trem->chord2();
                if (trem->has_manual_beam_position() || c1->staff_move() != c2->staff_move()) {
                    return true;
                }
            }
            if (e->is_chord() && !to_chord(e)->grace_notes().empty()) {
                for (const Chord *grace : to_chord(e)->grace_notes()) {
                    if (grace->beam() && (grace->beam()->cross() || grace->beam()->has_manual_beam_position())) {
                        return true;
                    }
                }
            }
        }
    }

    return false;
}

void SystemLayout::update_cross_beams(System *system, LayoutContext &ctx) {

    SystemLayout::layout2(system, ctx); // Computes staff distances, essential for the rest of the calculations
    // Update grace cross beams
    for (const MeasureBase *mb : system->measures()) {
        if (!mb->is_measure()) {
            continue;
        }
        for (const Segment &seg : to_measure(mb)->segments()) {
            if (!seg.is_chord_rest_type()) {
                continue;
            }
            for (const EngravingItem *e : seg.effective_elements()) {
                if (!e || !e->is_chord()) {
                    continue;
                }
                for (const Chord *grace : to_chord(e)->grace_notes()) {
                    if (grace->beam() && (grace->beam()->cross() || grace->beam()->has_manual_beam_position()) &&
                        grace->beam()->rendered_elements().front() == grace) {
                        BeamLayout::layout(grace->beam(), ctx);
                    }
                }
            }
        }
    }
    // Update normal chords cross beams and respective segments
    for (const MeasureBase *mb : system->measures()) {
        if (!mb->is_measure()) {
            continue;
        }
        bool something_changed = false;
        for (const Segment &seg : to_measure(mb)->segments()) {
            if (!seg.is_chord_rest_type()) {
                continue;
            }
            for (const EngravingItem *e : seg.effective_elements()) {
                if (!e || !e->is_chord()) {
                    continue;
                }
                const Chord *chord = to_chord(e);
                if (chord->beam() && (chord->beam()->cross() || chord->beam()->has_manual_beam_position()) &&
                    chord->beam()->rendered_elements().front() == chord) {
                    bool prev_up = chord->up();
                    double prev_stem_length = chord->stem() ? chord->stem_length() : 0.0;
                    BeamLayout::layout(chord->beam(), ctx);
                    if (chord->up() != prev_up || (chord->stem() && chord->stem_length() != prev_stem_length)) {
                        // If the chord has changed direction needs to be re-laid out
                        ChordLayout::layout_chords1(ctx, &seg, chord->v_staff_idx());
                        something_changed = true;
                    }
                } else if (chord->tremolo_two_chord()) {
                    const TremoloTwoChord *t = chord->tremolo_two_chord();
                    const Chord *c1 = t->chord1();
                    const Chord *c2 = t->chord2();
                    if (t->has_manual_beam_position() || (c1->staff_move() != 0 || c2->staff_move() != 0)) {
                        bool prev_up = chord->up();
                        ChordLayout::compute_up(chord, ctx);
                        if (chord->up() != prev_up) {
                            ChordLayout::layout_chords1(ctx, &seg, chord->v_staff_idx());
                            something_changed = true;
                        }
                    }
                }
            }
            if (something_changed) {
                seg.create_shapes(ctx.mut_layout_data());
            }
        }
    }
}

void SystemLayout::restore_old_system_layout(System *system, LayoutContext &ctx) { layout_system_elements(system, ctx); }

void SystemLayout::layout_system(System *system, LayoutContext &ctx, double leading_h_boxes_width) {
    SystemHeaderLayout::update_system_header_width(system, ctx);

    loia::usize nstaves = system->staves().size();

    for (loia::usize staff_idx = 0; staff_idx < nstaves; ++staff_idx) {
        SysStaff *s = system->staves()[staff_idx];
        const Staff *staff = ctx.dom().staff(staff_idx);
        if (!staff->layout_show() || !s->show()) {
            s->setbbox(RectF());
            continue;
        }

        double staff_mag = staff->staff_mag(Fraction(0, 1)); // ??? TODO
        int staff_lines = staff->lines(Fraction(0, 1));
        if (staff_lines <= 1) {
            double h = staff->line_distance(Fraction(0, 1)) * staff_mag * system->spatium();
            s->setbbox(system->left_margin() + leading_h_boxes_width, -h, 0.0, 2 * h);
        } else {
            double h = (staff_lines - 1) * staff->line_distance(Fraction(0, 1));
            h = h * staff_mag * system->spatium();
            s->setbbox(system->left_margin() + leading_h_boxes_width, 0.0, 0.0, h);
        }
    }

    //---------------------------------------------------
    //  layout brackets
    //---------------------------------------------------

    SystemHeaderLayout::set_brackets_x_position(system, system->left_margin() + leading_h_boxes_width);

    SystemHeaderLayout::set_instrument_names_horizontal_pos(system, ctx.mut_layout_data());
    SystemHeaderLayout::set_group_brackets_horizontal_pos(system);

    for (const MeasureBase *mb : system->measures()) {
        if (!mb->is_measure()) {
            continue;
        }
        const Measure *m = to_measure(mb);
        if (m == system->measures().front() || (m->prev() && m->prev()->is_h_box())) {
            MeasureLayout::create_system_begin_bar_line(m, ctx);
        }
    }
}

//---------------------------------------------------------
//   layout2
//    called after measure layout
//    adjusts staff distance
//---------------------------------------------------------

void SystemLayout::layout2(System *system, LayoutContext &ctx) {

    const Box *vb = system->vbox();
    if (vb) {
        BoxLayout::layout_box(vb, ctx.mut_ldata(vb), ctx);
        system->setbbox(vb->ldata()->bbox());
        return;
    }

    system->set_pos(0.0, 0.0);
    loia::Vec<loia::Pair<loia::usize, SysStaff *>> visible_staves;

    for (loia::usize i = 0; i < system->staves().size(); ++i) {
        const Staff *s = ctx.dom().staff(i);
        SysStaff *ss = system->staves()[i];
        if (s->layout_show() && ss->show()) {
            visible_staves.push_back({i, ss});
        } else {
            ss->setbbox(RectF()); // already done in layout() ?
        }
    }

    double spatium_value = system->spatium();
    double y = 0.0;
    double min_vertical_distance = ctx.conf().style_absolute(Sid::MIN_VERTICAL_DISTANCE);
    double staff_distance = ctx.conf().style_absolute(Sid::STAFF_DISTANCE);
    double akkolade_distance = ctx.conf().style_absolute(Sid::AKKOLADE_DISTANCE);
    if (ctx.conf().is_vertical_spread_enabled()) {
        staff_distance = ctx.conf().style_absolute(Sid::MIN_STAFF_SPREAD);
        akkolade_distance = ctx.conf().style_absolute(Sid::MIN_STAFF_SPREAD);
    }

    if (visible_staves.empty()) {
        return;
    }

    for (auto i = visible_staves.begin();; ++i) {
        SysStaff *ss = i->second;
        staff_idx_t si1 = i->first;
        const Staff *staff = ctx.dom().staff(si1);
        auto ni = i + 1;

        double dist = staff->staff_height();
        double y_offset;
        double h;
        // As in layout_system, a staff without lines (Jianpu) takes the extent of a one-line staff.
        if (staff->lines(Fraction(0, 1)) <= 1) {
            y_offset = spatium_value * ::engrave::score::barline_span_1_linestaff_to * 0.5;
            h = spatium_value * (::engrave::score::barline_span_1_linestaff_to - ::engrave::score::barline_span_1_linestaff_from) * 0.5;
        } else {
            y_offset = 0.0;
            h = staff->staff_height();
        }
        if (ni == visible_staves.end()) {
            ss->set_y_off(y_offset);
            ss->setbbox(system->left_margin(), y - y_offset, system->width() - system->left_margin(), h);
            ss->save_layout();
            break;
        }

        staff_idx_t si2 = ni->first;
        const Staff *staff2 = ctx.dom().staff(si2);

        if (staff->part() == staff2->part()) {
            const Measure *m = system->first_measure();
            double mag = m ? staff->staff_mag(m->tick()) : 1.0;
            dist += akkolade_distance * mag;
        } else {
            dist += staff_distance;
        }
        dist += staff2->absolute_from_spatium(staff2->user_dist());
        bool fixed_space = false;
        for (const MeasureBase *mb : system->measures()) {
            if (!mb->is_measure()) {
                continue;
            }
            const Measure *m = to_measure(mb);
            const Spacer *sp = m->vspacer_down(si1);
            if (sp) {
                if (sp->spacer_type() == SpacerType::FIXED) {
                    dist = staff->staff_height(m->tick()) + sp->absolute_gap();
                    fixed_space = true;
                    break;
                } else {
                    dist = loia::max(dist, staff->staff_height(m->tick()) + sp->absolute_gap());
                }
            }
            sp = m->vspacer_up(si2);
            if (sp) {
                dist = loia::max(dist, staff->staff_height(m->tick()) + sp->absolute_gap());
            }
        }
        if (!fixed_space) {
            // check minimum distance to next staff
            // note that in continuous view, we normally only have a partial skyline for the system
            // a full one is only built when triggering a full layout
            // therefore, we don't know the value we get from minDistance will actually be enough
            // so we remember the value between layouts and increase it when necessary
            // (the first layout on switching to continuous view gives us good initial values)
            // the result is space is good to start and grows as needed
            // it does not, however, shrink when possible - only by trigger a full layout
            // (such as by toggling to page view and back)
            const double min_horizontal_clearance = ctx.conf().style_absolute(Sid::SKYLINE_MIN_HORIZONTAL_CLEARANCE);
            double d = ss->skyline().min_distance(system->System::staff(si2)->skyline(), min_horizontal_clearance);
            if (ctx.conf().is_line_mode()) {
                double previous_dist = ss->continuous_dist();
                if (d > previous_dist) {
                    ss->set_continuous_dist(d);
                } else {
                    d = previous_dist;
                }
            }
            dist = loia::max(dist, d + min_vertical_distance);
            dist = loia::max(dist, min_vert_space_for_cross_staff_beams(system, si1, si2, ctx));
        }
        ss->set_y_off(y_offset);
        ss->setbbox(system->left_margin(), y - y_offset, system->width() - system->left_margin(), h);
        ss->save_layout();
        y += dist;
    }

    system->set_system_height(system->staff(visible_staves.back().first)->bbox().bottom());
    system->set_height(system->system_height());

    SystemLayout::set_measure_height(system, system->system_height(), ctx);

    //---------------------------------------------------
    //  layout brackets vertical position
    //---------------------------------------------------

    SystemHeaderLayout::layout_brackets_vertical(system, ctx);

    //---------------------------------------------------
    //  layout instrument names
    //---------------------------------------------------

    SystemHeaderLayout::set_instrument_names_vertical_pos(system, ctx);
}

double SystemLayout::min_vert_space_for_cross_staff_beams(System *system, staff_idx_t staff_idx1, staff_idx_t staff_idx2,
                                                          LayoutContext &ctx) {
    double min_space = loia::lowest_value<double>();
    track_idx_t start_track = staff_idx1 * ::engrave::score::voices;
    track_idx_t end_track = staff_idx2 * ::engrave::score::voices + ::engrave::score::voices;
    for (const MeasureBase *mb : system->measures()) {
        if (!mb->is_measure()) {
            continue;
        }
        for (const Segment &segment : to_measure(mb)->segments()) {
            if (!segment.is_chord_rest_type()) {
                continue;
            }
            for (track_idx_t track = start_track; track < end_track; ++track) {
                const EngravingItem *item = segment.effective_element(track);
                if (!item || !item->is_chord()) {
                    continue;
                }
                const Beam *beam = to_chord(item)->beam();
                if (!beam || !beam->autoplace() || beam->rendered_elements().front() != item) {
                    continue;
                }
                if (beam->ldata()->cross_staff_beam_pos != BeamBase::CrossStaffBeamPosition::BETWEEN) {
                    continue;
                }
                const Chord *limiting_chord_above = nullptr;
                const Chord *limiting_chord_below = nullptr;
                double limit_from_above = loia::lowest_value<double>();
                double limit_from_below = loia::max_value<double>();
                for (const ChordRest *cr : beam->rendered_elements()) {
                    if (!cr->is_chord()) {
                        continue;
                    }
                    const Chord *chord = to_chord(cr);
                    double min_stem_length = BeamTremoloLayout::min_stem_length(chord, beam->ldata()) * (chord->spatium() / 4);
                    bool is_under_cross_beam = cr->is_below_cross_beam(beam);
                    if (is_under_cross_beam && chord->v_staff_idx() == staff_idx2) {
                        const Note *top_note = chord->up_note();
                        double note_limit = top_note->y() - min_stem_length;
                        if (note_limit < limit_from_below) {
                            limit_from_below = note_limit;
                            limiting_chord_below = chord;
                        }
                        limit_from_below = loia::min(limit_from_below, note_limit);
                    } else if (!is_under_cross_beam && chord->v_staff_idx() == staff_idx1) {
                        const Note *bottom_note = chord->down_note();
                        double note_limit = bottom_note->y() + min_stem_length;
                        if (note_limit > limit_from_above) {
                            limit_from_above = note_limit;
                            limiting_chord_above = chord;
                        }
                    }
                }
                if (limiting_chord_above && limiting_chord_below) {
                    double min_space_required = limit_from_above - limit_from_below;
                    ctx.mut_ldata(beam)->limiting_chord_above = limiting_chord_above;
                    ctx.mut_ldata(beam)->limiting_chord_below = limiting_chord_below;

                    const BeamSegment *top_beam_segment_for_chord_above = beam->top_level_segment_for_element(limiting_chord_above);
                    const BeamSegment *top_beam_segment_for_chord_below = beam->top_level_segment_for_element(limiting_chord_below);
                    if (top_beam_segment_for_chord_above->above == top_beam_segment_for_chord_below->above) {
                        // In this case the two opposing stems overlap the beam height, so we must subtract it
                        int stroke_count = loia::min(BeamTremoloLayout::stroke_count(beam->ldata(), limiting_chord_above),
                                                     BeamTremoloLayout::stroke_count(beam->ldata(), limiting_chord_below));
                        double beam_height = ctx.conf().style_absolute(Sid::BEAM_WIDTH) + beam->beam_dist() * (stroke_count - 1);
                        min_space_required -= beam_height;
                    }
                    min_space = loia::max(min_space, min_space_required);
                }
            }
        }
    }

    return min_space;
}

void SystemLayout::restore_layout2(System *system, LayoutContext &ctx) {
    if (system->vbox()) {
        return;
    }

    for (SysStaff *s : system->staves()) {
        s->restore_layout();
    }

    system->set_height(system->system_height());
    SystemLayout::set_measure_height(system, system->system_height(), ctx);

    // Reused systems can move across pages during partial relayout.
    // Refresh geometry derived from SysStaff vertical positions.
    SystemHeaderLayout::layout_brackets_vertical(system, ctx);
    SystemHeaderLayout::set_instrument_names_vertical_pos(system, ctx);
}

void SystemLayout::set_measure_height(System *system, double height, LayoutContext &ctx) {
    double spatium = system->spatium();
    for (const MeasureBase *m : system->measures()) {
        MeasureBase::LayoutData *mldata = ctx.mut_ldata(m);
        if (m->is_measure()) {
            // note that the factor 2 * _spatium must be corrected for when exporting
            // system distance in MusicXML (issue #24733)
            mldata->set_bbox(0.0, -spatium, m->width(), height + 2.0 * spatium);
        } else if (m->is_h_box()) {
            mldata->set_bbox(m->absolute_from_spatium(to_h_box(m)->top_gap()), 0.0, m->width(), height);
            BoxLayout::layout_h_box2(to_h_box(m), ctx);
        } else if (m->is_t_box()) {
            BoxLayout::layout_t_box(to_t_box(m), ctx.mut_ldata(to_t_box(m)), ctx);
        } else if (m->is_f_box()) {
            BoxLayout::layout_f_box(to_f_box(m), ctx.mut_ldata(to_f_box(m)), ctx);
        } else {
            LOGD("unhandled measure type %s", m->type_name());
        }
    }
}

//---------------------------------------------------------
//   minDistance
//    Return the minimum distance between this system and s2
//    without any element collisions.
//
//    top - top system
//    bottom   - bottom system
//---------------------------------------------------------

double SystemLayout::min_distance(System *top, const System *bottom, const LayoutContext &ctx) {

    const LayoutConfiguration &conf = ctx.conf();
    const DomAccessor &dom = ctx.dom();

    const VBox *top_v_box = static_cast<const VBox *>(top->vbox());
    const VBox *bottom_v_box = static_cast<const VBox *>(bottom->vbox());

    if (top_v_box && !bottom_v_box) {
        return loia::max(top_v_box->absolute_from_spatium(top_v_box->bottom_gap()),
                         bottom->min_top() + top_v_box->absolute_from_spatium(top_v_box->padding_to_notation_below()));
    } else if (!top_v_box && bottom_v_box) {
        return loia::max(bottom_v_box->absolute_from_spatium(bottom_v_box->top_gap()),
                         top->min_bottom() + bottom_v_box->absolute_from_spatium(bottom_v_box->padding_to_notation_above()));
    } else if (top_v_box && bottom_v_box) {
        const double top_to_bottom_gap = top_v_box->absolute_from_spatium(top_v_box->bottom_gap());
        const double bottom_to_top_gap = bottom_v_box->absolute_from_spatium(bottom_v_box->top_gap());
        if (top_to_bottom_gap >= 0 && bottom_to_top_gap >= 0) {
            double largest_gap = loia::max(bottom_to_top_gap, top_to_bottom_gap);
            return largest_gap;
        } else {
            return top_to_bottom_gap + bottom_to_top_gap;
        }
    }

    if (top->staves().empty() || bottom->staves().empty()) {
        return 0.0;
    }

    double min_vertical_distance = conf.style_absolute(Sid::MIN_VERTICAL_DISTANCE);
    double dist =
        conf.is_vertical_spread_enabled() ? conf.style_absolute(Sid::MIN_SYSTEM_SPREAD) : conf.style_absolute(Sid::MIN_SYSTEM_DISTANCE);
    loia::usize first_staff = 0;
    loia::usize last_staff = 0;

    for (first_staff = 0; first_staff < top->staves().size() - 1; ++first_staff) {
        if (dom.staff(first_staff)->layout_show() && bottom->staff(first_staff)->show()) {
            break;
        }
    }
    for (last_staff = top->staves().size() - 1; last_staff > 0; --last_staff) {
        if (dom.staff(last_staff)->layout_show() && top->staff(last_staff)->show()) {
            break;
        }
    }

    const Staff *staff = dom.staff(first_staff);
    double user_dist = staff ? staff->absolute_from_spatium(staff->user_dist()) : 0.0;
    dist = loia::max(dist, user_dist);
    top->set_fixed_down_distance(false);

    const SysStaff *sys_staff = top->staff(last_staff);
    const double min_horizontal_clearance = conf.style_absolute(Sid::SKYLINE_MIN_HORIZONTAL_CLEARANCE);
    double sld = sys_staff ? sys_staff->skyline().min_distance(bottom->staff(first_staff)->skyline(), min_horizontal_clearance) : 0;
    sld -= sys_staff ? sys_staff->bbox().height() - min_vertical_distance : 0;

    if (conf.is_float_mode()) {
        return loia::max(dist, sld);
    }

    for (const MeasureBase *mb1 : top->measures()) {
        if (mb1->is_measure()) {
            const Measure *m = to_measure(mb1);
            const Spacer *sp = m->vspacer_down(last_staff);
            if (sp) {
                if (sp->spacer_type() == SpacerType::FIXED) {
                    dist = sp->absolute_gap();
                    top->set_fixed_down_distance(true);
                    break;
                } else {
                    dist = loia::max(dist, sp->absolute_gap());
                }
            }
        }
    }
    if (!top->has_fixed_down_distance()) {
        for (const MeasureBase *mb2 : bottom->measures()) {
            if (mb2->is_measure()) {
                const Measure *m = to_measure(mb2);
                const Spacer *sp = m->vspacer_up(first_staff);
                if (sp) {
                    dist = loia::max(dist, sp->absolute_gap());
                }
            }
        }

        dist = loia::max(dist, sld);
    }
    return dist;
}

static bool item_is_placed_above(const EngravingItem *item) {
    if (item->is_articulation_family()) {
        return to_articulation(item)->up();
    }
    if (item->is_lyrics_line()) {
        return to_lyrics_line(item)->lyrics_place_above();
    }
    return item->place_above();
}

void SystemLayout::remove_element_from_skyline(const EngravingItem *element, const System *system) {
    Skyline &skyline = system->staff(element->staff_idx())->skyline();
    SkylineLine &skyline_line = item_is_placed_above(element) ? skyline.north() : skyline.south();

    skyline_line.remove_if([element](ShapeElement &shape_el) {
        return shape_el.item() && (element == shape_el.item() || element == shape_el.item()->ownership_parent());
    });
}

void SystemLayout::update_skyline_for_element(const EngravingItem *element, const System *system, double y_move) {
    const staff_idx_t stf_idx = element->system_flag() ? element->effective_staff_idx_on_system(system) : element->staff_idx();
    if (stf_idx == engrave::base::nidx) {
        return;
    }
    Skyline &skyline = system->staff(stf_idx)->skyline();
    SkylineLine &skyline_line = item_is_placed_above(element) ? skyline.north() : skyline.south();
    const ElementType expected_type = element->is_spanner() ? spanner_segment_type(element->type()) : element->type();
    for (ShapeElement &shape_el : skyline_line.elements()) {
        if (shape_el.item() == element && shape_el.type() == expected_type) {
            shape_el.translate(0.0, y_move);
        }
    }
}

void SystemLayout::center_elements_between_staves(LayoutDataStore &store, const System *system) {
    loia::Vec<Gap> gaps;                          // populated by collectCenterableItems
    loia::Vec<const MMRest *> mm_rests_to_center; // populated by collectCenterableItems

    collect_centerable_items(system, gaps, mm_rests_to_center);

    for (const MMRest *mmrest : mm_rests_to_center) {
        center_mm_rest_between_staves(store, mmrest, system);
    }

    const double min_horizontal_clearance = system->style().style_absolute(Sid::SKYLINE_MIN_HORIZONTAL_CLEARANCE);

    for (const Gap &gap : gaps) {
        if (!gap.items.empty()) {
            center_items_in_gap(store, gap, system, min_horizontal_clearance);
        }
    }
}

void SystemLayout::center_pending_systems(LayoutContext &ctx) {
    for (System *system : ctx.state().systems_needing_centering()) {
        center_elements_between_staves(ctx.mut_layout_data(), system);
    }

    ctx.mut_state().clear_systems_needing_centering();
}

static Shape shape_relative_to_staff(const EngravingItem *item, double system_x) {
    // Offsets are applied after centering, so measure from the non-offset position
    const double x = item->page_x() - system_x - item->offset().x();
    const double y = item->is_lyrics() ? to_lyrics(item)->y_relative_to_staff() - item->offset().y() : item->ldata()->pos().y();
    return item->ldata()->shape().translated(PointF(x, y));
}

void SystemLayout::collect_centerable_items(const System *system, loia::Vec<Gap> &gaps, loia::Vec<const MMRest *> &mm_rests_to_center) {
    const loia::usize n_staves = system->staves().size();
    if (n_staves < 2) {
        return;
    }

    struct GapsOfStaff {
        loia::usize for_items_below = engrave::base::nidx;
        loia::usize for_items_above = engrave::base::nidx;
    };

    loia::Vec<GapsOfStaff> gaps_of_staff(n_staves);
    gaps.reserve(n_staves - 1);

    staff_idx_t upper_staff_idx = system->first_visible_staff();
    staff_idx_t lower_staff_idx = engrave::base::nidx;
    for (; upper_staff_idx < n_staves; upper_staff_idx = lower_staff_idx) {
        lower_staff_idx = system->next_visible_staff(upper_staff_idx);
        if (lower_staff_idx == engrave::base::nidx) {
            break; // the last visible staff of the system
        }

        gaps_of_staff[upper_staff_idx].for_items_below = gaps.size();
        gaps_of_staff[lower_staff_idx].for_items_above = gaps.size();
        gaps.emplace_back(upper_staff_idx, lower_staff_idx, system->staff(lower_staff_idx)->y() - system->staff(upper_staff_idx)->y());
    }

    const double system_x = system->page_x();

    auto add_item = [&](const EngravingItem *item, bool above, bool is_lyrics) {
        const staff_idx_t staff_idx = item->staff_idx();
        if (staff_idx >= n_staves) {
            return;
        }
        const loia::usize gap_idx = above ? gaps_of_staff[staff_idx].for_items_above : gaps_of_staff[staff_idx].for_items_below;
        if (gap_idx == engrave::base::nidx) {
            // The staff is hidden, or there is no staff on that side to center against
            return;
        }

        Shape shape = shape_relative_to_staff(item, system_x);
        shape.remove_if([](ShapeElement &shape_el) { return shape_el.ignore_for_layout(); });

        // Items left out of the skyline (e.g. invisible) must not take up space in the gap
        if (!item->add_to_skyline()) {
            shape.clear();
        }

        Gap &gap = gaps[gap_idx];
        if (above) {
            // Inside a gap, everything is expressed relative to its upper staff
            shape.translate(PointF(0.0, gap.y_staff_diff));
        }
        gap.items.push_back(CenterableItem{item, loia::move(shape), is_lyrics, !above, CenterableItem::no_segment});
    };

    for (const System::SpannerSegmentRef &ref : system->segment_refs()) {
        if (!ref.spanner) {
            continue;
        }
        if (ref.spanner->is_hairpin() || ref.spanner->is_whammy_bar()) {
            const TextLineBase *tl = to_text_line_base(ref.spanner);
            const TextLineBaseSegmentData *seg = tl->text_line_segment_at(ref.seg_idx);
            if (!seg || seg->system != system) {
                continue;
            }
            const bool should_center = ref.spanner->is_hairpin() ?
                                           snap_chain_should_be_centered_between_staves(SnapNode{tl, ref.seg_idx}, system) :
                                           whammy_bar_should_be_centered_between_staves(to_whammy_bar(tl), *seg, system);
            if (!should_center) {
                continue;
            }
            const bool above = tl->place_above();
            const staff_idx_t staff_idx = seg->staff_idx();
            if (staff_idx >= n_staves) {
                continue;
            }
            const loia::usize gap_idx = above ? gaps_of_staff[staff_idx].for_items_above : gaps_of_staff[staff_idx].for_items_below;
            if (gap_idx == engrave::base::nidx) {
                continue;
            }
            Shape shape = seg->shape.translated(seg->pos);
            shape.remove_if([](ShapeElement &shape_el) { return shape_el.ignore_for_layout(); });
            if (!seg->add_to_skyline()) {
                shape.clear();
            }
            Gap &gap = gaps[gap_idx];
            if (above) {
                shape.translate(PointF(0.0, gap.y_staff_diff));
            }
            gap.items.push_back(CenterableItem{tl, loia::move(shape), false, !above, ref.seg_idx});
            continue;
        }
        if (!ref.spanner->is_lyrics_line()) {
            continue;
        }
        const LyricsLine *line = to_lyrics_line(ref.spanner);
        const LyricsLineSegmentData *seg = line->lyrics_segment_at(ref.seg_idx);
        if (!seg || seg->system != system) {
            continue;
        }
        const bool above = line->lyrics_place_above();
        if (!element_should_be_centered_between_staves(line, system, above)) {
            continue;
        }
        const staff_idx_t staff_idx = seg->staff_idx();
        if (staff_idx >= n_staves) {
            continue;
        }
        const loia::usize gap_idx = above ? gaps_of_staff[staff_idx].for_items_above : gaps_of_staff[staff_idx].for_items_below;
        if (gap_idx == engrave::base::nidx) {
            continue;
        }
        Shape shape = seg->shape.translated(seg->pos);
        shape.remove_if([](ShapeElement &shape_el) { return shape_el.ignore_for_layout(); });
        if (!line->lyrics_add_to_skyline()) {
            shape.clear();
        }
        Gap &gap = gaps[gap_idx];
        if (above) {
            shape.translate(PointF(0.0, gap.y_staff_diff));
        }
        gap.items.push_back(CenterableItem{line, loia::move(shape), true, !above, ref.seg_idx});
    }

    for (const MeasureBase *mb : system->measures()) {
        if (!mb->is_measure()) {
            continue;
        }
        for (const auto *rendered : to_measure(mb)->rendered()) {
            const Segment &seg = *rendered;
            if (seg.is_chord_rest_type()) {
                for (const EngravingItem *item : seg.effective_elements()) {
                    if (!item) {
                        continue;
                    }
                    if (item->is_mm_rest() && mm_rest_should_be_centered_between_staves(to_mm_rest(item), system)) {
                        mm_rests_to_center.push_back(to_mm_rest(item));
                    } else if (item->is_chord_rest()) {
                        for (const Lyrics *lyrics : to_chord_rest(item)->lyrics()) {
                            bool above = lyrics->place_above();
                            if (element_should_be_centered_between_staves(lyrics, system, above)) {
                                add_item(lyrics, above, true);
                            }
                        }
                    }
                }
            }
            for (const EngravingItem *item : seg.effective_annotations()) {
                if ((item->is_dynamic() || item->is_expression()) && snap_chain_should_be_centered_between_staves(SnapNode{item}, system)) {
                    add_item(item, item->place_above(), false);
                }
            }
        }
    }
}

bool SystemLayout::shapes_stack_vertically(const Shape &shape1, const Shape &shape2, double min_horizontal_clearance) {
    for (const ShapeElement &shape_el1 : shape1.elements()) {
        if (shape_el1.height() <= 0.0) {
            continue;
        }
        for (const ShapeElement &shape_el2 : shape2.elements()) {
            if (shape_el2.height() <= 0.0) {
                continue;
            }
            if (intersects(shape_el1.left(), shape_el1.right(), shape_el2.left(), shape_el2.right(), min_horizontal_clearance)) {
                return true;
            }
        }
    }

    return false;
}

void SystemLayout::center_big_time_sigs_across_staves(LayoutDataStore &store, const System *system) {
    staff_idx_t nstaves = system->score()->nstaves();
    for (const MeasureBase *mb : system->measures()) {
        if (!mb->is_measure()) {
            continue;
        }
        for (const auto *rendered : to_measure(mb)->rendered()) {
            const Segment &segment = *rendered;
            if (!segment.is_type(SegmentType::TIME_SIG_TYPES)) {
                continue;
            }
            for (staff_idx_t staff_idx = 0; staff_idx < nstaves; ++staff_idx) {
                const TimeSig *time_sig = to_time_sig(segment.effective_element(staff2track(staff_idx)));
                if (!time_sig || !time_sig->show_on_this_staff()) {
                    continue;
                }
                staff_idx_t this_staff_idx = time_sig->effective_staff_idx();
                if (this_staff_idx == engrave::base::nidx) {
                    continue;
                }
                staff_idx_t next_staff_idx = this_staff_idx;
                for (staff_idx_t idx = this_staff_idx + 1; idx < nstaves; ++idx) {
                    const TimeSig *next_time_sig = to_time_sig(segment.effective_element(staff2track(idx)));
                    if (next_time_sig && next_time_sig->show_on_this_staff()) {
                        staff_idx_t next_time_sig_stave = next_time_sig->effective_staff_idx();
                        if (next_time_sig_stave != engrave::base::nidx) {
                            next_staff_idx = system->prev_visible_staff(next_time_sig_stave);
                            break;
                        }
                    }
                    if (idx == nstaves - 1) {
                        next_staff_idx = system->prev_visible_staff(nstaves);
                        break;
                    }
                }
                double y_top = system->staff(this_staff_idx)->y() + system->score()->staff(this_staff_idx)->staff_height(segment.tick());
                double y_bottom = system->staff(next_staff_idx)->y() + system->score()->staff(next_staff_idx)->staff_height(segment.tick());
                double new_y_pos = 0.5 * (y_bottom - y_top);
                store.mut_data(*time_sig)->set_pos_y(new_y_pos);
            }
        }
    }
}

bool SystemLayout::snap_chain_should_be_centered_between_staves(SnapNode node, const System *system) {
    // Snapped items are centered as one, so if any of them cannot be centered, none of them can
    bool all_centerable = true;
    scan_connected_snap_chain(node, system, [&all_centerable, system](SnapNode chain_node) {
        all_centerable =
            all_centerable && element_should_be_centered_between_staves(chain_node.item, system, chain_node.item->place_above());
    });

    return all_centerable;
}

bool SystemLayout::element_should_be_centered_between_staves(const EngravingItem *item, const System *system, bool place_above) {
    const Part *item_part = item->part();
    IF_ASSERT_FAILED(item_part) { return false; }

    const Staff *other_staff = item->staff_to_center_against(place_above, system);
    if (!other_staff) {
        return false;
    }

    const bool same_instrument = other_staff->part() == item_part;

    Sid center_style_id;
    if (item->is_lyrics() || item->is_lyrics_line()) {
        center_style_id = same_instrument ? Sid::LYRICS_AUTO_CENTER_ON_GRAND_STAFF : Sid::LYRICS_AUTO_CENTER_ON_VOCAL_STAVES;
    } else if (item->is_dynamic() || item->is_expression() || item->is_hairpin()) {
        center_style_id =
            same_instrument ? Sid::DYNAMICS_HAIRPINS_AUTO_CENTER_ON_GRAND_STAFF : Sid::DYNAMICS_HAIRPINS_AUTO_CENTER_ON_VOCAL_STAVES;
    } else {
        return false;
    }

    AutoOnOff center_property;
    if (item->is_lyrics_line() && !item->is_partial_lyrics_line()) {
        // A dash or melisma line belonging to a lyric has no setting of its own: it always
        // follows that lyric. Only partial lyrics lines are configurable individually.
        const Lyrics *lyrics = to_lyrics_line(item)->lyrics();
        center_property = lyrics ? lyrics->center_between_staves() : AutoOnOff::AUTO;
    } else {
        center_property = item->get_property(Pid::CENTER_BETWEEN_STAVES).value<AutoOnOff>();
    }

    const bool center_style = item->style().style_b(center_style_id);
    if (center_property == AutoOnOff::OFF || (!center_style && center_property != AutoOnOff::ON)) {
        return false;
    }

    if (same_instrument && center_property != AutoOnOff::ON && !item_part->instrument()->is_normally_multi_stave_instrument()) {
        return false;
    }

    if (item->is_dynamic() || item->is_expression() || item->is_hairpin()) {
        if (!(center_property == AutoOnOff::ON || item->applies_to_all_voices_in_instrument())) {
            return false;
        }
    }

    return true;
}

bool SystemLayout::mm_rest_should_be_centered_between_staves(const MMRest *mm_rest, const System *system) {
    if (!mm_rest->style().style_b(Sid::MM_REST_BETWEEN_STAVES)) {
        return false;
    }

    const Part *item_part = mm_rest->part();
    if (item_part->nstaves() <= 1) {
        return false;
    }

    staff_idx_t this_staff_idx = mm_rest->staff_idx();
    staff_idx_t prev_staff_idx = system->prev_visible_staff(this_staff_idx);

    return prev_staff_idx != engrave::base::nidx && mm_rest->score()->staff(prev_staff_idx)->part() == item_part;
}

bool SystemLayout::whammy_bar_should_be_centered_between_staves(const WhammyBar *wbar, const TextLineBaseSegmentData &seg,
                                                                const System *system) {
    staff_idx_t staff_idx = seg.staff_idx();
    const Staff *this_staff = wbar->score()->staff(staff_idx);
    const Staff *next_staff = wbar->score()->staff(staff_idx + 1);
    bool next_is_linked_tab = next_staff && next_staff->is_tab_staff(wbar->tick()) && this_staff->is_linked(next_staff);
    SysStaff *next_sys_staff = system->staff(staff_idx + 1);
    return wbar->place_below() && next_is_linked_tab && next_sys_staff && next_sys_staff->show();
}

bool SystemLayout::element_has_another_stacked_outside(const EngravingItem *element, ElementType element_type, const Shape &element_shape,
                                                       const SkylineLine &skyline_line, loia::u32 seg_idx) {
    double elem_shape_left = element_shape.left();
    double elem_shape_right = element_shape.right();
    double elem_shape_top = element_shape.top();
    double elem_shape_bottom = element_shape.bottom();

    for (const ShapeElement &skyline_element : skyline_line.elements()) {
        const EngravingItem *skyline_item = skyline_element.item();
        if (!skyline_item || (skyline_item == element && skyline_element.type() == element_type) || skyline_item->parent() == element ||
            skyline_item->is_accidental() ||
            Autoplace::items_should_ignore_each_other(element, element_type, skyline_item, skyline_element.type(), seg_idx)) {
            continue;
        }
        bool intersect_horizontally = elem_shape_right > skyline_element.left() && elem_shape_left < skyline_element.right();
        if (!intersect_horizontally) {
            continue;
        }
        bool skyline_element_is_stacked_on_it =
            skyline_line.is_north() ? skyline_element.bottom() <= elem_shape_top : skyline_element.top() >= elem_shape_bottom;
        if (skyline_element_is_stacked_on_it) {
            return true;
        }
    }

    return false;
}

static SkylineLine skyline_facing_gap(const System *system, staff_idx_t staff_idx, bool is_upper_staff_of_gap, double y_shift,
                                      const loia::HashSet<const EngravingItem *> &items_to_ignore) {
    const SkylineLine &skyline =
        is_upper_staff_of_gap ? system->staff(staff_idx)->skyline().south() : system->staff(staff_idx)->skyline().north();

    SkylineLine filtered_skyline = skyline.get_filtered_copy([&items_to_ignore](const ShapeElement &shape_el) {
        const EngravingItem *shape_item = shape_el.item();
        return shape_item && (engrave::base::contains(items_to_ignore, shape_item) ||
                              engrave::base::contains(items_to_ignore, shape_item->ownership_parent_item()));
    });

    if (y_shift != 0.0) {
        filtered_skyline.translate_y(y_shift);
    }

    return filtered_skyline;
}

void SystemLayout::center_items_in_gap(LayoutDataStore &store, const Gap &gap, const System *system, double min_horizontal_clearance) {
    /* Nothing which is itself centered in this gap may take part in measuring it */
    loia::HashSet<const EngravingItem *> movable_items;
    for (const CenterableItem &gap_item : gap.items) {
        movable_items.insert(gap_item.item);
    }

    auto get_verse = [](const EngravingItem *item) {
        if (item->is_lyrics()) {
            return to_lyrics(item)->verse();
        } else if (item->is_lyrics_line()) {
            return to_lyrics_line(item)->verse();
        }
        return -1;
    };

    /* An item with something non-centered stacked outside it has no gap to be centered in: it
     * stays where it is and joins the skyline, so that it constrains the items which do move */
    while (!movable_items.empty()) {
        const SkylineLine upper_skyline = skyline_facing_gap(system, gap.upper_staff_idx, true, 0.0, movable_items);
        const SkylineLine lower_skyline = skyline_facing_gap(system, gap.lower_staff_idx, false, gap.y_staff_diff, movable_items);

        loia::Vec<const CenterableItem *> items_to_center;
        bool can_center_group = true;
        for (const CenterableItem &gap_item : gap.items) {
            const EngravingItem *item = gap_item.item;
            if (!engrave::base::contains(movable_items, item)) {
                continue;
            }

            const ElementType item_type =
                gap_item.seg_idx != CenterableItem::no_segment && item->is_spanner() ? spanner_segment_type(item->type()) : item->type();
            const Shape item_shape = gap_item.shape.adjusted(-min_horizontal_clearance, 0.0, min_horizontal_clearance, 0.0);
            const SkylineLine &own_skyline = gap_item.on_upper_gap_staff ? upper_skyline : lower_skyline;
            if (!item_shape.empty() && element_has_another_stacked_outside(item, item_type, item_shape, own_skyline, gap_item.seg_idx)) {
                movable_items.erase(item);
                can_center_group = false;

                // Snapped items stay together:
                scan_connected_snap_chain(SnapNode{gap_item.item, gap_item.seg_idx}, system,
                                          [&movable_items](SnapNode chain_node) { movable_items.erase(chain_node.item); });

                // A lyrics verse stays together:
                if (gap_item.is_lyrics) {
                    int verse = get_verse(item);
                    for (const CenterableItem &i : gap.items) {
                        if (i.is_lyrics && i.on_upper_gap_staff == gap_item.on_upper_gap_staff && get_verse(i.item) == verse) {
                            movable_items.erase(i.item);
                        }
                    }
                }
            } else {
                items_to_center.push_back(&gap_item);
            }
        }

        if (!can_center_group) {
            continue;
        }

        for (const loia::Vec<const CenterableItem *> &group : group_items_to_center_together(items_to_center, min_horizontal_clearance)) {
            center_item_group(store, group, system, upper_skyline, lower_skyline, gap.y_staff_diff, min_horizontal_clearance);
        }
        return;
    }
}

loia::Vec<loia::Vec<const SystemLayout::CenterableItem *>>
SystemLayout::group_items_to_center_together(loia::Span<const CenterableItem *const> items, double min_horizontal_clearance) {
    /* We center lyrics as a single block so that the verses will not lose their alignment (separating the ones
     * below the upper staff from the ones above the lower staff if they don't overlap). Other centerable items
     * join the group if they overlap horizontally, or if they are snapped to each other, so that they will
     * preserve their relative positions. */
    const loia::usize n_items = items.size();
    loia::Vec<loia::usize> group_ids = loia::Vec<loia::usize>::filled(n_items, engrave::base::nidx);
    loia::usize n_group_ids = 0;

    for (loia::usize i = 0; i < n_items; ++i) {
        if (group_ids[i] == engrave::base::nidx) {
            group_ids[i] = n_group_ids++;
        }
        for (loia::usize j = i + 1; j < n_items; ++j) {
            const bool are_verses_of_the_same_block =
                items[i]->is_lyrics && items[j]->is_lyrics && items[i]->on_upper_gap_staff == items[j]->on_upper_gap_staff;
            const SnapNode node_i{items[i]->item, items[i]->seg_idx};
            const SnapNode node_j{items[j]->item, items[j]->seg_idx};
            const bool are_snapped_together = snap_node_before(node_i) == node_j || snap_node_after(node_i) == node_j;
            const bool must_move_together = are_verses_of_the_same_block || are_snapped_together ||
                                            shapes_stack_vertically(items[i]->shape, items[j]->shape, min_horizontal_clearance);
            if (!must_move_together) {
                continue;
            }
            if (group_ids[j] == engrave::base::nidx) {
                group_ids[j] = group_ids[i];
            } else if (group_ids[j] != group_ids[i]) {
                const loia::usize id_to_merge = group_ids[j];
                const loia::usize id_to_keep = group_ids[i];
                for (loia::usize &group_id : group_ids) {
                    if (group_id == id_to_merge) {
                        group_id = id_to_keep;
                    }
                }
            }
        }
    }

    loia::Vec<loia::usize> group_id_to_index = loia::Vec<loia::usize>::filled(n_group_ids, engrave::base::nidx);
    loia::Vec<loia::Vec<const CenterableItem *>> groups;

    for (loia::usize i = 0; i < n_items; ++i) {
        loia::usize &index = group_id_to_index[group_ids[i]];
        if (index == engrave::base::nidx) {
            index = groups.size();
            groups.emplace_back();
        }
        groups[index].push_back(items[i]);
    }

    return groups;
}

// How far an item moves when its group is converged: only the half sitting above the lower staff moves to meet the upper one
double SystemLayout::convergence_move_for(const CenterableItem *centerable_item, double converge_distance) {
    return centerable_item->on_upper_gap_staff ? 0.0 : -converge_distance;
}

double SystemLayout::gap_converge_distance(loia::Span<const CenterableItem *const> group, double y_staff_diff,
                                           double min_horizontal_clearance) {
    /* A group that has items below the upper staff and above the lower one, spreads over the whole gap and
     * has no space left to center the items, so we bring the items together into the middle of the gap. This
     * function calculates how much slack there is for the lower items to converge towards the upper ones
     * before centering, so that they will be centered together. */

    double slack = loia::max_value<double>();
    for (const CenterableItem *upper : group) {
        if (!upper->on_upper_gap_staff || upper->shape.empty()) {
            continue;
        }

        for (const CenterableItem *lower : group) {
            if (lower->on_upper_gap_staff || lower->shape.empty()) {
                continue;
            }
            if (!shapes_stack_vertically(upper->shape, lower->shape, min_horizontal_clearance)) {
                continue;
            }

            const EngravingItem *upper_item = upper->item;
            const EngravingItem *lower_item = lower->item;
            const Lyrics *upper_lyrics = upper_item->is_lyrics() ? to_lyrics(upper_item) : nullptr;
            const Lyrics *lower_lyrics = lower_item->is_lyrics() ? to_lyrics(lower_item) : nullptr;

            if (upper_lyrics && lower_lyrics) {
                // The distance between the top-staff and bottom-staff lyrics blocks will be like between verses:
                const double verse_space = loia::max(upper_lyrics->line_spacing(), lower_lyrics->line_spacing()) *
                                           upper_item->style().style_d(Sid::LYRICS_LINE_HEIGHT);
                const double space_between_lyrics = (lower_lyrics->y_relative_to_staff() - lower_lyrics->offset().y()) + y_staff_diff -
                                                    (upper_lyrics->y_relative_to_staff() - upper_lyrics->offset().y());
                slack = loia::min(slack, space_between_lyrics - verse_space);
                continue;
            }

            // If it's not lyrics, we just use the items' min distance
            const auto item_min_dist = [](const CenterableItem *ci) {
                if (ci->seg_idx != CenterableItem::no_segment && (ci->item->is_s_line() || ci->item->is_lyrics_line())) {
                    const SLine *line = static_cast<const SLine *>(ci->item);
                    const LineSegmentDataBase *seg = line->value_line_segment_at(ci->seg_idx);
                    return line->absolute_from_spatium(seg ? seg->min_distance : line->min_distance());
                }
                return ci->item->absolute_from_spatium(ci->item->min_distance());
            };
            const double min_dist = loia::max(item_min_dist(upper), item_min_dist(lower));
            slack = loia::min(slack, upper->shape.vertical_clearance(lower->shape, min_horizontal_clearance) - min_dist);
        }
    }

    // Nothing to do for a group that is on one staff only, or whose halves are already as close as possible
    return slack == loia::max_value<double>() ? 0.0 : loia::max(slack, 0.0);
}

void SystemLayout::center_item_group(LayoutDataStore &store, loia::Span<const CenterableItem *const> group, const System *system,
                                     const SkylineLine &upper_skyline, const SkylineLine &lower_skyline, double y_staff_diff,
                                     double min_horizontal_clearance) {
    // The least space each half has on either side
    double upper_half_space_above = loia::max_value<double>();
    double upper_half_space_below = loia::max_value<double>();
    double lower_half_space_above = loia::max_value<double>();
    double lower_half_space_below = loia::max_value<double>();

    for (const CenterableItem *centerable_item : group) {
        const Shape item_shape = centerable_item->shape.adjusted(-min_horizontal_clearance, 0.0, min_horizontal_clearance, 0.0);
        if (item_shape.empty()) {
            continue;
        }

        const ElementType item_type = centerable_item->seg_idx != CenterableItem::no_segment && centerable_item->item->is_spanner() ?
                                          spanner_segment_type(centerable_item->item->type()) :
                                          centerable_item->item->type();
        const bool on_upper_staff = centerable_item->on_upper_gap_staff;
        const SkylineLine own_skyline =
            (on_upper_staff ? upper_skyline : lower_skyline).get_filtered_copy([centerable_item, item_type](const ShapeElement &shape_el) {
                const EngravingItem *shape_item = shape_el.item();
                return shape_item && (shape_item->is_accidental() ||
                                      Autoplace::items_should_ignore_each_other(centerable_item->item, item_type, shape_item,
                                                                                shape_el.type(), centerable_item->seg_idx));
            });

        double min_dist = 0.0;
        if (centerable_item->seg_idx != CenterableItem::no_segment &&
            (centerable_item->item->is_s_line() || centerable_item->item->is_lyrics_line())) {
            const SLine *line = static_cast<const SLine *>(centerable_item->item);
            const LineSegmentDataBase *seg = line->value_line_segment_at(centerable_item->seg_idx);
            min_dist = line->absolute_from_spatium(seg ? seg->min_distance : line->min_distance());
        } else {
            min_dist = centerable_item->item->absolute_from_spatium(centerable_item->item->min_distance());
        }
        const double space_above = (on_upper_staff ? own_skyline : upper_skyline).vertical_clearance_below(item_shape) - min_dist;
        const double space_below = (on_upper_staff ? lower_skyline : own_skyline).vertical_clearance_above(item_shape) - min_dist;

        if (on_upper_staff) {
            upper_half_space_above = loia::min(upper_half_space_above, space_above);
            upper_half_space_below = loia::min(upper_half_space_below, space_below);
        } else {
            lower_half_space_above = loia::min(lower_half_space_above, space_above);
            lower_half_space_below = loia::min(lower_half_space_below, space_below);
        }
    }

    double converge_distance = gap_converge_distance(group, y_staff_diff, min_horizontal_clearance);
    if (lower_half_space_above != loia::max_value<double>() && upper_half_space_below != loia::max_value<double>()) {
        /* Convergence only measures the items of the two halves, but there might be other non-centered
         * items in the gap, so we cap it at the space the group actually has in the gap */
        converge_distance = loia::min(converge_distance, loia::max(lower_half_space_above + upper_half_space_below, 0.0));
    }

    // Space left above and below the entire group once converged, i.e. how far it can move as one rigid unit
    const double group_space_above = loia::min(upper_half_space_above, lower_half_space_above - converge_distance);
    const double group_space_below = loia::min(upper_half_space_below, lower_half_space_below + converge_distance);

    if (group_space_above == loia::max_value<double>() || group_space_below == loia::max_value<double>()) {
        return;
    }

    const double y_move = 0.5 * (group_space_below - group_space_above);

    // Move the items
    for (const CenterableItem *centerable_item : group) {
        const double item_move = y_move + convergence_move_for(centerable_item, converge_distance);
        if (centerable_item->seg_idx != CenterableItem::no_segment && centerable_item->item->is_lyrics_line()) {
            auto &segs = store.mut_data(*to_lyrics_line(centerable_item->item))->segments;
            if (centerable_item->seg_idx < segs.size()) {
                segs[centerable_item->seg_idx].pos.ry() += item_move;
            }
        } else if (centerable_item->seg_idx != CenterableItem::no_segment && centerable_item->item->is_text_line_base()) {
            auto &segs = store.mut_data(*to_text_line_base(centerable_item->item))->segments;
            if (centerable_item->seg_idx < segs.size()) {
                segs[centerable_item->seg_idx].pos.ry() += item_move;
            }
        } else {
            store.mut_data(*centerable_item->item)->move_y(item_move);
        }
        update_skyline_for_element(centerable_item->item, system, item_move);
    }
}

void SystemLayout::center_mm_rest_between_staves(LayoutDataStore &store, const MMRest *mm_rest, const System *system) {
    staff_idx_t this_idx = mm_rest->staff_idx();
    IF_ASSERT_FAILED(this_idx > 0) { return; }

    staff_idx_t prev_idx = system->prev_visible_staff(this_idx);
    IF_ASSERT_FAILED(prev_idx != engrave::base::nidx) { return; }

    SysStaff *this_staff = system->staff(this_idx);
    SysStaff *prev_staff = system->staff(prev_idx);
    double prev_staff_height = system->score()->staff(prev_idx)->staff_height(mm_rest->tick());
    double y_staff_diff = prev_staff->y() + prev_staff_height - this_staff->y();

    PointF mm_rest_default_number_position = mm_rest->number_pos() - PointF(0.0, mm_rest->absolute_from_spatium(mm_rest->number_offset()));
    RectF number_bbox = mm_rest->number_rect().translated(mm_rest_default_number_position + mm_rest->pos());
    double y_base_line = 0.5 * (y_staff_diff - number_bbox.height());
    double y_diff = y_base_line - number_bbox.top();

    store.mut_data(*mm_rest)->y_number_pos += y_diff;
}

void SystemLayout::MeasureState::clear() {
    measure = nullptr;
    measure_width = 0.0;
    measure_pos = 0.0;
    element_positions.clear();
    element_widths.clear();
    stave_sharing_states.clear();
}

void SystemLayout::MeasureState::restore_measure(LayoutContext &ctx) {
    bool map_changed = false;
    Fraction tick = measure->tick();
    const Fraction end_tick = measure->end_tick();
    for (const auto &[part, saved] : stave_sharing_states) {
        const auto &current = part->rendered_states();
        if (loia::equal(current.lower_bound(tick), current.lower_bound(end_tick), saved.begin(), saved.end())) continue;
        auto &dest = ctx.mut_layout_data().score_output().stave_sharing_states[part];
        dest.erase(dest.lower_bound(tick), dest.lower_bound(end_tick));
        for (const auto &[state_tick, state] : saved) dest.insert_or_assign(state_tick, state);
        map_changed = true;
    }
    if (map_changed) {
        StaveSharingLayout::update_notation_without_recomputing_track_map(measure, ctx);
    }

    ctx.mut_ldata(measure)->set_pos_x(measure_pos);
    ctx.mut_ldata(measure)->set_width(measure_width);
    for (const auto &pair : element_positions) {
        ctx.mut_ldata(pair.first)->set_pos(pair.second);
    }
    for (const auto &pair : element_widths) {
        ctx.mut_ldata(pair.first)->set_width(pair.second);
    }
}
