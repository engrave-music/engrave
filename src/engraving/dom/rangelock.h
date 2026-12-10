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
struct Score;

struct RangeLock {
    RangeLock() noexcept = default;
    RangeLock(MeasureBase *start, MeasureBase *end);
    RangeLock(const RangeLock &) noexcept = default;
    RangeLock &operator=(const RangeLock &) noexcept = default;
    RangeLock(RangeLock &&) noexcept = default;
    RangeLock &operator=(RangeLock &&) noexcept = default;
    ~RangeLock() noexcept = default;

    bool operator==(const RangeLock &) const noexcept = default;

    MeasureBase *start_mb() const noexcept;

    MeasureBase *end_mb() const noexcept;

    inline MeasureBaseId start_mb_id() const noexcept { return start_mb_; }

    inline MeasureBaseId end_mb_id() const noexcept { return end_mb_; }

    inline const Score *score() const noexcept { return score_; }

    bool contains(const MeasureBase *mb) const;

private:
    const Score *score_ = nullptr;
    MeasureBaseId start_mb_{};
    MeasureBaseId end_mb_{};
};

struct RangeLocks {
    struct Ordering {
        const Score *score = nullptr;

        bool operator()(MeasureBaseId a, MeasureBaseId b) const noexcept;
    };

    inline explicit RangeLocks(const Score *score = nullptr) noexcept : range_locks_(Ordering{score}) {}

    void add(const RangeLock &lock);
    void remove(const RangeLock &lock);

    void remove_lock_starting_at(const MeasureBase *mb);

    inline void clear() { range_locks_.clear(); }

    const RangeLock *lock_starting_at(const MeasureBase *mb) const;
    const RangeLock *lock_containing(const MeasureBase *mb) const;
    loia::Vec<RangeLock> locks_contained_in_range(const MeasureBase *start, const MeasureBase *end) const;

    loia::Vec<RangeLock> all_locks() const;

    inline const loia::BTreeMap<MeasureBaseId, RangeLock, Ordering> &entries() const { return range_locks_; }

private:
    friend struct CheckpointAccess;
#ifndef NDEBUG
    void sanity_check();
    void dump() const;
#endif

    loia::BTreeMap<MeasureBaseId, RangeLock, Ordering> range_locks_;
};
} // namespace mu::engraving
