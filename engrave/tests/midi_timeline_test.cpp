// SPDX-License-Identifier: GPL-3.0-only

#include <loia/macros/test.h>

import loia;
import engrave.score.types;
import loia.initializer_list;
import loia.test;
import engrave.io.midi;

namespace {

using engrave::io::midi::MidiEventId;
using engrave::io::midi::MidiTimeline;
using engrave::score::Fraction;

struct TestPayload {
    int val = 0;
    loia::String tag;
};

struct ModelEntry {
    Fraction tick;
    MidiEventId id;
    const TestPayload *ptr = nullptr;
    int val = 0;
};

loia::Vec<MidiEventId> collect_ids(auto range) {
    loia::Vec<MidiEventId> out;
    for (const auto entry : range) out.push_back(entry.id);
    return out;
}

void verify(const MidiTimeline<TestPayload> &tl, const loia::Vec<ModelEntry> &model, const loia::Vec<MidiEventId> &stale,
            bool check_ids = true) {
    CHECK(tl.size() == model.size());
    CHECK(tl.empty() == model.empty());
    CHECK(tl.prev(MidiEventId{}) == tl.last());
    CHECK(!tl.next(MidiEventId{}).valid());

    loia::usize idx = 0;
    for (MidiEventId id = tl.first(); id; id = tl.next(id), ++idx) {
        REQUIRE(idx < model.size());
        CHECK(tl.is_live(id));
        CHECK(tl.tick(id) == model[idx].tick);
        CHECK(tl.event(id).val == model[idx].val);
        if (check_ids) {
            CHECK(id == model[idx].id);
            CHECK(&tl.event(id) == model[idx].ptr);
        }
    }
    CHECK(idx == model.size());

    for (MidiEventId id = tl.last(); id; id = tl.prev(id)) {
        REQUIRE(idx > 0u);
        --idx;
        CHECK(tl.tick(id) == model[idx].tick);
        CHECK(tl.event(id).val == model[idx].val);
        if (check_ids) CHECK(id == model[idx].id);
    }
    CHECK(idx == 0u);

    for (const auto e : tl.entries()) {
        REQUIRE(idx < model.size());
        CHECK(&e.event == &tl.event(e.id));
        CHECK(e.tick == model[idx].tick);
        CHECK(e.event.val == model[idx++].val);
    }
    CHECK(idx == model.size());
    if (check_ids)
        for (MidiEventId s : stale) CHECK(!tl.is_live(s));

    for (int num : {-1, 0, 5, 16, 33, 66, 70}) {
        const Fraction t(num, 16);
        const auto lo =
            loia::lower_bound(model.begin(), model.end(), t, [](const ModelEntry &e, const Fraction &k) noexcept { return e.tick < k; });
        const auto hi =
            loia::upper_bound(model.begin(), model.end(), t, [](const Fraction &k, const ModelEntry &e) noexcept { return k < e.tick; });
        if (check_ids) {
            const MidiEventId lo_id = lo == model.end() ? MidiEventId{} : lo->id;
            const MidiEventId hi_id = hi == model.end() ? MidiEventId{} : hi->id;
            CHECK(tl.lower_bound(t) == lo_id);
            CHECK(tl.upper_bound(t) == hi_id);
            CHECK(tl.equal_range(t) == (loia::Pair{lo_id, hi_id}));
        }
        auto it = lo;
        for (const auto e : tl.entries_at(t)) {
            REQUIRE(it != hi);
            CHECK(e.tick == it->tick);
            CHECK(e.event.val == (it++)->val);
        }
        CHECK(it == hi);
    }
}

TEST("MidiTimelineTest/SignedTicksRoundingAndDivisionConversion") {
    using engrave::io::midi::from_midi_ticks;
    using engrave::io::midi::to_midi_ticks;
    using engrave::io::midi::to_score_ticks;
    constexpr int whole = engrave::score::Constants::division * 4;
    CHECK(from_midi_ticks(-1).identical(Fraction(-1, whole)));
    CHECK(to_midi_ticks({-1, 1}) == -whole);
    CHECK(to_midi_ticks({-1, 4}) == 1 - whole / 4);
    CHECK(to_midi_ticks({1, whole * 2}) == 1);
    CHECK(to_midi_ticks({1, whole * 2 + 1}) == 0);
    CHECK(to_midi_ticks({-1, whole * 2}) == 0);
    CHECK(to_score_ticks(-1, 0, true) == from_midi_ticks(-1));
    CHECK(to_score_ticks(1, whole / 2, false) == from_midi_ticks(1));
    CHECK(to_score_ticks(123456789, 960, false) == from_midi_ticks(61728395));
    CHECK(to_midi_ticks(from_midi_ticks(loia::max_value<int>())) == loia::max_value<int>());
    CHECK(to_midi_ticks({10000000, 20000001}) == whole / 2);
}

TEST("MidiTimelineTest/DeterministicModelCheck") {
    MidiTimeline<TestPayload> tl;
    loia::Vec<ModelEntry> model;
    auto stale = loia::Vec<MidiEventId>::of(MidiEventId{}, MidiEventId{999999u, 0u});
    CHECK(!tl.is_live(MidiEventId{0, 0}));

    verify(tl, model, stale);
    CHECK(collect_ids(tl.entries(MidiEventId{})).empty());
    CHECK(collect_ids(tl.entries(MidiEventId{}, MidiEventId{})).empty());

    auto model_insert = [&](Fraction tick, int val) -> MidiEventId {
        const MidiEventId id = tl.insert(tick, TestPayload{val, loia::format("ev-{}", val)});
        CHECK(tl.is_live(id));
        const auto pos =
            loia::upper_bound(model.begin(), model.end(), tick, [](const Fraction &k, const ModelEntry &e) noexcept { return k < e.tick; });
        model.insert(pos, ModelEntry{tick, id, &tl.event(id), val});
        return id;
    };

    // Multi-page growth (>2*256 slots) with out-of-order and equal-tick collisions.
    for (int i = 0; i < 600; ++i) {
        model_insert(Fraction((i * 97) % 67, 16), i);
        if (i == 0 || i == 9 || i == 299) verify(tl, model, stale);
    }
    verify(tl, model, stale);

    // Bounded entries(from, to) slices (single, empty, open tail, reversed) and in-place mutation.
    CHECK(collect_ids(tl.entries(model[10].id, model[11].id)) == (loia::Vec<MidiEventId>::of(model[10].id)));
    CHECK(collect_ids(tl.entries(model[10].id, model[10].id)).empty());
    CHECK(collect_ids(tl.entries(MidiEventId{}, model[10].id)).empty());
    CHECK(collect_ids(tl.entries(model[597].id)).size() == 3u);
    CHECK(collect_ids(tl.entries(model[597].id, model[10].id)).size() == 3u);
    for (auto e : tl.entries(model[10].id, model[25].id)) e.event.val += 1000;
    for (loia::usize i = 10; i < 25; ++i) model[i].val += 1000;
    const Fraction first_tick = model.front().tick;
    for (auto e : tl.entries_at(first_tick)) e.event.val += 500;
    for (auto &m : model)
        if (m.tick == first_tick) m.val += 500;
    verify(tl, model, stale);

    // Forward erase sweep (every 3rd) and reverse erase sweep (head, initial tail, every 5th).
    loia::usize step = 0;
    for (MidiEventId id = tl.first(); id; ++step) id = (step % 3 == 0) ? (stale.push_back(id), tl.erase(id)) : tl.next(id);
    loia::Vec<ModelEntry> kept;
    kept.reserve(model.size());
    for (loia::usize i = 0; i < model.size(); ++i)
        if (i % 3 != 0) kept.push_back(model[i]);
    model = loia::move(kept);

    const loia::usize initial_last = model.size() - 1;
    loia::usize ridx = model.size();
    for (MidiEventId id = tl.last(); id;) {
        --ridx;
        const MidiEventId prev_id = tl.prev(id);
        if (ridx == 0 || ridx == initial_last || ridx % 5 == 0) {
            stale.push_back(id);
            tl.erase(id);
            model.erase(model.begin() + static_cast<loia::isize>(ridx));
        }
        id = prev_id;
    }
    verify(tl, model, stale);

    // Deterministic mixed inserts (slot reuse + generation bump), range splits, overwrites, and erases.
    loia::u32 rng = 0x12345678u;
    int next_val = 10000, reused_gen_gt0 = 0;
    for (int op = 0; op < 250; ++op) {
        rng = rng * 1664525u + 1013904223u;
        const loia::u32 kind = rng % 3;
        if (kind == 0 || model.empty()) {
            if (model_insert(Fraction(static_cast<int>((rng >> 8) % 67), 16), next_val++).generation > 0) ++reused_gen_gt0;
        } else if (kind == 1) {
            const loia::usize idx = (rng >> 8) % model.size();
            tl.event(model[idx].id).val ^= 0x55;
            model[idx].val ^= 0x55;
            model_insert(model[idx].tick + Fraction(1, 32), next_val++);
        } else {
            const loia::usize idx = (rng >> 8) % model.size();
            const MidiEventId expected_next = (idx + 1 < model.size()) ? model[idx + 1].id : MidiEventId{};
            stale.push_back(model[idx].id);
            CHECK(tl.erase(model[idx].id) == expected_next);
            model.erase(model.begin() + static_cast<loia::isize>(idx));
        }
    }
    CHECK(reused_gen_gt0 > 0);
    verify(tl, model, stale);

    // Copy, move, clear, and post-clear handle invalidation.
    MidiTimeline<TestPayload> copied(tl);
    verify(copied, model, {}, false);
    MidiTimeline<TestPayload> moved(loia::move(copied));
    CHECK(copied.empty());
    CHECK(!copied.first().valid());
    verify(moved, model, {}, false);

    for (const auto &m : model) stale.push_back(m.id);
    tl.clear();
    model.clear();
    verify(tl, model, stale);
    stale = loia::Vec<MidiEventId>::of(MidiEventId{}, MidiEventId{999999u, 0u});
    model_insert(Fraction(1, 2), next_val++);
    verify(tl, model, stale);
}

} // namespace
