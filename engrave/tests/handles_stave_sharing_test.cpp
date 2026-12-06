#include "engraving/dom/dummyparent.h"
#include "engraving/dom/keysig.h"
#include "handles_test_fixture.h"

using namespace handles_test;

// A shared staff shows its mapped origins' notes, so a Jianpu digit and its octave dots
// count from the key of the origin they came from at each map, not from the shared
// staff's own C.
TEST(StaveSharingOutput, SharedJianpuDigitsCountFromTheMappedOriginKey) {
    using namespace mu::engraving;
    auto xml = read_text(engrave::fs::join(g_source_root, "tests/data/inputs/stave-sharing.mscx"));
    constexpr std::string_view jianpu = R"(<StaffType group="jianpu"><name>jianpu</name><lines>0</lines></StaffType>)";
    for (const std::string_view eid : {"<eid>B_B</eid>", "<eid>C_C</eid>"}) xml.insert(xml.find(eid) + eid.size(), jianpu);
    // D major on the first origin; the same signature numbered as E minor ("6=E") on the second.
    const std::pair<int, std::string_view> keys[] = {
        {3, "<KeySig><concertKey>2</concertKey></KeySig>"},
        {4, "<KeySig><concertKey>2</concertKey><jianpuNumbering>custom</jianpuNumbering><jianpuTonicKey>E</jianpuTonicKey>"
            "<jianpuTonicMode>minor</jianpuTonicMode></KeySig>"},
    };
    for (const auto &[staff, keysig] : keys) {
        const auto start = xml.find(to_std(loia::format("<Staff id=\"{}\">", staff)));
        xml.insert(xml.find("<voice>", start) + std::string_view("<voice>").size(), keysig);
    }
    // Every measure plays D5 then E5.
    for (const auto &[from, to] : {std::pair{"<pitch>74</pitch><tpc>16", "<pitch>76</pitch><tpc>18"},
                                   std::pair{"<pitch>72</pitch><tpc>14", "<pitch>74</pitch><tpc>16"}}) {
        for (size_t pos = xml.find(from); pos != std::string::npos; pos = xml.find(from, pos + std::string_view(to).size()))
            xml.replace(pos, std::string_view(from).size(), to);
    }
    // The first origin on the upper shared staff, then on the lower one.
    xml.insert(xml.find("</SharedPart>"),
               R"(<StaveSharingState tick="0/1"><trackMap origin="8" shared="0"/><trackMap origin="12" shared="4"/></StaveSharingState>)"
               R"(<StaveSharingState tick="1/1"><trackMap origin="8" shared="4"/><trackMap origin="12" shared="0"/></StaveSharingState>)");
    auto document = open_text(xml);
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    ASSERT_TRUE(master.staff(0)->is_jianpu_staff(Fraction(0, 1)));
    ASSERT_EQ(master.staff(0)->key(Fraction(0, 1)), Key::C);
    const auto cold = source_native(master);

    struct Expected {
        Fraction tick;
        track_idx_t track;
        std::string_view digit;
        size_t dots_above;
    };

    // Under D major D5 is "1" and E5 "2", two octaves above D3; numbered from E minor
    // they are "5" and "6", one octave above the "6" of E3. In C they would be "2" and "3".
    const Expected expected[] = {
        {{0, 1}, 0, "1", 2}, {{1, 2}, 0, "2", 2}, {{0, 1}, 4, "5", 1}, {{1, 2}, 4, "6", 1},
        {{1, 1}, 0, "5", 1}, {{3, 2}, 0, "6", 1}, {{1, 1}, 4, "1", 2}, {{3, 2}, 4, "2", 2},
    };
    for (int cycle = 0; cycle < 2; ++cycle) {
        SCOPED_TRACE(cycle);
        ASSERT_TRUE((*document)->render({.format = engrave::RenderFormat::SVG}));
        const auto *part = master.shared_parts().front();
        for (const Fraction tick : {Fraction(0, 1), Fraction(1, 1)}) {
            ASSERT_NE(part->rendered_state_at_tick(tick), nullptr);
            EXPECT_TRUE(part->rendered_state_at_tick(tick)->is_user_map_valid) << tick.ticks();
        }
        for (const auto &[tick, track, digit, dots_above] : expected) {
            SCOPED_TRACE(to_std(loia::format("tick {} on track {}", tick.ticks(), track)));
            auto *segment = master.tick2segment(tick, true, SegmentType::CHORD_REST);
            ASSERT_NE(segment, nullptr);
            auto *shown = segment->effective_element(track);
            ASSERT_TRUE(shown && shown->is_chord() && shown->is_layout_copy());
            const Note *note = to_chord(shown)->up_note();
            EXPECT_EQ(to_std(note->jianpu_digit()), digit);
            EXPECT_TRUE(note->jianpu_accidental().empty());
            ASSERT_EQ(note->jianpu_octave_dots().size(), dots_above);
            for (const auto &dot : note->jianpu_octave_dots()) EXPECT_TRUE(dot.above);
        }
        EXPECT_EQ(source_native(master), cold);
        master.layout_data_store()->clear();
    }
}

TEST(StaveSharingOutput, UnisonRenderingPreservesAuthoredSourceAndHandles) {
    using namespace mu::engraving;
    auto document = open_path(engrave::fs::join(g_source_root, "tests/data/inputs/stave-sharing.mscx"));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    ASSERT_EQ(master.shared_parts().size(), 1u);
    auto *part = master.shared_parts().front();
    ASSERT_EQ(part->origin_parts().size(), 2u);
    auto *segment = master.first_measure()->first(SegmentType::CHORD_REST);
    auto *authored_rest = segment->element(0);
    ASSERT_TRUE(authored_rest && authored_rest->is_rest());
    auto *origin = to_chord(segment->element(8))->up_note();
    EXPECT_EQ(origin->pitch(), 72);
    const auto objects = engrave::document_objects(master);
    const auto handles = master.eid_register()->size();
    const auto cold = source_native(master);
    EXPECT_NE(cold.find("<SharedPart"), std::string::npos);
    EXPECT_NE(cold.find("<sharedPart>A_A</sharedPart>"), std::string::npos);
    for (int cycle = 0; cycle < 2; ++cycle) {
        auto svg = (*document)->render({.format = engrave::RenderFormat::SVG});
        ASSERT_TRUE(svg) << svg.error().message.c_str();
        ASSERT_EQ(svg->pages.size(), 1u);
        EXPECT_GT(svg->pages.front().size(), 1000u);
        auto *shown = segment->effective_element(0);
        ASSERT_TRUE(shown && shown->is_chord());
        EXPECT_EQ(to_chord(shown)->up_note()->pitch(), 72);
        EXPECT_GT(to_chord(shown)->up_note()->width(), 0.0);
        EXPECT_EQ(to_chord(shown)->up_note()->origin_items().size(), 2u);
        EXPECT_EQ(master.layout_copy(*origin), to_chord(shown)->up_note());
        EXPECT_FALSE(source_object(*shown));
        EXPECT_EQ(segment->element(0), authored_rest);
        EXPECT_EQ(part->track_map_at_tick(Fraction(0, 1)), (SharedTrackMap{{{8, 0}, {12, 0}}}));
        EXPECT_EQ(engrave::document_objects(master), objects);
        EXPECT_EQ(master.eid_register()->size(), handles);
        EXPECT_EQ(source_native(master), cold);
        ASSERT_FALSE(segment->rendered_annotations().empty());
        EXPECT_TRUE(segment->rendered_annotations().back()->is_stave_sharing_label());
        EXPECT_TRUE(segment->annotations().empty());
        size_t labels_drawn = 0;
        segment->scan_elements([&](auto *item) {
            if (item->is_stave_sharing_label()) ++labels_drawn;
        });
        EXPECT_EQ(labels_drawn, 1u);
        EXPECT_TRUE(master.systems().front()->staff(0)->show());
        EXPECT_FALSE(master.systems().front()->staff(2)->show());
        EXPECT_FALSE(master.systems().front()->staff(3)->show());
        master.layout_data_store()->clear();
        EXPECT_EQ(segment->effective_element(0), authored_rest);
        EXPECT_EQ(master.layout_copy(*origin), nullptr);
        EXPECT_EQ(source_native(master), cold);
    }
}

TEST(StaveSharingOutput, TiesAndSlursRemainOutsideSourceSpannerMembership) {
    using namespace mu::engraving;
    auto document = open_path(engrave::fs::join(g_source_root, "tests/data/inputs/stave-sharing.mscx"));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    auto *first = master.first_measure()->first(SegmentType::CHORD_REST);
    auto *second = first->next(SegmentType::CHORD_REST);
    for (track_idx_t track : {8u, 12u}) {
        auto *start = to_chord(first->element(track))->up_note();
        auto *end = to_chord(second->element(track))->up_note();
        end->set_pitch(72);
        end->set_tpc1(14);
        end->set_tpc2(14);
        auto *tie = Factory::create_tie(start);
        tie->set_note_span(start, end);
        master.add_element(tie);
        tie->assign_new_eid();
        auto *slur = Factory::create_slur(master.dummy());
        slur->set_track(track);
        slur->set_track2(track);
        slur->set_tick(first->tick());
        slur->set_tick2(second->tick());
        master.add_element(slur);
        slur->assign_new_eid();
    }
    const auto objects = engrave::document_objects(master);
    const auto spans = master.spanner_list();
    const auto cold = source_native(master);
    for (int cycle = 0; cycle < 2; ++cycle) {
        ASSERT_TRUE((*document)->render({.format = engrave::RenderFormat::SVG}));
        const auto &shared = master.layout_data_store()->score_output().shared_spanners;
        EXPECT_EQ(std::ranges::count_if(shared, [](auto *sp) { return sp->is_tie(); }), 1);
        EXPECT_EQ(std::ranges::count_if(shared, [](auto *sp) { return sp->is_slur(); }), 1);
        for (auto *span : shared) {
            EXPECT_FALSE(source_object(*span));
            EXPECT_FALSE(span->segments_empty());
            ASSERT_NE(span->start_element(), nullptr);
            ASSERT_NE(span->end_element(), nullptr);
            EXPECT_FALSE(source_object(*span->start_element()));
            EXPECT_FALSE(source_object(*span->end_element()));
        }
        EXPECT_EQ(master.spanner_list(), spans);
        EXPECT_EQ(engrave::document_objects(master), objects);
        EXPECT_EQ(source_native(master), cold);
        master.layout_data_store()->clear();
    }
}

TEST(StaveSharingOutput, StaffEditsRebaseAuthoredTracksAcrossCheckpointRestoreAndSave) {
    using namespace mu::engraving;
    auto xml = read_text(engrave::fs::join(g_source_root, "tests/data/inputs/stave-sharing.mscx"));
    for (int id = 4; id >= 1; --id) {
        const auto tag = to_std(loia::format("<Staff id=\"{}\">", id));
        xml.replace(xml.find(tag), tag.size(), to_std(loia::format("<Staff id=\"{}\">", id + 1)));
    }
    xml.insert(xml.find("<SharedPart>"), "<Part><Staff/><Instrument id=\"flute\"/></Part>");
    xml.insert(xml.find("<Staff id=\"2\">"),
               "<Staff id=\"1\"><Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>"
               "<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure></Staff>");
    xml.insert(xml.find("</SharedPart>"),
               R"(<StaveSharingState tick="0/1"><trackMap origin="12" shared="4"/><trackMap origin="16" shared="8"/></StaveSharingState>)");
    auto document = open_text(xml);
    ASSERT_TRUE(document);
    const Fraction tick(0, 1);
    const SharedTrackMap original{{{12, 4}, {16, 8}}};
    const auto check = [&](engrave::Document &doc, const SharedTrackMap &expected) {
        auto &master = master_of(doc);
        ASSERT_EQ(master.shared_parts().size(), 1u);
        const auto *state = master.shared_parts().front()->exact_authored_state(tick);
        ASSERT_NE(state, nullptr);
        EXPECT_EQ(state->user_track_map, expected);
    };
    const auto edit = [&](auto operation, const SharedTrackMap &before, const SharedTrackMap &after) {
        ASSERT_TRUE((*document)->checkpoint("before"));
        auto &master = master_of(**document);
        auto *session = master.mutation_session();
        session->begin();
        operation(master);
        session->end();
        engrave::assign_missing_ids(master);
        check(**document, after);
        auto reopened = open_text(source_native(master));
        ASSERT_TRUE(reopened);
        check(**reopened, after);
        ASSERT_TRUE((*document)->checkpoint("after"));
        ASSERT_TRUE((*document)->restore_checkpoint("before"));
        check(**document, before);
        ASSERT_TRUE((*document)->restore_checkpoint("after"));
        check(**document, after);
    };
    check(**document, original);
    const SharedTrackMap inserted{{{16, 8}, {20, 12}}};
    edit([](MasterScore &master) { master.insert_staff_tracked(Factory::create_staff(master.parts().front()), 0); }, original, inserted);
    edit([](MasterScore &master) { master.cmd_remove_staff(0); }, inserted, original);
    edit(
        [](MasterScore &master) {
            auto order = loia::Vec<staff_idx_t>::of(1, 2, 0, 4, 3);
            master.sort_staves(order);
        },
        original, SharedTrackMap{{{12, 4}, {16, 0}}});
    edit([](MasterScore &master) { master.cmd_remove_staff(1); }, SharedTrackMap{{{12, 4}, {16, 0}}}, SharedTrackMap{{{12, 0}}});
    ASSERT_TRUE((*document)->render({.format = engrave::RenderFormat::SVG}));
    const auto *state = master_of(**document).shared_parts().front()->rendered_state_at_tick(tick);
    ASSERT_NE(state, nullptr);
    EXPECT_FALSE(state->is_user_map_valid);
    EXPECT_EQ(state->shared_track_map, (SharedTrackMap{{{8, 0}, {12, 0}}}));
}

TEST(StaveSharingOutput, InvalidAuthoredMapsKeepAllOriginNotesVisible) {
    using namespace mu::engraving;
    const auto source = read_text(engrave::fs::join(g_source_root, "tests/data/inputs/stave-sharing.mscx"));
    for (const std::string_view entries : {
             "",
             R"(<trackMap origin="8" shared="4"/>)",
             R"(<trackMap origin="8" shared="4"/><trackMap origin="12" shared="4"/><trackMap origin="8" shared="4"/>)",
             R"(<trackMap origin="8" shared="4"/><trackMap origin="12" shared="4"/><trackMap origin="8" shared="0"/>)",
         }) {
        SCOPED_TRACE(entries);
        auto xml = source;
        xml.insert(xml.find("</SharedPart>"), to_std(loia::format(R"(<StaveSharingState tick="0/1">{}</StaveSharingState>)",
                                                                  loia::StrView(entries.data(), entries.size()))));
        auto document = open_text(xml);
        ASSERT_TRUE(document);
        auto &master = master_of(**document);
        ASSERT_TRUE((*document)->render({.format = engrave::RenderFormat::SVG}));
        const auto *state = master.shared_parts().front()->rendered_state_at_tick(Fraction(0, 1));
        ASSERT_NE(state, nullptr);
        EXPECT_FALSE(state->is_user_map_valid);
        EXPECT_EQ(state->shared_track_map, (SharedTrackMap{{{8, 0}, {12, 0}}}));
        auto *segment = master.first_measure()->first(SegmentType::CHORD_REST);
        const auto *rendered = to_chord(segment->effective_element(0))->up_note();
        EXPECT_EQ(rendered->pitch(), 72);
        for (const auto track : {8u, 12u}) EXPECT_EQ(master.layout_copy(*to_chord(segment->element(track))->up_note()), rendered);
    }
}

TEST(StaveSharingOutput, CrossingSlurResolvesEachEndpointAndHairpinStaysOnStaff) {
    using namespace mu::engraving;
    const auto source = read_text(engrave::fs::join(g_source_root, "tests/data/inputs/stave-sharing.mscx"));
    for (bool system_break : {false, true}) {
        SCOPED_TRACE(system_break);
        auto xml = source;
        if (system_break) xml.insert(xml.find("<voice>"), "<LayoutBreak><subtype>line</subtype></LayoutBreak>");
        auto document = open_text(xml);
        ASSERT_TRUE(document);
        auto &master = master_of(**document);
        auto *first = master.first_measure()->first(SegmentType::CHORD_REST);
        auto *second = first->next(SegmentType::CHORD_REST);
        if (system_break) {
            first = second;
            second = master.first_measure()->next_measure()->first(SegmentType::CHORD_REST);
        }
        auto *part = master.shared_parts().front();
        part->set_authored_state(Fraction(0, 1), {SharedTrackMap{{{8, 0}, {12, 1}}}, false});
        part->set_authored_state(second->tick(), {SharedTrackMap{{{8, 1}, {12, 0}}}, false});
        auto *slur = Factory::create_slur(master.dummy());
        auto *hairpin = Factory::create_hairpin(master.dummy());
        for (Spanner *span : {static_cast<Spanner *>(slur), static_cast<Spanner *>(hairpin)}) {
            span->set_track(8);
            span->set_track2(8);
            span->set_tick(first->tick());
            span->set_tick2(second->tick());
            master.add_element(span);
            span->assign_new_eid();
        }
        const auto cold = source_native(master);
        ASSERT_TRUE((*document)->render({.format = engrave::RenderFormat::SVG}));
        EXPECT_EQ(first->system() != second->system(), system_break);
        const auto *shared_slur = to_slur(master.layout_copy(*slur));
        ASSERT_NE(shared_slur, nullptr);
        EXPECT_EQ(shared_slur->track(), 0u);
        EXPECT_EQ(shared_slur->track2(), 1u);
        EXPECT_EQ(shared_slur->start_element(), first->effective_element(0));
        EXPECT_EQ(shared_slur->end_element(), second->effective_element(1));
        const auto *shared_hairpin = to_hairpin(master.layout_copy(*hairpin));
        ASSERT_NE(shared_hairpin, nullptr);
        EXPECT_EQ(shared_hairpin->track(), 0u);
        EXPECT_EQ(shared_hairpin->track2(), 0u);
        EXPECT_EQ(shared_hairpin->voice_assignment(), VoiceAssignment::ALL_VOICE_IN_STAFF);
        EXPECT_FALSE(shared_hairpin->segments_empty());
        EXPECT_EQ(source_native(master), cold);
    }
}
