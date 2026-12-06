#include "read_test_fixture.h"

using namespace read_test;

TEST(Read, S16RemovingDuplicatePageBreakPreservesFollowingRepeat) {
    using namespace mu::engraving;
    for (bool remove_all : {false, true}) {
        for (bool warm : {false, true}) {
            SCOPED_TRACE(remove_all);
            SCOPED_TRACE(warm);
            auto xml = legacy_segment_fixture("");
            xml.insert(xml.find("</voice>"), "<BarLine><subtype>double</subtype></BarLine>");
            const std::string ending = "</voice></Measure></Staff>";
            xml.replace(xml.find(ending), ending.size(),
                        "</voice><LayoutBreak><subtype>section</subtype></LayoutBreak>"
                        "<LayoutBreak><subtype>page</subtype></LayoutBreak></Measure>"
                        "<Measure><startRepeat/><voice><Rest><durationType>whole</durationType></Rest></voice></Measure></Staff>");
            auto opened = g_engine->open(as_bytes(xml));
            ASSERT_TRUE(opened);
            auto &document = **opened;
            auto &master = master_of(document);
            auto *measure = master.first_measure();
            auto *bar = measure->end_bar_line();
            ASSERT_NE(bar, nullptr);
            ASSERT_TRUE(measure->section_break());
            ASSERT_TRUE(measure->page_break());
            auto *section = measure->section_break_element();
            ASSERT_NE(section, nullptr);
            LayoutBreak *page = nullptr;
            for (auto *item : measure->el())
                if (item->is_layout_break() && to_layout_break(item)->is_page_break()) page = to_layout_break(item);
            ASSERT_NE(page, nullptr);
            const auto section_id = engrave::from_engine(section->eid());
            const auto page_id = engrave::from_engine(page->eid());
            if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
            const auto layouts = layout_count(master);
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::Remove{section_id})}));
            EXPECT_FALSE(measure->section_break());
            EXPECT_TRUE(measure->page_break());
            if (remove_all) ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::Remove{page_id})}));
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                engrave::SetProperty{engrave::from_engine(bar->eid()), "BARLINE_TYPE", engrave::Enum{"end"}})}));
            EXPECT_EQ(measure->next_measure()->repeat_start(), !remove_all);
            EXPECT_EQ(measure->page_break(), !remove_all);
            EXPECT_EQ(layout_count(master), layouts);
        }
    }
}

TEST(Read, S16RestAnchorUsesEffectiveBeamMode) {
    using namespace mu::engraving;
    for (const std::string mode : {"auto", "no", "begin", "mid"}) {
        for (bool warm : {false, true}) {
            SCOPED_TRACE(mode);
            SCOPED_TRACE(warm);
            auto xml = legacy_segment_fixture("");
            for (size_t at; (at = xml.find("<durationType>half</durationType>")) != std::string::npos;)
                xml.replace(at, 33, "<durationType>eighth</durationType>");
            xml.insert(xml.find("<Chord>"), "<Beam><eid>F_F</eid></Beam><Rest><durationType>quarter</durationType>"
                                            "<BeamMode>begin</BeamMode></Rest>");
            auto opened = g_engine->open(as_bytes(xml));
            ASSERT_TRUE(opened);
            auto &document = **opened;
            auto &master = master_of(document);
            auto *rest = to_rest(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
            auto *first = to_chord(rest->segment()->next(SegmentType::CHORD_REST)->element(0));
            auto *second = to_chord(first->segment()->next(SegmentType::CHORD_REST)->element(0));
            auto *beam = rest->authored_beam();
            ASSERT_NE(beam, nullptr);
            if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
            const auto layouts = layout_count(master);
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                engrave::SetProperty{engrave::from_engine(rest->eid()), "BeamMode", engrave::Enum{loia::String(mode)}})}));
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                engrave::SetProperty{engrave::from_engine(beam->eid()), "StemDirection", engrave::Enum{"down"}})}));
            const auto expected = mode == "begin" || mode == "mid" ? DirectionV::DOWN : DirectionV::AUTO;
            EXPECT_EQ(first->stem_direction(), expected);
            EXPECT_EQ(second->stem_direction(), expected);
            EXPECT_EQ(layout_count(master), layouts);
            ASSERT_TRUE(document.page_count());
            if (mode == "auto" || mode == "no") {
                EXPECT_EQ(rest->beam(), nullptr);
                EXPECT_NE(first->beam(), nullptr);
                EXPECT_EQ(first->beam(), second->beam());
            } else {
                ASSERT_NE(rest->beam(), nullptr);
                EXPECT_EQ(first->beam(), rest->beam());
                EXPECT_EQ(second->beam(), rest->beam());
            }
        }
    }
}

TEST(Read, S16GraceBeamValidationIncludesPrecedingMembers) {
    using namespace mu::engraving;
    for (bool after : {false, true}) {
        for (int anchor_index : {0, 1}) {
            for (bool warm : {false, true}) {
                SCOPED_TRACE(after);
                SCOPED_TRACE(anchor_index);
                SCOPED_TRACE(warm);
                auto xml = cross_staff_grace_beam_fixture(after, anchor_index);
                auto opened = g_engine->open(as_bytes(xml));
                ASSERT_TRUE(opened);
                auto &document = **opened;
                auto &master = master_of(document);
                auto *main = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
                const auto notes = after ? main->grace_notes_after() : main->grace_notes_before();
                ASSERT_EQ(notes.size(), 3u);
                ASSERT_EQ(notes.front()->staff_move(), 1);
                auto *beam = notes[anchor_index]->authored_beam();
                ASSERT_NE(beam, nullptr);
                if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                const auto layouts = layout_count(master);
                const auto id = engrave::from_engine(beam->eid());
                ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{id, "crossStaffMove", int64_t{-1}})}));
                EXPECT_EQ(beam->cross_staff_move(), -1);
                ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{id, "crossStaffMove", int64_t{-2}})}));
                EXPECT_EQ(beam->cross_staff_move(), -1);
                ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{id, "StemDirection", engrave::Enum{"down"}})}));
                EXPECT_EQ(beam->direction(), DirectionV::AUTO);
                for (auto *note : notes) EXPECT_EQ(note->stem_direction(), DirectionV::AUTO);
                EXPECT_EQ(layout_count(master), layouts);
            }
        }
    }
}

TEST(Read, S16GraceAnchorRespectsBeamBoundaries) {
    using namespace mu::engraving;
    for (bool after : {false, true}) {
        for (const std::string boundary : {"begin", "no", "quarter", "end"}) {
            for (bool warm : {false, true}) {
                SCOPED_TRACE(after);
                SCOPED_TRACE(boundary);
                SCOPED_TRACE(warm);
                auto xml = cross_staff_grace_beam_fixture(after, 1);
                const auto anchor = xml.find("<Chord>", xml.find("<Beam>"));
                if (boundary == "quarter")
                    xml.replace(xml.find("<durationType>eighth</durationType>", anchor), 35, "<durationType>quarter</durationType>");
                else
                    xml.insert(anchor + 7, "<BeamMode>" + boundary + "</BeamMode>");
                auto opened = g_engine->open(as_bytes(xml));
                ASSERT_TRUE(opened);
                auto &document = **opened;
                auto &master = master_of(document);
                auto *main = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
                const auto notes = after ? main->grace_notes_after() : main->grace_notes_before();
                ASSERT_EQ(notes.size(), 3u);
                auto *beam = notes[1]->authored_beam();
                ASSERT_NE(beam, nullptr);
                if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                const auto layouts = layout_count(master);
                const auto id = engrave::from_engine(beam->eid());
                ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{id, "crossStaffMove", int64_t{-1}},
                                                                      engrave::SetProperty{id, "StemDirection", engrave::Enum{"down"}})}));
                const bool cross = boundary == "end";
                EXPECT_EQ(beam->cross_staff_move(), cross ? -1 : 0);
                EXPECT_EQ(beam->direction(), cross ? DirectionV::AUTO : DirectionV::DOWN);
                EXPECT_EQ(notes[0]->stem_direction(), DirectionV::AUTO);
                EXPECT_EQ(notes[1]->stem_direction(), cross ? DirectionV::AUTO : DirectionV::DOWN);
                EXPECT_EQ(notes[2]->stem_direction(), boundary == "begin" ? DirectionV::DOWN : DirectionV::AUTO);
                EXPECT_EQ(layout_count(master), layouts);
            }
        }
    }
}

TEST(Read, S17LayoutBreakReplacementRemovesConflictingElements) {
    using namespace mu::engraving;
    const std::array<std::string, 4> kinds{"line", "page", "section", "nobreak"};
    for (const auto &old : kinds) {
        for (const auto &replacement : kinds) {
            for (bool warm : {false, true}) {
                SCOPED_TRACE(old + " -> " + replacement);
                SCOPED_TRACE(warm);
                auto xml = legacy_segment_fixture("");
                xml.insert(xml.find("</Measure>"), "<LayoutBreak><subtype>" + old + "</subtype></LayoutBreak>");
                auto opened = g_engine->open(as_bytes(xml));
                ASSERT_TRUE(opened);
                auto &document = **opened;
                auto &master = master_of(document);
                auto *measure = master.first_measure();
                if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                const auto layouts = layout_count(master);
                ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                    engrave::SetLayoutBreak{engrave::from_engine(measure->eid()), loia::String(replacement), true})}));
                EXPECT_EQ(layout_count(master), layouts);
                const bool coexist = (old == "page" && replacement == "section") || (old == "section" && replacement == "page");
                const auto check = [&](bool on) {
                    std::array<int, 4> counts{};
                    for (auto *item : measure->el()) {
                        if (!item->is_layout_break()) continue;
                        const auto *br = to_layout_break(item);
                        if (br->is_line_break()) ++counts[0];
                        if (br->is_page_break()) ++counts[1];
                        if (br->is_section_break()) ++counts[2];
                        if (br->is_no_break()) ++counts[3];
                    }
                    const std::array<bool, 4> flags{measure->line_break(), measure->page_break(), measure->section_break(),
                                                    measure->no_break()};
                    for (size_t i = 0; i < kinds.size(); ++i) {
                        const bool expected = (on && kinds[i] == replacement) || (coexist && kinds[i] == old);
                        EXPECT_EQ(counts[i], expected ? 1 : 0) << kinds[i];
                        EXPECT_EQ(flags[i], expected) << kinds[i];
                    }
                };
                check(true);
                ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                check(true);
                ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                    engrave::SetLayoutBreak{engrave::from_engine(measure->eid()), loia::String(replacement), false})}));
                check(false);
                ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                check(false);
            }
        }
    }
}

TEST(Read, S17SectionReplacementInvalidatesRepeatTraversal) {
    using namespace mu::engraving;
    const std::string xml = R"(<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff><StaffType group="pitched"/></Staff><Instrument id="piano"><Channel/></Instrument></Part>
<Staff id="1"><Measure len="1/4"><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Rest><durationType>quarter</durationType></Rest></voice><LayoutBreak><subtype>section</subtype></LayoutBreak></Measure>
<Measure len="1/4"><endRepeat>2</endRepeat><voice><Rest><durationType>quarter</durationType></Rest></voice></Measure>
</Staff></Score></museScore>)";
    for (bool warm : {false, true}) {
        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        master.update_repeat_list(false);
        // The first quarter plays once, the second repeats within its section.
        EXPECT_EQ(master.repeat_list(true).ticks(), 1440);
        const auto layouts = layout_count(master);
        const auto id = engrave::from_engine(master.first_measure()->eid());
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetLayoutBreak{id, "nobreak", true})}));
        master.update_repeat_list(false);
        EXPECT_EQ(master.repeat_list(true).ticks(), 1920);
        EXPECT_EQ(layout_count(master), layouts);
        ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        EXPECT_EQ(master.repeat_list(true).ticks(), 1920);
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetLayoutBreak{id, "section", true})}));
        master.update_repeat_list(false);
        EXPECT_EQ(master.repeat_list(true).ticks(), 1440);
    }
}

TEST(Read, S18ImportBreakConflictsUseIncomingOrderWithoutLayout) {
    using enum mu::engraving::LayoutBreakType;

    struct Case {
        std::vector<std::string> incoming;
        std::vector<mu::engraving::LayoutBreakType> expected;
    };

    const std::vector<Case> cases{
        {{"section", "nobreak"}, {NOBREAK}},
        {{"nobreak", "section"}, {SECTION}},
        {{"line", "page"}, {PAGE}},
        {{"page", "line"}, {LINE}},
        {{"line", "section"}, {SECTION}},
        {{"section", "line"}, {LINE}},
        {{"page", "nobreak"}, {NOBREAK}},
        {{"nobreak", "page"}, {PAGE}},
        {{"line", "nobreak"}, {NOBREAK}},
        {{"nobreak", "line"}, {LINE}},
        {{"page", "section"}, {PAGE, SECTION}},
        {{"section", "page"}, {SECTION, PAGE}},
        {{"line", "page", "section"}, {PAGE, SECTION}},
        {{"page", "line", "section"}, {SECTION}},
        {{"page", "section", "nobreak"}, {NOBREAK}},
    };
    for (const std::string version : {"4.60", "5.00"}) {
        for (const auto &spec : cases) {
            SCOPED_TRACE(version);
            std::string breaks;
            for (const auto &type : spec.incoming) breaks += s18_break_xml(type);
            SCOPED_TRACE(breaks);
            auto xml = s18_break_fixture(breaks);
            xml.replace(xml.find("5.00"), 4, version);
            auto opened = g_engine->open(as_bytes(xml));
            ASSERT_TRUE(opened);
            auto &master = master_of(**opened);
            expect_s18_breaks(master.first_measure(), spec.expected);
            EXPECT_EQ(layout_count(master), 0u);
        }
    }
}

TEST(Read, S18BreakSubtypeEditsRemoveSiblingsAndRepeatBoundary) {
    using namespace mu::engraving;
    for (const std::string selected : {"page", "section"}) {
        for (const std::string replacement : {"nobreak", "line"}) {
            for (bool warm : {false, true}) {
                SCOPED_TRACE(selected + " -> " + replacement);
                SCOPED_TRACE(warm);
                auto opened = g_engine->open(as_bytes(s18_break_fixture(s18_break_xml("section") + s18_break_xml("page"))));
                ASSERT_TRUE(opened);
                auto &document = **opened;
                auto &master = master_of(document);
                auto *measure = master.first_measure();
                LayoutBreak *target = nullptr;
                LayoutBreak *sibling = nullptr;
                for (auto *item : measure->el()) {
                    if (!item->is_layout_break()) continue;
                    auto *br = to_layout_break(item);
                    if (br->is_page_break() == (selected == "page"))
                        target = br;
                    else
                        sibling = br;
                }
                ASSERT_NE(target, nullptr);
                ASSERT_NE(sibling, nullptr);
                const auto target_id = engrave::from_engine(target->eid());
                const auto sibling_id = engrave::from_engine(sibling->eid());
                if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                master.update_repeat_list(false);
                // Without a section boundary the end repeat includes both quarters.
                EXPECT_EQ(master.repeat_list(true).ticks(), 1440);
                const auto layouts = layout_count(master);
                const auto result = document.edit({loia::Vec<engrave::Op>::of(
                    engrave::SetProperty{target_id, "LAYOUT_BREAK", engrave::Enum{loia::String(replacement)}})});
                ASSERT_TRUE(result);
                ASSERT_FALSE(result->rejection);
                EXPECT_FALSE(engrave::resolve(master, sibling_id));
                EXPECT_TRUE(engrave::resolve(master, target_id));
                const auto expected = replacement == "line" ? LayoutBreakType::LINE : LayoutBreakType::NOBREAK;
                expect_s18_breaks(measure, {expected});
                EXPECT_EQ(layout_count(master), layouts);
                master.update_repeat_list(false);
                EXPECT_EQ(master.repeat_list(true).ticks(), 1920);
                for (const auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
                    auto saved = document.export_score({.format = format});
                    ASSERT_TRUE(saved);
                    auto reopened = g_engine->open(*saved, {.format = format});
                    ASSERT_TRUE(reopened);
                    auto &copy = master_of(**reopened);
                    expect_s18_breaks(copy.first_measure(), {expected});
                    copy.update_repeat_list(false);
                    EXPECT_EQ(copy.repeat_list(true).ticks(), 1920);
                    ASSERT_TRUE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
                    expect_s18_breaks(copy.first_measure(), {expected});
                }
                ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                expect_s18_breaks(measure, {expected});
            }
        }
    }
}

TEST(Read, S18BreakSubtypeBatchFailurePreservesTheBatchContract) {
    using namespace mu::engraving;
    for (bool warm : {false, true}) {
        SCOPED_TRACE(warm);
        auto opened = g_engine->open(as_bytes(s18_break_fixture(s18_break_xml("section") + s18_break_xml("page"))));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *measure = master.first_measure();
        const auto section = engrave::from_engine(measure->section_break_element()->eid());
        LayoutBreak *page = nullptr;
        for (auto *item : measure->el())
            if (item->is_layout_break() && to_layout_break(item)->is_page_break()) page = to_layout_break(item);
        ASSERT_NE(page, nullptr);
        const auto page_id = engrave::from_engine(page->eid());
        if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        const auto layouts = layout_count(master);
        const auto preflight =
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{page_id, "LAYOUT_BREAK", engrave::Enum{"line"}},
                                                      engrave::SetProperty{section, "unknown-property", int64_t{1}})});
        ASSERT_FALSE(preflight);
        EXPECT_FALSE(preflight.error().poisoned);
        expect_s18_breaks(measure, {LayoutBreakType::SECTION, LayoutBreakType::PAGE});
        const auto prefix = document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{page_id, "LAYOUT_BREAK", engrave::Enum{"line"}}, engrave::Remove{section})});
        ASSERT_TRUE(prefix);
        ASSERT_TRUE(prefix->rejection);
        EXPECT_EQ(prefix->applied, 1u);
        EXPECT_EQ(prefix->rejection->op_index, 1u);
        EXPECT_FALSE(prefix->rejection->error.poisoned);
        expect_s18_breaks(measure, {LayoutBreakType::LINE});
        EXPECT_FALSE(engrave::resolve(master, section));
        EXPECT_EQ(layout_count(master), layouts);
        ASSERT_TRUE(document.edit({}));
        ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    }
}

TEST(Read, S18DirectBreakSubtypeEditsRemoveLinkedSiblings) {
    using namespace mu::engraving;
    for (bool active : {false, true}) {
        SCOPED_TRACE(active);
        auto opened = g_engine->open(as_bytes(s18_break_fixture(s18_break_xml("section") + s18_break_xml("page"))));
        ASSERT_TRUE(opened);
        auto &master = master_of(**opened);
        ASSERT_TRUE((*opened)->edit({loia::Vec<engrave::Op>::of(
            engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
        ASSERT_EQ(master.excerpts().size(), 1u);
        auto *part = master.excerpts().front()->excerpt_score();
        ASSERT_NE(part, nullptr);
        auto *measure = master.first_measure();
        auto *other = part->first_measure();
        ASSERT_NE(other->section_break_element(), nullptr);
        ASSERT_TRUE(other->section_break_element()->has_links());
        auto *page = to_layout_break(measure->el().back());
        // Generated excerpts omit page breaks; attach a linked authored copy.
        auto *page_copy = page->linked_clone();
        page_copy->set_ownership_parent(other);
        other->add(page_copy);
        expect_s18_breaks(other, {LayoutBreakType::SECTION, LayoutBreakType::PAGE});
        if (active) {
            ASSERT_TRUE((*opened)->edit({loia::Vec<engrave::Op>::of(
                engrave::SetProperty{engrave::from_engine(page->eid()), "LAYOUT_BREAK", engrave::Enum{"line"}})}));
        } else {
            page->set_layout_break_type(LayoutBreakType::LINE);
        }
        expect_s18_breaks(measure, {LayoutBreakType::LINE});
        if (active)
            expect_s18_breaks(other, {LayoutBreakType::LINE});
        else
            expect_s18_breaks(other, {LayoutBreakType::SECTION, LayoutBreakType::PAGE});
        master.update_repeat_list(false);
        EXPECT_EQ(master.repeat_list(true).ticks(), 1920);
        ASSERT_TRUE((*opened)->render({.format = engrave::RenderFormat::SVG}));
        ASSERT_TRUE((*opened)->render({.score = {engrave::from_engine(part->eid())}, .format = engrave::RenderFormat::SVG}));
    }
}

TEST(Read, S19DuplicateSubtypeEditPreservesIdentityAndFollowingRepeat) {
    using namespace mu::engraving;
    for (bool warm : {false, true}) {
        SCOPED_TRACE(warm);
        auto xml = s18_break_fixture(s18_break_xml("section") + s18_break_xml("page"));
        xml.insert(xml.find("</voice>"), "<BarLine><subtype>double</subtype></BarLine>");
        xml.insert(xml.find("<endRepeat>"), "<startRepeat/>");
        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *measure = master.first_measure();
        auto *section = measure->section_break_element();
        ASSERT_NE(section, nullptr);
        const auto section_id = engrave::from_engine(section->eid());
        const auto page_id = engrave::from_engine(measure->el().back()->eid());
        if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        const auto layouts = layout_count(master);
        const auto edited =
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{section_id, "LAYOUT_BREAK", engrave::Enum{"page"}})});
        ASSERT_TRUE(edited);
        ASSERT_FALSE(edited->rejection);
        const auto check = [&](engrave::Document &doc) {
            auto &score = master_of(doc);
            auto *first = score.first_measure();
            expect_s18_breaks(first, {LayoutBreakType::PAGE});
            ASSERT_EQ(first->el().size(), 1u);
            EXPECT_EQ(engrave::from_engine(first->el().front()->eid()), section_id);
            EXPECT_TRUE(doc.get(section_id));
            EXPECT_FALSE(doc.get(page_id));
            EXPECT_TRUE(first->next_measure()->repeat_start());
        };
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
            engrave::SetProperty{engrave::from_engine(measure->end_bar_line()->eid()), "BARLINE_TYPE", engrave::Enum{"end"}})}));
        check(document);
        EXPECT_EQ(layout_count(master), layouts);
        ASSERT_TRUE(document.checkpoint("single page"));
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::Remove{section_id})}));
        ASSERT_TRUE(document.restore_checkpoint("single page"));
        check(document);
        for (const auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
            SCOPED_TRACE(static_cast<int>(format));
            const auto saved = document.export_score({.format = format});
            ASSERT_TRUE(saved);
            auto reopened = g_engine->open(*saved, {.format = format});
            ASSERT_TRUE(reopened);
            check(**reopened);
            ASSERT_TRUE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
            check(**reopened);
        }
    }
}

TEST(Read, S19LocalReplacementPreservesIndependentExcerptBreak) {
    using namespace mu::engraving;
    for (bool measure_break : {false, true}) {
        for (bool warm : {false, true}) {
            SCOPED_TRACE(measure_break);
            SCOPED_TRACE(warm);
            auto opened = g_engine->open(as_bytes(s18_break_fixture(s18_break_xml("section") + s18_break_xml("page"))));
            ASSERT_TRUE(opened);
            auto &document = **opened;
            auto &master = master_of(document);
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
            ASSERT_EQ(master.excerpts().size(), 1u);
            auto *part = master.excerpts().front()->excerpt_score();
            ASSERT_NE(part, nullptr);
            auto *section = part->first_measure()->section_break_element();
            ASSERT_NE(section, nullptr);
            ASSERT_TRUE(section->has_links());
            const auto excerpt_break_id = engrave::from_engine(section->eid());
            const auto excerpt_id = engrave::from_engine(part->eid());
            auto *measure = master.first_measure();
            const auto page_id = engrave::from_engine(measure->el().back()->eid());
            if (warm) {
                ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                ASSERT_TRUE(document.render({.score = {excerpt_id}, .format = engrave::RenderFormat::SVG}));
            }
            const auto layouts = layout_count(master);
            const auto part_layouts = layout_count(*part);
            const auto independent =
                document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{excerpt_break_id, "LAYOUT_BREAK", engrave::Enum{"page"}})});
            ASSERT_TRUE(independent);
            ASSERT_FALSE(independent->rejection);
            expect_s18_breaks(measure, {LayoutBreakType::SECTION, LayoutBreakType::PAGE});
            expect_s18_breaks(part->first_measure(), {LayoutBreakType::PAGE});
            const auto replaced =
                measure_break ?
                    document.edit(
                        {loia::Vec<engrave::Op>::of(engrave::SetLayoutBreak{engrave::from_engine(measure->eid()), "line", true})}) :
                    document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{page_id, "LAYOUT_BREAK", engrave::Enum{"line"}})});
            ASSERT_TRUE(replaced);
            ASSERT_FALSE(replaced->rejection);
            const auto check = [&](engrave::Document &doc) {
                auto &score = master_of(doc);
                expect_s18_breaks(score.first_measure(), {LayoutBreakType::LINE});
                if (!measure_break) EXPECT_TRUE(doc.get(page_id));
                ASSERT_EQ(score.excerpts().size(), 1u);
                auto *excerpt = score.excerpts().front()->excerpt_score();
                ASSERT_NE(excerpt, nullptr);
                expect_s18_breaks(excerpt->first_measure(), {LayoutBreakType::PAGE});
                ASSERT_EQ(excerpt->first_measure()->el().size(), 1u);
                EXPECT_EQ(engrave::from_engine(excerpt->first_measure()->el().front()->eid()), excerpt_break_id);
                EXPECT_TRUE(doc.get(excerpt_break_id));
            };
            check(document);
            EXPECT_EQ(layout_count(master), layouts);
            EXPECT_EQ(layout_count(*part), part_layouts);
            ASSERT_TRUE(document.checkpoint("independent excerpt"));
            ASSERT_TRUE(document.restore_checkpoint("independent excerpt"));
            check(document);
            for (const auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
                SCOPED_TRACE(static_cast<int>(format));
                const auto saved = document.export_score({.format = format});
                ASSERT_TRUE(saved);
                auto reopened = g_engine->open(*saved, {.format = format});
                ASSERT_TRUE(reopened);
                check(**reopened);
                ASSERT_TRUE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
                const auto restored_excerpt = engrave::from_engine(master_of(**reopened).excerpts().front()->excerpt_score()->eid());
                ASSERT_TRUE((*reopened)->render({.score = {restored_excerpt}, .format = engrave::RenderFormat::SVG}));
                check(**reopened);
            }
        }
    }
}

TEST(Read, S20MasterSectionTogglePreservesIndependentExcerptPage) {
    using namespace mu::engraving;
    for (bool warm : {false, true}) {
        SCOPED_TRACE(warm);
        auto opened = g_engine->open(as_bytes(s18_break_fixture(s18_break_xml("section") + s18_break_xml("page"))));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
            engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
        auto *part = master.excerpts().front()->excerpt_score();
        auto *section = part->first_measure()->section_break_element();
        ASSERT_NE(section, nullptr);
        const auto excerpt_break_id = engrave::from_engine(section->eid());
        const auto master_section_id = engrave::from_engine(master.first_measure()->section_break_element()->eid());
        const auto master_page_id = engrave::from_engine(master.first_measure()->el().back()->eid());
        if (warm) ASSERT_NO_FATAL_FAILURE(render_s20_scores(document));
        const auto independent =
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{excerpt_break_id, "LAYOUT_BREAK", engrave::Enum{"page"}})});
        ASSERT_TRUE(independent);
        ASSERT_FALSE(independent->rejection);
        EXPECT_FALSE(section->is_property_linked_to_master(Pid::LAYOUT_BREAK));
        expect_s18_breaks(master.first_measure(), {LayoutBreakType::SECTION, LayoutBreakType::PAGE});
        expect_s18_breaks(part->first_measure(), {LayoutBreakType::PAGE});
        const auto removed = document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetLayoutBreak{engrave::from_engine(master.first_measure()->eid()), "section", false})});
        ASSERT_TRUE(removed);
        ASSERT_FALSE(removed->rejection);
        const auto check = [&](engrave::Document &doc) {
            auto &score = master_of(doc);
            expect_s18_breaks(score.first_measure(), {LayoutBreakType::PAGE});
            EXPECT_FALSE(doc.get(master_section_id));
            EXPECT_TRUE(doc.get(master_page_id));
            ASSERT_EQ(score.excerpts().size(), 1u);
            auto *measure = score.excerpts().front()->excerpt_score()->first_measure();
            expect_s18_breaks(measure, {LayoutBreakType::PAGE});
            ASSERT_EQ(measure->el().size(), 1u);
            EXPECT_EQ(engrave::from_engine(measure->el().front()->eid()), excerpt_break_id);
            EXPECT_TRUE(doc.get(excerpt_break_id));
        };
        ASSERT_NO_FATAL_FAILURE(check_s20_roundtrips(document, check));
    }
}

TEST(Read, S20MasterSectionReadditionRetainsSingleExcerptSection) {
    using namespace mu::engraving;
    for (bool measure_break : {false, true}) {
        for (bool warm : {false, true}) {
            SCOPED_TRACE(measure_break);
            SCOPED_TRACE(warm);
            auto opened = g_engine->open(as_bytes(s18_break_fixture(s18_break_xml("section") + s18_break_xml("page"))));
            ASSERT_TRUE(opened);
            auto &document = **opened;
            auto &master = master_of(document);
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
            auto *part = master.excerpts().front()->excerpt_score();
            const auto excerpt_break_id = engrave::from_engine(part->first_measure()->section_break_element()->eid());
            const auto measure_id = engrave::from_engine(master.first_measure()->eid());
            const auto page_id = engrave::from_engine(master.first_measure()->el().back()->eid());
            if (warm) ASSERT_NO_FATAL_FAILURE(render_s20_scores(document));
            const auto replaced =
                measure_break ?
                    document.edit({loia::Vec<engrave::Op>::of(engrave::SetLayoutBreak{measure_id, "line", true})}) :
                    document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{page_id, "LAYOUT_BREAK", engrave::Enum{"line"}})});
            ASSERT_TRUE(replaced);
            ASSERT_FALSE(replaced->rejection);
            expect_s18_breaks(master.first_measure(), {LayoutBreakType::LINE});
            expect_s18_breaks(part->first_measure(), {LayoutBreakType::SECTION});
            const auto added = document.edit({loia::Vec<engrave::Op>::of(engrave::SetLayoutBreak{measure_id, "section", true})});
            ASSERT_TRUE(added);
            ASSERT_FALSE(added->rejection);
            const auto master_break_id = engrave::from_engine(master.first_measure()->section_break_element()->eid());
            const auto check = [&](engrave::Document &doc) {
                auto &score = master_of(doc);
                expect_s18_breaks(score.first_measure(), {LayoutBreakType::SECTION});
                EXPECT_TRUE(doc.get(master_break_id));
                EXPECT_FALSE(doc.get(page_id));
                ASSERT_EQ(score.excerpts().size(), 1u);
                auto *measure = score.excerpts().front()->excerpt_score()->first_measure();
                expect_s18_breaks(measure, {LayoutBreakType::SECTION});
                ASSERT_EQ(measure->el().size(), 1u);
                EXPECT_EQ(engrave::from_engine(measure->el().front()->eid()), excerpt_break_id);
                EXPECT_TRUE(doc.get(excerpt_break_id));
            };
            ASSERT_NO_FATAL_FAILURE(check_s20_roundtrips(document, check));
        }
    }
}

TEST(Read, S20MasterSectionAdditionDisplacesExcerptConflictsAndKeepsPage) {
    using namespace mu::engraving;
    for (const std::string type : {"line", "nobreak", "page"}) {
        for (bool warm : {false, true}) {
            SCOPED_TRACE(type);
            SCOPED_TRACE(warm);
            auto opened = g_engine->open(as_bytes(s18_break_fixture("")));
            ASSERT_TRUE(opened);
            auto &document = **opened;
            auto &master = master_of(document);
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
            auto *part = master.excerpts().front()->excerpt_score();
            if (warm) ASSERT_NO_FATAL_FAILURE(render_s20_scores(document));
            const auto independent = document.edit({loia::Vec<engrave::Op>::of(
                engrave::SetLayoutBreak{engrave::from_engine(part->first_measure()->eid()), loia::String(type), true})});
            ASSERT_TRUE(independent);
            ASSERT_FALSE(independent->rejection);
            ASSERT_EQ(part->first_measure()->el().size(), 1u);
            const auto excerpt_break_id = engrave::from_engine(part->first_measure()->el().front()->eid());
            expect_s18_breaks(master.first_measure(), {});
            const auto added = document.edit({loia::Vec<engrave::Op>::of(
                engrave::SetLayoutBreak{engrave::from_engine(master.first_measure()->eid()), "section", true})});
            ASSERT_TRUE(added);
            ASSERT_FALSE(added->rejection);
            auto *section = part->first_measure()->section_break_element();
            ASSERT_NE(section, nullptr);
            const auto excerpt_section_id = engrave::from_engine(section->eid());
            const auto check = [&](engrave::Document &doc) {
                auto &score = master_of(doc);
                expect_s18_breaks(score.first_measure(), {LayoutBreakType::SECTION});
                ASSERT_EQ(score.excerpts().size(), 1u);
                auto *measure = score.excerpts().front()->excerpt_score()->first_measure();
                if (type == "page") {
                    expect_s18_breaks(measure, {LayoutBreakType::PAGE, LayoutBreakType::SECTION});
                    ASSERT_EQ(measure->el().size(), 2u);
                    EXPECT_EQ(engrave::from_engine(measure->el().front()->eid()), excerpt_break_id);
                    EXPECT_TRUE(doc.get(excerpt_break_id));
                } else {
                    expect_s18_breaks(measure, {LayoutBreakType::SECTION});
                    EXPECT_FALSE(doc.get(excerpt_break_id));
                }
                ASSERT_NE(measure->section_break_element(), nullptr);
                EXPECT_EQ(engrave::from_engine(measure->section_break_element()->eid()), excerpt_section_id);
                EXPECT_TRUE(doc.get(excerpt_section_id));
            };
            ASSERT_NO_FATAL_FAILURE(check_s20_roundtrips(document, check));
        }
    }
}

TEST(Read, S19DuplicateImportAndCleanupKeepTheIncomingBreak) {
    using namespace mu::engraving;
    const std::vector<std::pair<std::string, LayoutBreakType>> cases{{"page", LayoutBreakType::PAGE},
                                                                     {"section", LayoutBreakType::SECTION},
                                                                     {"line", LayoutBreakType::LINE},
                                                                     {"nobreak", LayoutBreakType::NOBREAK}};
    for (const auto &[type, subtype] : cases) {
        for (const std::string version : {"4.60", "5.00"}) {
            SCOPED_TRACE(type);
            SCOPED_TRACE(version);
            auto xml = s18_break_fixture("<LayoutBreak><eid>A_A</eid><subtype>" + type + "</subtype></LayoutBreak>" +
                                         "<LayoutBreak><eid>B_B</eid><subtype>" + type + "</subtype></LayoutBreak>");
            xml.replace(xml.find("5.00"), 4, version);
            auto opened = g_engine->open(as_bytes(xml));
            ASSERT_TRUE(opened);
            auto &master = master_of(**opened);
            auto *measure = master.first_measure();
            ASSERT_EQ(measure->el().size(), 1u);
            EXPECT_EQ(measure->el().front()->eid().to_string(), "B_B");
            EXPECT_FALSE((*opened)->get(*engrave::element_id_from_string("A_A")));
            EXPECT_TRUE((*opened)->get(*engrave::element_id_from_string("B_B")));
            expect_s18_breaks(measure, {subtype});
            for (bool undo : {false, true}) {
                SCOPED_TRACE(undo);
                auto *incoming = Factory::create_layout_break(measure);
                incoming->set_layout_break_type(subtype);
                incoming->set_track(0);
                measure->add(incoming);
                measure->cleanup_layout_breaks(undo);
                expect_s18_breaks(measure, {subtype});
                ASSERT_EQ(measure->el().size(), 1u);
                EXPECT_EQ(measure->el().front(), incoming);
            }
            EXPECT_EQ(layout_count(master), 0u);
        }
    }
}

TEST(Read, S17GraceBeamEditsRespectSeparateAuthoredOwnership) {
    using namespace mu::engraving;
    for (bool after : {false, true}) {
        for (bool warm : {false, true}) {
            loia::Vec<loia::u8> unslashed_svg;
            for (bool slashed : {false, true}) {
                SCOPED_TRACE(slashed);
                SCOPED_TRACE(after);
                SCOPED_TRACE(warm);
                auto xml = cross_staff_grace_beam_fixture(after, 1);
                if (!slashed) {
                    for (size_t pos; (pos = xml.find("<acciaccatura/>")) != std::string::npos;) xml.replace(pos, 15, "<appoggiatura/>");
                }
                if (after && slashed) {
                    for (size_t pos = 0; (pos = xml.find("<grace8after/>", pos)) != std::string::npos;) {
                        xml.insert(pos + 14, "<showStemSlash>1</showStemSlash>");
                        pos += 44;
                    }
                }
                const auto first_chord = xml.find("<Chord>");
                const auto next_chord = xml.find("<Chord>", first_chord + 7);
                xml.insert(after ? xml.find("<Chord>", next_chord + 7) : first_chord, "<Beam><eid>G_G</eid></Beam>");
                auto opened = g_engine->open(as_bytes(xml));
                ASSERT_TRUE(opened);
                auto &document = **opened;
                auto &master = master_of(document);
                auto *main = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
                const auto notes = after ? main->grace_notes_after() : main->grace_notes_before();
                ASSERT_EQ(notes.size(), 3u);
                ASSERT_NE(notes[0]->authored_beam(), nullptr);
                auto *beam = notes[1]->authored_beam();
                ASSERT_NE(beam, nullptr);
                ASSERT_NE(beam, notes[0]->authored_beam());
                const auto expected = loia::Vec<ChordRest *>::of(notes[1], notes[2]);
                EXPECT_EQ(beam->source_elements(), expected);
                const auto rendered_expected = loia::Vec<ChordRest *>::of(notes[0], notes[1], notes[2]);
                const auto check_slashes = [&]() {
                    auto *rendered_beam = notes[1]->beam();
                    ASSERT_NE(rendered_beam, nullptr);
                    EXPECT_EQ(rendered_beam, notes[0]->beam());
                    EXPECT_EQ(rendered_beam, notes[2]->beam());
                    EXPECT_EQ(rendered_beam->rendered_elements(), rendered_expected);
                    EXPECT_EQ(notes[0]->stem_slash() != nullptr, slashed);
                    EXPECT_EQ(notes[1]->stem_slash(), nullptr);
                    EXPECT_EQ(notes[2]->stem_slash(), nullptr);
                    if (slashed) {
                        ASSERT_NE(notes[0]->stem_slash(), nullptr);
                        EXPECT_FALSE(notes[0]->stem_slash()->bbox.is_empty());
                    }
                };
                if (warm) {
                    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                    check_slashes();
                }
                const auto layouts = layout_count(master);
                const auto id = engrave::from_engine(beam->eid());
                ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{id, "crossStaffMove", int64_t{-1}},
                                                                      engrave::SetProperty{id, "StemDirection", engrave::Enum{"down"}})}));
                EXPECT_EQ(beam->cross_staff_move(), 0);
                EXPECT_EQ(beam->direction(), DirectionV::DOWN);
                EXPECT_EQ(notes[0]->stem_direction(), DirectionV::AUTO);
                EXPECT_EQ(notes[1]->stem_direction(), DirectionV::DOWN);
                EXPECT_EQ(notes[2]->stem_direction(), DirectionV::DOWN);
                EXPECT_EQ(layout_count(master), layouts);
                const auto rendered = document.render({.format = engrave::RenderFormat::SVG});
                ASSERT_TRUE(rendered);
                ASSERT_EQ(rendered->pages.size(), 1u);
                EXPECT_EQ(beam->source_elements(), expected);
                EXPECT_EQ(notes[0]->stem_direction(), DirectionV::AUTO);
                EXPECT_EQ(notes[1]->hook(), nullptr);
                EXPECT_EQ(notes[2]->hook(), nullptr);
                check_slashes();
                if (!slashed) {
                    unslashed_svg = rendered->pages.front();
                } else {
                    EXPECT_NE(rendered->pages.front(), unslashed_svg);
                }
            }
        }
    }
}

TEST(Read, S18AuthoredBeamOwnersPartitionUnanchoredMembers) {
    using namespace mu::engraving;
    for (int grace : {-1, 0, 1}) {
        for (bool cross_staff : {false, true}) {
            for (bool warm : {false, true}) {
                SCOPED_TRACE(grace);
                SCOPED_TRACE(cross_staff);
                SCOPED_TRACE(warm);
                std::string voice;
                for (int i = 0; i < 4; ++i) {
                    const int index = grace == 1 ? 3 - i : i;
                    if (index == 0) voice += "<Beam><eid>F_F</eid></Beam>";
                    if (index == 2) voice += "<Beam><eid>G_G</eid></Beam>";
                    voice += "<Chord>";
                    if (grace != 0) voice += grace == -1 ? "<appoggiatura/>" : "<grace8after/>";
                    voice += "<durationType>eighth</durationType><BeamMode>";
                    voice += index == 0 ? "begin" : "mid";
                    voice += "</BeamMode>";
                    if (cross_staff && index == 0) voice += "<staffMove>1</staffMove>";
                    voice += "<Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>";
                }
                if (grace != 0) voice += "<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>";
                auto opened = g_engine->open(as_bytes(s17_beam_fixture(voice)));
                ASSERT_TRUE(opened);
                auto &document = **opened;
                auto &master = master_of(document);
                auto *measure = master.first_measure();
                std::vector<ChordRest *> notes;
                if (grace == 0) {
                    for (auto *seg = measure->first(SegmentType::CHORD_REST); seg; seg = seg->next(SegmentType::CHORD_REST))
                        if (auto *cr = to_chord_rest(seg->element(0)); cr && cr->is_chord()) notes.push_back(cr);
                } else {
                    auto *main = to_chord(measure->first(SegmentType::CHORD_REST)->element(0));
                    const auto graces = grace == -1 ? main->grace_notes_before() : main->grace_notes_after();
                    for (auto *cr : graces) notes.push_back(cr);
                }
                ASSERT_EQ(notes.size(), 4u);
                auto *first = notes[0]->authored_beam();
                auto *second = notes[2]->authored_beam();
                ASSERT_NE(first, nullptr);
                ASSERT_NE(second, nullptr);
                ASSERT_NE(first, second);
                const auto first_members = loia::Vec<ChordRest *>::of(notes[0], notes[1]);
                const auto second_members = loia::Vec<ChordRest *>::of(notes[2], notes[3]);
                const auto check = [&] {
                    EXPECT_EQ(first->source_elements(), first_members);
                    EXPECT_EQ(second->source_elements(), second_members);
                };
                check();
                EXPECT_EQ(layout_count(master), 0u);
                if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                check();
                const auto layouts = layout_count(master);
                ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                    engrave::SetProperty{engrave::from_engine(second->eid()), "StemDirection", engrave::Enum{"down"}})}));
                EXPECT_EQ(to_chord(notes[0])->stem_direction(), DirectionV::AUTO);
                EXPECT_EQ(to_chord(notes[1])->stem_direction(), DirectionV::AUTO);
                ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                    engrave::SetProperty{engrave::from_engine(first->eid()), "StemDirection", engrave::Enum{"up"}})}));
                EXPECT_EQ(to_chord(notes[0])->stem_direction(), cross_staff ? DirectionV::AUTO : DirectionV::UP);
                EXPECT_EQ(to_chord(notes[1])->stem_direction(), cross_staff ? DirectionV::AUTO : DirectionV::UP);
                EXPECT_EQ(to_chord(notes[2])->stem_direction(), DirectionV::DOWN);
                EXPECT_EQ(to_chord(notes[3])->stem_direction(), DirectionV::DOWN);
                EXPECT_EQ(layout_count(master), layouts);
                ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                check();
                EXPECT_EQ(to_chord(notes[1])->stem_direction(), cross_staff ? DirectionV::AUTO : DirectionV::UP);
                EXPECT_EQ(to_chord(notes[2])->stem_direction(), DirectionV::DOWN);
            }
        }
    }
}

TEST(Read, S17SourceBeamGroupsMatchRenderedTransitions) {
    using namespace mu::engraving;

    struct Case {
        std::array<std::string, 3> modes;
        std::array<int, 3> groups;
    };

    const std::array<Case, 8> cases{{
        {{{"auto", "mid", "mid"}}, {0, 0, 0}},
        {{{"begin", "end", "mid"}}, {0, 0, 0}},
        {{{"begin", "mid", "end"}}, {0, 0, 0}},
        {{{"end", "mid", "mid"}}, {0, 0, 0}},
        {{{"begin", "begin", "mid"}}, {0, 1, 1}},
        {{{"begin", "no", "mid"}}, {0, 1, 2}},
        {{{"begin", "mid", "begin"}}, {0, 0, 1}},
        {{{"begin", "begin16", "begin32"}}, {0, 0, 0}},
    }};
    for (const auto &spec : cases) {
        for (int grace : {-1, 0, 1}) {
            for (int anchor = 0; anchor < 3; ++anchor) {
                for (bool warm : {false, true}) {
                    SCOPED_TRACE(spec.modes[0] + "/" + spec.modes[1] + "/" + spec.modes[2]);
                    SCOPED_TRACE(grace);
                    SCOPED_TRACE(anchor);
                    SCOPED_TRACE(warm);
                    std::string voice;
                    for (int i = 0; i < 3; ++i) {
                        const int index = grace == 1 ? 2 - i : i;
                        if (index == anchor) voice += "<Beam><eid>F_F</eid></Beam>";
                        voice += "<Chord>";
                        if (grace != 0) voice += grace == -1 ? "<appoggiatura/>" : "<grace8after/>";
                        voice += "<durationType>eighth</durationType><BeamMode>" + spec.modes[index] +
                                 "</BeamMode><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>";
                    }
                    if (grace != 0)
                        voice += "<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>";
                    auto opened = g_engine->open(as_bytes(s17_beam_fixture(voice)));
                    ASSERT_TRUE(opened);
                    auto &document = **opened;
                    auto &master = master_of(document);
                    auto *measure = master.first_measure();
                    std::vector<ChordRest *> notes;
                    if (grace == 0) {
                        for (auto *seg = measure->first(SegmentType::CHORD_REST); seg; seg = seg->next(SegmentType::CHORD_REST))
                            if (auto *cr = to_chord_rest(seg->element(0)); cr && cr->is_chord()) notes.push_back(cr);
                    } else {
                        auto *main = to_chord(measure->first(SegmentType::CHORD_REST)->element(0));
                        const auto grace_notes = grace == -1 ? main->grace_notes_before() : main->grace_notes_after();
                        for (auto *cr : grace_notes) notes.push_back(cr);
                    }
                    ASSERT_EQ(notes.size(), 3u);
                    loia::Vec<ChordRest *> expected;
                    for (int i = 0; i < 3; ++i)
                        if (spec.groups[i] == spec.groups[anchor]) expected.push_back(notes[i]);
                    auto *beam = notes[anchor]->authored_beam();
                    ASSERT_NE(beam, nullptr);
                    EXPECT_EQ(beam->source_elements(), expected);
                    EXPECT_EQ(layout_count(master), 0u);
                    if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                    const auto layouts = layout_count(master);
                    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                        engrave::SetProperty{engrave::from_engine(beam->eid()), "StemDirection", engrave::Enum{"down"}})}));
                    for (int i = 0; i < 3; ++i)
                        EXPECT_EQ(to_chord(notes[i])->stem_direction(),
                                  spec.groups[i] == spec.groups[anchor] ? DirectionV::DOWN : DirectionV::AUTO);
                    EXPECT_EQ(layout_count(master), layouts);
                    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                    EXPECT_EQ(beam->source_elements(), expected);
                    if (expected.size() > 1) {
                        ASSERT_NE(notes[anchor]->beam(), nullptr);
                        EXPECT_EQ(notes[anchor]->beam()->rendered_elements(), expected);
                    } else {
                        EXPECT_EQ(notes[anchor]->beam(), nullptr);
                    }
                }
            }
        }
    }
}

TEST(Read, S17MiddleBeamAnchorIncludesPrecedingCrossStaffChord) {
    using namespace mu::engraving;
    for (bool warm : {false, true}) {
        auto opened = g_engine->open(as_bytes(s17_beam_fixture(R"(
<Chord><durationType>eighth</durationType><staffMove>1</staffMove><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Beam><eid>F_F</eid></Beam><Chord><durationType>eighth</durationType><BeamMode>mid</BeamMode><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><BeamMode>mid</BeamMode><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>)")));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *segment = master.first_measure()->first(SegmentType::CHORD_REST);
        auto *first = to_chord(segment->element(0));
        auto *second = to_chord(segment->next(SegmentType::CHORD_REST)->element(0));
        auto *third = to_chord(second->segment()->next(SegmentType::CHORD_REST)->element(0));
        auto *beam = second->authored_beam();
        ASSERT_NE(beam, nullptr);
        const auto expected = loia::Vec<ChordRest *>::of(first, second, third);
        EXPECT_EQ(beam->source_elements(), expected);
        EXPECT_FALSE(first->has_layout_data());
        if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        const auto layouts = layout_count(master);
        const auto id = engrave::from_engine(beam->eid());
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{id, "crossStaffMove", int64_t{-1}},
                                                              engrave::SetProperty{id, "StemDirection", engrave::Enum{"down"}})}));
        EXPECT_EQ(beam->cross_staff_move(), -1);
        EXPECT_EQ(beam->direction(), DirectionV::AUTO);
        for (auto *chord : {first, second, third}) EXPECT_EQ(chord->stem_direction(), DirectionV::AUTO);
        EXPECT_EQ(layout_count(master), layouts);
        ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        ASSERT_NE(first->beam(), nullptr);
        EXPECT_EQ(first->beam()->rendered_elements(), expected);
        EXPECT_EQ(beam->source_elements(), expected);
    }
}

TEST(Read, S17EndRestAnchorIncludesFollowingMidChords) {
    using namespace mu::engraving;
    for (const std::string duration : {"quarter", "eighth"}) {
        for (bool warm : {false, true}) {
            SCOPED_TRACE(duration);
            SCOPED_TRACE(warm);
            auto opened = g_engine->open(as_bytes(s17_beam_fixture("<Beam><eid>F_F</eid></Beam><Rest><durationType>" + duration +
                                                                   R"(</durationType><BeamMode>end</BeamMode></Rest>
<Chord><durationType>eighth</durationType><BeamMode>mid</BeamMode><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><BeamMode>mid</BeamMode><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>)")));
            ASSERT_TRUE(opened);
            auto &document = **opened;
            auto &master = master_of(document);
            auto *rest = to_rest(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
            auto *first = to_chord(rest->segment()->next(SegmentType::CHORD_REST)->element(0));
            auto *second = to_chord(first->segment()->next(SegmentType::CHORD_REST)->element(0));
            auto *beam = rest->authored_beam();
            ASSERT_NE(beam, nullptr);
            const auto expected = loia::Vec<ChordRest *>::of(rest, first, second);
            EXPECT_EQ(beam->source_elements(), expected);
            EXPECT_FALSE(rest->has_layout_data());
            if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
            const auto layouts = layout_count(master);
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                engrave::SetProperty{engrave::from_engine(beam->eid()), "StemDirection", engrave::Enum{"down"}})}));
            EXPECT_EQ(beam->direction(), DirectionV::DOWN);
            EXPECT_EQ(first->stem_direction(), DirectionV::DOWN);
            EXPECT_EQ(second->stem_direction(), DirectionV::DOWN);
            EXPECT_EQ(layout_count(master), layouts);
            ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
            ASSERT_NE(rest->beam(), nullptr);
            EXPECT_EQ(rest->beam()->rendered_elements(), expected);
            EXPECT_EQ(beam->source_elements(), expected);
        }
    }
}

TEST(Read, S16SemanticArticulationsDistinguishTextTappingAndSymbols) {
    const std::array<std::pair<std::string_view, std::string_view>, 5> cases{{
        {"<Articulation><subtype>Slap</subtype></Articulation>", "Slap"},
        {"<Articulation><subtype>Pop</subtype></Articulation>", "Pop"},
        {"<Tapping><hand>left</hand></Tapping>", "tapping:left"},
        {"<Tapping><hand>right</hand></Tapping>", "tapping:right"},
        {"<Articulation><subtype>articStaccatoBelow</subtype></Articulation>", "articStaccatoAbove"},
    }};
    for (const auto &[element, expected] : cases) {
        SCOPED_TRACE(expected);
        auto xml = legacy_segment_fixture("");
        xml.insert(xml.find("</Chord>"), element);
        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        const auto before = layout_count(master);
        const auto dump = music::semantic_dump(&master);
        EXPECT_EQ(layout_count(master), before);
        const auto &articulations = music::json_at(music::json_at(dump, "events")[0][0][0], "articulations");
        ASSERT_EQ(articulations.size(), 1u);
        EXPECT_EQ(music::json_as<loia::String>(articulations[0]), loia::StrView(expected.data(), expected.size()));
        ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        EXPECT_TRUE(music::json_equal(dump, music::semantic_dump(&master)));
    }
}

TEST(Read, NativeBeamDirectionRespectsCrossMeasureBoundaries) {
    using namespace mu::engraving;
    for (const std::string boundary : {"", "line", "page", "section", "frame", "other-beam", "end-mode"}) {
        for (bool warm : {false, true}) {
            SCOPED_TRACE(boundary);
            SCOPED_TRACE(warm);
            std::string xml = R"(<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff><StaffType group="pitched"/></Staff><Instrument id="piano"><Channel/></Instrument></Part>
<Staff id="1"><Measure len="1/8"><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Beam><eid>F_F</eid></Beam><Chord><durationType>eighth</durationType>)";
            if (boundary == "end-mode") xml += "<BeamMode>end</BeamMode>";
            xml += "<Note><pitch>60</pitch><tpc>14</tpc></Note></Chord></voice>";
            if (boundary == "line" || boundary == "page" || boundary == "section")
                xml += "<LayoutBreak><subtype>" + boundary + "</subtype></LayoutBreak>";
            xml += "</Measure>";
            if (boundary == "frame") xml += "<VBox><height>4</height></VBox>";
            xml += "<Measure len=\"1/8\"><voice>";
            if (boundary == "other-beam") xml += "<Beam><eid>G_G</eid></Beam>";
            xml += "<Chord><durationType>eighth</durationType><BeamMode>mid</BeamMode>"
                   "<Note><pitch>62</pitch><tpc>16</tpc></Note></Chord></voice></Measure></Staff></Score></museScore>";
            auto opened = g_engine->open(as_bytes(xml));
            ASSERT_TRUE(opened);
            auto &document = **opened;
            auto &master = master_of(document);
            auto *first = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
            auto *second = to_chord(master.last_measure()->first(SegmentType::CHORD_REST)->element(0));
            ASSERT_NE(first->authored_beam(), nullptr);
            if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
            const auto layouts = layout_count(master);
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                engrave::SetProperty{engrave::from_engine(first->authored_beam()->eid()), "StemDirection", engrave::Enum{"down"}})}));
            EXPECT_EQ(first->stem_direction(), DirectionV::DOWN);
            EXPECT_EQ(second->stem_direction(), boundary.empty() ? DirectionV::DOWN : DirectionV::AUTO);
            EXPECT_EQ(layout_count(master), layouts);
        }
    }
}

TEST(Read, NativeGraceBeamDirectionFollowsSourceGraceList) {
    using namespace mu::engraving;
    for (bool warm : {false, true}) {
        auto xml = legacy_segment_fixture("");
        xml.insert(xml.find("<Chord>"), R"(<Beam><eid>F_F</eid></Beam>
<Chord><acciaccatura/><durationType>eighth</durationType><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord>
<Chord><acciaccatura/><durationType>eighth</durationType><Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>)");
        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *main = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
        ASSERT_EQ(main->grace_notes().size(), 2u);
        auto *beam = main->grace_notes().front()->authored_beam();
        ASSERT_NE(beam, nullptr);
        if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        const auto layouts = layout_count(master);
        ASSERT_TRUE(document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(beam->eid()), "StemDirection", engrave::Enum{"down"}})}));
        for (const auto *grace : main->grace_notes()) EXPECT_EQ(grace->stem_direction(), DirectionV::DOWN);
        EXPECT_EQ(main->stem_direction(), DirectionV::AUTO);
        EXPECT_EQ(layout_count(master), layouts);
    }
}

TEST(Read, S14DormantBeamDirectionUsesAuthoredMembers) {
    using namespace mu::engraving;
    for (bool warm : {false, true}) {
        auto xml = legacy_segment_fixture("");
        for (size_t at; (at = xml.find("<durationType>half</durationType>")) != std::string::npos;)
            xml.replace(at, 33, "<durationType>eighth</durationType>");
        xml.insert(xml.find("<Chord>"), "<Beam><eid>F_F</eid></Beam>");
        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *first = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
        auto *second = to_chord(first->segment()->next(SegmentType::CHORD_REST)->element(0));
        auto *beam = first->authored_beam();
        ASSERT_NE(beam, nullptr);
        ASSERT_TRUE(document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(second->eid()), "BeamMode", engrave::Enum{"no"}})}));
        if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        const auto layouts = layout_count(master);
        ASSERT_TRUE(document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(beam->eid()), "StemDirection", engrave::Enum{"down"}})}));
        EXPECT_EQ(beam->direction(), DirectionV::DOWN);
        EXPECT_EQ(first->stem_direction(), DirectionV::DOWN);
        EXPECT_EQ(second->stem_direction(), DirectionV::AUTO);
        EXPECT_EQ(layout_count(master), layouts);
    }
}

TEST(Read, S14MovedBeamRenderingPreservesSourceTrackAndRevision) {
    using namespace mu::engraving;
    auto xml = legacy_segment_fixture("");
    xml.insert(xml.find("</Part>"), "<Staff><StaffType group=\"pitched\"/></Staff>");
    xml.insert(xml.find("<SpannerMap>"),
               "<Staff id=\"2\"><Measure><voice><Rest><durationType>whole</durationType></Rest></voice></Measure></Staff>");
    for (size_t at; (at = xml.find("<durationType>half</durationType>")) != std::string::npos;)
        xml.replace(at, 33, "<durationType>eighth</durationType><staffMove>1</staffMove>");
    xml.insert(xml.find("<Chord>"), "<Beam><eid>F_F</eid></Beam>");
    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    auto *beam = chord->authored_beam();
    ASSERT_NE(beam, nullptr);
    const auto id = engrave::from_engine(beam->eid());
    const auto revision = document.revision();
    for (int pass = 0; pass != 3; ++pass) {
        const auto track = document.get(id, loia::Vec<loia::String>::of("TRACK"));
        ASSERT_TRUE(track);
        EXPECT_EQ(loia::get<int64_t>(track->front().value), 0);
        const auto found = document.query({.types = loia::Vec<loia::String>::of("Beam"), .staves = loia::Vec<loia::i32>::of(0)});
        ASSERT_TRUE(found);
        ASSERT_EQ(found->elements.size(), 1u);
        EXPECT_EQ(found->elements.front().id, id);
        EXPECT_EQ(found->elements.front().staff, 0);
        EXPECT_EQ(document.revision(), revision);
        ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        EXPECT_EQ(beam->v_staff_idx(), 1u);
        if (pass == 1) engrave::DocumentAccess::impl(document).discard_layout_output(master);
    }
}

TEST(Read, S14EndBarlinePreservesRepeatOnlyAtAuthoredBoundaries) {
    using namespace mu::engraving;
    for (const std::string boundary : {"", "line", "page", "section", "frame", "removed-line"}) {
        for (bool warm : {false, true}) {
            SCOPED_TRACE(boundary);
            SCOPED_TRACE(warm);
            auto xml = legacy_segment_fixture("");
            const std::string subtype = boundary == "removed-line" ? "line" : boundary;
            std::string measure_end = "</voice>";
            if (!boundary.empty() && boundary != "frame") measure_end += "<LayoutBreak><subtype>" + subtype + "</subtype></LayoutBreak>";
            measure_end += "</Measure>";
            if (boundary == "frame") measure_end += "<VBox><height>4</height></VBox>";
            measure_end += "<Measure><startRepeat/><voice><Rest><durationType>whole</durationType></Rest></voice></Measure></Staff>";
            xml.insert(xml.find("</voice>"), "<BarLine><subtype>double</subtype></BarLine>");
            const std::string ending = "</voice></Measure></Staff>";
            xml.replace(xml.find(ending), ending.size(), measure_end);
            auto opened = g_engine->open(as_bytes(xml));
            ASSERT_TRUE(opened);
            auto &document = **opened;
            auto &master = master_of(document);
            auto *measure = master.first_measure();
            ASSERT_TRUE(measure->next_measure()->repeat_start());
            auto *bar = measure->end_bar_line();
            ASSERT_NE(bar, nullptr);
            ASSERT_EQ(bar->bar_line_type(), BarLineType::DOUBLE);
            if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
            if (boundary == "removed-line") {
                const auto breaks = document.query({.types = loia::Vec<loia::String>::of("LayoutBreak")});
                ASSERT_TRUE(breaks);
                ASSERT_EQ(breaks->elements.size(), 1u);
                ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::Remove{breaks->elements.front().id})}));
            }
            const auto layouts = layout_count(master);
            const auto changed = document.edit(
                {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(bar->eid()), "BARLINE_TYPE", engrave::Enum{"end"}})});
            ASSERT_TRUE(changed) << changed.error().message.c_str();
            EXPECT_EQ(measure->next_measure()->repeat_start(), !boundary.empty() && boundary != "removed-line");
            EXPECT_EQ(layout_count(master), layouts);
        }
    }
}

TEST(Read, LayoutBreakSubtypeEditsControlFollowingRepeatWithoutLayout) {
    using namespace mu::engraving;
    for (const std::string target : {"nobreak", "line", "page", "section"}) {
        for (bool warm : {false, true}) {
            SCOPED_TRACE(target);
            SCOPED_TRACE(warm);
            auto xml = legacy_segment_fixture("");
            xml.insert(xml.find("</voice>"), "<BarLine><subtype>double</subtype></BarLine>");
            const std::string ending = "</voice></Measure></Staff>";
            const std::string initial = target == "nobreak" ? "line" : "nobreak";
            xml.replace(xml.find(ending), ending.size(),
                        "</voice><LayoutBreak><subtype>" + initial +
                            "</subtype></LayoutBreak></Measure><Measure><startRepeat/><voice><Rest>"
                            "<durationType>whole</durationType></Rest></voice></Measure></Staff>");
            auto opened = g_engine->open(as_bytes(xml));
            ASSERT_TRUE(opened);
            auto &document = **opened;
            auto &master = master_of(document);
            auto *measure = master.first_measure();
            const auto breaks = document.query({.types = loia::Vec<loia::String>::of("LayoutBreak")});
            ASSERT_TRUE(breaks);
            ASSERT_EQ(breaks->elements.size(), 1u);
            if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
            const auto layouts = layout_count(master);
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                engrave::SetProperty{breaks->elements.front().id, "LAYOUT_BREAK", engrave::Enum{loia::String(target)}})}));
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                engrave::SetProperty{engrave::from_engine(measure->end_bar_line()->eid()), "BARLINE_TYPE", engrave::Enum{"end"}})}));
            EXPECT_EQ(measure->next_measure()->repeat_start(), target != "nobreak");
            EXPECT_EQ(layout_count(master), layouts);
            const auto saved = document.export_score({.format = engrave::Format::MSCX});
            ASSERT_TRUE(saved);
            auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
            ASSERT_TRUE(reopened);
            auto *restored = master_of(**reopened).first_measure();
            EXPECT_EQ(restored->line_break(), target == "line");
            EXPECT_EQ(restored->page_break(), target == "page");
            EXPECT_EQ(restored->section_break(), target == "section");
            EXPECT_EQ(restored->no_break(), target == "nobreak");
            EXPECT_EQ(restored->next_measure()->repeat_start(), target != "nobreak");
        }
    }
}

TEST(Read, StartRepeatBarlineEditsUseAuthoredBoundaries) {
    using namespace mu::engraving;
    for (const std::string boundary : {"first", "line", "page", "section", "frame", "wrapped"}) {
        for (const std::string type : {"end", "normal", "end-repeat"}) {
            for (bool warm : {false, true}) {
                SCOPED_TRACE(boundary + ":" + type);
                SCOPED_TRACE(warm);
                auto xml = legacy_segment_fixture("");
                const std::string ending = "</voice></Measure></Staff>";
                if (boundary != "first") {
                    xml.insert(xml.find("</voice>"), "<BarLine><subtype>double</subtype></BarLine>");
                    std::string tail = "</voice>";
                    if (boundary == "line" || boundary == "page" || boundary == "section")
                        tail += "<LayoutBreak><subtype>" + boundary + "</subtype></LayoutBreak>";
                    tail += "</Measure>";
                    if (boundary == "frame") tail += "<VBox><height>4</height></VBox>";
                    tail += "<Measure><voice><Rest><durationType>whole</durationType></Rest></voice></Measure></Staff>";
                    xml.replace(xml.find(ending), ending.size(), tail);
                }
                const auto voice = boundary == "first" ? xml.find("<voice>") : xml.rfind("<voice>");
                xml.insert(voice + 7, "<BarLine><subtype>start-repeat</subtype></BarLine>");
                xml.insert(voice, "<startRepeat/>");
                if (boundary == "wrapped") {
                    xml.insert(xml.find("<Style>") + 7,
                               "<pageWidth>4</pageWidth><pagePrintableWidth>2</pagePrintableWidth><minMeasureWidth>16</minMeasureWidth>");
                }
                auto opened = g_engine->open(as_bytes(xml));
                ASSERT_TRUE(opened);
                auto &document = **opened;
                auto &master = master_of(document);
                auto *measure = boundary == "first" ? master.first_measure() : master.first_measure()->next_measure();
                auto *bar = to_bar_line(measure->first(SegmentType::START_REPEAT_BAR_LINE)->element(0));
                ASSERT_NE(bar, nullptr);
                const auto bar_id = engrave::from_engine(bar->eid());
                if (warm) {
                    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                    if (boundary == "wrapped") EXPECT_NE(measure->system(), measure->prev_measure()->system());
                }
                const auto layouts = layout_count(master);
                ASSERT_TRUE(document.edit(
                    {loia::Vec<engrave::Op>::of(engrave::SetProperty{bar_id, "BARLINE_TYPE", engrave::Enum{loia::String(type)}})}));
                EXPECT_EQ(measure->repeat_start(), type == "end-repeat" && boundary != "wrapped");
                if (auto *prev = measure->prev_measure()) {
                    EXPECT_EQ(prev->repeat_end(), boundary == "wrapped" && type == "end-repeat");
                    if (boundary != "wrapped") EXPECT_EQ(prev->end_bar_line()->bar_line_type(), BarLineType::DOUBLE);
                }
                EXPECT_EQ(layout_count(master), layouts);
                const auto saved = document.export_score({.format = engrave::Format::MSCX});
                ASSERT_TRUE(saved);
                auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
                ASSERT_TRUE(reopened);
                auto *restored = master_of(**reopened).first_measure();
                if (boundary != "first") restored = restored->next_measure();
                EXPECT_EQ(restored->repeat_start(), type == "end-repeat" && boundary != "wrapped");
                if (auto *prev = restored->prev_measure()) EXPECT_EQ(prev->repeat_end(), boundary == "wrapped" && type == "end-repeat");
            }
        }
    }
}

TEST(Read, S14BeamCrossStaffValidationUsesCurrentSourceMoves) {
    using namespace mu::engraving;
    auto xml = legacy_segment_fixture("");
    xml.insert(xml.find("</Part>"), "<Staff><StaffType group=\"pitched\"/></Staff>");
    xml.insert(xml.find("<SpannerMap>"),
               "<Staff id=\"2\"><Measure><voice><Rest><durationType>whole</durationType></Rest></voice></Measure></Staff>");
    for (size_t at; (at = xml.find("<durationType>half</durationType>")) != std::string::npos;)
        xml.replace(at, 33, "<durationType>eighth</durationType>");
    xml.insert(xml.find("<Chord>"), "<Beam><eid>F_F</eid></Beam>");
    for (bool warm : {false, true}) {
        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *first = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
        auto *second = to_chord(first->segment()->next(SegmentType::CHORD_REST)->element(0));
        auto *beam = first->authored_beam();
        ASSERT_NE(beam, nullptr);
        ASSERT_TRUE(document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(second->eid()), "staffMove", int64_t{1}})}));
        if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        const auto layouts = layout_count(master);
        const auto id = engrave::from_engine(beam->eid());
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{id, "crossStaffMove", int64_t{-1}},
                                                              engrave::SetProperty{id, "StemDirection", engrave::Enum{"down"}})}));
        EXPECT_EQ(beam->cross_staff_move(), -1);
        EXPECT_EQ(beam->direction(), DirectionV::AUTO);
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
            engrave::SetProperty{engrave::from_engine(second->eid()), "staffMove", int64_t{0}},
            engrave::SetProperty{id, "crossStaffMove", int64_t{0}}, engrave::SetProperty{id, "StemDirection", engrave::Enum{"down"}})}));
        EXPECT_EQ(beam->cross_staff_move(), 0);
        EXPECT_EQ(beam->direction(), DirectionV::DOWN);
        EXPECT_EQ(first->stem_direction(), DirectionV::DOWN);
        EXPECT_EQ(second->stem_direction(), DirectionV::DOWN);
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{id, "crossStaffMove", int64_t{-1}})}));
        EXPECT_EQ(beam->cross_staff_move(), 0);
        EXPECT_EQ(layout_count(master), layouts);
    }
}

TEST(Read, AuthoredBeamPositionSurvivesRegroupingAndFullLayout) {
    using namespace mu::engraving;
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
    ASSERT_TRUE(document.page_count());
    ASSERT_TRUE(document.edit(
        {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(second->eid()), "BeamMode", engrave::Enum{"no"}})}));
    ASSERT_TRUE(document.page_count());
    EXPECT_EQ(first->beam(), nullptr);
    ASSERT_TRUE(document.edit(
        {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(second->eid()), "BeamMode", engrave::Enum{"auto"}})}));
    const auto range = document.render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(range);
    EXPECT_EQ(first->beam(), authored);
    ASSERT_FALSE(authored->beam_fragments().empty());
    EXPECT_DOUBLE_EQ(authored->beam_fragments().front()->py1[0] / authored->spatium(), 1.25);
    EXPECT_DOUBLE_EQ(authored->beam_fragments().front()->py2[0] / authored->spatium(), 2.5);
    master.do_layout();
    const auto full = document.render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(full);
    EXPECT_EQ(range->pages, full->pages);
    EXPECT_EQ(first->beam(), authored);
    EXPECT_TRUE(engrave::resolve(master, engrave::from_engine(authored->eid())));
    ASSERT_TRUE(document.edit(
        {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(authored->eid()), "BEAM_POS", engrave::Point{5.25, 6.75}},
                                    engrave::SetProperty{engrave::from_engine(authored->eid()), "noSlope", true})}));
    ASSERT_TRUE(document.page_count());
    EXPECT_DOUBLE_EQ(authored->beam_fragments().front()->py1[0] / authored->spatium(), 6.0);
    EXPECT_DOUBLE_EQ(authored->beam_fragments().front()->py2[0] / authored->spatium(), 6.0);
    ASSERT_TRUE(document.edit(
        {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(first->eid()), "color", engrave::Color{20, 40, 60}},
                                    engrave::SetProperty{engrave::from_engine(authored->eid()), "StemDirection", engrave::Enum{"down"}})}));
    EXPECT_EQ(first->stem_direction(), DirectionV::DOWN);
    EXPECT_EQ(second->stem_direction(), DirectionV::DOWN);
    ASSERT_TRUE(document.edit(
        {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(second->eid()), "BeamMode", engrave::Enum{"no"}})}));
    ASSERT_TRUE(document.page_count());
    EXPECT_EQ(second->stem_direction(), DirectionV::DOWN);
    const auto saved = document.export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(saved);
    auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
    ASSERT_TRUE(reopened);
    const auto restored = engrave::resolve(master_of(**reopened), engrave::from_engine(second->eid()));
    ASSERT_TRUE(restored);
    EXPECT_EQ(to_chord(restored->object)->stem_direction(), DirectionV::DOWN);
}

TEST(Read, IndividualTabStemSuppressionOnlyDetachesRenderedBeams) {
    using namespace mu::engraving;
    for (bool authored : {false, true}) {
        auto xml = legacy_segment_fixture("");
        xml.replace(xml.find("<StaffType group=\"pitched\"/>"), 28,
                    "<StaffType group=\"tablature\"><lines>6</lines><stemless>0</stemless><stemsThrough>1</stemsThrough></StaffType>");
        xml.insert(xml.find("<Channel>"), "<StringData><frets>24</frets><string>40</string><string>45</string>"
                                          "<string>50</string><string>55</string><string>59</string><string>64</string></StringData>");
        for (size_t at; (at = xml.find("<durationType>half</durationType>")) != std::string::npos;)
            xml.replace(at, 33, "<durationType>eighth</durationType>");
        if (authored) xml.insert(xml.find("<Chord>"), "<Beam><eid>F_F</eid><Fragment><y1>1.25</y1><y2>2.5</y2></Fragment></Beam>");
        xml.insert(xml.find("<durationType>"), "<noStem>1</noStem>");
        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *first = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
        const auto cold = document.export_score({.format = engrave::Format::MSCX});
        ASSERT_TRUE(cold);
        ASSERT_TRUE(document.page_count());
        EXPECT_EQ(first->beam(), nullptr);
        const auto warm = document.export_score({.format = engrave::Format::MSCX});
        ASSERT_TRUE(warm);
        EXPECT_EQ(*cold, *warm);
        if (authored) EXPECT_TRUE(engrave::resolve(master, engrave::from_engine(first->authored_beam()->eid())));
        ASSERT_TRUE(document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(first->eid()), "color", engrave::Color{20, 40, 60}})}));
        ASSERT_TRUE(document.page_count());
        master.layout_data_store()->clear();
        ASSERT_TRUE(document.page_count());
        EXPECT_EQ(first->beam(), nullptr);
    }
}

TEST(Read, AutomaticBeamsStayOutsideSourceAndHandlesAcrossRegrouping) {
    using namespace mu::engraving;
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
    const auto cold = document.export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(cold);
    const auto cold_beams = document.query({.types = loia::Vec<loia::String>::of("Beam")});
    ASSERT_TRUE(cold_beams);
    EXPECT_TRUE(cold_beams->elements.empty());
    ASSERT_TRUE(document.page_count());
    ASSERT_NE(first->beam(), nullptr);
    EXPECT_EQ(first->beam(), second->beam());
    ASSERT_NE(first->beamlet(), nullptr);
    EXPECT_EQ(first->authored_beam(), nullptr);
    EXPECT_EQ(second->authored_beam(), nullptr);
    EXPECT_FALSE(source_object(*first->beam()));
    EXPECT_FALSE(engrave::takes_id(*first->beam()));
    EXPECT_FALSE(engrave::address_of(*first->beam()));
    engrave::assign_missing_ids(master);
    EXPECT_FALSE(engrave::resolve(master, engrave::from_engine(first->beam()->eid())));
    EXPECT_FALSE(
        document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(first->beam()->eid()), "growLeft", 0.5})}));
    const auto warm_beams = document.query({.types = loia::Vec<loia::String>::of("Beam")});
    ASSERT_TRUE(warm_beams);
    EXPECT_TRUE(warm_beams->elements.empty());
    const auto warm = document.export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(warm);
    EXPECT_EQ(*cold, *warm);
    master.layout_data_store()->clear();
    EXPECT_EQ(first->beamlet(), nullptr);
    EXPECT_EQ(first->beam(), nullptr);
    ASSERT_TRUE(document.page_count());
    ASSERT_NE(first->beamlet(), nullptr);
    const auto edited = document.edit(
        {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(second->eid()), "BeamMode", engrave::Enum{"no"}})});
    ASSERT_TRUE(edited) << edited.error().message.c_str();
    EXPECT_EQ(first->beam(), nullptr);
    master.do_layout_range(Fraction(0, 1), Fraction(1, 1));
    EXPECT_EQ(first->beam(), nullptr);
    EXPECT_EQ(second->beam(), nullptr);
    const auto range = document.render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(range);
    master.do_layout();
    const auto full = document.render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(full);
    EXPECT_EQ(range->pages, full->pages);
    master.layout_data_store()->clear();
    EXPECT_EQ(first->beamlet(), nullptr);
    EXPECT_EQ(first->beam(), nullptr);
}

TEST(Read, BeamManualLegacyOrdinalsAndDirectionsSurviveLayout) {
    using namespace mu::engraving;
    for (const std::string version : {"4.60", "5.00"}) {
        auto input = read_text(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/layout_elements.mscx"));
        const auto score_version = input.find("version=\"", input.find("<museScore"));
        input.replace(score_version + 9, 4, version);
        input.insert(input.find("<Beam>") + 6, R"(<Fragment><y1>1.25</y1><y2>2.5</y2></Fragment>
<Fragment no="2"><y1>3.75</y1><y2>4.5</y2></Fragment>
<Fragment no="0" direction="1"><y1>-1.25</y1><y2>-2.5</y2></Fragment>)");
        auto document = g_engine->open(as_bytes(input));
        ASSERT_TRUE(document) << document.error().message.c_str();
        const auto find = [](Score &score) {
            Beam *result = nullptr;
            score.scan_elements([&](EngravingItem *item) {
                if (!item->is_note()) return;
                auto *beam = to_note(item)->chord()->beam();
                if (beam && beam->authored_overrides.find({AuthoredChildRole::BEAM_FRAGMENT, 2, 0}, Pid::BEAM_POS)) result = beam;
            });
            return result;
        };
        auto *beam = find(master_of(**document));
        ASSERT_NE(beam, nullptr);
        EXPECT_TRUE(beam->beam_fragments().empty());
        EXPECT_TRUE(beam->beam_segments().empty());
        EXPECT_DOUBLE_EQ(beam->beam_pos().first, 3.75);
        EXPECT_DOUBLE_EQ(beam->beam_pos().second, 4.5);
        const auto beam_id = engrave::from_engine(beam->eid());
        const auto source = beam->authored_overrides.entries;
        const auto bytes = legacy_override_write(beam);
        EXPECT_NE(bytes.find("no=\"2\""), std::string::npos);
        EXPECT_NE(bytes.find("direction=\"1\""), std::string::npos);
        ASSERT_TRUE((*document)->page_count());
        beam = find(master_of(**document));
        ASSERT_NE(beam, nullptr);
        EXPECT_EQ(legacy_override_write(beam), bytes);
        ASSERT_FALSE(beam->beam_fragments().empty());
        EXPECT_DOUBLE_EQ(beam->beam_fragments().front()->py1[0] / beam->spatium(), 1.25);
        EXPECT_DOUBLE_EQ(beam->beam_fragments().front()->py2[0] / beam->spatium(), 2.5);
        ASSERT_EQ(beam->authored_overrides.entries.size(), source.size());
        for (size_t i = 0; i < source.size(); ++i) EXPECT_EQ(beam->authored_overrides.entries[i].value, source[i].value);
        for (auto *fragment : beam->beam_fragments()) {
            fragment->py1[0] = 99;
            fragment->py2[0] = -99;
        }
        EXPECT_EQ(legacy_override_write(beam), bytes);
        auto saved = (*document)->export_score({.format = engrave::Format::MSCX, .native_version = "5.00"});
        ASSERT_TRUE(saved) << saved.error().message.c_str();
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        ASSERT_TRUE(reopened) << reopened.error().message.c_str();
        auto *restored = find(master_of(**reopened));
        ASSERT_NE(restored, nullptr);
        EXPECT_EQ(legacy_override_write(restored), bytes);
        std::unique_ptr<Beam> copy(restored->clone());
        EXPECT_EQ(copy->authored_overrides.entries.size(), source.size());
        const auto edited = (*document)->edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{beam_id, "BEAM_POS", engrave::Point{5.25, 6.75}},
                                        engrave::SetProperty{beam_id, "noSlope", true}, engrave::SetProperty{beam_id, "growLeft", 0.5})});
        ASSERT_TRUE(edited) << edited.error().message.c_str();
        EXPECT_DOUBLE_EQ(beam->beam_pos().first, 6.0);
        EXPECT_DOUBLE_EQ(beam->beam_pos().second, 6.0);
        EXPECT_DOUBLE_EQ(beam->grow_left(), 0.5);
        const auto same =
            (*document)->edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{beam_id, "BEAM_POS", engrave::Point{6.0, 6.0}})});
        ASSERT_TRUE(same);
        EXPECT_EQ(same->revision, edited->revision);
        const auto authored = beam->elements();
        master_of(**document).layout_data_store()->clear();
        EXPECT_TRUE(beam->beam_fragments().empty());
        EXPECT_TRUE(beam->beam_segments().empty());
        ASSERT_TRUE((*document)->page_count());
        EXPECT_EQ(beam->elements(), authored);
        EXPECT_TRUE(engrave::resolve(master_of(**document), beam_id));
    }
}
