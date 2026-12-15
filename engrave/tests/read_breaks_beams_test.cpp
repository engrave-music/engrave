#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.test_core;

using namespace read_test;

TEST("Read/LayoutBreakReplacementAndImportConflicts") {
    using namespace engrave::score;
    using enum LayoutBreakType;

    // Conflicting breaks on import resolve in incoming order; only page+section coexist.
    struct ImportCase {
        loia::Vec<loia::StrView> incoming;
        loia::Vec<LayoutBreakType> expected;
    };

    const auto import_cases = loia::Vec<ImportCase>::of(
        ImportCase{loia::Vec<loia::StrView>::of("line", "page"), loia::Vec<LayoutBreakType>::of(PAGE)},
        ImportCase{loia::Vec<loia::StrView>::of("page", "line"), loia::Vec<LayoutBreakType>::of(LINE)},
        ImportCase{loia::Vec<loia::StrView>::of("page", "section"), loia::Vec<LayoutBreakType>::of(PAGE, SECTION)},
        ImportCase{loia::Vec<loia::StrView>::of("section", "page"), loia::Vec<LayoutBreakType>::of(SECTION, PAGE)},
        ImportCase{loia::Vec<loia::StrView>::of("line", "page", "section"), loia::Vec<LayoutBreakType>::of(PAGE, SECTION)},
        ImportCase{loia::Vec<loia::StrView>::of("page", "section", "nobreak"), loia::Vec<LayoutBreakType>::of(NOBREAK)});
    for (const auto &spec : import_cases) {
        loia::String breaks;
        for (const auto &type : spec.incoming) breaks += s18_break_xml(type);
        INFO("{}", breaks);
        auto opened = g_engine->open(as_bytes(s18_break_fixture(breaks)));
        REQUIRE(opened);
        expect_s18_breaks(master_of(**opened).first_measure(), spec.expected);
    }

    // Duplicate break subtypes keep the later incoming element.
    {
        auto xml = s18_break_fixture("<LayoutBreak><eid>A_A</eid><subtype>page</subtype></LayoutBreak>"
                                     "<LayoutBreak><eid>B_B</eid><subtype>page</subtype></LayoutBreak>");
        auto opened = g_engine->open(as_bytes(xml));
        REQUIRE(opened);
        auto *measure = master_of(**opened).first_measure();
        REQUIRE(measure->el().size() == 1u);
        CHECK(measure->el().front()->eid().to_string() == "B_B");
        expect_s18_breaks(measure, {PAGE});
    }

    // SetLayoutBreak replaces conflicting breaks, updates repeat traversal, and toggles off cleanly.
    {
        auto opened = g_engine->open(as_bytes(s18_break_fixture(s18_break_xml("section") + s18_break_xml("page"))));
        REQUIRE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *measure = master.first_measure();
        const auto measure_id = engrave::from_engine(measure->eid());
        master.update_repeat_list(false);
        CHECK(master.repeat_list(true).ticks() == 1440);

        REQUIRE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetLayoutBreak{measure_id, "nobreak", true})}));
        expect_s18_breaks(measure, {NOBREAK});
        master.update_repeat_list(false);
        CHECK(master.repeat_list(true).ticks() == 1920);

        REQUIRE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetLayoutBreak{measure_id, "section", true})}));
        REQUIRE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetLayoutBreak{measure_id, "page", true})}));
        expect_s18_breaks(measure, {SECTION, PAGE});
        master.update_repeat_list(false);
        CHECK(master.repeat_list(true).ticks() == 1440);

        REQUIRE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetLayoutBreak{measure_id, "page", false})}));
        expect_s18_breaks(measure, {SECTION});
        REQUIRE(document.render({.format = engrave::RenderFormat::SVG}));
    }

    // Editing LAYOUT_BREAK removes conflicting siblings while preserving batch preflight/prefix semantics.
    {
        auto opened = g_engine->open(as_bytes(s18_break_fixture(s18_break_xml("section") + s18_break_xml("page"))));
        REQUIRE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *measure = master.first_measure();
        const auto section_id = engrave::from_engine(measure->section_break_element()->eid());
        const auto page_id = engrave::from_engine(measure->el().back()->eid());

        const auto preflight =
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{page_id, "LAYOUT_BREAK", engrave::Enum{"line"}},
                                                      engrave::SetProperty{section_id, "unknown-property", loia::i64{1}})});
        REQUIRE(!preflight);
        CHECK(!preflight.error().poisoned);
        expect_s18_breaks(measure, {SECTION, PAGE});

        const auto prefix = document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{page_id, "LAYOUT_BREAK", engrave::Enum{"line"}}, engrave::Remove{section_id})},
            engrave::EditOptions{.mode = engrave::EditMode::Prefix});
        REQUIRE(prefix);
        REQUIRE(prefix->rejection);
        CHECK(prefix->applied == 1u);
        CHECK(prefix->rejection->op_index == 1u);
        CHECK(!prefix->rejection->error.poisoned);
        expect_s18_breaks(measure, {LINE});
        CHECK(!engrave::resolve(master, section_id));
    }
}

TEST("Read/ExcerptLayoutBreaksStayIndependentFromMaster") {
    using namespace engrave::score;
    using enum LayoutBreakType;

    // Independent excerpt page break survives master break replacement, section toggle, checkpoint, and MSCX roundtrip.
    {
        auto opened = g_engine->open(as_bytes(s18_break_fixture(s18_break_xml("section") + s18_break_xml("page"))));
        REQUIRE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        REQUIRE(document.edit({loia::Vec<engrave::Op>::of(
            engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
        auto *part = master.excerpts().front()->excerpt_score();
        auto *excerpt_section = part->first_measure()->section_break_element();
        REQUIRE(excerpt_section != nullptr);
        const auto excerpt_break_id = engrave::from_engine(excerpt_section->eid());
        const auto master_measure_id = engrave::from_engine(master.first_measure()->eid());

        REQUIRE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{excerpt_break_id, "LAYOUT_BREAK", engrave::Enum{"page"}})}));
        expect_s18_breaks(master.first_measure(), {SECTION, PAGE});
        expect_s18_breaks(part->first_measure(), {PAGE});

        REQUIRE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetLayoutBreak{master_measure_id, "line", true})}));
        const auto check = [&](engrave::Document &doc) {
            auto &score = master_of(doc);
            expect_s18_breaks(score.first_measure(), {LINE});
            REQUIRE(score.excerpts().size() == 1u);
            auto *measure = score.excerpts().front()->excerpt_score()->first_measure();
            expect_s18_breaks(measure, {PAGE});
            CHECK(engrave::from_engine(measure->el().front()->eid()) == excerpt_break_id);
        };
        check(document);
        REQUIRE(document.checkpoint("independent excerpt"));
        REQUIRE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetLayoutBreak{master_measure_id, "section", true})}));
        REQUIRE(document.restore_checkpoint("independent excerpt"));
        check(document);
        const auto saved = document.export_score({.format = engrave::Format::MSCX});
        REQUIRE(saved);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        REQUIRE(reopened);
        check(**reopened);
        REQUIRE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
    }

    // Adding a section break on master displaces a conflicting excerpt line break but keeps a coexisting page break.
    for (const loia::StrView type : {loia::StrView("line"), loia::StrView("page")}) {
        INFO("{}", type);
        auto opened = g_engine->open(as_bytes(s18_break_fixture("")));
        REQUIRE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        REQUIRE(document.edit({loia::Vec<engrave::Op>::of(
            engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
        auto *part = master.excerpts().front()->excerpt_score();
        REQUIRE(document.edit({loia::Vec<engrave::Op>::of(
            engrave::SetLayoutBreak{engrave::from_engine(part->first_measure()->eid()), loia::String(type), true})}));
        REQUIRE(document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetLayoutBreak{engrave::from_engine(master.first_measure()->eid()), "section", true})}));
        expect_s18_breaks(master.first_measure(), {SECTION});
        if (type == "page")
            expect_s18_breaks(part->first_measure(), {PAGE, SECTION});
        else
            expect_s18_breaks(part->first_measure(), {SECTION});
    }
}

TEST("Read/AuthoredAndAutomaticBeamGrouping") {
    using namespace engrave::score;

    // Automatic beams stay out of source queries/handles and update across BeamMode regrouping.
    {
        auto xml = legacy_segment_fixture("");
        replace_all(xml, "<durationType>half</durationType>", "<durationType>eighth</durationType>");
        replace_first(xml, "<durationType>eighth</durationType>", "<durationType>16th</durationType>");
        auto opened = g_engine->open(as_bytes(xml));
        REQUIRE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *first = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
        auto *second = to_chord(first->segment()->next(SegmentType::CHORD_REST)->element(0));
        REQUIRE(document.page_count());
        REQUIRE(first->beam() != nullptr);
        CHECK(first->beam() == second->beam());
        CHECK(!engrave::takes_id(*first->beam()));
        const auto beams = document.query({.types = loia::Vec<loia::String>::of("Beam")});
        REQUIRE(beams);
        CHECK(beams->elements.empty());

        REQUIRE(document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(second->eid()), "BeamMode", engrave::Enum{"no"}})}));
        REQUIRE(document.page_count());
        CHECK(first->beam() == nullptr);
        CHECK(second->beam() == nullptr);
    }

    // Authored beam fragment geometry and stem direction survive regrouping and MSCX roundtrip.
    {
        auto xml = legacy_segment_fixture("");
        replace_all(xml, "<durationType>half</durationType>", "<durationType>eighth</durationType>");
        insert_before(xml, "<Chord>", "<Beam><eid>F_F</eid><Fragment><y1>1.25</y1><y2>2.5</y2></Fragment></Beam>");
        auto opened = g_engine->open(as_bytes(xml));
        REQUIRE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *first = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
        auto *second = to_chord(first->segment()->next(SegmentType::CHORD_REST)->element(0));
        auto *authored = first->authored_beam();
        REQUIRE(authored != nullptr);
        const auto beam_id = engrave::from_engine(authored->eid());

        REQUIRE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{beam_id, "BEAM_POS", engrave::Point{5.25, 6.75}},
                                                          engrave::SetProperty{beam_id, "noSlope", true},
                                                          engrave::SetProperty{beam_id, "StemDirection", engrave::Enum{"down"}})}));
        REQUIRE(document.page_count());
        REQUIRE(!authored->beam_fragments().empty());
        CHECK_NEAR(authored->beam_fragments().front()->py1[0] / authored->spatium(), 6.0, 1e-9);
        CHECK_NEAR(authored->beam_fragments().front()->py2[0] / authored->spatium(), 6.0, 1e-9);
        CHECK(first->stem_direction() == DirectionV::DOWN);
        CHECK(second->stem_direction() == DirectionV::DOWN);

        REQUIRE(document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(second->eid()), "BeamMode", engrave::Enum{"no"}})}));
        REQUIRE(document.page_count());
        CHECK(first->beam() == nullptr);
        const auto saved = document.export_score({.format = engrave::Format::MSCX});
        REQUIRE(saved);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        REQUIRE(reopened);
        const auto restored = engrave::resolve(master_of(**reopened), engrave::from_engine(second->eid()));
        REQUIRE(restored);
        CHECK(to_chord(restored->object)->stem_direction() == DirectionV::DOWN);
    }
}

TEST("Read/GraceBeamsCrossStaffBoundariesAndSemanticArticulations") {
    using namespace engrave::score;

    // Cross-staff grace beam validates crossStaffMove and respects BeamMode boundaries.
    {
        auto opened = g_engine->open(as_bytes(cross_staff_grace_beam_fixture(false, 1)));
        REQUIRE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *main = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
        const auto graces = main->grace_notes_before();
        REQUIRE(graces.size() == 3u);
        auto *beam = graces[1]->authored_beam();
        REQUIRE(beam != nullptr);
        const auto beam_id = engrave::from_engine(beam->eid());

        REQUIRE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{beam_id, "crossStaffMove", loia::i64{-1}},
                                                          engrave::SetProperty{beam_id, "StemDirection", engrave::Enum{"down"}})}));
        CHECK(beam->cross_staff_move() == -1);
        CHECK(beam->direction() == DirectionV::AUTO);
        for (auto *g : graces) CHECK(g->stem_direction() == DirectionV::AUTO);

        REQUIRE(document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(graces[1]->eid()), "BeamMode", engrave::Enum{"begin"}},
                                        engrave::SetProperty{beam_id, "crossStaffMove", loia::i64{0}},
                                        engrave::SetProperty{beam_id, "StemDirection", engrave::Enum{"down"}})}));
        CHECK(beam->cross_staff_move() == 0);
        CHECK(graces[0]->stem_direction() == DirectionV::AUTO);
        CHECK(graces[1]->stem_direction() == DirectionV::DOWN);
        CHECK(graces[2]->stem_direction() == DirectionV::DOWN);
        REQUIRE(document.render({.format = engrave::RenderFormat::SVG}));
    }

    // Rest anchor only joins an authored beam when BeamMode permits it.
    {
        auto xml = legacy_segment_fixture("");
        replace_all(xml, "<durationType>half</durationType>", "<durationType>eighth</durationType>");
        insert_before(xml, "<Chord>",
                      "<Beam><eid>F_F</eid></Beam><Rest><durationType>quarter</durationType><BeamMode>begin</BeamMode></Rest>");
        auto opened = g_engine->open(as_bytes(xml));
        REQUIRE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *rest = to_rest(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
        auto *first = to_chord(rest->segment()->next(SegmentType::CHORD_REST)->element(0));
        REQUIRE(document.page_count());
        REQUIRE(rest->beam() != nullptr);
        CHECK(first->beam() == rest->beam());
        REQUIRE(document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(rest->eid()), "BeamMode", engrave::Enum{"no"}})}));
        REQUIRE(document.page_count());
        CHECK(rest->beam() == nullptr);
        CHECK(first->beam() != nullptr);
    }

    // Semantic dump distinguishes text, tapping, and normalized symbol articulations.
    const loia::Pair<loia::StrView, loia::StrView> artics[] = {
        {"<Articulation><subtype>Slap</subtype></Articulation>", "Slap"},
        {"<Tapping><hand>left</hand></Tapping>", "tapping:left"},
        {"<Tapping><hand>right</hand></Tapping>", "tapping:right"},
        {"<Articulation><subtype>articStaccatoBelow</subtype></Articulation>", "articStaccatoAbove"},
    };
    for (const auto &[element, expected] : artics) {
        INFO("{}", expected);
        auto xml = legacy_segment_fixture("");
        insert_before(xml, "</Chord>", element);
        auto opened = g_engine->open(as_bytes(xml));
        REQUIRE(opened);
        const auto dump = engrave::runtime::semantic_dump(&master_of(**opened));
        const auto &articulations = engrave::runtime::json_at(engrave::runtime::json_at(dump, "events")[0][0][0], "articulations");
        REQUIRE(articulations.size() == 1u);
        CHECK((engrave::runtime::json_as<loia::String>(articulations[0])) == expected);
    }
}
