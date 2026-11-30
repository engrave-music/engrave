// SPDX-License-Identifier: GPL-3.0-only
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "importexport/midi/internal/midiimport/importmidi_timeline.h"

namespace {

using mu::iex::midi::MidiEventId;
using mu::iex::midi::MidiTimeline;
using mu::iex::midi::ReducedFraction;

struct TestPayload {
    int id = 0;
    std::string tag;
};

std::vector<std::pair<ReducedFraction, int>> collect_forward(const MidiTimeline<TestPayload> &tl) {
    std::vector<std::pair<ReducedFraction, int>> out;
    for (MidiEventId id = tl.first(); id; id = tl.next(id)) {
        out.emplace_back(tl.tick(id), tl.event(id).id);
    }
    return out;
}

std::vector<std::pair<ReducedFraction, int>> collect_reverse(const MidiTimeline<TestPayload> &tl) {
    std::vector<std::pair<ReducedFraction, int>> out;
    for (MidiEventId id = tl.last(); id; id = tl.prev(id)) {
        out.emplace_back(tl.tick(id), tl.event(id).id);
    }
    return out;
}

TEST(MidiTimelineTest, EmptyAndBoundaryNavigation) {
    MidiTimeline<TestPayload> tl;
    EXPECT_TRUE(tl.empty());
    EXPECT_EQ(tl.size(), 0u);
    EXPECT_FALSE(tl.first().valid());
    EXPECT_FALSE(tl.last().valid());
    EXPECT_FALSE(tl.lower_bound(ReducedFraction(0, 1)).valid());
    EXPECT_FALSE(tl.upper_bound(ReducedFraction(0, 1)).valid());
    const auto empty_range = tl.equal_range(ReducedFraction(0, 1));
    EXPECT_FALSE(empty_range.first.valid());
    EXPECT_FALSE(empty_range.second.valid());
    EXPECT_FALSE(tl.next(MidiEventId{}).valid());
    EXPECT_FALSE(tl.prev(MidiEventId{}).valid());
    EXPECT_FALSE(tl.is_live(MidiEventId{}));
    EXPECT_FALSE(tl.is_live(MidiEventId{0, 0}));

    // Single element boundary checks.
    const MidiEventId only = tl.insert(ReducedFraction(2, 4), TestPayload{20, "only"});
    ASSERT_TRUE(only.valid());
    EXPECT_TRUE(tl.is_live(only));
    EXPECT_FALSE(tl.empty());
    EXPECT_EQ(tl.size(), 1u);
    EXPECT_EQ(tl.first(), only);
    EXPECT_EQ(tl.last(), only);
    EXPECT_FALSE(tl.prev(only).valid());
    EXPECT_FALSE(tl.next(only).valid());
    EXPECT_EQ(tl.prev(MidiEventId{}), only);

    // Out-of-order insertions sort by tick.
    const MidiEventId late = tl.insert(ReducedFraction(3, 4), TestPayload{30, "late"});
    const MidiEventId early = tl.insert(ReducedFraction(1, 4), TestPayload{10, "early"});
    EXPECT_EQ(tl.size(), 3u);
    EXPECT_EQ(tl.first(), early);
    EXPECT_EQ(tl.last(), late);
    EXPECT_EQ(tl.next(early), only);
    EXPECT_EQ(tl.next(only), late);
    EXPECT_FALSE(tl.next(late).valid());
    EXPECT_EQ(tl.prev(MidiEventId{}), late);
    EXPECT_EQ(tl.prev(late), only);
    EXPECT_EQ(tl.prev(only), early);
    EXPECT_FALSE(tl.prev(early).valid());
}

TEST(MidiTimelineTest, MultiPageGrowthPreservesPointersAndOrder) {
    constexpr int kCount = 700; // > 2 * kPageSize (256), spans 3 pages
    MidiTimeline<TestPayload> tl;

    std::vector<MidiEventId> ids;
    std::vector<const TestPayload *> ptrs;
    std::vector<std::pair<ReducedFraction, int>> expected;
    ids.reserve(kCount);
    ptrs.reserve(kCount);
    expected.reserve(kCount);

    for (int i = 0; i < kCount; ++i) {
        // Deterministic non-monotonic tick sequence with intentional collisions.
        const int bucket = (i * 97) % 131;
        const ReducedFraction tick(bucket, 16);
        const MidiEventId id = tl.insert(tick, TestPayload{i, "ev-" + std::to_string(i)});
        ASSERT_TRUE(tl.is_live(id));
        ids.push_back(id);
        ptrs.push_back(&tl.event(id));
        expected.emplace_back(tick, i);
    }

    EXPECT_EQ(tl.size(), static_cast<size_t>(kCount));

    // Live pointers captured before subsequent page allocations must remain stable.
    for (int i = 0; i < kCount; ++i) {
        ASSERT_TRUE(tl.is_live(ids[i]));
        EXPECT_EQ(&tl.event(ids[i]), ptrs[i]);
        EXPECT_EQ(ptrs[i]->id, i);
        EXPECT_EQ(ptrs[i]->tag, "ev-" + std::to_string(i));
    }

    std::stable_sort(expected.begin(), expected.end(), [](const auto &a, const auto &b) { return a.first < b.first; });

    const auto forward = collect_forward(tl);
    EXPECT_EQ(forward, expected);

    auto reverse_expected = expected;
    std::reverse(reverse_expected.begin(), reverse_expected.end());
    EXPECT_EQ(collect_reverse(tl), reverse_expected);
}

TEST(MidiTimelineTest, EqualTickOrderingAndBounds) {
    MidiTimeline<TestPayload> tl;

    const MidiEventId b1 = tl.insert(ReducedFraction(2, 4), TestPayload{40, "b1"});
    const MidiEventId a1 = tl.insert(ReducedFraction(1, 4), TestPayload{10, "a1"});
    const MidiEventId c1 = tl.insert(ReducedFraction(3, 4), TestPayload{60, "c1"});
    const MidiEventId a2 = tl.insert(ReducedFraction(1, 4), TestPayload{20, "a2"});
    const MidiEventId b2 = tl.insert(ReducedFraction(2, 4), TestPayload{50, "b2"});
    const MidiEventId a3 = tl.insert(ReducedFraction(1, 4), TestPayload{30, "a3"});

    const std::vector<std::pair<ReducedFraction, int>> expected = {
        {ReducedFraction(1, 4), 10}, {ReducedFraction(1, 4), 20}, {ReducedFraction(1, 4), 30},
        {ReducedFraction(2, 4), 40}, {ReducedFraction(2, 4), 50}, {ReducedFraction(3, 4), 60},
    };
    EXPECT_EQ(collect_forward(tl), expected);

    // lower_bound / upper_bound / equal_range checks.
    EXPECT_EQ(tl.lower_bound(ReducedFraction(0, 1)), a1);
    EXPECT_EQ(tl.upper_bound(ReducedFraction(0, 1)), a1);

    EXPECT_EQ(tl.lower_bound(ReducedFraction(1, 4)), a1);
    EXPECT_EQ(tl.upper_bound(ReducedFraction(1, 4)), b1);
    EXPECT_EQ(tl.equal_range(ReducedFraction(1, 4)), (base::Pair{a1, b1}));

    EXPECT_EQ(tl.lower_bound(ReducedFraction(3, 8)), b1);
    EXPECT_EQ(tl.upper_bound(ReducedFraction(3, 8)), b1);
    EXPECT_EQ(tl.equal_range(ReducedFraction(3, 8)), (base::Pair{b1, b1}));

    EXPECT_EQ(tl.lower_bound(ReducedFraction(2, 4)), b1);
    EXPECT_EQ(tl.upper_bound(ReducedFraction(2, 4)), c1);
    EXPECT_EQ(tl.equal_range(ReducedFraction(2, 4)), (base::Pair{b1, c1}));

    EXPECT_EQ(tl.lower_bound(ReducedFraction(3, 4)), c1);
    EXPECT_FALSE(tl.upper_bound(ReducedFraction(3, 4)).valid());
    EXPECT_EQ(tl.equal_range(ReducedFraction(3, 4)), (base::Pair{c1, MidiEventId{}}));

    EXPECT_FALSE(tl.lower_bound(ReducedFraction(1, 1)).valid());
    EXPECT_EQ(tl.prev(tl.lower_bound(ReducedFraction(1, 1))), c1);

    // Erase middle of equal-tick bucket and append another at same tick.
    EXPECT_EQ(tl.erase(a2), a3);
    EXPECT_FALSE(tl.is_live(a2));
    const MidiEventId a4 = tl.insert(ReducedFraction(1, 4), TestPayload{35, "a4"});

    std::vector<int> bucket_ids;
    const auto [lo, hi] = tl.equal_range(ReducedFraction(1, 4));
    for (MidiEventId id = lo; id != hi; id = tl.next(id)) {
        bucket_ids.push_back(tl.event(id).id);
    }
    EXPECT_EQ(bucket_ids, (std::vector<int>{10, 30, 35}));
    EXPECT_EQ(tl.next(a3), a4);
    EXPECT_EQ(tl.next(a4), b1);
    EXPECT_EQ(tl.prev(b1), a4);
    base::ignore = b2;
}

TEST(MidiTimelineTest, EraseDuringForwardAndReverseIteration) {
    MidiTimeline<TestPayload> tl;
    for (int i = 0; i < 20; ++i) {
        tl.insert(ReducedFraction(i / 2, 4), TestPayload{i, ""});
    }

    // Forward erase: remove all even ids.
    for (MidiEventId id = tl.first(); id;) {
        if (tl.event(id).id % 2 == 0) {
            id = tl.erase(id);
            continue;
        }
        id = tl.next(id);
    }
    EXPECT_EQ(tl.size(), 10u);
    std::vector<int> remaining_after_fwd;
    for (MidiEventId id = tl.first(); id; id = tl.next(id)) {
        remaining_after_fwd.push_back(tl.event(id).id);
    }
    EXPECT_EQ(remaining_after_fwd, (std::vector<int>{1, 3, 5, 7, 9, 11, 13, 15, 17, 19}));

    // Reverse erase: remove ids divisible by 3 (3, 9, 15) plus tail (19) and head (1).
    for (MidiEventId id = tl.last(); id;) {
        const MidiEventId prev_id = tl.prev(id);
        const int val = tl.event(id).id;
        if (val % 3 == 0 || val == 1 || val == 19) {
            tl.erase(id);
        }
        id = prev_id;
    }

    EXPECT_EQ(tl.size(), 5u);
    std::vector<int> remaining_fwd;
    for (MidiEventId id = tl.first(); id; id = tl.next(id)) {
        remaining_fwd.push_back(tl.event(id).id);
    }
    std::vector<int> remaining_rev;
    for (MidiEventId id = tl.last(); id; id = tl.prev(id)) {
        remaining_rev.push_back(tl.event(id).id);
    }
    EXPECT_EQ(remaining_fwd, (std::vector<int>{5, 7, 11, 13, 17}));
    EXPECT_EQ(remaining_rev, (std::vector<int>{17, 13, 11, 7, 5}));
}

TEST(MidiTimelineTest, SlotReuseStaleGenerationAndCopyMove) {
    MidiTimeline<TestPayload> tl;

    const MidiEventId id0 = tl.insert(ReducedFraction(1, 4), TestPayload{1, "first"});
    const MidiEventId id1 = tl.insert(ReducedFraction(2, 4), TestPayload{2, "second"});
    EXPECT_TRUE(tl.is_live(id0));
    EXPECT_TRUE(tl.is_live(id1));

    EXPECT_EQ(tl.erase(id0), id1);
    EXPECT_FALSE(tl.is_live(id0));

    // Next insert reuses id0's slot index with incremented generation.
    const MidiEventId reused = tl.insert(ReducedFraction(3, 4), TestPayload{3, "reused"});
    EXPECT_EQ(reused.index, id0.index);
    EXPECT_EQ(reused.generation, id0.generation + 1);
    EXPECT_NE(reused, id0);
    EXPECT_FALSE(tl.is_live(id0));
    EXPECT_TRUE(tl.is_live(reused));
    EXPECT_EQ(tl.event(reused).tag, "reused");

    // clear() invalidates all handles, and subsequent re-insert bumps generation.
    tl.clear();
    EXPECT_TRUE(tl.empty());
    EXPECT_EQ(tl.size(), 0u);
    EXPECT_FALSE(tl.is_live(id1));
    EXPECT_FALSE(tl.is_live(reused));

    const MidiEventId after_clear = tl.insert(ReducedFraction(1, 2), TestPayload{4, "fresh"});
    EXPECT_TRUE(tl.is_live(after_clear));
    EXPECT_FALSE(tl.is_live(id0));
    EXPECT_FALSE(tl.is_live(id1));
    EXPECT_FALSE(tl.is_live(reused));

    // Copy and move preserve timeline contents and leave moved-from empty.
    tl.insert(ReducedFraction(1, 4), TestPayload{5, "earlier"});
    MidiTimeline<TestPayload> copied(tl);
    EXPECT_EQ(collect_forward(copied), collect_forward(tl));

    MidiTimeline<TestPayload> moved(std::move(copied));
    EXPECT_TRUE(copied.empty());
    EXPECT_FALSE(copied.first().valid());
    EXPECT_EQ(collect_forward(moved), collect_forward(tl));
}

TEST(MidiTimelineTest, EntriesRangeFullBoundedAndAtTick) {
    MidiTimeline<TestPayload> tl;
    const MidiTimeline<TestPayload> &ctl = tl;

    // Empty timeline yields zero entries for all view overloads.
    auto count_entries = [](auto range) {
        size_t count = 0;
        for (const auto entry : range) {
            base::ignore = entry;
            ++count;
        }
        return count;
    };
    EXPECT_EQ(count_entries(tl.entries()), 0u);
    EXPECT_EQ(count_entries(ctl.entries()), 0u);
    EXPECT_EQ(count_entries(tl.entries(MidiEventId{})), 0u);
    EXPECT_EQ(count_entries(ctl.entries(MidiEventId{}, MidiEventId{})), 0u);
    EXPECT_EQ(count_entries(tl.entries_at(ReducedFraction(1, 4))), 0u);
    EXPECT_EQ(count_entries(ctl.entries_at(ReducedFraction(1, 4))), 0u);

    const MidiEventId b1 = tl.insert(ReducedFraction(2, 4), TestPayload{40, "b1"});
    const MidiEventId a1 = tl.insert(ReducedFraction(1, 4), TestPayload{10, "a1"});
    const MidiEventId c1 = tl.insert(ReducedFraction(3, 4), TestPayload{60, "c1"});
    const MidiEventId a2 = tl.insert(ReducedFraction(1, 4), TestPayload{20, "a2"});
    const MidiEventId b2 = tl.insert(ReducedFraction(2, 4), TestPayload{50, "b2"});
    const MidiEventId a3 = tl.insert(ReducedFraction(1, 4), TestPayload{30, "a3"});

    // Full const view yields exact ids, ticks, and stable event references.
    std::vector<MidiEventId> seen_ids;
    std::vector<std::pair<ReducedFraction, int>> seen_items;
    for (const auto entry : ctl.entries()) {
        EXPECT_TRUE(ctl.is_live(entry.id));
        EXPECT_EQ(&entry.event, &ctl.event(entry.id));
        seen_ids.push_back(entry.id);
        seen_items.emplace_back(entry.tick, entry.event.id);
    }
    EXPECT_EQ(seen_ids, (std::vector<MidiEventId>{a1, a2, a3, b1, b2, c1}));
    EXPECT_EQ(seen_items, (std::vector<std::pair<ReducedFraction, int>>{
                              {ReducedFraction(1, 4), 10},
                              {ReducedFraction(1, 4), 20},
                              {ReducedFraction(1, 4), 30},
                              {ReducedFraction(2, 4), 40},
                              {ReducedFraction(2, 4), 50},
                              {ReducedFraction(3, 4), 60},
                          }));

    // Bounded ranges: half-open slice, single item, open tail, empty bounds, reversed bounds.
    auto collect_ids = [](auto range) {
        std::vector<MidiEventId> out;
        for (const auto entry : range) {
            out.push_back(entry.id);
        }
        return out;
    };
    EXPECT_EQ(collect_ids(ctl.entries(a2, b2)), (std::vector<MidiEventId>{a2, a3, b1}));
    EXPECT_EQ(collect_ids(ctl.entries(b1, b2)), (std::vector<MidiEventId>{b1}));
    EXPECT_EQ(collect_ids(ctl.entries(b1)), (std::vector<MidiEventId>{b1, b2, c1}));
    EXPECT_EQ(collect_ids(ctl.entries(b1, MidiEventId{})), (std::vector<MidiEventId>{b1, b2, c1}));
    EXPECT_TRUE(collect_ids(ctl.entries(b1, b1)).empty());
    EXPECT_TRUE(collect_ids(ctl.entries(MidiEventId{}, b1)).empty());
    EXPECT_EQ(collect_ids(ctl.entries(b2, a1)), (std::vector<MidiEventId>{b2, c1}));

    // entries_at covers missing ticks, multi-element buckets, and tail bucket.
    EXPECT_TRUE(collect_ids(ctl.entries_at(ReducedFraction(0, 1))).empty());
    EXPECT_EQ(collect_ids(ctl.entries_at(ReducedFraction(1, 4))), (std::vector<MidiEventId>{a1, a2, a3}));
    EXPECT_TRUE(collect_ids(ctl.entries_at(ReducedFraction(3, 8))).empty());
    EXPECT_EQ(collect_ids(ctl.entries_at(ReducedFraction(2, 4))), (std::vector<MidiEventId>{b1, b2}));
    EXPECT_EQ(collect_ids(ctl.entries_at(ReducedFraction(3, 4))), (std::vector<MidiEventId>{c1}));
    EXPECT_TRUE(collect_ids(ctl.entries_at(ReducedFraction(1, 1))).empty());

    // Mutable views update payload in place without disturbing ids or ordering.
    for (auto entry : tl.entries_at(ReducedFraction(2, 4))) {
        entry.event.id += 100;
    }
    for (auto entry : tl.entries(a1, a3)) {
        entry.event.tag += "!";
    }
    EXPECT_EQ(tl.event(a1).tag, "a1!");
    EXPECT_EQ(tl.event(a2).tag, "a2!");
    EXPECT_EQ(tl.event(a3).tag, "a3");
    EXPECT_EQ(tl.event(b1).id, 140);
    EXPECT_EQ(tl.event(b2).id, 150);
    EXPECT_EQ(tl.event(c1).id, 60);
}

TEST(MidiTimelineTest, EntriesAcrossMultiplePagesAndSlotReuse) {
    constexpr int kCount = 600; // spans 3 pages (256 slots/page)
    MidiTimeline<TestPayload> tl;
    std::vector<std::pair<ReducedFraction, int>> model;
    model.reserve(kCount + 200);

    for (int i = 0; i < kCount; ++i) {
        const ReducedFraction tick((i * 53) % 101, 16);
        tl.insert(tick, TestPayload{i, ""});
        model.emplace_back(tick, i);
    }
    std::stable_sort(model.begin(), model.end(), [](const auto &a, const auto &b) { return a.first < b.first; });

    // Erase every third entry in sorted order, then re-insert to exercise recycled slots with generation > 0.
    int step = 0;
    for (MidiEventId id = tl.first(); id;) {
        if (step++ % 3 == 0) {
            id = tl.erase(id);
            continue;
        }
        id = tl.next(id);
    }
    std::vector<std::pair<ReducedFraction, int>> retained;
    retained.reserve(model.size());
    for (size_t i = 0; i < model.size(); ++i) {
        if (i % 3 != 0) {
            retained.push_back(model[i]);
        }
    }

    for (int i = 0; i < 200; ++i) {
        const ReducedFraction tick((i * 37) % 101, 16);
        tl.insert(tick, TestPayload{1000 + i, ""});
        retained.emplace_back(tick, 1000 + i);
    }
    std::stable_sort(retained.begin(), retained.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    for (auto &item : retained) {
        item.second *= 2;
    }

    // Mutate in place through entries() and verify against the independent sorted model.
    std::vector<std::pair<ReducedFraction, int>> observed;
    observed.reserve(tl.size());
    for (auto entry : tl.entries()) {
        EXPECT_TRUE(tl.is_live(entry.id));
        entry.event.id *= 2;
        observed.emplace_back(entry.tick, entry.event.id);
    }
    EXPECT_EQ(observed, retained);
    EXPECT_EQ(collect_forward(tl), retained);
}

} // namespace
