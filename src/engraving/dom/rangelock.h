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

#pragma once

#include <loia/btree.h>
#include <loia/vec.h>

#include "measurebase.h"

namespace mu::engraving {
struct RangeLock {
    RangeLock() noexcept = default;
    RangeLock(MeasureBase *start, MeasureBase *end);
    RangeLock(const RangeLock &) noexcept = default;
    RangeLock &operator=(const RangeLock &) noexcept = default;
    RangeLock(RangeLock &&) noexcept = default;
    RangeLock &operator=(RangeLock &&) noexcept = default;
    ~RangeLock() noexcept = default;

    bool operator==(const RangeLock &) const noexcept = default;

    MeasureBase *start_mb() const { return start_mb_; }

    MeasureBase *end_mb() const { return end_mb_; }

    bool contains(const MeasureBase *mb) const;

private:
    MeasureBase *start_mb_ = nullptr;
    MeasureBase *end_mb_ = nullptr;
};

struct RangeLocks {
    struct Ordering {
        bool operator()(const MeasureBase *a, const MeasureBase *b) const noexcept { return a->is_before(b); }
    };

    void add(const RangeLock &lock);
    void remove(const RangeLock &lock);

    void remove_lock_starting_at(const MeasureBase *mb) { range_locks_.erase(mb); }

    void clear() { range_locks_.clear(); }

    const RangeLock *lock_starting_at(const MeasureBase *mb) const;
    const RangeLock *lock_containing(const MeasureBase *mb) const;
    loia::Vec<RangeLock> locks_contained_in_range(const MeasureBase *start, const MeasureBase *end) const;

    loia::Vec<RangeLock> all_locks() const;

    const loia::BTreeMap<const MeasureBase *, RangeLock, Ordering> &entries() const { return range_locks_; }

private:
#ifndef NDEBUG
    void sanity_check();
    void dump() const;
#endif

    loia::BTreeMap<const MeasureBase *, RangeLock, Ordering> range_locks_;
};
} // namespace mu::engraving
