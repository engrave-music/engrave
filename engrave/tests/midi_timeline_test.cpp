// SPDX-License-Identifier: GPL-3.0-only
#include <algorithm>
#include <cstddef>
#include <cstdint>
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
    int val = 0;
    std::string tag;
};

struct ModelEntry {
    ReducedFraction tick;
    MidiEventId id;
    const TestPayload *ptr = nullptr;
    int val = 0;
};

std::vector<MidiEventId> collect_ids(auto range) {
    std::vector<MidiEventId> out;
    for (const auto entry : range) out.push_back(entry.id);
    return out;
}

void verify(const MidiTimeline<TestPayload> &tl, const std::vector<ModelEntry> &model, const std::vector<MidiEventId> &stale,
            bool check_ids = true) {
    EXPECT_EQ(tl.size(), model.size());
    EXPECT_EQ(tl.empty(), model.empty());
    EXPECT_EQ(tl.prev(MidiEventId{}), tl.last());
    EXPECT_FALSE(tl.next(MidiEventId{}).valid());

    size_t idx = 0;
    for (MidiEventId id = tl.first(); id; id = tl.next(id), ++idx) {
        ASSERT_LT(idx, model.size());
        EXPECT_TRUE(tl.is_live(id));
        EXPECT_EQ(tl.tick(id), model[idx].tick);
        EXPECT_EQ(tl.event(id).val, model[idx].val);
        if (check_ids) {
            EXPECT_EQ(id, model[idx].id);
            EXPECT_EQ(&tl.event(id), model[idx].ptr);
        }
    }
    EXPECT_EQ(idx, model.size());

    for (MidiEventId id = tl.last(); id; id = tl.prev(id)) {
        ASSERT_GT(idx, 0u);
        --idx;
        EXPECT_EQ(tl.tick(id), model[idx].tick);
        EXPECT_EQ(tl.event(id).val, model[idx].val);
        if (check_ids) EXPECT_EQ(id, model[idx].id);
    }
    EXPECT_EQ(idx, 0u);

    for (const auto e : tl.entries()) {
        ASSERT_LT(idx, model.size());
        EXPECT_EQ(&e.event, &tl.event(e.id));
        EXPECT_EQ(e.tick, model[idx].tick);
        EXPECT_EQ(e.event.val, model[idx++].val);
    }
    EXPECT_EQ(idx, model.size());
    if (check_ids)
        for (MidiEventId s : stale) EXPECT_FALSE(tl.is_live(s));

    for (int num : {-1, 0, 5, 16, 33, 66, 70}) {
        const ReducedFraction t(num, 16);
        const auto lo =
            std::lower_bound(model.begin(), model.end(), t, [](const ModelEntry &e, const ReducedFraction &k) { return e.tick < k; });
        const auto hi =
            std::upper_bound(model.begin(), model.end(), t, [](const ReducedFraction &k, const ModelEntry &e) { return k < e.tick; });
        if (check_ids) {
            const MidiEventId lo_id = lo == model.end() ? MidiEventId{} : lo->id;
            const MidiEventId hi_id = hi == model.end() ? MidiEventId{} : hi->id;
            EXPECT_EQ(tl.lower_bound(t), lo_id);
            EXPECT_EQ(tl.upper_bound(t), hi_id);
            EXPECT_EQ(tl.equal_range(t), (loia::Pair{lo_id, hi_id}));
        }
        auto it = lo;
        for (const auto e : tl.entries_at(t)) {
            ASSERT_NE(it, hi);
            EXPECT_EQ(e.tick, it->tick);
            EXPECT_EQ(e.event.val, (it++)->val);
        }
        EXPECT_EQ(it, hi);
    }
}

TEST(MidiTimelineTest, DeterministicModelCheck) {
    MidiTimeline<TestPayload> tl;
    std::vector<ModelEntry> model;
    std::vector<MidiEventId> stale = {MidiEventId{}, MidiEventId{999999u, 0u}};
    EXPECT_FALSE(tl.is_live(MidiEventId{0, 0}));

    verify(tl, model, stale);
    EXPECT_TRUE(collect_ids(tl.entries(MidiEventId{})).empty());
    EXPECT_TRUE(collect_ids(tl.entries(MidiEventId{}, MidiEventId{})).empty());

    auto model_insert = [&](ReducedFraction tick, int val) -> MidiEventId {
        const MidiEventId id = tl.insert(tick, TestPayload{val, "ev-" + std::to_string(val)});
        EXPECT_TRUE(tl.is_live(id));
        const auto pos =
            std::upper_bound(model.begin(), model.end(), tick, [](const ReducedFraction &k, const ModelEntry &e) { return k < e.tick; });
        model.insert(pos, ModelEntry{tick, id, &tl.event(id), val});
        return id;
    };

    // Multi-page growth (>2*256 slots) with out-of-order and equal-tick collisions.
    for (int i = 0; i < 600; ++i) {
        model_insert(ReducedFraction((i * 97) % 67, 16), i);
        if (i == 0 || i == 9 || i == 299) verify(tl, model, stale);
    }
    verify(tl, model, stale);

    // Bounded entries(from, to) slices (single, empty, open tail, reversed) and in-place mutation.
    EXPECT_EQ(collect_ids(tl.entries(model[10].id, model[11].id)), (std::vector<MidiEventId>{model[10].id}));
    EXPECT_TRUE(collect_ids(tl.entries(model[10].id, model[10].id)).empty());
    EXPECT_TRUE(collect_ids(tl.entries(MidiEventId{}, model[10].id)).empty());
    EXPECT_EQ(collect_ids(tl.entries(model[597].id)).size(), 3u);
    EXPECT_EQ(collect_ids(tl.entries(model[597].id, model[10].id)).size(), 3u);
    for (auto e : tl.entries(model[10].id, model[25].id)) e.event.val += 1000;
    for (size_t i = 10; i < 25; ++i) model[i].val += 1000;
    const ReducedFraction first_tick = model.front().tick;
    for (auto e : tl.entries_at(first_tick)) e.event.val += 500;
    for (auto &m : model)
        if (m.tick == first_tick) m.val += 500;
    verify(tl, model, stale);

    // Forward erase sweep (every 3rd) and reverse erase sweep (head, initial tail, every 5th).
    size_t step = 0;
    for (MidiEventId id = tl.first(); id; ++step) id = (step % 3 == 0) ? (stale.push_back(id), tl.erase(id)) : tl.next(id);
    std::vector<ModelEntry> kept;
    kept.reserve(model.size());
    for (size_t i = 0; i < model.size(); ++i)
        if (i % 3 != 0) kept.push_back(model[i]);
    model = std::move(kept);

    const size_t initial_last = model.size() - 1;
    size_t ridx = model.size();
    for (MidiEventId id = tl.last(); id;) {
        --ridx;
        const MidiEventId prev_id = tl.prev(id);
        if (ridx == 0 || ridx == initial_last || ridx % 5 == 0) {
            stale.push_back(id);
            tl.erase(id);
            model.erase(model.begin() + static_cast<std::ptrdiff_t>(ridx));
        }
        id = prev_id;
    }
    verify(tl, model, stale);

    // Deterministic mixed inserts (slot reuse + generation bump), range splits, overwrites, and erases.
    uint32_t rng = 0x12345678u;
    int next_val = 10000, reused_gen_gt0 = 0;
    for (int op = 0; op < 250; ++op) {
        rng = rng * 1664525u + 1013904223u;
        const uint32_t kind = rng % 3;
        if (kind == 0 || model.empty()) {
            if (model_insert(ReducedFraction(static_cast<int>((rng >> 8) % 67), 16), next_val++).generation > 0) ++reused_gen_gt0;
        } else if (kind == 1) {
            const size_t idx = (rng >> 8) % model.size();
            tl.event(model[idx].id).val ^= 0x55;
            model[idx].val ^= 0x55;
            model_insert(model[idx].tick + ReducedFraction(1, 32), next_val++);
        } else {
            const size_t idx = (rng >> 8) % model.size();
            const MidiEventId expected_next = (idx + 1 < model.size()) ? model[idx + 1].id : MidiEventId{};
            stale.push_back(model[idx].id);
            EXPECT_EQ(tl.erase(model[idx].id), expected_next);
            model.erase(model.begin() + static_cast<std::ptrdiff_t>(idx));
        }
    }
    EXPECT_GT(reused_gen_gt0, 0);
    verify(tl, model, stale);

    // Copy, move, clear, and post-clear handle invalidation.
    MidiTimeline<TestPayload> copied(tl);
    verify(copied, model, {}, false);
    MidiTimeline<TestPayload> moved(std::move(copied));
    EXPECT_TRUE(copied.empty());
    EXPECT_FALSE(copied.first().valid());
    verify(moved, model, {}, false);

    for (const auto &m : model) stale.push_back(m.id);
    tl.clear();
    model.clear();
    verify(tl, model, stale);
    stale = {MidiEventId{}, MidiEventId{999999u, 0u}};
    model_insert(ReducedFraction(1, 2), next_val++);
    verify(tl, model, stale);
}

} // namespace
