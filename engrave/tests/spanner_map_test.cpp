// SPDX-License-Identifier: GPL-3.0-only
#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.base;
import engrave.score.dom;
import engrave.score.editing;
import engrave.api.internal;
import engrave.test_core;

using namespace engrave::score;

namespace {
using Interval = SpannerMap::Interval;
using List = SpannerMap::IntervalList;
constexpr int low = loia::min_value<int>();
constexpr int high = loia::max_value<int>();

// Independent registry in stable insertion order within each registered tick.
// Form the two frontiers afresh from live objects, just as the old scan did.
struct Oracle {
    struct Entry {
        int tick;
        Spanner *sp;
    };

    loia::Vec<Entry> entries;

    void add(Spanner *sp) {
        int tick = sp->tick().ticks();
        auto it = entries.begin();
        while (it != entries.end() && it->tick <= tick) ++it;
        entries.insert(it, Entry{tick, sp});
    }

    bool remove(Spanner *sp) {
        for (auto it = entries.begin(); it != entries.end(); ++it) {
            if (it->sp == sp) {
                entries.erase(it);
                return true;
            }
        }
        return false;
    }

    List frontier(bool clipped) const {
        List out;

        struct Grouped {
            loia::u64 part;
            ElementType type;
            Spanner *sp;
        };

        loia::Vec<Grouped> grouped;
        for (auto [tick, sp] : entries) {
            if (clipped && sp->part())
                grouped.push_back({sp->part()->id().to_uint64(), sp->type(), sp});
            else
                out.emplace_back(sp->tick().ticks(), sp->tick2().ticks(), sp);
        }
        loia::stable_sort(grouped.begin(), grouped.end(), [](const Grouped &a, const Grouped &b) noexcept {
            if (a.part != b.part) return a.part < b.part;
            return a.type < b.type;
        });
        const Grouped *prev = nullptr;
        for (const auto &item : grouped) {
            const int x = item.sp->tick().ticks();
            if (prev && prev->part == item.part && prev->type == item.type && out.back().stop >= x && !prev->sp->is_linked(item.sp))
                out.back().stop = x - 1;
            out.emplace_back(x, item.sp->tick2().ticks(), item.sp);
            prev = &item;
        }
        loia::stable_sort(out.begin(), out.end(), [](const Interval &a, const Interval &b) noexcept {
            return a.start == b.start ? a.stop < b.stop : a.start < b.start;
        });
        return out;
    }

    void check(SpannerMap &map, int lo, int hi) const {
        REQUIRE(map.size() == entries.size());
        auto it = map.begin();
        auto lower = map.end(), upper = map.end();
        for (auto row : entries) {
            REQUIRE(it != map.end());
            REQUIRE(it->first == row.tick);
            REQUIRE(it->second == row.sp);
            if (row.tick >= lo && lower == map.end()) lower = it;
            if (row.tick > lo && upper == map.end()) upper = it;
            ++it;
        }
        CHECK(it == map.end());
        CHECK(map.map().lower_bound(lo) == lower);
        CHECK(map.map().upper_bound(lo) == upper);
        CHECK(map.map().find(lo) == (lower != map.end() && lower->first == lo ? lower : map.end()));
        const SpannerMap &cmap = map;
        for (bool clipped : loia::Array{false, true}) {
            const auto all = frontier(clipped);
            List overlap, contained, streamed;
            for (const auto &iv : all) {
                if (iv.start <= hi && iv.stop >= lo) overlap.push_back(iv);
                if (iv.start >= lo && iv.stop <= hi) contained.push_back(iv);
            }
            REQUIRE(map.find_contained(low, high, clipped) == all);
            REQUIRE(map.find_overlapping(lo, hi, clipped) == overlap);
            REQUIRE(map.find_contained(lo, hi, clipped) == contained);
            map.for_each_overlapping(lo, hi, [&](const Interval &iv) { streamed.push_back(iv); }, clipped);
            REQUIRE(streamed == overlap);
            streamed.clear();
            map.for_each_contained(lo, hi, [&](const Interval &iv) { streamed.push_back(iv); }, clipped);
            REQUIRE(streamed == contained);
            CHECK(cmap.find_overlapping(lo, hi, clipped).size() == overlap.size());
            CHECK(cmap.find_contained(lo, hi, clipped).size() == contained.size());
        }
    }
};

TEST("SpannerMap/RandomizedOrderedDifferential") {
    auto doc = engrave::test::core_env().engine->create_document({.parts = loia::Vec<loia::String>::of("violin", "violoncello")});
    REQUIRE(doc);
    auto &score = read_test::master_of(**doc);
    auto &map = score.spanner_map();
    REQUIRE(map.empty());
    Oracle oracle;
    loia::Vec<OwnedPtr<Spanner>> objects;
    loia::u32 seed = 0xd3ab21;
    auto random = [&](int n) {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        return static_cast<int>(seed % n);
    };
    for (int i = 0; i < 104; ++i) {
        if (i % 4)
            objects.emplace_back(Factory::create_slur(score.dummy()));
        else
            objects.emplace_back(Factory::create_hairpin(score.dummy()));
        auto *sp = objects.back().get();
        sp->set_track(i % 5 == 0 ? engrave::base::nidx : (i % 2) * 4);
        sp->set_tick(Fraction::from_ticks(100));
        sp->set_ticks(Fraction(0, 1));
    }
    for (int i = 103; i >= 0; --i) {
        map.add_spanner(objects[i].get());
        oracle.add(objects[i].get());
    }
    oracle.check(map, 99, 99);
    REQUIRE(!map.find_contained(99, 99, true).empty());
    CHECK(map.find_contained(99, 99, true).front().start == 100);
    CHECK(map.find_contained(99, 99, true).front().stop == 99);
    oracle.check(map, 99, 100);
    score.staff(0)->part()->set_id(engrave::base::ID{0xf000000000000001ull});
    oracle.check(map, 100, 100);
    auto *original = score.staff(0)->part();
    score.staff(0)->set_part(score.staff(1)->part());
    oracle.check(map, 99, 99);
    score.staff(0)->set_part(original);
    objects[0]->set_tick(Fraction::from_ticks(low));
    objects[5]->set_tick(Fraction::from_ticks(high));
    oracle.check(map, low, low);
    oracle.check(map, high, high);
    objects[0]->set_tick(Fraction::from_ticks(50));
    objects[5]->set_tick(Fraction::from_ticks(50));
    objects[1]->set_ticks(Fraction::from_ticks(10));
    objects[1]->set_tick2(Fraction::from_ticks(90)); // start changes, duration stays 10
    oracle.check(map, 90, 90);
    for (int step = 0; step < 1500; ++step) {
        Spanner *sp = objects[random(104)].get();
        switch (random(10)) {
            case 0:
            case 1:
                map.add_spanner(sp);
                oracle.add(sp);
                break;
            case 2:
            case 3:
            case 4: REQUIRE(map.remove_spanner(sp) == oracle.remove(sp)); break;
            case 5: sp->set_tick(Fraction::from_ticks(random(101) * 5 - 200)); break;
            case 6: sp->set_ticks(Fraction::from_ticks(random(50))); break;
            case 7: sp->set_track(random(4) ? random(8) : engrave::base::nidx); break;
            case 8: {
                auto *peer = objects[random(104)].get();
                if (sp->has_links())
                    sp->unlink();
                else if (sp != peer && sp->type() == peer->type())
                    sp->link_to(peer);
                break;
            }
            default: sp->set_tick2(Fraction::from_ticks(random(201) - 100)); break;
        }
        loia::Optional<int> tick;
        for (auto row : oracle.entries) {
            if (row.sp == sp) {
                tick = row.tick;
                break;
            }
        }
        CHECK(map.registered_tick(SpannerId{sp->dom_id()}) == tick);
        oracle.check(map, random(600) - 300, random(600) - 300);
    }
    while (!oracle.entries.empty()) {
        auto *sp = oracle.entries[random(static_cast<int>(oracle.entries.size()))].sp;
        REQUIRE(map.remove_spanner(sp));
        REQUIRE(oracle.remove(sp));
        oracle.check(map, 0, 100);
    }
    CHECK(map.empty());
    for (auto &sp : objects) map.add_spanner(sp.get());
    objects.clear();
    CHECK(map.empty());
}

TEST("SpannerMap/MergeAndRetireInterleavedLinks") {
    auto doc = engrave::test::core_env().engine->create_document({.template_id = "Treble_Clef"});
    REQUIRE(doc);
    auto &score = read_test::master_of(**doc);
    auto &map = score.spanner_map();
    Oracle oracle;
    loia::Vec<OwnedPtr<Slur>> objects;
    for (int i = 0; i < 4; ++i) {
        objects.emplace_back(Factory::create_slur(score.dummy()));
        auto *sp = objects.back().get();
        sp->set_tick(Fraction::from_ticks(i * 100));
        sp->set_ticks({1, 2});
        sp->set_track(0);
        map.add_spanner(sp);
        oracle.add(sp);
    }
    objects[2]->link_to(objects[0].get());
    objects[3]->link_to(objects[1].get());
    oracle.check(map, 300, 300);
    REQUIRE(map.find_overlapping(300, 300, true).size() == 1u);
    score.link_pool()->merge_groups(objects[0]->link_group_id(), objects[1]->link_group_id());
    oracle.check(map, 300, 300);
    REQUIRE(map.find_overlapping(300, 300, true).size() == 4u);
    objects[1]->unlink();
    oracle.check(map, 100, 100);
    REQUIRE(oracle.remove(objects[1].get()));
    objects[1].reset();
    oracle.check(map, 300, 300);
    REQUIRE(map.find_overlapping(300, 300, true).size() == 3u);
}

TEST("SpannerMap/TypedEditsDistinguishLinkedAndLocalWrites") {
    auto doc = engrave::test::core_env().engine->create_document({.template_id = "Treble_Clef"});
    REQUIRE(doc);
    auto &score = read_test::master_of(**doc);
    auto &map = score.spanner_map();
    OwnedPtr<Volta> a(Factory::create_volta(score.dummy())), b(Factory::create_volta(score.dummy()));
    for (auto *line : loia::Array{a.get(), b.get()}) {
        line->set_track(0);
        line->set_tick({0, 1});
        line->set_ticks({1, 2});
        line->set_generated(true);
        map.add_spanner(line);
    }
    b->link_to(a.get());
    score.mutation_session()->begin();
    mutate_spanner_tick(*a, {1, 4});
    CHECK(map.size() == 2u);
    REQUIRE(map.map().find(480) != map.end());
    CHECK(map.map().find(0) == map.end());
    CHECK(map.find_overlapping(0, 0).empty());
    CHECK(map.find_overlapping(480, 480).size() == 2u);
    CHECK(!a->generated());
    CHECK(b->generated());
    mutate_spanner_span(*a, {1, 4});
    CHECK(map.find_overlapping(1200, 1200).empty());
    mutate_local_spanner_span(*b, {1, 2});
    const auto &hits = map.find_overlapping(1200, 1200);
    REQUIRE(hits.size() == 1u);
    CHECK(hits.front().value == b.get());
    CHECK(b->generated());
    score.mutation_session()->end();
}

TEST("SpannerMap/LinkedVoltasInsertTimeAndRollback") {
    auto doc = engrave::test::core_env().engine->create_document({.template_id = "Treble_Clef"});
    REQUIRE(doc);
    auto &score = read_test::master_of(**doc);
    auto &map = score.spanner_map();
    Oracle oracle;
    OwnedPtr<Volta> a(Factory::create_volta(score.dummy())), b(Factory::create_volta(score.dummy()));
    for (auto *v : loia::Array{a.get(), b.get()}) {
        v->set_track(0);
        v->set_tick({0, 1});
        v->set_ticks({1, 2});
        map.add_spanner(v);
        oracle.add(v);
    }
    b->link_to(a.get());
    oracle.check(map, 0, 0);
    REQUIRE(map.find_overlapping(0, 0, true).size() == 2);
    score.mutation_session()->begin();
    score.insert_time_linked({0, 1}, {1, 4});
    REQUIRE(a->tick() == Fraction(0, 1));
    REQUIRE(a->ticks() == Fraction(3, 4));
    REQUIRE(b->ticks() == a->ticks());
    oracle.check(map, 1200, 1200);
    score.insert_time_linked({1, 4}, {-1, 4});
    CHECK(a->ticks() == Fraction(1, 2));
    oracle.check(map, 1200, 1200);
    score.mutation_session()->end();
    a->set_tick({1, 4});
    map.add_spanner(a.get());
    oracle.add(a.get());
    score.begin_transaction();
    score.mutation_session()->begin();
    b->unlink();
    a->set_tick({1, 1});
    REQUIRE(map.remove_spanner(a.get()));
    map.add_spanner(b.get());
    score.finish_transaction(false);
    oracle.check(map, 0, 480);
    REQUIRE(map.remove_spanner(a.get()));
    REQUIRE(oracle.remove(a.get()));
    b->set_tick({1, 4});
    map.add_spanner(b.get());
    oracle.add(b.get());
    oracle.check(map, 480, 480);
    REQUIRE(oracle.remove(b.get()));
    REQUIRE(oracle.remove(b.get()));
    b.reset();
    oracle.check(map, 480, 480);
}
} // namespace
