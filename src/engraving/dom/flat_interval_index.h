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

#include <cstddef>

#include <loia/algo.h>
#include <loia/array.h>
#include <loia/limits.h>
#include <loia/utility.h>
#include <loia/vec.h>

namespace mu::engraving {

template <typename Value, typename Scalar = int>
struct FlatInterval {
    Scalar start{};
    Scalar stop{};
    Value value{};

    constexpr FlatInterval() = default;

    constexpr FlatInterval(const Scalar &s, const Scalar &e, Value v)
        : start(loia::min(s, e)), stop(loia::max(s, e)), value(loia::move(v)) {}

    friend constexpr bool operator==(const FlatInterval &, const FlatInterval &) = default;
};

// Flat sorted-vector interval index augmented with a blocked range-max binary
// tree over `stop` endpoints. Eliminates per-node heap allocations and recursive
// tree nodes while preserving closed-endpoint [start, stop] semantics and
// deterministic (start, stop) output order.
template <typename Value, typename Scalar = int>
class FlatIntervalIndex {
public:
    using Interval = FlatInterval<Value, Scalar>;
    using IntervalList = loia::Vec<Interval>;

    static constexpr size_t kBlockSize = 16;

    FlatIntervalIndex() = default;

    explicit FlatIntervalIndex(IntervalList &&items) { build(loia::move(items)); }

    void build(IntervalList &&items) {
        items_ = loia::move(items);
        tree_.clear();
        cap_ = 0;
        max_trim_ = 0;

        if (items_.empty()) {
            return;
        }

        for (const Interval &iv : items_) {
            if (iv.stop < iv.start) {
                const loia::u64 gap = static_cast<loia::u64>(iv.start) - static_cast<loia::u64>(iv.stop);
                if (gap > max_trim_) {
                    max_trim_ = gap;
                }
            }
        }

        const auto less_iv = [](const Interval &a, const Interval &b) noexcept {
            return a.start < b.start || (a.start == b.start && a.stop < b.stop);
        };
        const size_t n = items_.size();
        constexpr size_t kRun = 16;
        for (size_t offset = 0; offset < n; offset += kRun) {
            loia::insertion_sort(items_.begin() + offset, items_.begin() + loia::min(offset + kRun, n), less_iv);
        }
        if (n > kRun) {
            IntervalList scratch;
            scratch.reserve(n);
            for (size_t width = kRun; width < n; width *= 2) {
                scratch.clear();
                for (size_t left = 0; left < n; left += 2 * width) {
                    const size_t mid = loia::min(left + width, n);
                    const size_t right = loia::min(left + 2 * width, n);
                    size_t i = left;
                    size_t j = mid;
                    while (i < mid && j < right) {
                        if (less_iv(items_[j], items_[i])) {
                            scratch.push_back(loia::move(items_[j++]));
                        } else {
                            scratch.push_back(loia::move(items_[i++]));
                        }
                    }
                    while (i < mid) scratch.push_back(loia::move(items_[i++]));
                    while (j < right) scratch.push_back(loia::move(items_[j++]));
                }
                loia::swap(items_, scratch);
            }
        }

        if (n <= kBlockSize) {
            return;
        }

        const size_t num_blocks = (n + kBlockSize - 1) / kBlockSize;
        cap_ = next_pow2(num_blocks);
        tree_.clear();
        tree_.resize(2 * cap_, loia::lowest_value<Scalar>());

        for (size_t b = 0; b < num_blocks; ++b) {
            const size_t begin = b * kBlockSize;
            const size_t end = loia::min(begin + kBlockSize, n);
            Scalar block_max = items_[begin].stop;
            for (size_t i = begin + 1; i < end; ++i) {
                block_max = loia::max(block_max, items_[i].stop);
            }
            tree_[cap_ + b] = block_max;
        }

        for (size_t idx = cap_ - 1; idx >= 1; --idx) {
            tree_[idx] = loia::max(tree_[idx << 1], tree_[(idx << 1) | 1]);
        }
    }

    void clear() noexcept {
        items_.clear();
        tree_.clear();
        cap_ = 0;
        max_trim_ = 0;
    }

    bool empty() const noexcept { return items_.empty(); }

    size_t size() const noexcept { return items_.size(); }

    const IntervalList &intervals() const noexcept { return items_; }

    void find_overlapping(Scalar start, Scalar stop, IntervalList &out) const {
        out.clear();
        if (items_.empty()) {
            return;
        }

        const auto upper =
            loia::upper_bound(items_.begin(), items_.end(), stop, [](Scalar s, const Interval &iv) noexcept { return s < iv.start; });
        const size_t end_idx = static_cast<size_t>(upper - items_.begin());
        if (end_idx == 0) {
            return;
        }

        if (tree_.empty() || end_idx <= kBlockSize) {
            for (size_t i = 0; i < end_idx; ++i) {
                if (items_[i].stop >= start) {
                    out.push_back(items_[i]);
                }
            }
            return;
        }

        if (tree_[1] < start) {
            return;
        }

        struct Frame {
            size_t node;
            size_t begin;
            size_t span;
        };

        loia::Array<Frame, 64> stack{};
        size_t sp = 0;
        stack[sp++] = {1, 0, cap_ * kBlockSize};

        while (sp > 0) {
            const Frame f = stack[--sp];
            if (f.node >= cap_) {
                const size_t limit = loia::min(f.begin + kBlockSize, end_idx);
                for (size_t i = f.begin; i < limit; ++i) {
                    if (items_[i].stop >= start) {
                        out.push_back(items_[i]);
                    }
                }
                continue;
            }

            const size_t half = f.span >> 1;
            const size_t right_begin = f.begin + half;
            const size_t left_node = f.node << 1;
            const size_t right_node = left_node | 1;

            // Push right before left so left is popped first, preserving sorted order.
            if (right_begin < end_idx && tree_[right_node] >= start) {
                stack[sp++] = {right_node, right_begin, half};
            }
            if (tree_[left_node] >= start) {
                stack[sp++] = {left_node, f.begin, half};
            }
        }
    }

    void find_contained(Scalar start, Scalar stop, IntervalList &out) const {
        out.clear();
        if (items_.empty()) {
            return;
        }

        Scalar upper_start = stop;
        if (max_trim_ > 0) {
            constexpr Scalar max_scalar = loia::max_value<Scalar>();
            const loia::u64 headroom = static_cast<loia::u64>(max_scalar) - static_cast<loia::u64>(stop);
            upper_start = max_trim_ >= headroom ? max_scalar : static_cast<Scalar>(static_cast<loia::u64>(stop) + max_trim_);
        }

        const auto lo =
            loia::lower_bound(items_.begin(), items_.end(), start, [](const Interval &iv, Scalar s) noexcept { return iv.start < s; });
        for (auto it = lo; it != items_.end() && it->start <= upper_start; ++it) {
            if (it->stop <= stop) {
                out.push_back(*it);
            }
        }
    }

    IntervalList find_overlapping(Scalar start, Scalar stop) const {
        IntervalList out;
        find_overlapping(start, stop, out);
        return out;
    }

    IntervalList find_contained(Scalar start, Scalar stop) const {
        IntervalList out;
        find_contained(start, stop, out);
        return out;
    }

private:
    static constexpr size_t next_pow2(size_t n) noexcept {
        if (n <= 1) return 1;
        const int bits = static_cast<int>(sizeof(unsigned long long) * 8) - __builtin_clzll(static_cast<unsigned long long>(n - 1));
        return size_t{1} << bits;
    }

    IntervalList items_;
    loia::Vec<Scalar> tree_;
    size_t cap_ = 0;
    loia::u64 max_trim_ = 0;
};

} // namespace mu::engraving
