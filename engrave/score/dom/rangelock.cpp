module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

module engrave.score.dom:impl_rangelock;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :infra_style;
import :infra_rhythm;
import :infra_harmony;
import :infra_staff;
import :object;
import :item_bases;
import :measure;
import :chord_note;
import :text;
import :staff;
import :page_layout;
import :score;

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

namespace engrave::score {
RangeLock::RangeLock(MeasureBase *start, MeasureBase *end) {
    MeasureBase *s = start->is_measure() && to_measure(start)->is_mm_rest() ? to_measure(start)->mm_rest_first() : start;
    MeasureBase *e = end->is_measure() && to_measure(end)->is_mm_rest() ? to_measure(end)->mm_rest_last() : end;
    LOIA_DEBUG_ASSERT(s && e && s->is_before_or_equal(e));
    score_ = s->score();
    start_mb_ = EngravingObject::dom_handle(s);
    end_mb_ = EngravingObject::dom_handle(e);
}

MeasureBase *RangeLock::start_mb() const noexcept { return score_ ? score_->resolve(start_mb_) : nullptr; }

MeasureBase *RangeLock::end_mb() const noexcept { return score_ ? score_->resolve(end_mb_) : nullptr; }

bool RangeLock::contains(const MeasureBase *mb) const {
    const MeasureBase *s = start_mb();
    const MeasureBase *e = end_mb();
    return s && e && mb && s->is_before_or_equal(mb) && mb->is_before_or_equal(e);
}

bool RangeLocks::Ordering::operator()(MeasureBaseId a_id, MeasureBaseId b_id) const noexcept {
    if (a_id == b_id) {
        return false;
    }
    const MeasureBase *a = score ? score->resolve(a_id) : nullptr;
    const MeasureBase *b = score ? score->resolve(b_id) : nullptr;
    if (!a || !b) {
        if (a != b) {
            return a != nullptr;
        }
        return a_id < b_id;
    }
    return a->is_before(b);
}

void RangeLocks::clear() {
    if (auto *tx = score_ ? score_->dom_pool()->recorder : nullptr) tx->field(range_locks_);
    if (score_ && !range_locks_.empty()) score_->record_layout_effect(layout_effect::locks);
    range_locks_.clear();
}

void RangeLocks::add(const RangeLock &lock) {
    if (auto *tx = score_ ? score_->dom_pool()->recorder : nullptr) tx->field(range_locks_);
    if (lock.start_mb_id().is_null()) {
        return;
    }
    if (range_locks_.emplace(lock.start_mb_id(), lock).second && score_) score_->record_layout_effect(layout_effect::locks);

#ifndef NDEBUG
    sanity_check();
#endif
}

void RangeLocks::remove(const RangeLock &lock) {
    if (auto *tx = score_ ? score_->dom_pool()->recorder : nullptr) tx->field(range_locks_);
    if (lock.start_mb_id().is_null()) {
        return;
    }
    if (range_locks_.erase(lock.start_mb_id()) && score_) score_->record_layout_effect(layout_effect::locks);

#ifndef NDEBUG
    sanity_check();
#endif
}

void RangeLocks::remove_lock_starting_at(const MeasureBase *mb) {
    if (auto *tx = score_ ? score_->dom_pool()->recorder : nullptr) tx->field(range_locks_);
    if (mb) {
        if (range_locks_.erase(EngravingObject::dom_handle(mb)) && score_) score_->record_layout_effect(layout_effect::locks);
    }
}

const RangeLock *RangeLocks::lock_starting_at(const MeasureBase *mb) const {
    if (!mb) {
        return nullptr;
    }
    if (mb->is_measure() && to_measure(mb)->is_mm_rest()) mb = to_measure(mb)->mm_rest_first();
    if (!mb) {
        return nullptr;
    }
    auto iter = range_locks_.find(EngravingObject::dom_handle(mb));
    if (iter == range_locks_.end() || !iter->second.start_mb() || !iter->second.end_mb()) {
        return nullptr;
    }
    return &iter->second;
}

const RangeLock *RangeLocks::lock_containing(const MeasureBase *mb) const {
    if (!mb) {
        return nullptr;
    }
    if (mb->is_measure() && to_measure(mb)->is_mm_rest()) mb = to_measure(mb)->mm_rest_first();
    if (!mb || range_locks_.empty()) {
        return nullptr;
    }

    auto iter = range_locks_.lower_bound(EngravingObject::dom_handle(mb));
    if (iter != range_locks_.begin() &&
        (iter == range_locks_.end() || !iter->second.start_mb() || mb->is_before(iter->second.start_mb()))) {
        --iter;
    }

    if (iter == range_locks_.end()) {
        return nullptr;
    }

    const RangeLock &lock = iter->second;

    return lock.contains(mb) ? &lock : nullptr;
}

loia::Vec<RangeLock> RangeLocks::locks_contained_in_range(const MeasureBase *start, const MeasureBase *end) const {
    if (!start || !end) {
        return {};
    }
    if (start->is_measure() && to_measure(start)->is_mm_rest()) start = to_measure(start)->mm_rest_first();
    if (end->is_measure() && to_measure(end)->is_mm_rest()) end = to_measure(end)->mm_rest_last();
    if (!start || !end) {
        return {};
    }
    loia::Vec<RangeLock> result;

    for (const auto &pair : range_locks_) {
        const RangeLock &lock = pair.second;
        const MeasureBase *lock_start = lock.start_mb();
        const MeasureBase *lock_end = lock.end_mb();
        if (!lock_start || !lock_end) {
            continue;
        }
        if (start->is_before_or_equal(lock_start) && lock_end->is_before_or_equal(end)) {
            result.push_back(lock);
        }
        if (lock_start->is_after(end)) {
            break;
        }
    }

    return result;
}

loia::Vec<RangeLock> RangeLocks::all_locks() const {
    loia::Vec<RangeLock> result;
    result.reserve(range_locks_.size());
    for (const auto &pair : range_locks_) {
        if (pair.second.start_mb() && pair.second.end_mb()) {
            result.push_back(pair.second);
        }
    }
    return result;
}

#ifndef NDEBUG
void RangeLocks::sanity_check() {
    for (auto iter = range_locks_.begin(); iter != range_locks_.end();) {
        auto cur_iter = iter;
        auto next_iter = ++iter;
        if (next_iter == range_locks_.end()) {
            break;
        }

        const MeasureBaseId cur_id = cur_iter->first;
        const RangeLock &cur_lock = cur_iter->second;
        const MeasureBase *cur_mb = cur_lock.start_mb();

        DO_ASSERT(cur_lock.start_mb_id() == cur_id);

        const MeasureBaseId next_id = next_iter->first;
        const RangeLock &next_lock = next_iter->second;
        const MeasureBase *next_mb = next_lock.start_mb();

        DO_ASSERT(next_lock.start_mb_id() == next_id);
        if (cur_mb && next_mb && cur_lock.end_mb()) {
            DO_ASSERT(cur_mb->is_before(next_mb));
            DO_ASSERT(cur_lock.end_mb()->is_before(next_mb));
        }
    }
}

void RangeLocks::dump() const {
    for (const auto &pair : range_locks_) {
        const RangeLock &sl = pair.second;
        const MeasureBase *start_mb = sl.start_mb();
        const MeasureBase *end_mb = sl.end_mb();
        if (!start_mb || !end_mb) {
            continue;
        }
        const Measure *start_measure = start_mb->is_measure() ? to_measure(start_mb) : start_mb->prev_measure();
        const Measure *end_measure = end_mb->is_measure() ? to_measure(end_mb) : end_mb->prev_measure();
        LOGD() << "RangeLock --- Start measure: " << (start_measure ? start_measure->measure_number() : -1)
               << ", End Measure: " << (end_measure ? end_measure->measure_number() : -1);
    }
}

#endif
} // namespace engrave::score
