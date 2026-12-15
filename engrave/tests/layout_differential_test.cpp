// SPDX-License-Identifier: GPL-3.0-only
#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave;
import engrave.fs;
import engrave.score.types;
import engrave.score.dom;
import engrave.test_core;
import engrave.test_music_api;

using namespace engrave;
using namespace music_api_test;

namespace {

loia::String multi_page_piano_xml(int bar_count) {
    loia::String xml = R"(<museScore version="5.00"><Score><Division>480</Division>
<Part id="1"><Staff/><trackName>Piano</trackName><Instrument id="piano"/></Part>
<Staff id="1">)";
    for (int i = 0; i < bar_count; ++i) {
        xml += "<Measure><voice>";
        if (i == 0) xml += "<TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>";
        const int base = 60 + (i % 7);
        xml += loia::format(R"(<Chord><durationType>quarter</durationType><Note><pitch>{}</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>{}</pitch><tpc>16</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>{}</pitch><tpc>18</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>{}</pitch><tpc>13</tpc></Note></Chord>)",
                            base, base + 2, base + 4, base + 5);
        xml += "</voice></Measure>";
    }
    xml += "</Staff></Score></museScore>";
    return xml;
}

void check_positions_equal(const Positions &a, const Positions &b) {
    CHECK(a.page_width == b.page_width);
    CHECK(a.page_height == b.page_height);
    REQUIRE(a.elements.size() == b.elements.size());
    for (loia::usize i = 0; i < a.elements.size(); ++i) {
        CHECK(a.elements[i].id == b.elements[i].id);
        CHECK(a.elements[i].page == b.elements[i].page);
        CHECK(a.elements[i].x == b.elements[i].x);
        CHECK(a.elements[i].y == b.elements[i].y);
        CHECK(a.elements[i].sx == b.elements[i].sx);
        CHECK(a.elements[i].sy == b.elements[i].sy);
    }
    REQUIRE(a.events.size() == b.events.size());
    for (loia::usize i = 0; i < a.events.size(); ++i) {
        CHECK(a.events[i].elid == b.events[i].elid);
        CHECK(a.events[i].position == b.events[i].position);
    }
}

void check_layout_equal(const loia::Vec<PageLayout> &a, const loia::Vec<PageLayout> &b) {
    REQUIRE(a.size() == b.size());
    for (loia::usize p = 0; p < a.size(); ++p) {
        REQUIRE(a[p].systems.size() == b[p].systems.size());
        for (loia::usize s = 0; s < a[p].systems.size(); ++s) {
            CHECK(a[p].systems[s].first_measure == b[p].systems[s].first_measure);
            CHECK(a[p].systems[s].last_measure == b[p].systems[s].last_measure);
        }
    }
}

void run_differential_check(loia::StrView label, loia::FnRef<Result<loia::Box<Document>>()> open_fn,
                            loia::FnRef<Batch(Document &)> make_edit) {
    INFO("{}", label);
    auto doc_inc = open_fn();
    auto doc_full = open_fn();
    REQUIRE(doc_inc);
    REQUIRE(doc_full);

    // Default must be OFF.
    CHECK(!(*doc_inc)->incremental_layout());
    CHECK(!(*doc_full)->incremental_layout());
    (*doc_inc)->set_incremental_layout(true);
    CHECK((*doc_inc)->incremental_layout());

    // Initial baseline full layout on both.
    REQUIRE((*doc_inc)->render({.format = RenderFormat::SVG}));
    REQUIRE((*doc_full)->render({.format = RenderFormat::SVG}));

    const auto inc_before = (*doc_inc)->layout_stats();
    const auto full_before = (*doc_full)->layout_stats();
    REQUIRE((inc_before && full_before));
    CHECK(inc_before->whole_layout_count == 1u);
    CHECK(inc_before->range_layout_count == 0u);

    // Apply the exact same allow-listed edit to both; assert ZERO layouts during edit().
    auto res_inc = (*doc_inc)->edit(make_edit(**doc_inc), EditOptions{});
    auto res_full = (*doc_full)->edit(make_edit(**doc_full), EditOptions{});
    REQUIRE(!refused(res_inc));
    REQUIRE(!refused(res_full));

    const auto inc_after_edit = (*doc_inc)->layout_stats();
    const auto full_after_edit = (*doc_full)->layout_stats();
    REQUIRE((inc_after_edit && full_after_edit));
    CHECK(inc_after_edit->whole_layout_count == inc_before->whole_layout_count);
    CHECK(inc_after_edit->range_layout_count == inc_before->range_layout_count);
    CHECK(full_after_edit->whole_layout_count == full_before->whole_layout_count);
    CHECK(full_after_edit->range_layout_count == full_before->range_layout_count);

    // Trigger geometry read + SVG render on both.
    auto layout_inc = (*doc_inc)->layout();
    auto layout_full = (*doc_full)->layout();
    REQUIRE((layout_inc && layout_full));

    const auto inc_after = (*doc_inc)->layout_stats();
    const auto full_after = (*doc_full)->layout_stats();
    REQUIRE((inc_after && full_after));
    CHECK(inc_after->range_layout_count > 0u);
    CHECK(inc_after->whole_layout_count == 1u);
    CHECK(full_after->range_layout_count == 0u);
    CHECK(full_after->whole_layout_count == 2u);

    check_layout_equal(*layout_inc, *layout_full);

    auto mpos_inc = (*doc_inc)->positions(PositionKind::MEASURE);
    auto mpos_full = (*doc_full)->positions(PositionKind::MEASURE);
    REQUIRE((mpos_inc && mpos_full));
    check_positions_equal(*mpos_inc, *mpos_full);

    auto spos_inc = (*doc_inc)->positions(PositionKind::SEGMENT);
    auto spos_full = (*doc_full)->positions(PositionKind::SEGMENT);
    REQUIRE((spos_inc && spos_full));
    check_positions_equal(*spos_inc, *spos_full);

    auto svg_inc = (*doc_inc)->render({.format = RenderFormat::SVG});
    auto svg_full = (*doc_full)->render({.format = RenderFormat::SVG});
    REQUIRE((svg_inc && svg_full));
    CHECK(svg_inc->pages == svg_full->pages);
}

ElementId first_note_id_in_bar(Document &doc, int bar) {
    using namespace engrave::score;
    auto &master = read_test::master_of(doc);
    Measure *m = master.first_measure();
    for (int i = 0; m && i < bar; ++i) m = m->next_measure();
    CHECK(m != nullptr);
    if (!m) return {};
    for (Segment *s = m->first(SegmentType::CHORD_REST); s; s = s->next(SegmentType::CHORD_REST)) {
        if (auto *el = s->element(0); el && el->is_chord()) {
            return from_engine(to_chord(el)->notes().front()->eid());
        }
    }
    CHECK(false);
    return {};
}

} // namespace

TEST("LayoutDifferential/IncrementalMatchesFullLayoutByteForByte") {
    const auto piano_xml = multi_page_piano_xml(48);
    const auto open_piano = [&]() { return open_fixture(piano_xml); };

    run_differential_check("piano/SetPitch", open_piano,
                           [](Document &doc) { return make_batch(SetPitch{.note = first_note_id_in_bar(doc, 2), .pitch = 67}); });

    run_differential_check("piano/SetPropertyColor", open_piano, [](Document &doc) {
        return make_batch(SetProperty{first_note_id_in_bar(doc, 3), "color", engrave::Color{200, 30, 40, 255}});
    });

    run_differential_check("piano/SetPropertyHeadGroup", open_piano, [](Document &doc) {
        return make_batch(SetProperty{first_note_id_in_bar(doc, 4), "head", engrave::Enum{"cross"}});
    });

    run_differential_check("piano/SetPropertyGhost", open_piano,
                           [](Document &doc) { return make_batch(SetProperty{first_note_id_in_bar(doc, 5), "ghost", true}); });

    run_differential_check("piano/SetPropertySmall", open_piano,
                           [](Document &doc) { return make_batch(SetProperty{first_note_id_in_bar(doc, 6), "small", true}); });

    const auto evening_path = engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/evening.musicxml");
    const auto open_evening = [&]() { return engrave::test::core_env().engine->open(evening_path); };
    run_differential_check("evening/SetPitch", open_evening,
                           [](Document &doc) { return make_batch(SetPitch{.note = first_note_id_in_bar(doc, 0), .pitch = 62}); });
    run_differential_check("evening/SetPropertyColor", open_evening, [](Document &doc) {
        return make_batch(SetProperty{first_note_id_in_bar(doc, 0), "color", engrave::Color{10, 90, 180, 255}});
    });
}

TEST("LayoutDifferential/ConservativeFallbackPredicates") {
    // 1. Spanner crossing dirty measure boundary falls back to full layout.
    {
        auto doc = open_fixture(piano_score_xml(R"(
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>whole</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord></voice></Measure>
<Measure><voice>
<Chord><durationType>half</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord></voice></Measure>
<Measure><voice><Chord><durationType>whole</durationType><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord></voice></Measure>)"));
        REQUIRE(doc);
        auto add_hp = (*doc)->edit(make_batch(AddSpanner{"HairPin", onset(0, 0), onset(2, 1), {}}));
        REQUIRE(!refused(add_hp));
        (*doc)->set_incremental_layout(true);
        REQUIRE((*doc)->render({.format = RenderFormat::SVG}));

        // Edit note in bar 0 (crossed by hairpin spanning bar 0..1) -> must fall back to whole layout.
        auto edited = (*doc)->edit(make_batch(SetPitch{.note = first_note_id_in_bar(**doc, 0), .pitch = 67}), EditOptions{});
        REQUIRE(!refused(edited));
        REQUIRE((*doc)->page_count());
        const auto stats = (*doc)->layout_stats();
        REQUIRE(stats);
        CHECK(stats->whole_layout_count == 2u);
        CHECK(stats->range_layout_count == 0u);
    }

    // 2. Structural edit (InsertMeasures) falls back to full layout; atomic rollback also falls back to full layout.
    {
        auto doc = open_fixture(multi_page_piano_xml(8));
        REQUIRE(doc);
        (*doc)->set_incremental_layout(true);
        REQUIRE((*doc)->render({.format = RenderFormat::SVG}));

        // Structural edit -> full layout.
        auto ins = (*doc)->edit(make_batch(InsertMeasures{.count = 1}), EditOptions{});
        REQUIRE(!refused(ins));
        REQUIRE((*doc)->page_count());
        auto stats = (*doc)->layout_stats();
        REQUIRE(stats);
        CHECK(stats->whole_layout_count == 2u);
        CHECK(stats->range_layout_count == 0u);

        // Failed atomic batch (rollback) -> next geometry call falls back to full layout.
        auto rolled = (*doc)->edit(
            make_batch(SetPitch{.note = first_note_id_in_bar(**doc, 0), .pitch = 69}, RemoveMeasures{MeasureIndex{99}, MeasureIndex{99}}),
            EditOptions{.mode = EditMode::Atomic});
        REQUIRE(rolled);
        REQUIRE(rolled->rejection);
        REQUIRE((*doc)->page_count());
        stats = (*doc)->layout_stats();
        REQUIRE(stats);
        CHECK(stats->whole_layout_count == 3u);
        CHECK(stats->range_layout_count == 0u);
    }
}
