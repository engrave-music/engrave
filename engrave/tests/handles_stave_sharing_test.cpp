#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.score.dom;
import engrave.test_core;

using namespace handles_test;

// A shared staff shows its mapped origins' notes, so a Jianpu digit and its octave dots
// count from the key of the origin they came from at each map, not from the shared
// staff's own C.
TEST("StaveSharingOutput/SharedJianpuDigitsCountFromTheMappedOriginKey") {
    using namespace engrave::score;
    auto xml = read_text(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/stave-sharing.mscx"));
    constexpr loia::StrView jianpu = R"(<StaffType group="jianpu"><name>jianpu</name><lines>0</lines></StaffType>)";
    for (const loia::StrView eid : {"<eid>B_B</eid>", "<eid>C_C</eid>"}) {
        const auto pos = xml.find(eid);
        REQUIRE(pos);
        xml = spliced(xml, *pos + eid.size(), 0, jianpu);
    }
    // D major on the first origin; the same signature numbered as E minor ("6=E") on the second.
    const loia::Pair<int, loia::StrView> keys[] = {
        {3, "<KeySig><concertKey>2</concertKey></KeySig>"},
        {4, "<KeySig><concertKey>2</concertKey><jianpuNumbering>custom</jianpuNumbering><jianpuTonicKey>E</jianpuTonicKey>"
            "<jianpuTonicMode>minor</jianpuTonicMode></KeySig>"},
    };
    for (const auto &[staff, keysig] : keys) {
        const auto start = xml.find(loia::format("<Staff id=\"{}\">", staff));
        REQUIRE(start);
        const auto voice = xml.find("<voice>", *start);
        REQUIRE(voice);
        xml = spliced(xml, *voice + loia::StrView("<voice>").size(), 0, keysig);
    }
    // Every measure plays D5 then E5.
    const loia::Pair<loia::StrView, loia::StrView> replacements[] = {
        {"<pitch>74</pitch><tpc>16", "<pitch>76</pitch><tpc>18"},
        {"<pitch>72</pitch><tpc>14", "<pitch>74</pitch><tpc>16"},
    };
    for (const auto &[from, to] : replacements) {
        for (auto pos = xml.find(from); pos; pos = xml.find(from, *pos + to.size())) xml = spliced(xml, *pos, from.size(), to);
    }
    // The first origin on the upper shared staff, then on the lower one.
    {
        const auto pos = xml.find("</SharedPart>");
        REQUIRE(pos);
        xml = spliced(
            xml, *pos, 0,
            R"(<StaveSharingState tick="0/1"><trackMap origin="8" shared="0"/><trackMap origin="12" shared="4"/></StaveSharingState>)"
            R"(<StaveSharingState tick="1/1"><trackMap origin="8" shared="4"/><trackMap origin="12" shared="0"/></StaveSharingState>)");
    }
    auto document = open_text(xml);
    REQUIRE(document);
    auto &master = master_of(**document);
    REQUIRE(master.staff(0)->is_jianpu_staff(Fraction(0, 1)));
    REQUIRE(master.staff(0)->key(Fraction(0, 1)) == Key::C);
    const auto cold = source_native(master);

    struct Expected {
        Fraction tick;
        track_idx_t track;
        loia::StrView digit;
        loia::usize dots_above;
    };

    // Under D major D5 is "1" and E5 "2", two octaves above D3; numbered from E minor
    // they are "5" and "6", one octave above the "6" of E3. In C they would be "2" and "3".
    const Expected expected[] = {
        {{0, 1}, 0, "1", 2}, {{1, 2}, 0, "2", 2}, {{0, 1}, 4, "5", 1}, {{1, 2}, 4, "6", 1},
        {{1, 1}, 0, "5", 1}, {{3, 2}, 0, "6", 1}, {{1, 1}, 4, "1", 2}, {{3, 2}, 4, "2", 2},
    };
    for (int cycle = 0; cycle < 2; ++cycle) {
        INFO("{}", cycle);
        REQUIRE((*document)->render({.format = engrave::RenderFormat::SVG}));
        const auto *part = master.shared_parts().front();
        for (const Fraction tick : {Fraction(0, 1), Fraction(1, 1)}) {
            REQUIRE(part->rendered_state_at_tick(tick) != nullptr);
            CHECK(part->rendered_state_at_tick(tick)->is_user_map_valid, "{}", tick.ticks());
        }
        for (const auto &[tick, track, digit, dots_above] : expected) {
            INFO("{}", loia::format("tick {} on track {}", tick.ticks(), track));
            auto *segment = master.tick2segment(tick, true, SegmentType::CHORD_REST);
            REQUIRE(segment != nullptr);
            auto *shown = segment->effective_element(track);
            REQUIRE((shown && shown->is_chord() && shown->is_layout_copy()));
            const Note *note = to_chord(shown)->up_note();
            CHECK(note->jianpu_digit() == digit);
            CHECK(note->jianpu_accidental().empty());
            REQUIRE(note->jianpu_octave_dots().size() == dots_above);
            for (const auto &dot : note->jianpu_octave_dots()) CHECK(dot.above);
        }
        CHECK(source_native(master) == cold);
        master.layout_data_store()->clear();
    }
}

TEST("StaveSharingOutput/UnisonRenderingPreservesAuthoredSourceAndHandles") {
    using namespace engrave::score;
    auto document = open_path(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/stave-sharing.mscx"));
    REQUIRE(document);
    auto &master = master_of(**document);
    REQUIRE(master.shared_parts().size() == 1u);
    auto *part = master.shared_parts().front();
    REQUIRE(part->origin_parts().size() == 2u);
    auto *segment = master.first_measure()->first(SegmentType::CHORD_REST);
    auto *authored_rest = segment->element(0);
    REQUIRE((authored_rest && authored_rest->is_rest()));
    auto *origin = to_chord(segment->element(8))->up_note();
    CHECK(origin->pitch() == 72);
    const auto objects = engrave::document_objects(master);
    const auto handles = master.eid_register()->size();
    const auto cold = source_native(master);
    CHECK(cold.contains("<SharedPart"));
    CHECK(cold.contains("<sharedPart>A_A</sharedPart>"));
    for (int cycle = 0; cycle < 2; ++cycle) {
        auto svg = (*document)->render({.format = engrave::RenderFormat::SVG});
        REQUIRE(svg, "{}", svg.error().message.c_str());
        REQUIRE(svg->pages.size() == 1u);
        CHECK(svg->pages.front().size() > 1000u);
        auto *shown = segment->effective_element(0);
        REQUIRE((shown && shown->is_chord()));
        CHECK(to_chord(shown)->up_note()->pitch() == 72);
        CHECK(to_chord(shown)->up_note()->width() > 0.0);
        CHECK(to_chord(shown)->up_note()->origin_items().size() == 2u);
        CHECK(master.layout_copy(*origin) == to_chord(shown)->up_note());
        CHECK(!source_object(*shown));
        CHECK(segment->element(0) == authored_rest);
        CHECK(part->track_map_at_tick(Fraction(0, 1)) == (SharedTrackMap{{{8, 0}, {12, 0}}}));
        CHECK(engrave::document_objects(master) == objects);
        CHECK(master.eid_register()->size() == handles);
        CHECK(source_native(master) == cold);
        REQUIRE(!segment->effective_annotations().empty());
        CHECK(segment->effective_annotations().last()->is_stave_sharing_label());
        CHECK(segment->annotations().empty());
        loia::usize labels_drawn = 0;
        segment->scan_elements([&](const EngravingItem *item) {
            if (item->is_stave_sharing_label()) ++labels_drawn;
        });
        CHECK(labels_drawn == 1u);
        CHECK(master.systems().front()->staff(0)->show());
        CHECK(!master.systems().front()->staff(2)->show());
        CHECK(!master.systems().front()->staff(3)->show());
        master.layout_data_store()->clear();
        CHECK(segment->effective_element(0) == authored_rest);
        CHECK(master.layout_copy(*origin) == nullptr);
        CHECK(source_native(master) == cold);
    }
}

TEST("StaveSharingOutput/TiesAndSlursRemainOutsideSourceSpannerMembership") {
    using namespace engrave::score;
    auto document = open_path(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/stave-sharing.mscx"));
    REQUIRE(document);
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
        REQUIRE((*document)->render({.format = engrave::RenderFormat::SVG}));
        const auto &shared = master.layout_data_store()->score_output().shared_spanners;
        CHECK(loia::count_if(shared.begin(), shared.end(), [](auto *sp) { return sp->is_tie(); }) == 1u);
        CHECK(loia::count_if(shared.begin(), shared.end(), [](auto *sp) { return sp->is_slur(); }) == 1u);
        for (auto *span : shared) {
            CHECK(!source_object(*span));
            CHECK(!span->segments_empty());
            REQUIRE(span->start_element() != nullptr);
            REQUIRE(span->end_element() != nullptr);
            CHECK(!source_object(*span->start_element()));
            CHECK(!source_object(*span->end_element()));
        }
        CHECK(master.spanner_list() == spans);
        CHECK(engrave::document_objects(master) == objects);
        CHECK(source_native(master) == cold);
        master.layout_data_store()->clear();
    }
}

TEST("StaveSharingOutput/StaffEditsRebaseAuthoredTracksAcrossCheckpointRestoreAndSave") {
    using namespace engrave::score;
    auto xml = read_text(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/stave-sharing.mscx"));
    for (int id = 4; id >= 1; --id) {
        const auto tag = loia::format("<Staff id=\"{}\">", id);
        const auto pos = xml.find(tag);
        REQUIRE(pos);
        xml = spliced(xml, *pos, tag.size(), loia::format("<Staff id=\"{}\">", id + 1));
    }
    {
        const auto pos = xml.find("<SharedPart>");
        REQUIRE(pos);
        xml = spliced(xml, *pos, 0, "<Part><Staff/><Instrument id=\"flute\"/></Part>");
    }
    {
        const auto pos = xml.find("<Staff id=\"2\">");
        REQUIRE(pos);
        xml = spliced(xml, *pos, 0,
                      "<Staff id=\"1\"><Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>"
                      "<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure></Staff>");
    }
    {
        const auto pos = xml.find("</SharedPart>");
        REQUIRE(pos);
        xml = spliced(
            xml, *pos, 0,
            R"(<StaveSharingState tick="0/1"><trackMap origin="12" shared="4"/><trackMap origin="16" shared="8"/></StaveSharingState>)");
    }
    auto document = open_text(xml);
    REQUIRE(document);
    const Fraction tick(0, 1);
    const SharedTrackMap original{{{12, 4}, {16, 8}}};
    const auto check = [&](engrave::Document &doc, const SharedTrackMap &expected) {
        auto &master = master_of(doc);
        REQUIRE(master.shared_parts().size() == 1u);
        const auto *state = master.shared_parts().front()->exact_authored_state(tick);
        REQUIRE(state != nullptr);
        CHECK(state->user_track_map == expected);
    };
    const auto edit = [&](auto operation, const SharedTrackMap &before, const SharedTrackMap &after) {
        REQUIRE((*document)->checkpoint("before"));
        auto &master = master_of(**document);
        auto *session = master.mutation_session();
        session->begin();
        operation(master);
        session->end();
        engrave::assign_missing_ids(master);
        check(**document, after);
        auto reopened = open_text(source_native(master));
        REQUIRE(reopened);
        check(**reopened, after);
        REQUIRE((*document)->checkpoint("after"));
        REQUIRE((*document)->restore_checkpoint("before"));
        check(**document, before);
        REQUIRE((*document)->restore_checkpoint("after"));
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
    REQUIRE((*document)->render({.format = engrave::RenderFormat::SVG}));
    const auto *state = master_of(**document).shared_parts().front()->rendered_state_at_tick(tick);
    REQUIRE(state != nullptr);
    CHECK(!state->is_user_map_valid);
    CHECK(state->shared_track_map == (SharedTrackMap{{{8, 0}, {12, 0}}}));
}

TEST("StaveSharingOutput/InvalidAuthoredMapsKeepAllOriginNotesVisible") {
    using namespace engrave::score;
    const auto source = read_text(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/stave-sharing.mscx"));
    for (const loia::StrView entries : {
             "",
             R"(<trackMap origin="8" shared="4"/>)",
             R"(<trackMap origin="8" shared="4"/><trackMap origin="12" shared="4"/><trackMap origin="8" shared="4"/>)",
             R"(<trackMap origin="8" shared="4"/><trackMap origin="12" shared="4"/><trackMap origin="8" shared="0"/>)",
         }) {
        INFO("{}", entries);
        auto xml = source;
        const auto pos = xml.find("</SharedPart>");
        REQUIRE(pos);
        xml = spliced(xml, *pos, 0, loia::format(R"(<StaveSharingState tick="0/1">{}</StaveSharingState>)", entries));
        auto document = open_text(xml);
        REQUIRE(document);
        auto &master = master_of(**document);
        REQUIRE((*document)->render({.format = engrave::RenderFormat::SVG}));
        const auto *state = master.shared_parts().front()->rendered_state_at_tick(Fraction(0, 1));
        REQUIRE(state != nullptr);
        CHECK(!state->is_user_map_valid);
        CHECK(state->shared_track_map == (SharedTrackMap{{{8, 0}, {12, 0}}}));
        auto *segment = master.first_measure()->first(SegmentType::CHORD_REST);
        const auto *rendered = to_chord(segment->effective_element(0))->up_note();
        CHECK(rendered->pitch() == 72);
        for (const auto track : {8u, 12u}) CHECK(master.layout_copy(*to_chord(segment->element(track))->up_note()) == rendered);
    }
}

TEST("StaveSharingOutput/CrossingSlurResolvesEachEndpointAndHairpinStaysOnStaff") {
    using namespace engrave::score;
    const auto source = read_text(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/stave-sharing.mscx"));
    for (bool system_break : {false, true}) {
        INFO("{}", system_break);
        auto xml = source;
        if (system_break) {
            const auto pos = xml.find("<voice>");
            REQUIRE(pos);
            xml = spliced(xml, *pos, 0, "<LayoutBreak><subtype>line</subtype></LayoutBreak>");
        }
        auto document = open_text(xml);
        REQUIRE(document);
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
        REQUIRE((*document)->render({.format = engrave::RenderFormat::SVG}));
        CHECK((first->system() != second->system()) == system_break);
        const auto *shared_slur = to_slur(master.layout_copy(*slur));
        REQUIRE(shared_slur != nullptr);
        CHECK(shared_slur->track() == 0u);
        CHECK(shared_slur->track2() == 1u);
        CHECK(shared_slur->start_element() == first->effective_element(0));
        CHECK(shared_slur->end_element() == second->effective_element(1));
        const auto *shared_hairpin = to_hairpin(master.layout_copy(*hairpin));
        REQUIRE(shared_hairpin != nullptr);
        CHECK(shared_hairpin->track() == 0u);
        CHECK(shared_hairpin->track2() == 0u);
        CHECK(shared_hairpin->voice_assignment() == VoiceAssignment::ALL_VOICE_IN_STAFF);
        CHECK(!shared_hairpin->segments_empty());
        CHECK(source_native(master) == cold);
    }
}
