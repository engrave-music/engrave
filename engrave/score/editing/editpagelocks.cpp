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

static void apply_add_page_lock(const RangeLock &lock) {
    auto *score = lock.start_mb()->score();
    note_change(lock.start_mb());
    note_change(lock.end_mb());
    score->add_page_lock(lock);
}

static void apply_remove_page_lock(const RangeLock &lock) {
    auto *score = lock.start_mb()->score();
    note_change(lock.start_mb());
    note_change(lock.end_mb());
    score->remove_page_lock(lock);
}

void EditPageLocks::add_page_lock(const RangeLock &lock) {
    remove_layout_breaks_on_add_page_lock(lock);
    apply_add_page_lock(lock);
}

void EditPageLocks::remove_page_lock(const RangeLock &lock) { apply_remove_page_lock(lock); }

void EditPageLocks::remove_layout_breaks_on_add_page_lock(const RangeLock &lock) {
    for (MeasureBase *mb = lock.start_mb(); mb && mb->is_before_or_equal(lock.end_mb()); mb = mb->next()) {
        mb->change_break(false, LayoutBreakType::PAGE);
    }
}

void EditPageLocks::remove_page_locks_on_remove_measures(Score *score, const MeasureBase *m1, const MeasureBase *m2) {
    loia::Vec<RangeLock> all_page_locks = score->page_locks()->all_locks();
    for (const RangeLock &lock : all_page_locks) {
        MeasureBase *lock_start = lock.start_mb();
        MeasureBase *lock_end = lock.end_mb();
        bool lock_start_is_in_range = lock_start->is_after_or_equal(m1) && lock_start->is_before_or_equal(m2);
        bool lock_end_is_in_range = lock_end->is_after_or_equal(m1) && lock_end->is_before_or_equal(m2);
        if (lock_start_is_in_range || lock_end_is_in_range) {
            remove_page_lock(lock);
        }
        if (lock_start_is_in_range && !lock_end_is_in_range) {
            MeasureBase *new_lock_start = m2->next_measure();
            if (new_lock_start) {
                add_page_lock(RangeLock(new_lock_start, lock_end));
            }
        } else if (!lock_start_is_in_range && lock_end_is_in_range) {
            MeasureBase *new_lock_end = m1->prev_measure();
            if (new_lock_end) {
                add_page_lock(RangeLock(lock_start, new_lock_end));
            }
        }
    }
}

void EditPageLocks::remove_page_locks_containing_mm_rests(Score *score, loia::Span<const MMRestRun> runs) {
    for (const RangeLock &lock : score->page_locks()->all_locks()) {
        if (loia::any_of(runs.begin(), runs.end(), [&](const auto &run) { return lock.contains(run.first); })) remove_page_lock(lock);
    }
}
