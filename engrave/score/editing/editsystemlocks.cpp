module;
#include <loia/macros/assert.h>

module engrave.score.editing;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;

/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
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

static void apply_add_system_lock(const RangeLock &lock) {
    auto *score = lock.start_mb()->score();
    note_change(lock.start_mb());
    note_change(lock.end_mb());
    score->add_system_lock(lock);
}

static void apply_remove_system_lock(const RangeLock &lock) {
    auto *score = lock.start_mb()->score();
    note_change(lock.start_mb());
    note_change(lock.end_mb());
    score->remove_system_lock(lock);
}

bool EditSystemLocks::add_system_lock(const RangeLock &lock) {
    if (!update_layout_breaks_on_add_system_lock(lock)) return false;
    apply_add_system_lock(lock);
    return true;
}

void EditSystemLocks::remove_system_lock(const RangeLock &lock) { apply_remove_system_lock(lock); }

loia::Vec<EditSystemLocks::PageLockChange> EditSystemLocks::page_lock_changes(const MeasureBase *first, const MeasureBase *last) {
    // Work on the authored ranges. Display endpoints can belong to a collapsed MMRest.
    loia::Vec<PageLockChange> changes;
    if (!first || !last) return changes;
    for (const auto &[_, page] : first->score()->page_locks()->entries()) {
        auto *start = page.start_mb();
        auto *end = page.end_mb();
        if (!start || !end || end->is_before(first)) continue;
        if (start->is_after(last)) break;
        if (start->is_after(first)) {
            // A page starting mid-system loses the covered prefix, possibly the whole page.
            auto &change = changes.emplace_back(PageLockChange{page, {}});
            if (end->is_after(last) && last->next()) change.replacement.emplace(last->next(), end);
        } else if (end->is_before(last)) {
            if (MeasureBase *mut_last = start->score()->resolve(MeasureBaseId{last->dom_id()})) {
                changes.push_back({page, RangeLock(start, mut_last)});
            }
        }
    }
    return changes;
}

loia::Vec<EditSystemLocks::PageLockChange> EditSystemLocks::page_lock_changes(const RangeLock &lock) {
    return page_lock_changes(lock.start_mb(), lock.end_mb());
}

bool EditSystemLocks::update_layout_breaks_on_add_system_lock(const RangeLock &lock) {
    MeasureBase *section_src = nullptr;
    MeasureBase *page_src = nullptr;
    for (MeasureBase *mb = lock.start_mb(); mb && mb->is_before_or_equal(lock.end_mb()); mb = mb->next()) {
        const bool had_line = mb->line_break();
        mb->change_break(false, LayoutBreakType::LINE);
        if (had_line && !mb->line_break() && mb->score()->mutation_session()->reject_after(RollbackPoint::BREAK_REMOVED)) return false;
        if (mb != lock.end_mb()) {
            // Preserve existing page breaks and section breaks by re-parenting them to the end of the range.
            if (mb->section_break()) {
                if (section_src) section_src->change_break(false, LayoutBreakType::SECTION);
                section_src = mb;
            }
            if (mb->page_break()) {
                if (page_src) page_src->change_break(false, LayoutBreakType::PAGE);
                page_src = mb;
            }
        } else {
            // End of system lock
            // System lock and no-break would conflict
            mb->change_break(false, LayoutBreakType::NOBREAK);
        }
    }

    const auto changes = page_lock_changes(lock);
    for (const auto &change : changes) EditPageLocks::remove_page_lock(change.original);
    for (const auto &change : changes)
        if (change.replacement) EditPageLocks::add_page_lock(*change.replacement);
    if (section_src) {
        section_src->move_break(*lock.end_mb(), LayoutBreakType::SECTION);
    }
    if (page_src) {
        page_src->move_break(*lock.end_mb(), LayoutBreakType::PAGE);
    }
    return true;
}

void EditSystemLocks::remove_system_locks_on_remove_measures(Score *score, const MeasureBase *m1, const MeasureBase *m2) {
    loia::Vec<RangeLock> all_sys_locks = score->system_locks()->all_locks();
    for (const RangeLock &lock : all_sys_locks) {
        MeasureBase *lock_start = lock.start_mb();
        MeasureBase *lock_end = lock.end_mb();
        bool lock_start_is_in_range = lock_start->is_after_or_equal(m1) && lock_start->is_before_or_equal(m2);
        bool lock_end_is_in_range = lock_end->is_after_or_equal(m1) && lock_end->is_before_or_equal(m2);
        if (lock_start_is_in_range || lock_end_is_in_range) {
            remove_system_lock(lock);
        }
        if (lock_start_is_in_range && !lock_end_is_in_range) {
            MeasureBase *new_lock_start = m2->next_measure();
            if (new_lock_start) {
                add_system_lock(RangeLock(new_lock_start, lock_end));
            }
        } else if (!lock_start_is_in_range && lock_end_is_in_range) {
            MeasureBase *new_lock_end = m1->prev_measure();
            if (new_lock_end) {
                add_system_lock(RangeLock(lock_start, new_lock_end));
            }
        }
    }
}

void EditSystemLocks::remove_system_locks_containing_mm_rests(Score *score, loia::Span<const MMRestRun> runs) {
    for (const RangeLock &lock : score->system_locks()->all_locks()) {
        if (loia::any_of(runs.begin(), runs.end(), [&](const auto &run) { return lock.contains(run.first); })) remove_system_lock(lock);
    }
}
