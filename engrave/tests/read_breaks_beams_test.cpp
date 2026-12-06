#include "read_test_fixture.h"

using namespace read_test;

TEST(Read, LayoutBreakReplacementAndImportConflicts) {
    using namespace mu::engraving;
    using enum LayoutBreakType;

    // Conflicting breaks on import resolve in incoming order; only page+section coexist.
    struct ImportCase {
        std::vector<std::string> incoming;
        std::vector<LayoutBreakType> expected;
    };

    const std::array<ImportCase, 6> import_cases{{
        {{"line", "page"}, {PAGE}},
        {{"page", "line"}, {LINE}},
        {{"page", "section"}, {PAGE, SECTION}},
        {{"section", "page"}, {SECTION, PAGE}},
        {{"line", "page", "section"}, {PAGE, SECTION}},
        {{"page", "section", "nobreak"}, {NOBREAK}},
    }};
    for (const auto &spec : import_cases) {
        std::string breaks;
        for (const auto &type : spec.incoming) breaks += s18_break_xml(type);
        SCOPED_TRACE(breaks);
        auto opened = g_engine->open(as_bytes(s18_break_fixture(breaks)));
        ASSERT_TRUE(opened);
        expect_s18_breaks(master_of(**opened).first_measure(), spec.expected);
    }

    // Duplicate break subtypes keep the later incoming element.
    {
        auto xml = s18_break_fixture("<LayoutBreak><eid>A_A</eid><subtype>page</subtype></LayoutBreak>"
                                     "<LayoutBreak><eid>B_B</eid><subtype>page</subtype></LayoutBreak>");
        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened);
        auto *measure = master_of(**opened).first_measure();
        ASSERT_EQ(measure->el().size(), 1u);
        EXPECT_EQ(measure->el().front()->eid().to_string(), "B_B");
        expect_s18_breaks(measure, {PAGE});
    }

    // SetLayoutBreak replaces conflicting breaks, updates repeat traversal, and toggles off cleanly.
    {
        auto opened = g_engine->open(as_bytes(s18_break_fixture(s18_break_xml("section") + s18_break_xml("page"))));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *measure = master.first_measure();
        const auto measure_id = engrave::from_engine(measure->eid());
        master.update_repeat_list(false);
        EXPECT_EQ(master.repeat_list(true).ticks(), 1440);

        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetLayoutBreak{measure_id, "nobreak", true})}));
        expect_s18_breaks(measure, {NOBREAK});
        master.update_repeat_list(false);
        EXPECT_EQ(master.repeat_list(true).ticks(), 1920);

        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetLayoutBreak{measure_id, "section", true})}));
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetLayoutBreak{measure_id, "page", true})}));
        expect_s18_breaks(measure, {SECTION, PAGE});
        master.update_repeat_list(false);
        EXPECT_EQ(master.repeat_list(true).ticks(), 1440);

        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetLayoutBreak{measure_id, "page", false})}));
        expect_s18_breaks(measure, {SECTION});
        ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    }

    // Editing LAYOUT_BREAK removes conflicting siblings while preserving batch preflight/prefix semantics.
    {
        auto opened = g_engine->open(as_bytes(s18_break_fixture(s18_break_xml("section") + s18_break_xml("page"))));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *measure = master.first_measure();
        const auto section_id = engrave::from_engine(measure->section_break_element()->eid());
        const auto page_id = engrave::from_engine(measure->el().back()->eid());

        const auto preflight =
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{page_id, "LAYOUT_BREAK", engrave::Enum{"line"}},
                                                      engrave::SetProperty{section_id, "unknown-property", int64_t{1}})});
        ASSERT_FALSE(preflight);
        EXPECT_FALSE(preflight.error().poisoned);
        expect_s18_breaks(measure, {SECTION, PAGE});

        const auto prefix = document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{page_id, "LAYOUT_BREAK", engrave::Enum{"line"}},
                                                                      engrave::Remove{section_id})});
        ASSERT_TRUE(prefix);
        ASSERT_TRUE(prefix->rejection);
        EXPECT_EQ(prefix->applied, 1u);
        EXPECT_EQ(prefix->rejection->op_index, 1u);
        EXPECT_FALSE(prefix->rejection->error.poisoned);
        expect_s18_breaks(measure, {LINE});
        EXPECT_FALSE(engrave::resolve(master, section_id));
    }
}

TEST(Read, ExcerptLayoutBreaksStayIndependentFromMaster) {
    using namespace mu::engraving;
    using enum LayoutBreakType;

    // Independent excerpt page break survives master break replacement, section toggle, checkpoint, and MSCX roundtrip.
    {
        auto opened = g_engine->open(as_bytes(s18_break_fixture(s18_break_xml("section") + s18_break_xml("page"))));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
            engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
        auto *part = master.excerpts().front()->excerpt_score();
        auto *excerpt_section = part->first_measure()->section_break_element();
        ASSERT_NE(excerpt_section, nullptr);
        const auto excerpt_break_id = engrave::from_engine(excerpt_section->eid());
        const auto master_measure_id = engrave::from_engine(master.first_measure()->eid());

        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{excerpt_break_id, "LAYOUT_BREAK", engrave::Enum{"page"}})}));
        expect_s18_breaks(master.first_measure(), {SECTION, PAGE});
        expect_s18_breaks(part->first_measure(), {PAGE});

        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetLayoutBreak{master_measure_id, "line", true})}));
        const auto check = [&](engrave::Document &doc) {
            auto &score = master_of(doc);
            expect_s18_breaks(score.first_measure(), {LINE});
            ASSERT_EQ(score.excerpts().size(), 1u);
            auto *measure = score.excerpts().front()->excerpt_score()->first_measure();
            expect_s18_breaks(measure, {PAGE});
            EXPECT_EQ(engrave::from_engine(measure->el().front()->eid()), excerpt_break_id);
        };
        check(document);
        ASSERT_TRUE(document.checkpoint("independent excerpt"));
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetLayoutBreak{master_measure_id, "section", true})}));
        ASSERT_TRUE(document.restore_checkpoint("independent excerpt"));
        check(document);
        const auto saved = document.export_score({.format = engrave::Format::MSCX});
        ASSERT_TRUE(saved);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        ASSERT_TRUE(reopened);
        check(**reopened);
        ASSERT_TRUE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
    }

    // Adding a section break on master displaces a conflicting excerpt line break but keeps a coexisting page break.
    for (const std::string type : {"line", "page"}) {
        SCOPED_TRACE(type);
        auto opened = g_engine->open(as_bytes(s18_break_fixture("")));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
            engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
        auto *part = master.excerpts().front()->excerpt_score();
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
            engrave::SetLayoutBreak{engrave::from_engine(part->first_measure()->eid()), loia::String(type), true})}));
        ASSERT_TRUE(document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetLayoutBreak{engrave::from_engine(master.first_measure()->eid()), "section", true})}));
        expect_s18_breaks(master.first_measure(), {SECTION});
        if (type == "page")
            expect_s18_breaks(part->first_measure(), {PAGE, SECTION});
        else
            expect_s18_breaks(part->first_measure(), {SECTION});
    }
}

TEST(Read, AuthoredAndAutomaticBeamGrouping) {
    using namespace mu::engraving;

    // Automatic beams stay out of source queries/handles and update across BeamMode regrouping.
    {
        auto xml = legacy_segment_fixture("");
        for (size_t at; (at = xml.find("<durationType>half</durationType>")) != std::string::npos;)
            xml.replace(at, 33, "<durationType>eighth</durationType>");
        xml.replace(xml.find("<durationType>eighth</durationType>"), 35, "<durationType>16th</durationType>");
        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *first = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
        auto *second = to_chord(first->segment()->next(SegmentType::CHORD_REST)->element(0));
        ASSERT_TRUE(document.page_count());
        ASSERT_NE(first->beam(), nullptr);
        EXPECT_EQ(first->beam(), second->beam());
        EXPECT_FALSE(engrave::takes_id(*first->beam()));
        const auto beams = document.query({.types = loia::Vec<loia::String>::of("Beam")});
        ASSERT_TRUE(beams);
        EXPECT_TRUE(beams->elements.empty());

        ASSERT_TRUE(document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(second->eid()), "BeamMode", engrave::Enum{"no"}})}));
        ASSERT_TRUE(document.page_count());
        EXPECT_EQ(first->beam(), nullptr);
        EXPECT_EQ(second->beam(), nullptr);
    }

    // Authored beam fragment geometry and stem direction survive regrouping and MSCX roundtrip.
    {
        auto xml = legacy_segment_fixture("");
        for (size_t at; (at = xml.find("<durationType>half</durationType>")) != std::string::npos;)
            xml.replace(at, 33, "<durationType>eighth</durationType>");
        xml.insert(xml.find("<Chord>"), "<Beam><eid>F_F</eid><Fragment><y1>1.25</y1><y2>2.5</y2></Fragment></Beam>");
        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *first = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
        auto *second = to_chord(first->segment()->next(SegmentType::CHORD_REST)->element(0));
        auto *authored = first->authored_beam();
        ASSERT_NE(authored, nullptr);
        const auto beam_id = engrave::from_engine(authored->eid());

        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{beam_id, "BEAM_POS", engrave::Point{5.25, 6.75}},
                                                              engrave::SetProperty{beam_id, "noSlope", true},
                                                              engrave::SetProperty{beam_id, "StemDirection", engrave::Enum{"down"}})}));
        ASSERT_TRUE(document.page_count());
        ASSERT_FALSE(authored->beam_fragments().empty());
        EXPECT_DOUBLE_EQ(authored->beam_fragments().front()->py1[0] / authored->spatium(), 6.0);
        EXPECT_DOUBLE_EQ(authored->beam_fragments().front()->py2[0] / authored->spatium(), 6.0);
        EXPECT_EQ(first->stem_direction(), DirectionV::DOWN);
        EXPECT_EQ(second->stem_direction(), DirectionV::DOWN);

        ASSERT_TRUE(document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(second->eid()), "BeamMode", engrave::Enum{"no"}})}));
        ASSERT_TRUE(document.page_count());
        EXPECT_EQ(first->beam(), nullptr);
        const auto saved = document.export_score({.format = engrave::Format::MSCX});
        ASSERT_TRUE(saved);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        ASSERT_TRUE(reopened);
        const auto restored = engrave::resolve(master_of(**reopened), engrave::from_engine(second->eid()));
        ASSERT_TRUE(restored);
        EXPECT_EQ(to_chord(restored->object)->stem_direction(), DirectionV::DOWN);
    }
}

TEST(Read, GraceBeamsCrossStaffBoundariesAndSemanticArticulations) {
    using namespace mu::engraving;

    // Cross-staff grace beam validates crossStaffMove and respects BeamMode boundaries.
    {
        auto opened = g_engine->open(as_bytes(cross_staff_grace_beam_fixture(false, 1)));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *main = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
        const auto graces = main->grace_notes_before();
        ASSERT_EQ(graces.size(), 3u);
        auto *beam = graces[1]->authored_beam();
        ASSERT_NE(beam, nullptr);
        const auto beam_id = engrave::from_engine(beam->eid());

        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{beam_id, "crossStaffMove", int64_t{-1}},
                                                              engrave::SetProperty{beam_id, "StemDirection", engrave::Enum{"down"}})}));
        EXPECT_EQ(beam->cross_staff_move(), -1);
        EXPECT_EQ(beam->direction(), DirectionV::AUTO);
        for (auto *g : graces) EXPECT_EQ(g->stem_direction(), DirectionV::AUTO);

        ASSERT_TRUE(document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(graces[1]->eid()), "BeamMode", engrave::Enum{"begin"}},
                                        engrave::SetProperty{beam_id, "crossStaffMove", int64_t{0}},
                                        engrave::SetProperty{beam_id, "StemDirection", engrave::Enum{"down"}})}));
        EXPECT_EQ(beam->cross_staff_move(), 0);
        EXPECT_EQ(graces[0]->stem_direction(), DirectionV::AUTO);
        EXPECT_EQ(graces[1]->stem_direction(), DirectionV::DOWN);
        EXPECT_EQ(graces[2]->stem_direction(), DirectionV::DOWN);
        ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    }

    // Rest anchor only joins an authored beam when BeamMode permits it.
    {
        auto xml = legacy_segment_fixture("");
        for (size_t at; (at = xml.find("<durationType>half</durationType>")) != std::string::npos;)
            xml.replace(at, 33, "<durationType>eighth</durationType>");
        xml.insert(xml.find("<Chord>"),
                   "<Beam><eid>F_F</eid></Beam><Rest><durationType>quarter</durationType><BeamMode>begin</BeamMode></Rest>");
        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *rest = to_rest(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
        auto *first = to_chord(rest->segment()->next(SegmentType::CHORD_REST)->element(0));
        ASSERT_TRUE(document.page_count());
        ASSERT_NE(rest->beam(), nullptr);
        EXPECT_EQ(first->beam(), rest->beam());
        ASSERT_TRUE(document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(rest->eid()), "BeamMode", engrave::Enum{"no"}})}));
        ASSERT_TRUE(document.page_count());
        EXPECT_EQ(rest->beam(), nullptr);
        EXPECT_NE(first->beam(), nullptr);
    }

    // Semantic dump distinguishes text, tapping, and normalized symbol articulations.
    const std::array<std::pair<std::string_view, std::string_view>, 4> artics{{
        {"<Articulation><subtype>Slap</subtype></Articulation>", "Slap"},
        {"<Tapping><hand>left</hand></Tapping>", "tapping:left"},
        {"<Tapping><hand>right</hand></Tapping>", "tapping:right"},
        {"<Articulation><subtype>articStaccatoBelow</subtype></Articulation>", "articStaccatoAbove"},
    }};
    for (const auto &[element, expected] : artics) {
        SCOPED_TRACE(expected);
        auto xml = legacy_segment_fixture("");
        xml.insert(xml.find("</Chord>"), element);
        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened);
        const auto dump = music::semantic_dump(&master_of(**opened));
        const auto &articulations = music::json_at(music::json_at(dump, "events")[0][0][0], "articulations");
        ASSERT_EQ(articulations.size(), 1u);
        EXPECT_EQ(music::json_as<loia::String>(articulations[0]), loia::StrView(expected.data(), expected.size()));
    }
}
