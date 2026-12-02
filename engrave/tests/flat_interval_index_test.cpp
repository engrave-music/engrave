// SPDX-License-Identifier: GPL-3.0-only
#include "engraving/dom/flat_interval_index.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <gtest/gtest.h>
#include <loia/limits.h>
#include <loia/rng.h>

#include "engraving/dom/spannermap.h"

using namespace mu::engraving;

namespace {

using Index = FlatIntervalIndex<int>;
using Interval = Index::Interval;
using IntervalList = Index::IntervalList;

IntervalList naive_overlapping(const IntervalList &items, int start, int stop) {
    IntervalList out;
    for (const auto &iv : items) {
        if (iv.stop >= start && iv.start <= stop) {
            out.push_back(iv);
        }
    }
    std::stable_sort(out.begin(), out.end(),
                     [](const Interval &a, const Interval &b) { return a.start < b.start || (a.start == b.start && a.stop < b.stop); });
    return out;
}

IntervalList naive_contained(const IntervalList &items, int start, int stop) {
    IntervalList out;
    for (const auto &iv : items) {
        if (start <= iv.start && iv.stop <= stop) {
            out.push_back(iv);
        }
    }
    std::stable_sort(out.begin(), out.end(),
                     [](const Interval &a, const Interval &b) { return a.start < b.start || (a.start == b.start && a.stop < b.stop); });
    return out;
}

} // namespace

TEST(FlatIntervalIndex, EmptyAndSingleInterval) {
    Index idx;
    EXPECT_TRUE(idx.empty());
    EXPECT_EQ(idx.size(), 0u);
    EXPECT_TRUE(idx.find_overlapping(0, 100).empty());
    EXPECT_TRUE(idx.find_contained(0, 100).empty());

    IntervalList single = IntervalList::of(Interval(10, 20, 42));
    idx.build(std::move(single));
    EXPECT_FALSE(idx.empty());
    EXPECT_EQ(idx.size(), 1u);

    // Point queries on boundaries and interior.
    EXPECT_TRUE(idx.find_overlapping(9, 9).empty());
    EXPECT_EQ(idx.find_overlapping(10, 10), IntervalList::of(Interval(10, 20, 42)));
    EXPECT_EQ(idx.find_overlapping(15, 15), IntervalList::of(Interval(10, 20, 42)));
    EXPECT_EQ(idx.find_overlapping(20, 20), IntervalList::of(Interval(10, 20, 42)));
    EXPECT_TRUE(idx.find_overlapping(21, 21).empty());

    // Touching and partial overlaps.
    EXPECT_TRUE(idx.find_overlapping(0, 9).empty());
    EXPECT_EQ(idx.find_overlapping(0, 10), IntervalList::of(Interval(10, 20, 42)));
    EXPECT_EQ(idx.find_overlapping(20, 30), IntervalList::of(Interval(10, 20, 42)));
    EXPECT_TRUE(idx.find_overlapping(21, 30).empty());
    EXPECT_EQ(idx.find_overlapping(12, 18), IntervalList::of(Interval(10, 20, 42)));
    EXPECT_EQ(idx.find_overlapping(5, 25), IntervalList::of(Interval(10, 20, 42)));

    // Containment checks.
    EXPECT_EQ(idx.find_contained(10, 20), IntervalList::of(Interval(10, 20, 42)));
    EXPECT_EQ(idx.find_contained(5, 25), IntervalList::of(Interval(10, 20, 42)));
    EXPECT_TRUE(idx.find_contained(11, 20).empty());
    EXPECT_TRUE(idx.find_contained(10, 19).empty());
}

TEST(FlatIntervalIndex, ReversedConstructionAndZeroLengthIntervals) {
    // Reversed constructor bounds are normalized to [min, max].
    Interval reversed(20, 10, 1);
    EXPECT_EQ(reversed.start, 10);
    EXPECT_EQ(reversed.stop, 20);

    Interval zero(15, 15, 2);
    Interval zero_dup(15, 15, 3);
    Index idx(IntervalList::of(reversed, zero, zero_dup));

    EXPECT_EQ(idx.find_overlapping(15, 15), IntervalList::of(reversed, zero, zero_dup));
    EXPECT_EQ(idx.find_overlapping(14, 14), IntervalList::of(reversed));
    EXPECT_EQ(idx.find_overlapping(16, 16), IntervalList::of(reversed));
    EXPECT_EQ(idx.find_contained(15, 15), IntervalList::of(zero, zero_dup));
    EXPECT_EQ(idx.find_contained(10, 15), IntervalList::of(zero, zero_dup));
    EXPECT_EQ(idx.find_contained(10, 20), IntervalList::of(reversed, zero, zero_dup));
}

TEST(FlatIntervalIndex, TrimmedInvertedIntervalsPreserveClosedSemantics) {
    // SpannerMap::collect_intervals trims colliding same-start intervals via `stop = next_start - 1`,
    // which can produce `stop < start`. The index must still match closed-endpoint predicates.
    Interval trimmed;
    trimmed.start = 100;
    trimmed.stop = 99;
    trimmed.value = 7;

    Interval early(0, 1, 6);
    Interval normal(100, 150, 8);
    Index idx(IntervalList::of(early, trimmed, normal));

    EXPECT_EQ(idx.find_overlapping(99, 100), IntervalList::of(trimmed, normal));
    EXPECT_EQ(idx.find_overlapping(100, 120), IntervalList::of(normal));
    EXPECT_EQ(idx.find_overlapping(90, 99), IntervalList{});
    EXPECT_EQ(idx.find_contained(99, 99), IntervalList::of(trimmed));
    EXPECT_EQ(idx.find_contained(90, 99), IntervalList::of(trimmed));
    EXPECT_EQ(idx.find_contained(99, 100), IntervalList::of(trimmed));
    EXPECT_EQ(idx.find_contained(101, 150), IntervalList{});
    EXPECT_EQ(idx.find_contained(100, 150), IntervalList::of(trimmed, normal));

    // Overflow-safe bound near INT_MAX with a trimmed interval.
    constexpr int kMax = loia::max_value<int>();
    Interval near_max;
    near_max.start = kMax;
    near_max.stop = kMax - 1;
    near_max.value = 9;
    Index max_idx(IntervalList::of(near_max));
    EXPECT_EQ(max_idx.find_contained(kMax - 1, kMax - 1), IntervalList::of(near_max));
    EXPECT_EQ(max_idx.find_contained(kMax - 2, kMax), IntervalList::of(near_max));
}

TEST(FlatIntervalIndex, DeepOverlappingLongSpanPastManyShortSpans) {
    IntervalList items;
    items.emplace_back(0, 1'000'000, 999);
    for (int i = 0; i < 500; ++i) {
        const int s = 10 + i * 20;
        items.emplace_back(s, s + 5, i);
    }
    items.emplace_back(499'995, 500'005, 1000);
    items.emplace_back(500'010, 500'020, 1001);

    Index idx(IntervalList{items});

    const auto got_late = idx.find_overlapping(500'000, 500'010);
    const IntervalList expected_late =
        IntervalList::of(Interval(0, 1'000'000, 999), Interval(499'995, 500'005, 1000), Interval(500'010, 500'020, 1001));
    EXPECT_EQ(got_late, expected_late);

    const auto got_gap = idx.find_overlapping(600'000, 600'100);
    EXPECT_EQ(got_gap, IntervalList::of(Interval(0, 1'000'000, 999)));

    const auto got_mid = idx.find_overlapping(210, 232);
    EXPECT_EQ(got_mid, naive_overlapping(items, 210, 232));
}

TEST(FlatIntervalIndex, BlockBoundarySizesAndOutputBufferReuse) {
    for (size_t n : {size_t{15}, size_t{16}, size_t{17}, size_t{31}, size_t{32}, size_t{33}, size_t{63}, size_t{64}, size_t{65}}) {
        IntervalList items;
        items.reserve(n);
        for (size_t i = 0; i < n; ++i) {
            const int start = static_cast<int>(i * 10);
            const int stop = start + static_cast<int>((i % 7) * 8);
            items.emplace_back(start, stop, static_cast<int>(i));
        }

        Index idx(IntervalList{items});
        EXPECT_EQ(idx.size(), n);

        IntervalList out;
        out.reserve(128);
        const Interval *const initial_buf = out.data();

        for (int qstart : {-5, 0, 50, 155, 320, 700}) {
            const int qstop = qstart + 35;
            idx.find_overlapping(qstart, qstop, out);
            EXPECT_EQ(out.data(), initial_buf);
            EXPECT_EQ(out, naive_overlapping(items, qstart, qstop));

            idx.find_contained(qstart, qstop, out);
            EXPECT_EQ(out.data(), initial_buf);
            EXPECT_EQ(out, naive_contained(items, qstart, qstop));
        }
    }

    Index idx(IntervalList::of(Interval(1, 5, 1), Interval(6, 10, 2)));
    idx.clear();
    EXPECT_TRUE(idx.empty());
    EXPECT_EQ(idx.size(), 0u);
    EXPECT_TRUE(idx.find_overlapping(0, 100).empty());
    EXPECT_TRUE(idx.find_contained(0, 100).empty());

    // SpannerMap interface uses FlatIntervalIndex with Spanner* values.
    static_assert(std::is_same_v<SpannerMap::Interval, FlatInterval<Spanner *>>);
    static_assert(std::is_same_v<SpannerMap::IntervalList, FlatIntervalIndex<Spanner *>::IntervalList>);
    SpannerMap smap;
    EXPECT_TRUE(smap.empty());
    EXPECT_TRUE(smap.find_overlapping(0, 100).empty());
    EXPECT_TRUE(smap.find_contained(0, 100).empty());
}

TEST(FlatIntervalIndex, RandomizedQueriesMatchNaiveOracle) {
    loia::Xoshiro256 rng(0x5F3759DFu);
    const auto coord_dist = [](loia::Xoshiro256 &r) { return static_cast<int>(r.uniform_i64(-200, 400)); };
    const auto len_dist = [](loia::Xoshiro256 &r) { return static_cast<int>(r.uniform_i64(0, 120)); };

    for (size_t n :
         {size_t{0}, size_t{1}, size_t{2}, size_t{15}, size_t{16}, size_t{17}, size_t{32}, size_t{33}, size_t{65}, size_t{250}}) {
        IntervalList items;
        items.reserve(n);
        for (size_t i = 0; i < n; ++i) {
            const int s = coord_dist(rng);
            const int len = (i % 5 == 0) ? 0 : len_dist(rng);
            items.emplace_back(s, s + len, static_cast<int>(i));
        }

        // Preserve input copy sorted identically so tie-breaking matches stable_sort.
        IntervalList oracle_items = items;
        std::stable_sort(oracle_items.begin(), oracle_items.end(),
                         [](const Interval &a, const Interval &b) { return a.start < b.start || (a.start == b.start && a.stop < b.stop); });

        Index idx(std::move(items));
        IntervalList got;

        for (int q = 0; q < 100; ++q) {
            int a = coord_dist(rng);
            int b = coord_dist(rng);
            if (q % 10 == 0) {
                b = a; // point query
            } else if (a > b) {
                std::swap(a, b);
            }

            idx.find_overlapping(a, b, got);
            EXPECT_EQ(got, naive_overlapping(oracle_items, a, b)) << "n=" << n << " q=[" << a << "," << b << "]";

            idx.find_contained(a, b, got);
            EXPECT_EQ(got, naive_contained(oracle_items, a, b)) << "n=" << n << " q=[" << a << "," << b << "]";
        }
    }
}
