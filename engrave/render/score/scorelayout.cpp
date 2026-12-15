module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

module engrave.engraving.rendering;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import engrave.engraving.dom;
import engrave.engraving.editing;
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

struct CmdStateLocker {
private:
    Score *score_ = nullptr;
public:
    CmdStateLocker(Score *s) : score_(s) { score_->cmd_state().lock(); }

    ~CmdStateLocker() {
        score_->cmd_state().unlock();
        score_->mutation_session()->cleanup_detached();
    }
};

namespace {
Measure *enclosing_measure(EngravingItem &item) noexcept {
    for (EngravingObject *cur = &item; cur; cur = cur->ownership_parent()) {
        if (cur->is_measure()) return to_measure(cur);
    }
    return nullptr;
}

// Composites whose shape TLayout::complete_item_shape rebuilds from their children.
bool is_shape_composite(ElementType type) noexcept {
    switch (type) {
        case ElementType::CHORD:
        case ElementType::REST:
        case ElementType::MEASURE_REPEAT:
        case ElementType::MMREST:
        case ElementType::TUPLET: return true;
        default: return false;
    }
}

bool has_display_output(const Segment::LayoutData &data) noexcept {
    return data.suppressed || !data.display_copies.empty() || !data.suppressed_annotations.empty();
}

// A range pass rebuilds composite shapes only where an input may have changed:
// the composite itself, or anything in its measure, its system, or a page that
// placed that system was written since the last pass (see needs_completion()).
// A full pass completes every output. Either way every record leaves completed.
void complete_output_shapes(LayoutContext &ctx, bool all) {
    auto &store = ctx.mut_layout_data();
    loia::HashSet<const Measure *> dirty_measures;
    loia::HashSet<const System *> dirty_systems;
    loia::Vec<Measure *> display_measures;
    store.for_each_output([&](EngravingItem &item, ItemLayoutData &data) {
        if (!data.needs_completion()) return;
        if (item.is_segment()) {
            if (has_display_output(static_cast<const Segment::LayoutData &>(data))) {
                if (auto *measure = enclosing_measure(item)) display_measures.push_back(measure);
            }
        }
        // Spanner payloads feed no composite shape; a range pass rewrites them all.
        if (all || item.is_spanner()) return;
        if (item.is_page()) {
            for (const System *system : to_page(&item)->systems()) dirty_systems.insert(system);
        } else if (item.is_system()) {
            dirty_systems.insert(to_system(&item));
        } else if (const Measure *measure = enclosing_measure(item)) {
            dirty_measures.insert(measure);
        }
    });
    for (auto *measure : display_measures) {
        if (!measure->ldata()->has_display_output) measure->mutldata()->has_display_output = true;
    }
    const auto composite_dirty = [&](EngravingItem &item) {
        if (!is_shape_composite(item.type())) return false;
        const Measure *measure = enclosing_measure(item);
        if (!measure || dirty_measures.contains(measure)) return true;
        const System *system = measure->system();
        return !system || dirty_systems.contains(system);
    };
    auto &output = store.score_output();
    output.completed_composites = 0;
    output.published_composites = 0;
    store.for_each_output([&](EngravingItem &item, ItemLayoutData &data) {
        const bool composite = is_shape_composite(item.type()) && item.ownership_parent();
        output.published_composites += composite;
        if (all || data.needs_completion() || composite_dirty(item)) {
            TLayout::complete_item_shape(item, data, ctx.conf());
            output.completed_composites += composite;
        }
        data.mark_completed();
    });
}
} // namespace

void ScoreLayout::layout_range(Score *score, const Fraction &st, const Fraction &et) {

    CmdStateLocker cmd_state_locker(score);
    LayoutContext ctx(score);

    Fraction stick(st);
    Fraction etick(et);
    LOIA_DEBUG_ASSERT(!(stick == Fraction(-1, 1) && etick == Fraction(-1, 1)));

    // Check empty score
    if (!score->last()) {
        LOGD() << "empty score";
        ctx.mut_layout_data().discard_score_output();
        PageLayout::get_next_page(ctx);
        return;
    }

    // Check range
    bool is_layout_all = stick <= Fraction(0, 1) && (etick < Fraction(0, 1) || etick == Fraction::max());
    if (stick < Fraction(0, 1)) {
        stick = Fraction(0, 1);
    }
    if (etick < Fraction(0, 1) || etick == Fraction::max()) {
        etick = score->end_tick();
    }

    auto &sharing_output = ctx.mut_layout_data().score_output();
    // Suspended shared parts force a full retry below, which needs every measure reconciled.
    bool full_layout = is_layout_all || !sharing_output.suspended_shared_parts.empty();

    // A source insertion can supersede output still borrowed by a reused
    // system. Retire those views before deleting nodes, and rebuild that system.
    const auto retire_collisions = [&](Measure *measure) {
        bool collision = measure->ldata()->segment_output_invalid ||
                         (measure->ldata()->output_ticks >= Fraction(0, 1) && measure->ldata()->output_ticks != measure->ticks());
        for (auto *output : measure->ldata()->segments) {
            collision |=
                measure->find_segment_r(output->segment_type(), output->rtick()) != nullptr || output->ntracks() != score->ntracks();
        }
        bool display_output = false;
        for (auto *segment = measure->rendered_first(); segment; segment = segment->rendered_next()) {
            if (has_display_output(*segment->ldata())) {
                display_output = true;
                measure->mutldata()->segment_output_invalid = true;
                collision = true;
            }
        }
        if (measure->ldata()->has_display_output != display_output) measure->mutldata()->has_display_output = display_output;
        for (auto *source = measure->first(); source; source = source->next()) {
            const auto &generated = source->ldata()->generated;
            collision |= !generated.empty() && generated.size() != score->ntracks();
        }
        if (!collision) return;
        ctx.mut_layout_data().retire_measure_borrowers(*measure);
        if (auto *system = measure->system()) {
            if (auto *first = system->first_measure()) stick = loia::min(stick, first->tick());
            if (auto *last = system->last_measure()) etick = loia::max(etick, last->end_tick());
        }
    };
    // Outside a full pass only measures written since the last pass, never
    // reconciled, resized, or still showing display output can collide or need
    // their output segments reconciled; for all others both steps are no-ops.
    const auto may_collide = [&](const Measure &measure, bool scan_all) {
        if (scan_all || !measure.has_layout_data()) return true;
        const auto *data = measure.ldata();
        return data->needs_completion() || data->segment_output_invalid || data->has_display_output ||
               data->output_ticks != measure.ticks();
    };
    const auto retire_segment_output = [&](bool scan_all) {
        auto &output = ctx.mut_layout_data().score_output();
        scan_all |= output.reconciled_ntracks != score->ntracks();
        for (auto *m = score->first_measure(); m; m = m->next_measure()) {
            if (may_collide(*m, scan_all)) retire_collisions(m);
            if (auto *mmr = m->mm_rest(); mmr && may_collide(*mmr, scan_all)) retire_collisions(mmr);
        }
        ctx.mut_layout_data().retire_shared_auxiliary_output();
        output.suppressed_shared_spanners.clear();
        for (auto *m = score->first_measure(); m; m = m->next_measure()) {
            if (may_collide(*m, scan_all)) m->reconcile_output_segments();
            if (auto *mmr = m->mm_rest(); mmr && may_collide(*mmr, scan_all)) mmr->reconcile_output_segments();
        }
        output.reconciled_ntracks = score->ntracks();
    };
    retire_segment_output(full_layout);
    if (!is_layout_all) {
        if (auto *m = score->tick2measure(stick); m && m->prev_measure()) stick = m->prev_measure()->tick();
        if (auto *m = score->tick2measure(etick); m && m->next_measure()) etick = m->next_measure()->end_tick();
    }
    if (sharing_output.suspended_shared_parts.empty()) {
        ctx.mut_state().set_is_layout_all(is_layout_all);
        ScorePageViewLayout::layout_page_view(score, ctx, stick, etick);
    } else {
        // A subsequent edit may make the group representable again.
        sharing_output.suspended_shared_parts.clear();
        LayoutContext retry(score);
        retry.mut_state().set_is_layout_all(true);
        ScorePageViewLayout::layout_page_view(score, retry, Fraction(0, 1), score->end_tick());
    }

    for (;;) {
        const auto suspended_count = sharing_output.suspended_shared_parts.size();
        // Score-wide visibility must agree in all systems, including those
        // reused by a range layout. Refit them with the affected origins visible.
        for (const auto &[part, states] : sharing_output.stave_sharing_states) {
            if (loia::any_of(states.begin(), states.end(), [](const auto &entry) noexcept { return entry.second.capacity_exhausted; })) {
                auto &suspended = sharing_output.suspended_shared_parts;
                if (loia::find(suspended.begin(), suspended.end(), part) == suspended.end()) {
                    suspended.push_back(part);
                }
            }
        }
        if (sharing_output.suspended_shared_parts.size() == suspended_count) break;

        full_layout = true;
        retire_segment_output(true);
        LayoutContext retry(score);
        retry.mut_state().set_is_layout_all(true);
        ScorePageViewLayout::layout_page_view(score, retry, Fraction(0, 1), score->end_tick());
    }
    PageLayout::repair_shared_spanners(*score);
    ctx.mut_layout_data().prune_spanner_segments();
    complete_output_shapes(ctx, full_layout);
}
