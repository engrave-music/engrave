// SPDX-License-Identifier: GPL-3.0-only
#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave;
import engrave.fs;
import engrave.api.internal;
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

void check_outputs(Document &inc, Document &full, ScoreSel a, ScoreSel b, bool all_formats = false) {
    for (const auto kind : loia::Array{PositionKind::MEASURE, PositionKind::SEGMENT}) {
        const auto lhs = inc.positions(kind, a);
        const auto rhs = full.positions(kind, b);
        REQUIRE((lhs && rhs));
        check_positions_equal(*lhs, *rhs);
    }
    const auto compare_render = [&](RenderFormat format) {
        const auto dpi = format == RenderFormat::PNG ? 72 : 144;
        auto lhs = inc.render({.score = a, .format = format, .dpi = dpi});
        auto rhs = full.render({.score = b, .format = format, .dpi = dpi});
        REQUIRE((lhs && rhs));
        CHECK(lhs->pages == rhs->pages);
        CHECK(lhs->document == rhs->document);
    };
    compare_render(RenderFormat::SVG);
    if (!all_formats) return;

    // Freeze only the PDF writer's wall clock. Compare every encoded byte.
    const bool previous = loia::exchange(api::fixed_pdf_date_for_test(), true);
    auto restore_date = loia::make_defer([previous] { api::fixed_pdf_date_for_test() = previous; });
    compare_render(RenderFormat::PDF);
    compare_render(RenderFormat::PNG);
    const auto midi = inc.export_score({.format = Format::MIDI, .score = a});
    const auto reference = full.export_score({.format = Format::MIDI, .score = b});
    REQUIRE((midi && reference));
    CHECK(*midi == *reference);
}

void run_differential_check(loia::StrView label, loia::FnRef<Result<loia::Box<Document>>()> open_fn,
                            loia::FnRef<Batch(Document &)> make_edit, bool expect_range = true, bool all_formats = false) {
    INFO("{}", label);
    auto doc_inc = open_fn();
    auto doc_full = open_fn();
    REQUIRE(doc_inc);
    REQUIRE(doc_full);

    CHECK((*doc_inc)->incremental_layout());
    CHECK((*doc_full)->incremental_layout());
    (*doc_full)->set_incremental_layout(false);
    CHECK(!(*doc_full)->incremental_layout());

    // Initial baseline full layout on both.
    REQUIRE((*doc_inc)->layout());
    REQUIRE((*doc_full)->layout());

    const auto inc_before = (*doc_inc)->layout_stats();
    const auto full_before = (*doc_full)->layout_stats();
    REQUIRE((inc_before && full_before));
    CHECK(inc_before->whole_layout_count == 1u);
    CHECK(inc_before->range_layout_count == 0u);

    // Apply the exact same edit to both; assert ZERO layouts during edit().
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
    CHECK(inc_after->range_layout_count == (expect_range ? 1u : 0u));
    CHECK(inc_after->whole_layout_count == (expect_range ? 1u : 2u));
    CHECK(full_after->range_layout_count == 0u);
    CHECK(full_after->whole_layout_count == 2u);

    check_layout_equal(*layout_inc, *layout_full);

    check_outputs(**doc_inc, **doc_full, {}, {}, all_formats);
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

    run_differential_check(
        "piano/SetPitch", open_piano, [](Document &doc) { return make_batch(SetPitch{.note = first_note_id_in_bar(doc, 2), .pitch = 67}); },
        true, true);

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

    const auto colored = [&]() {
        auto doc = open_piano();
        if (doc) CHECK(!refused((*doc)->edit(make_batch(SetProperty{first_note_id_in_bar(**doc, 18), "color", Color{30, 40, 50, 255}}))));
        return doc;
    };
    run_differential_check("piano/ResetProperty", colored,
                           [](Document &doc) { return make_batch(ResetProperty{first_note_id_in_bar(doc, 18), "color"}); });
    run_differential_check("piano/AddMark", open_piano, [](Document &) { return make_batch(add_mark(DynamicMark{"mf"}, onset(1, 22))); });
    run_differential_check("piano/AddSpanner", open_piano,
                           [](Document &) { return make_batch(AddSpanner{"HairPin", onset(0, 25), onset(3, 25), {}}); });
    run_differential_check("piano/AddLyrics", open_piano,
                           [](Document &) { return make_batch(AddLyrics{.at = onset(0, 28), .text = "one two"}); });
    run_differential_check("piano/EnterNotes", open_piano, [](Document &) { return make_batch(single(1, 69, 24)); });
    run_differential_check("piano/SetDuration", open_piano, [](Document &) { return make_batch(SetDuration{onset(0, 32), {1, 8}}); });
    run_differential_check(
        "piano/SetStyle", open_piano, [](Document &) { return make_batch(SetStyle{{}, "pageWidth", 10.0}); }, false, true);
    run_differential_check(
        "piano/SetLayoutBreak", open_piano, [](Document &) { return make_batch(SetLayoutBreak{MeasureIndex{8}, "page", true}); }, false);
    const auto mmrests = []() {
        auto doc = blank_pair();
        if (doc) CHECK(!refused((*doc)->edit(make_batch(SetStyle{{}, "createMultiMeasureRests", true}))));
        return doc;
    };
    run_differential_check("MMRest/EnterNotes", mmrests, [](Document &) { return make_batch(single(0, 67)); }, false);

    const auto shared_path = engrave::fs::join(engrave::test::source_root(), "engrave/tests/data/write470/shared_parts.source.mscx");
    const auto shared = [&]() { return engrave::test::core_env().engine->open(shared_path); };
    run_differential_check(
        "shared/SetProperty", shared,
        [](Document &doc) {
            CHECK(read_test::master_of(doc).has_shared_parts());
            return make_batch(SetProperty{first_note_id_in_bar(doc, 0), "color", Color{200, 30, 40, 255}});
        },
        false);

    const auto evening_path = engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/evening.musicxml");
    const auto open_evening = [&]() { return engrave::test::core_env().engine->open(evening_path); };
    run_differential_check("evening/SetPitch", open_evening,
                           [](Document &doc) { return make_batch(SetPitch{.note = first_note_id_in_bar(doc, 0), .pitch = 62}); });
    run_differential_check("evening/SetPropertyColor", open_evening, [](Document &doc) {
        return make_batch(SetProperty{first_note_id_in_bar(doc, 0), "color", engrave::Color{10, 90, 180, 255}});
    });
}

TEST("LayoutDifferential/LinkedExcerpt") {
    const auto xml = multi_page_piano_xml(48);
    auto inc = open_fixture(xml);
    auto full = open_fixture(xml);
    REQUIRE((inc && full));
    (*full)->set_incremental_layout(false);
    for (auto *doc : loia::Array{inc->get(), full->get()}) {
        REQUIRE(!refused(doc->edit(make_batch(GenerateExcerpts{loia::Vec<Ref>::of(PartIndex{0})}))));
        const ScoreSel part{doc->outline()->excerpts.front().id};
        REQUIRE(doc->layout());
        REQUIRE(doc->layout(part));
        REQUIRE(!refused(doc->edit(make_batch(SetPitch{.note = first_note_id_in_bar(*doc, 24), .pitch = 70}))));
    }
    const ScoreSel a{(*inc)->outline()->excerpts.front().id};
    const ScoreSel b{(*full)->outline()->excerpts.front().id};
    const auto lhs = (*inc)->layout(a);
    const auto rhs = (*full)->layout(b);
    REQUIRE((lhs && rhs));
    check_layout_equal(*lhs, *rhs);
    check_outputs(**inc, **full, a, b, true);
    check_outputs(**inc, **full, {}, {});
    CHECK((*inc)->layout_stats(a)->range_layout_count == 1u);
    CHECK((*full)->layout_stats(b)->whole_layout_count == 2u);
    CHECK((*inc)->layout_stats()->range_layout_count == 1u);

    // Clone both chord- and segment-anchored lines after both scores have
    // output. The new identities must leave existing layout borrowers intact.
    for (auto *doc : loia::Array{inc->get(), full->get()}) {
        REQUIRE(!refused(doc->edit(
            make_batch(AddSpanner{"Slur", onset(0, 18), onset(2, 18), {}}, AddSpanner{"HairPin", onset(0, 18), onset(3, 18), {}}))));
    }
    check_outputs(**inc, **full, a, b);
    check_outputs(**inc, **full, {}, {});
    CHECK((*inc)->layout_stats()->range_layout_count == 2u);

    // A master-only break must not add the master's dirty range to the part.
    const auto before = (*inc)->layout_stats(a);
    REQUIRE(before);
    REQUIRE(!refused((*inc)->edit(make_batch(SetLayoutBreak{MeasureIndex{3}, "line", true}))));
    REQUIRE((*inc)->layout(a));
    CHECK((*inc)->layout_stats(a)->range_layout_count == before->range_layout_count);
    CHECK((*inc)->layout_stats(a)->whole_layout_count == before->whole_layout_count);
}

TEST("LayoutDifferential/AdjacentLinesDoNotCrossTheEditedBar") {
    const auto xml = multi_page_piano_xml(48);
    const auto open = [&]() {
        auto doc = open_fixture(xml);
        if (doc) CHECK(!refused((*doc)->edit(make_batch(AddSpanner{"HairPin", onset(0, 1), onset(3, 1), {}}))));
        return doc;
    };
    run_differential_check("line at following downbeat", open,
                           [](Document &doc) { return make_batch(SetPitch{.note = first_note_id_in_bar(doc, 0), .pitch = 67}); });
}

TEST("LayoutDifferential/StructuralVersionsFollowSourceWrites") {
    auto doc = open_fixture(multi_page_piano_xml(12));
    REQUIRE(doc);
    auto &master = read_test::master_of(**doc);
    REQUIRE((*doc)->layout());
    const auto initial = master.layout_versions;
    const auto membership = master.measure_membership_version;
    REQUIRE(!refused((*doc)->edit(make_batch(SetPitch{.note = first_note_id_in_bar(**doc, 1), .pitch = 72}))));
    CHECK((master.layout_versions == initial));
    REQUIRE(!refused((*doc)->edit(make_batch(SetKeySig{MeasureIndex{2}, 2, loia::nullopt}))));
    CHECK(master.layout_versions.timeline_version > initial.timeline_version);
    CHECK(master.layout_versions.mmrest_version > initial.mmrest_version);
    LockSystems lock;
    lock.mode = LockSystems::Mode::EXPLICIT;
    lock.groups.push_back({MeasureIndex{4}, MeasureIndex{5}});
    REQUIRE(!refused((*doc)->edit(make_batch(loia::move(lock)))));
    CHECK(master.layout_versions.lock_version > initial.lock_version);
    CHECK(master.measure_membership_version == membership);
    REQUIRE(!refused((*doc)->edit(make_batch(InsertMeasures{.count = 1}))));
    CHECK(master.measure_membership_version > membership);
    CHECK(master.layout_versions.structure_version > initial.structure_version);
    REQUIRE((*doc)->layout());
    CHECK((*doc)->layout_stats()->whole_layout_count == 2u);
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

    // 2. Structural publication requires full layout. An aborted pitch change preserves it.
    {
        auto doc = open_fixture(multi_page_piano_xml(8));
        REQUIRE(doc);
        REQUIRE((*doc)->render({.format = RenderFormat::SVG}));

        // Structural edit -> full layout.
        auto ins = (*doc)->edit(make_batch(InsertMeasures{.count = 1}), EditOptions{});
        REQUIRE(!refused(ins));
        REQUIRE((*doc)->page_count());
        auto stats = (*doc)->layout_stats();
        REQUIRE(stats);
        CHECK(stats->whole_layout_count == 2u);
        CHECK(stats->range_layout_count == 0u);

        // The failed atomic batch leaves the last committed geometry current.
        auto rolled = (*doc)->edit(
            make_batch(SetPitch{.note = first_note_id_in_bar(**doc, 0), .pitch = 69}, RemoveMeasures{MeasureIndex{99}, MeasureIndex{99}}),
            EditOptions{.mode = EditMode::Atomic});
        REQUIRE(rolled);
        REQUIRE(rolled->rejection);
        REQUIRE((*doc)->page_count());
        stats = (*doc)->layout_stats();
        REQUIRE(stats);
        CHECK(stats->whole_layout_count == 2u);
        CHECK(stats->range_layout_count == 0u);
    }
}

TEST("LayoutDifferential/CrossSystemMelismaMatchesFullLayout") {
    loia::String xml = R"(<museScore version="5.00"><Score><Division>480</Division>
<Style><createMultiMeasureRests>0</createMultiMeasureRests></Style>
<Part id="1"><Staff/><trackName>Voice</trackName><Instrument id="voice"/></Part>
<Staff id="1">)";
    for (int i = 0; i < 12; ++i) {
        xml += "<Measure><voice>";
        if (i == 0) xml += "<TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>";
        xml += "<Chord><durationType>whole</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>";
        xml += "</voice>";
        if (i + 1 < 12) xml += "<LayoutBreak><subtype>line</subtype></LayoutBreak>";
        xml += "</Measure>";
    }
    xml += "</Staff></Score></museScore>";

    run_differential_check(
        "cross-system melisma", [&]() { return open_fixture(xml); },
        [](Document &) {
            AddText op;
            op.at = RelativePosition{MeasureIndex{0}, 0, 0, {0, 1}};
            op.style = "lyrics_odd";
            op.text = "ah";
            op.lyric = LyricOptions{.melisma = Fraction{10, 1}};
            return make_batch(loia::move(op));
        },
        /*expect_range=*/false);
}

TEST("LayoutDifferential/MasterMetadataInvalidatesInheritedExcerptFooter") {
    const loia::String xml = R"(<museScore version="5.00"><Score><Division>480</Division>
<metaTag name="copyright">Old Copyright</metaTag>
<Part id="1"><Staff/><trackName>Violin</trackName><Instrument id="violin"/></Part>
<Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>whole</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord></voice></Measure></Staff></Score></museScore>)";
    auto inc = open_fixture(xml);
    auto full = open_fixture(xml);
    REQUIRE((inc && full));
    (*full)->set_incremental_layout(false);

    const auto make_part = [](Document &doc) -> ScoreSel {
        auto &master = read_test::master_of(doc);
        auto parts = loia::Vec<Ref>::of(Ref{from_engine(master.parts()[0]->eid())});
        CHECK(!refused(doc.edit(Batch{loia::Vec<Op>::of(Op{GenerateExcerpts{loia::move(parts)}})})));
        return ScoreSel{from_engine(master.excerpts()[0]->excerpt_score()->eid())};
    };
    const auto ex_inc = make_part(**inc);
    const auto ex_full = make_part(**full);

    REQUIRE((*inc)->render({.score = ex_inc, .format = RenderFormat::SVG}));
    REQUIRE((*full)->render({.score = ex_full, .format = RenderFormat::SVG}));

    SetScoreInfo clear_copy;
    clear_copy.copyright = loia::String("");
    REQUIRE(!refused((*inc)->edit(make_batch(clear_copy))));
    REQUIRE(!refused((*full)->edit(make_batch(clear_copy))));

    check_outputs(**inc, **full, ex_inc, ex_full);
}

TEST("LayoutDifferential/DirectStructuralWriteInvalidatesCachedLayout") {
    auto doc = open_fixture(multi_page_piano_xml(2));
    REQUIRE(doc);
    const auto before = (*doc)->page_count();
    REQUIRE(before);
    CHECK(*before == 1u);

    auto &master = read_test::master_of(**doc);
    master.first_measure()->set_page_break(true);

    const auto after = (*doc)->page_count();
    REQUIRE(after);
    CHECK(*after == 2u);
}
