#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.io.midi;
import engrave.test_core;

using namespace read_test;

namespace {

loia::String corpus_named(loia::StrView name) {
    const auto it = loia::find_if(g_corpus.begin(), g_corpus.end(), [&](const auto &path) { return engrave::fs::filename(path) == name; });
    CHECK(it != g_corpus.end(), "{}", name);
    return it == g_corpus.end() ? loia::String() : *it;
}

} // namespace

TEST("Read/RepeatChangeAndTieInOneBatchMatchSeparateBatches") {
    using namespace engrave::score;
    loia::Vec<loia::Tuple<int, bool, bool>> expected;
    loia::Vec<loia::u8> expected_midi;
    for (bool combined : {false, true}) {
        auto opened = g_engine->open(as_bytes(repeat_edit_xml), {.format = engrave::Format::MUSIC_XML});
        REQUIRE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *repeat_measure = master.first_measure()->next_measure();
        auto *note = to_chord(repeat_measure->first(SegmentType::CHORD_REST)->element(0))->up_note();
        const auto repeat_ref = engrave::Ref{engrave::from_engine(repeat_measure->eid())};
        const auto note_ref = engrave::Ref{engrave::from_engine(note->eid())};
        REQUIRE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{repeat_ref, "repeatEnd", false})}));
        if (combined) {
            REQUIRE(document.edit(
                {loia::Vec<engrave::Op>::of(engrave::SetProperty{repeat_ref, "repeatEnd", true}, engrave::AddTie{note_ref})}));
        } else {
            REQUIRE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{repeat_ref, "repeatEnd", true})}));
            REQUIRE(document.edit({loia::Vec<engrave::Op>::of(engrave::AddTie{note_ref})}));
        }
        REQUIRE(note->tie_for() != nullptr);
        REQUIRE(note->tie_for()->tie_jump_points() != nullptr);
        loia::Vec<loia::Tuple<int, bool, bool>> actual;
        for (const auto &point : *note->tie_for()->tie_jump_points()) {
            actual.emplace_back(point->note()->tick().ticks(), point->active(), point->following_note());
        }
        REQUIRE(actual.size() == 2u);
        CHECK(to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0))->up_note()->incoming_partial_tie() != nullptr);
        const auto midi = document.export_score({.format = engrave::Format::MIDI});
        REQUIRE(midi);
        if (!combined) {
            expected = actual;
            expected_midi = *midi;
        } else {
            CHECK(actual == expected);
            CHECK(*midi == expected_midi);
        }
        const auto saved = document.export_score({.format = engrave::Format::MSCX});
        REQUIRE(saved);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        REQUIRE(reopened);
        auto &reloaded = master_of(**reopened);
        CHECK(to_chord(reloaded.first_measure()->first(SegmentType::CHORD_REST)->element(0))->up_note()->incoming_partial_tie() != nullptr);
    }
}

TEST("Read/ActualMeasureLengthRefreshesFollowingTempo") {
    using namespace engrave::score;
    loia::String xml(repeat_edit_xml);
    replace_first(
        xml, R"(<measure number="2"><note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note>)",
        R"(<measure number="2"><note><rest measure="yes"/><duration>4</duration></note>)");
    auto opened = g_engine->open(as_bytes(xml), {.format = engrave::Format::MUSIC_XML});
    REQUIRE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *measure = master.first_measure()->next_measure();
    auto *following = measure->next_measure();
    CHECK(following->tick().ticks() == 3840);
    CHECK_NEAR(master.tempo_timeline(false).tempo(3839).val, 2.0, 1e-9);
    CHECK_NEAR(master.tempo_timeline(false).tempo(3840).val, 1.0, 1e-9);
    // Keep the shortened bar numbered so it does not inherit the following tempo as a pickup.
    const auto id = engrave::from_engine(measure->eid());
    const auto edit = document.edit({loia::Vec<engrave::Op>::of(engrave::SetPickup{{1, 2}, id}, engrave::ResetProperty{id, "irregular"})});
    REQUIRE((edit && !edit->rejection));
    CHECK(following->tick().ticks() == 2880);
    CHECK_NEAR(master.tempo_timeline(false).tempo(2879).val, 2.0, 1e-9);
    CHECK_NEAR(master.tempo_timeline(false).tempo(2880).val, 1.0, 1e-9);
    CHECK_NEAR(master.tempo_timeline(true).tempo(5760).val, 1.0, 1e-9);
}

TEST("Read/PlaybackFinalizationPublishesStableReadsAndReplay") {
    using namespace engrave::score;
    constexpr loia::StrView xml = R"(<score-partwise version="4.0">
<part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list>
<part id="P1"><measure number="1"><attributes><divisions>1</divisions>
<time><beats>4</beats><beat-type>4</beat-type></time></attributes>
<direction><sound tempo="120"/></direction>
<barline location="left"><repeat direction="forward"/></barline>
<note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note>
<barline location="right"><repeat direction="backward"/></barline></measure></part>
</score-partwise>)";
    auto opened = g_engine->open(as_bytes(xml), {.format = engrave::Format::MUSIC_XML});
    REQUIRE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *session = master.mutation_session();
    const auto before = engrave::runtime::dump_json(engrave::runtime::semantic_dump(&master), 1);
    const AutomationCurveMap automation = (*master.automation_data())->curves();
    const auto count = layout_count(master);
    const auto *first = master.repeat_list(true).front();
    for (int i = 0; i < 4; ++i) {
        for (bool expand : {false, true}) {
            const auto &repeats = master.repeat_list(expand);
            const auto &tempo = master.tempo_timeline(expand);
            CHECK(repeats.utick2tick(1920) == (expand ? 0 : 1920));
            CHECK_NEAR(tempo.utick2utime(1920), 2.0, 1e-9);
            CHECK(tempo.utime2utick(2.0) == 1920);
            CHECK_NEAR(tempo.tempo(0).val, 2.0, 1e-9);
        }
    }
    CHECK(master.repeat_list(true).front() == first);
    CHECK((*master.automation_data())->curves() == automation);
    CHECK(layout_count(master) == count);
    CHECK(engrave::runtime::dump_json(engrave::runtime::semantic_dump(&master), 1) == before);

    session->begin();
    mutate_property(master.first_measure(), Pid::REPEAT_COUNT, 3);
    session->end();
    CHECK(master.repeat_list(true).ticks() == 5760);
    CHECK(master.repeat_list(false).ticks() == 1920);

    TempoText *mark = nullptr;
    master.scan_elements([&](const EngravingItem *item) {
        if (item->is_tempo_text()) mark = to_tempo_text(master.resolve(ItemId{item->dom_id()}));
    });
    REQUIRE(mark != nullptr);
    const auto midi_before = document.export_score({.format = engrave::Format::MIDI});
    REQUIRE(midi_before);
    session->begin();
    mutate_property(mark, Pid::TEMPO, BeatsPerSecond(1.0));
    session->end();
    CHECK_NEAR(master.tempo_timeline(true).utick2utime(1920), 4.0, 1e-9);
    CHECK_NEAR(master.tempo_timeline(false).utick2utime(1920), 4.0, 1e-9);
    const auto midi_after = document.export_score({.format = engrave::Format::MIDI});
    REQUIRE(midi_after);
    CHECK(*midi_after != *midi_before);
    REQUIRE(master.set_tempo_multiplier(BeatsPerSecond(2.0)));
    master.init_automation();
    CHECK_NEAR(master.tempo_timeline(true).utick2utime(1920), 2.0, 1e-9);
    CHECK_NEAR(master.tempo_timeline(false).utick2utime(1920), 2.0, 1e-9);
    TempoTimeline override;
    override.rebuild(TempoValues::of(loia::Pair{0, 4.0}), {});
    master.set_tempo_timeline_override(override);
    CHECK_NEAR(master.tempo_timeline(true).utick2utime(1920), 1.0, 1e-9);
    CHECK_NEAR(master.tempo_timeline(false).utick2utime(1920), 1.0, 1e-9);
    master.set_tempo_timeline_override(loia::nullopt);
    CHECK_NEAR(master.tempo_timeline(true).utick2utime(1920), 2.0, 1e-9);
    AutomationPoint point;
    point.value.out_value = normalize_tempo(BeatsPerSecond(3.0));
    auto edits = AutomationPointEdits::of(AutomationPointEdit{480, AutomationPointEdit::SetPoint{point}});
    master.apply_automation_points(tempo_key, edits);
    const auto authored = (*master.automation_data())->curve(tempo_key).at(480);
    master.init_automation();
    CHECK((*master.automation_data())->curve(tempo_key).at(480) == authored);
    CHECK(!(*master.automation_data())->curve(tempo_key).at(480).generated);
    const auto measures = document.query({.types = loia::Vec<loia::String>::of("Measure")});
    REQUIRE(measures);
    REQUIRE(!measures->elements.empty());
    REQUIRE(document.edit(
        {loia::Vec<engrave::Op>::of(engrave::InsertMeasures{.before = engrave::Ref{measures->elements.front().id}, .count = 1})}));
    const auto shifted_data = master.automation_data();
    const auto &shifted = (*shifted_data)->curve(tempo_key);
    REQUIRE(shifted.contains(2400));
    CHECK(shifted.at(2400) == authored);
}

TEST("Read/VoltaAndJumpReplayPublishesRepeatState") {
    using namespace engrave::score;

    struct ReplayCase {
        const char *type;
        Pid property;
        PropertyValue replacement;
        const char *fixture;
    };

    for (const auto &[type, property, replacement, fixture] :
         {ReplayCase{"Volta", Pid::VOLTA_ENDING, PropertyValue::from_value(loia::Vec<int>::of(2)),
                     "tests/data/inputs/golden/repeat_with_2_voltas.mscx"},
          ReplayCase{"Jump", Pid::JUMP_TO, PropertyValue(loia::String("invalid-target")),
                     "engrave/tests/score/playback/playbackmodel_data/da_capo_al_fine/da_capo_al_fine.mscx"}}) {
        auto document = open_path(engrave::fs::join(engrave::test::source_root(), fixture));
        REQUIRE(document, "{}", type);
        auto &master = master_of(**document);
        EngravingItem *target = nullptr;
        master.scan_elements([&](const EngravingItem *item) {
            if ((loia::StrView(type) == "Volta" && item->is_volta()) || (loia::StrView(type) == "Jump" && item->is_jump()))
                target = master.resolve(ItemId{item->dom_id()});
        });
        if (loia::StrView(type) == "Volta") {
            for (const auto &[tick, spanner] : master.spanner()) {
                if (spanner->is_volta() && (!target || spanner->tick() < target->tick())) target = spanner;
            }
        }
        REQUIRE(target != nullptr, "{}", type);
        auto signature = [&master] {
            loia::Vec<int> result;
            for (const auto *segment : master.repeat_list(true)) {
                result.push_back(segment->tick);
                result.push_back(segment->utick);
                result.push_back(segment->len());
                result.push_back(segment->playback_count);
            }
            return result;
        };
        const auto before = signature();
        auto *session = master.mutation_session();
        session->begin();
        mutate_property(target, property, replacement);
        session->end();
        const auto after = signature();
        CHECK(after != before, "{}", type);
        // An explicit independent rebuild must agree with the already published state.
        master.invalidate_repeat_list();
        master.update_repeat_list(false);
        CHECK(signature() == after, "{}", type);
    }
}

TEST("Read/GeometryBoundaryReusesFreshLayout") {
    auto document = open_path(corpus_file({".mscx"}));
    REQUIRE(document);
    auto &master = master_of(**document);
    master.invalidate_layout(engrave::score::Fraction(0, 1), engrave::score::Fraction(-1, 1));
    const auto count = layout_count(master);
    REQUIRE((*document)->render({}));
    CHECK(layout_count(master) == count + 1);
    for (int i = 0; i < 2; ++i) {
        REQUIRE((*document)->render({}));
        REQUIRE((*document)->page_count());
        REQUIRE((*document)->positions(engrave::PositionKind::MEASURE));
        REQUIRE((*document)->query({.types = loia::Vec<loia::String>::of("Note"), .layout_boxes = true}));
        REQUIRE((*document)->export_score({.format = engrave::Format::MSCX}));
    }
    CHECK(layout_count(master) == count + 1);
    REQUIRE((*document)->edit({loia::Vec<engrave::Op>::of(engrave::SetStyle{{}, "staffDistance", 9.0})}));
    const auto after_edit = layout_count(master);
    CHECK(after_edit == count + 1); // Edits preserve pending geometry until the boundary.
    REQUIRE((*document)->render({}));
    REQUIRE((*document)->page_count());
    CHECK(layout_count(master) == after_edit + 1);
}

TEST("Read/DirtyLayoutRangeSurvivesCommandReset") {
    auto document = open_path(corpus_file({".mscx"}));
    REQUIRE(document);
    auto &master = master_of(**document);
    REQUIRE((*document)->page_count());
    using engrave::score::Fraction;
    master.set_layout(Fraction(1, 4), 0);
    master.cmd_state().reset();
    master.set_layout(Fraction(3, 4), 0);
    master.cmd_state().reset();
    CHECK(master.layout_data_store()->layout_state.dirty);
    CHECK(master.layout_data_store()->layout_state.start == Fraction(1, 4));
    CHECK(master.layout_data_store()->layout_state.end == Fraction(3, 4));
    const auto count = layout_count(master);
    REQUIRE((*document)->page_count());
    CHECK(layout_count(master) == count + 1);
    CHECK(!master.layout_data_store()->layout_state.dirty);
    REQUIRE((*document)->page_count());
    CHECK(layout_count(master) == count + 1);
}

TEST("Read/LayoutRangeIncludesEveryOverlappingSpanner") {
    auto document = open_path(corpus_file({".mscx"}));
    REQUIRE(document);
    auto &master = master_of(**document);
    using engrave::score::Fraction;
    // Neither endpoint of the union belongs to every spanner. The previous
    // loop discarded the earlier interval's extension on every iteration.
    for (const auto &range : {loia::Pair{Fraction(0, 1), Fraction(3, 4)}, loia::Pair{Fraction(1, 4), Fraction(1, 1)}}) {
        auto *hairpin = engrave::score::Factory::create_hairpin(master.dummy());
        hairpin->set_track(0);
        hairpin->set_tick(range.first);
        hairpin->set_tick2(range.second);
        master.add_spanner(hairpin);
    }
    master.layout_data_store()->layout_state.dirty = false; // Isolate expansion from insertion dirtiness.
    master.do_layout_range(Fraction(1, 2), Fraction(5, 8));
    CHECK(master.layout_data_store()->layout_state.last_start == Fraction(0, 1));
    CHECK(master.layout_data_store()->layout_state.last_end >= Fraction(1, 1));
}

TEST("Read/PositionsExpandRepeatsInRawPageUnitsWithoutEditing") {
    constexpr loia::StrView xml = R"(<score-partwise version="4.0">
<part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list>
<part id="P1"><measure number="1"><attributes><divisions>1</divisions>
<time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef>
</attributes><barline location="left"><repeat direction="forward"/></barline>
<note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note>
<barline location="right"><repeat direction="backward"/></barline></measure></part>
</score-partwise>)";
    auto opened = g_engine->open(as_bytes(xml), {.format = engrave::Format::MUSIC_XML});
    REQUIRE(opened);
    auto &document = **opened;
    const auto revision = document.revision();
    for (const auto kind : {engrave::PositionKind::MEASURE, engrave::PositionKind::SEGMENT}) {
        const auto positions = document.positions(kind);
        REQUIRE(positions);
        REQUIRE(positions->elements.size() == 1u);
        REQUIRE(positions->events.size() == 2u);
        CHECK(positions->elements[0].id == 0);
        CHECK(positions->elements[0].page == 0);
        CHECK(positions->events[0].elid == 0);
        CHECK(positions->events[0].position == 0);
        CHECK(positions->events[1].elid == 0);
        CHECK(positions->events[1].position == 2000);
        CHECK(positions->page_width > 9000.0);
        CHECK(positions->page_width < 11000.0);
        CHECK(positions->page_height > 12000.0);
        CHECK(positions->elements[0].sy > 0.0);
        if (kind == engrave::PositionKind::SEGMENT) {
            CHECK(positions->elements[0].x == loia::trunc(positions->elements[0].x));
            CHECK(positions->elements[0].y == loia::trunc(positions->elements[0].y));
        }
    }
    CHECK(document.revision() == revision);
}

TEST("Read/PositionsUsePageLocalCoordinatesOnLaterPages") {
    auto document = open_path(corpus_named("slurs.mscz"));
    REQUIRE(document);
    const auto pages = (*document)->page_count();
    REQUIRE(pages);
    REQUIRE(*pages >= 2);
    const auto layout = (*document)->layout({});
    REQUIRE(layout);
    loia::i32 next = 0;
    for (const auto &page : *layout) {
        for (const auto &system : page.systems) {
            CHECK(system.first_measure == next);
            CHECK(system.last_measure >= next);
            next = system.last_measure + 1;
        }
    }
    CHECK(next == static_cast<loia::i32>((*document)->outline()->measures.size()));
    const auto positions = (*document)->positions(engrave::PositionKind::MEASURE);
    REQUIRE(positions);
    CHECK_NEAR(positions->page_width, 9921.264, 1.0);
    CHECK_NEAR(positions->page_height, 1417.32, 1.0);
    const auto second_page =
        loia::find_if(positions->elements.begin(), positions->elements.end(), [](const auto &e) { return e.page == 1; });
    REQUIRE(second_page != positions->elements.end());
    CHECK_NEAR(second_page->x, 708.6612, 1.0);
    CHECK_NEAR(second_page->y, 578.6674, 1.0);
    CHECK(second_page->y < positions->page_height);
    for (const auto &element : positions->elements) {
        CHECK(element.page >= 0);
        CHECK(element.page < *pages);
    }
    CHECK((*document)->revision() == 1u);
}

TEST("Read/PositionCaptureLimitsAndCancellation") {
    auto document = open_path(corpus_file({".mscx"}));
    REQUIRE(document);
    for (const auto kind : {engrave::PositionKind::MEASURE, engrave::PositionKind::SEGMENT}) {
        const auto original = (*document)->positions(kind);
        REQUIRE(original);
        REQUIRE(!original->elements.empty());
        const auto size = engrave::position_payload_bytes(*original);
        REQUIRE(size > 0u);
        const auto rejected = (*document)->positions(kind, {}, {.max_bytes = size - 1});
        expect_code(rejected, ErrorCode::RESOURCE_LIMIT, "position payload limit");
        const auto bounded = (*document)->positions(kind, {}, {.max_bytes = size + 1});
        REQUIRE(bounded);
        CHECK(bounded->page_width == original->page_width);
        CHECK(bounded->page_height == original->page_height);
        REQUIRE(bounded->elements.size() == original->elements.size());
        REQUIRE(bounded->events.size() == original->events.size());
        for (loia::usize i = 0; i < bounded->elements.size(); ++i) {
            const auto &a = bounded->elements[i];
            const auto &b = original->elements[i];
            CHECK(a.id == b.id);
            CHECK(a.page == b.page);
            CHECK_NEAR(a.x, b.x, 1e-9);
            CHECK_NEAR(a.y, b.y, 1e-9);
            CHECK_NEAR(a.sx, b.sx, 1e-9);
            CHECK_NEAR(a.sy, b.sy, 1e-9);
        }
        for (loia::usize i = 0; i < bounded->events.size(); ++i) {
            CHECK(bounded->events[i].elid == original->events[i].elid);
            CHECK(bounded->events[i].position == original->events[i].position);
        }
        REQUIRE(!original->events.empty());
        const loia::usize elements = original->elements.size();
        const auto pass = elements + original->events.size();
        for (const loia::usize stop : {3uz, 3 + elements, 3 + pass, 3 + pass + elements, 3 + 2 * pass}) {
            loia::usize checks = 0;
            const auto cancelled = (*document)->positions(kind, {}, {.cancelled = [&] { return ++checks == stop; }});
            REQUIRE(!cancelled);
            CHECK(cancelled.error().code == ErrorCode::CANCELLED);
            CHECK(cancelled.error().message == "position capture cancelled");
            CHECK(checks == stop);
        }
    }
}

TEST("Read/ExcerptPositionsMatchTheLegacyWriterAndSelectionErrors") {
    auto document = open_path(corpus_named("linked_parts.mscx"));
    REQUIRE(document);
    const auto outline = (*document)->outline();
    REQUIRE(outline);
    REQUIRE(!outline->excerpts.empty());
    const engrave::ScoreSel excerpt{outline->excerpts.front().id};
    const auto revision = (*document)->revision();
    for (const auto kind : {engrave::PositionKind::MEASURE, engrave::PositionKind::SEGMENT}) {
        const auto positions = (*document)->positions(kind, excerpt);
        REQUIRE(positions);
        REQUIRE(!positions->elements.empty());
        const auto pages = (*document)->page_count(excerpt);
        REQUIRE(pages);
        auto selected = engrave::select_score(master_of(**document), excerpt);
        REQUIRE(selected);
        const auto legacy_res = engrave::runtime::score_positions(*selected, kind == engrave::PositionKind::SEGMENT);
        REQUIRE(legacy_res, "{}", legacy_res.error().message.c_str());
        const auto &legacy = *legacy_res;
        CHECK_NEAR(positions->page_width,
                   engrave::runtime::json_as<double>(engrave::runtime::json_at(engrave::runtime::json_at(legacy, "pageSize"), "width")),
                   1e-9);
        CHECK_NEAR(positions->page_height,
                   engrave::runtime::json_as<double>(engrave::runtime::json_at(engrave::runtime::json_at(legacy, "pageSize"), "height")),
                   1e-9);
        CHECK_NEAR(positions->page_width, 9921.2598, 0.1);
        CHECK_NEAR(positions->page_height, 14031.4961, 0.1);
        const auto &legacy_elements = engrave::runtime::json_at(legacy, "elements");
        const auto &legacy_events = engrave::runtime::json_at(legacy, "events");
        REQUIRE(positions->elements.size() == legacy_elements.size());
        REQUIRE(positions->events.size() == legacy_events.size());
        for (loia::usize i = 0; i < positions->elements.size(); ++i) {
            const auto &element = positions->elements[i];
            const auto &expected = legacy_elements[i];
            CHECK(element.id == (static_cast<int>(i)));
            CHECK(element.page >= 0);
            CHECK(element.page < *pages);
            CHECK_NEAR(element.x, engrave::runtime::json_as<double>(engrave::runtime::json_at(expected, "x")), 1e-9);
            CHECK_NEAR(element.y, engrave::runtime::json_as<double>(engrave::runtime::json_at(expected, "y")), 1e-9);
            CHECK_NEAR(element.sx, engrave::runtime::json_as<double>(engrave::runtime::json_at(expected, "sx")), 1e-9);
            CHECK_NEAR(element.sy, engrave::runtime::json_as<double>(engrave::runtime::json_at(expected, "sy")), 1e-9);
            CHECK(element.page == (engrave::runtime::json_as<int>(engrave::runtime::json_at(expected, "page"))));
            if (kind == engrave::PositionKind::SEGMENT) {
                CHECK(element.x == loia::trunc(element.x));
                CHECK(element.y == loia::trunc(element.y));
            }
        }
        for (loia::usize i = 0; i < positions->events.size(); ++i) {
            CHECK(positions->events[i].elid == (engrave::runtime::json_as<int>(engrave::runtime::json_at(legacy_events[i], "elid"))));
            CHECK(positions->events[i].position ==
                  (engrave::runtime::json_as<int>(engrave::runtime::json_at(legacy_events[i], "position"))));
        }
    }
    CHECK((*document)->revision() == revision);
    const ElementId missing{0x1234, 0x5678};
    expect_code((*document)->positions(engrave::PositionKind::MEASURE, {missing}), ErrorCode::NOT_FOUND, "missing score");
    const auto notes = (*document)->query({.types = loia::Vec<loia::String>::of("Note"), .limit = 1});
    REQUIRE(notes);
    REQUIRE(!notes->elements.empty());
    expect_code((*document)->positions(engrave::PositionKind::MEASURE, {notes->elements.front().id}), ErrorCode::INVALID_ARGUMENT,
                "note is not a score");
    expect_code((*document)->positions(static_cast<engrave::PositionKind>(99)), ErrorCode::INVALID_ARGUMENT, "unknown kind");

    // Keep the removed score alive in the engine's id registry while checking
    // that it is no longer reachable from the document, then restore ownership.
    MasterScore &master = master_of(**document);
    auto *removed = master.excerpts().front();
    auto owner = master.remove_excerpt(removed);
    expect_code((*document)->outline(excerpt), ErrorCode::STALE_HANDLE, "stale outline");
    expect_code((*document)->positions(engrave::PositionKind::MEASURE, excerpt), ErrorCode::STALE_HANDLE, "stale score");
    master.add_excerpt(loia::move(owner));
}

TEST("Read/ExcerptExportsReopenAsIndependentScores") {
    auto document = open_path(corpus_named("chordline_path.mscx"));
    REQUIRE(document);
    const auto full = (*document)->outline();
    REQUIRE(full);
    REQUIRE(full->parts.size() >= 2u);
    const engrave::Batch create{loia::Vec<engrave::Op>::of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(full->parts[1].id)})};
    REQUIRE((*document)->edit(create));
    const auto with_excerpt = (*document)->outline();
    REQUIRE(with_excerpt);
    REQUIRE(with_excerpt->excerpts.size() == 1u);
    const engrave::ScoreSel selection{with_excerpt->excerpts.front().id};
    REQUIRE((*document)->edit({loia::Vec<engrave::Op>::of(engrave::SetStyle{selection, "staffDistance", 9.0})}));
    const auto source = (*document)->outline(selection);
    REQUIRE(source);
    REQUIRE(source->parts.size() == 1u);
    const auto source_notes = (*document)->query(
        {.score = selection, .types = loia::Vec<loia::String>::of("Note"), .props = loia::Vec<loia::String>::of("pitch")});
    REQUIRE(source_notes);
    REQUIRE(!source_notes->elements.empty());
    const auto pitches = [](const engrave::QueryResult &notes) {
        loia::Vec<loia::i64> result;
        for (const auto &note : notes.elements) {
            if (!note.props.empty()) result.push_back(loia::get<loia::i64>(note.props.front().value));
        }
        loia::sort(result.begin(), result.end());
        return result;
    };
    const auto revision = (*document)->revision();
    for (const auto format :
         {engrave::Format::MSCX, engrave::Format::MSCZ, engrave::Format::MUSIC_XML, engrave::Format::MXL, engrave::Format::MIDI}) {
        INFO("{}", engrave::to_string(format));
        const auto exported = (*document)->export_score({.format = format, .score = selection});
        REQUIRE(exported);
        if (format == engrave::Format::MSCX) {
            const loia::StrView xml = as_text(*exported);
            CHECK(!xml.contains("<linkedTo>"), "this one-staff excerpt must not refer to master-score elements");
            const auto bounded =
                (*document)->export_score({.format = format, .score = selection, .capture = {.max_bytes = exported->size() + 1}});
            REQUIRE(bounded);
            CHECK(*bounded == *exported);
            expect_code((*document)->export_score({.format = format, .score = selection, .capture = {.max_bytes = exported->size() - 1}}),
                        ErrorCode::RESOURCE_LIMIT, "standalone excerpt output limit");
        }
        auto reopened = g_engine->open(*exported, {.format = format});
        REQUIRE(reopened, "{}", reopened.error().message.c_str());
        const auto part = (*reopened)->outline();
        REQUIRE(part);
        CHECK(part->parts.size() == 1u);
        CHECK(part->excerpts.empty());
        if (format != engrave::Format::MIDI) {
            CHECK(part->parts.front().name == source->parts.front().name);
            CHECK(part->measure_count == source->measure_count);
            CHECK(part->title == source->title);
        }
        const auto notes =
            (*reopened)->query({.types = loia::Vec<loia::String>::of("Note"), .props = loia::Vec<loia::String>::of("pitch")});
        REQUIRE(notes);
        CHECK(pitches(*notes) == pitches(*source_notes));
        if (format == engrave::Format::MSCX || format == engrave::Format::MSCZ) {
            CHECK_NEAR(master_of(**reopened).style().style_s(engrave::score::Sid::STAFF_DISTANCE).val(), 9.0, 1e-9);
            CHECK(master_of(**reopened).meta_tag("workTitle") == master_of(**document).meta_tag("workTitle"));
            CHECK(master_of(**reopened).meta_tag("partName") == with_excerpt->excerpts.front().name);
        }
    }
    CHECK((*document)->revision() == revision);
    const ElementId missing{0x1234, 0x5678};
    expect_code((*document)->export_score({.format = engrave::Format::MSCZ, .score = {missing}}), ErrorCode::NOT_FOUND,
                "missing excerpt export");
    const auto master_notes = (*document)->query({.types = loia::Vec<loia::String>::of("Note"), .limit = 1});
    REQUIRE(master_notes);
    REQUIRE(!master_notes->elements.empty());
    expect_code((*document)->export_score({.format = engrave::Format::MUSIC_XML, .score = {master_notes->elements.front().id}}),
                ErrorCode::INVALID_ARGUMENT, "note is not an excerpt");
    auto *removed = master_of(**document).excerpts().front();
    auto owner = master_of(**document).remove_excerpt(removed);
    expect_code((*document)->export_score({.format = engrave::Format::MSCZ, .score = selection}), ErrorCode::STALE_HANDLE,
                "stale excerpt export");
    master_of(**document).add_excerpt(loia::move(owner));
}

TEST("Read/MscxMasterExportRetainsStyle") {
    auto document = open_path(corpus_named("linked_parts.mscx"));
    REQUIRE(document);
    const auto original = (*document)->outline();
    REQUIRE(original);
    REQUIRE(!original->excerpts.empty());
    REQUIRE((*document)->edit({loia::Vec<engrave::Op>::of(engrave::SetStyle{{}, "staffDistance", 9.0})}));
    const auto exported = (*document)->export_score({.format = engrave::Format::MSCX});
    REQUIRE(exported);
    auto reopened = g_engine->open(*exported, {.format = engrave::Format::MSCX});
    REQUIRE(reopened);
    CHECK_NEAR(master_of(**reopened).style().style_s(engrave::score::Sid::STAFF_DISTANCE).val(), 9.0, 1e-9);
    const auto outline = (*reopened)->outline();
    REQUIRE(outline);
    REQUIRE(outline->excerpts.size() == original->excerpts.size());
    CHECK(outline->excerpts.front().name == original->excerpts.front().name);
}

TEST("Read/ScoreCaptureLimitsAndCancellation") {
    auto document = open_path(corpus_file({".mscx"}));
    REQUIRE(document);
    for (const auto format :
         {engrave::Format::MSCX, engrave::Format::MSCZ, engrave::Format::MUSIC_XML, engrave::Format::MXL, engrave::Format::MIDI}) {
        INFO("{}", engrave::to_string(format));
        auto tick = loia::SystemClock::now().since_unix_epoch().as_s() / 2;
        auto original = (*document)->export_score({.format = format});
        REQUIRE(original);
        REQUIRE(!original->empty());
        auto bounded = (*document)->export_score({.format = format, .capture = {.max_bytes = original->size() + 1}});
        // ZIP stores the current time in two-second units. Retry a pair that
        // happened to straddle that boundary, so identical writers compare
        // exactly without masking any archive bytes.
        for (int attempt = 0; attempt < 2 && (format == engrave::Format::MSCZ || format == engrave::Format::MXL) &&
                              tick != loia::SystemClock::now().since_unix_epoch().as_s() / 2;
             ++attempt) {
            tick = loia::SystemClock::now().since_unix_epoch().as_s() / 2;
            original = (*document)->export_score({.format = format});
            REQUIRE(original);
            bounded = (*document)->export_score({.format = format, .capture = {.max_bytes = original->size() + 1}});
        }
        REQUIRE(bounded, "{}", bounded.error().message.c_str());
        CHECK(*bounded == *original);
        const auto rejected = (*document)->export_score({.format = format, .capture = {.max_bytes = original->size() - 1}});
        expect_code(rejected, ErrorCode::RESOURCE_LIMIT, "score output limit");
        const auto workspace = (*document)->export_score({.format = format, .capture = {.max_working_bytes = 64}});
        expect_code(workspace, ErrorCode::RESOURCE_LIMIT, "score workspace limit");
        int checks = 0;
        const auto cancelled = (*document)->export_score({.format = format, .capture = {.cancelled = [&] { return ++checks == 20; }}});
        expect_code(cancelled, ErrorCode::CANCELLED, "cancelled score capture");
        CHECK(checks == 20);
    }
    CHECK((*document)->export_score({.format = engrave::Format::MSCZ}));
}

TEST("Read/MpeMidiExportRendersGuitarBendAndHonorsOptions") {
    using namespace engrave::score;
    using namespace engrave::io::midi;
    const auto parse_smf = [](loia::Span<const loia::u8> bytes) {
        auto raw = loia::Vec<loia::u8>::from_span(bytes);
        engrave::base::io::Buffer buf(&raw);
        CHECK(buf.open(engrave::base::io::IODevice::READ_ONLY));
        MidiFile mf;
        CHECK(mf.read(&buf));
        return mf;
    };

    // Defect 032: modern GuitarBend renders pitch-bend curves in MIDI export too.
    {
        auto opened = g_engine->open(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/golden/bend.gp"));
        REQUIRE(opened, "{}", opened.error().message.c_str());
        auto &doc = **opened;
        const auto rpn_on = doc.export_score({.format = engrave::Format::MIDI, .midi_rpns = true});
        const auto rpn_off = doc.export_score({.format = engrave::Format::MIDI, .midi_rpns = false});
        REQUIRE((rpn_on && rpn_off));
        CHECK(*rpn_on != *rpn_off);

        const MidiFile mf_on = parse_smf(*rpn_on);
        const MidiFile mf_off = parse_smf(*rpn_off);
        REQUIRE(mf_on.tracks().size() == master_of(doc).nstaves());
        int non_center_bends = 0;
        int center_resets = 0;
        bool saw_rpn_range_12 = false;
        int note_ons_on = 0;
        for (const MidiTrack &tr : mf_on.tracks()) {
            for (const auto &[tick, ev] : tr.events()) {
                if (ev.type() == ME_PITCHBEND) {
                    if (ev.data_a() == 0 && ev.data_b() == 64)
                        ++center_resets;
                    else
                        ++non_center_bends;
                } else if (ev.type() == ME_CONTROLLER && ev.controller() == CTRL_HDATA && ev.value() == 12) {
                    saw_rpn_range_12 = true;
                } else if (ev.type() == ME_NOTEON && ev.velo() > 0) {
                    ++note_ons_on;
                }
            }
        }
        CHECK(non_center_bends > 0, "GuitarBend must emit non-center SMF pitch-bend events");
        CHECK(center_resets > 0, "GuitarBend must reset pitch bend back to center");
        CHECK(saw_rpn_range_12);
        CHECK(note_ons_on > 0);

        int rpn_ccs_off = 0;
        int note_ons_off = 0;
        for (const MidiTrack &tr : mf_off.tracks()) {
            for (const auto &[tick, ev] : tr.events()) {
                if (ev.type() == ME_CONTROLLER &&
                    (ev.controller() == CTRL_LRPN || ev.controller() == CTRL_HRPN || ev.controller() == CTRL_HDATA)) {
                    ++rpn_ccs_off;
                } else if (ev.type() == ME_NOTEON && ev.velo() > 0) {
                    ++note_ons_off;
                }
            }
        }
        CHECK(rpn_ccs_off == 0);
        CHECK(note_ons_off == note_ons_on);
    }

    // Repeat expansion toggle.
    {
        auto opened = g_engine->open(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/golden/hairpins_and_repeats.mscx"));
        REQUIRE(opened, "{}", opened.error().message.c_str());
        const auto exp = (*opened)->export_score({.format = engrave::Format::MIDI, .midi_expand_repeats = true});
        const auto unexp = (*opened)->export_score({.format = engrave::Format::MIDI, .midi_expand_repeats = false});
        REQUIRE((exp && unexp));
        const auto count_notes = [&](loia::Span<const loia::u8> b) {
            int n = 0;
            for (const MidiTrack &tr : parse_smf(b).tracks()) {
                for (const auto &[tick, ev] : tr.events()) {
                    if (ev.type() == ME_NOTEON && ev.velo() > 0) ++n;
                }
            }
            return n;
        };
        CHECK(count_notes(*exp) > count_notes(*unexp));
        CHECK(count_notes(*unexp) > 0);
    }
}

TEST("Read/LargeScoreCaptureStopsBeforeMaterializingTheOutput") {
    auto document = open_path(corpus_file({".mscx"}));
    REQUIRE(document);
    master_of(**document).set_meta_tag("workTitle", loia::String::repeated('x', 512 * 1024));
    const auto rejected = (*document)->export_score({.format = engrave::Format::MSCX, .capture = {.max_bytes = 1024}});
    expect_code(rejected, ErrorCode::RESOURCE_LIMIT, "large score output limit");
    const auto success = (*document)->export_score({.format = engrave::Format::MSCX});
    REQUIRE(success);
    REQUIRE(success->size() > 512u * 1024u);
    const auto bounded = (*document)->export_score({.format = engrave::Format::MSCX, .capture = {.max_bytes = success->size() + 1}});
    REQUIRE(bounded);
    CHECK(*bounded == *success);
    auto tick = loia::SystemClock::now().since_unix_epoch().as_s() / 2;
    auto archive = (*document)->export_score({.format = engrave::Format::MSCZ});
    REQUIRE(archive);
    auto bounded_archive = (*document)->export_score(
        {.format = engrave::Format::MSCZ, .capture = {.max_bytes = archive->size() + 1, .max_working_bytes = 16 * 1024 * 1024}});
    for (int attempt = 0; attempt < 2 && tick != loia::SystemClock::now().since_unix_epoch().as_s() / 2; ++attempt) {
        tick = loia::SystemClock::now().since_unix_epoch().as_s() / 2;
        archive = (*document)->export_score({.format = engrave::Format::MSCZ});
        REQUIRE(archive);
        bounded_archive = (*document)->export_score(
            {.format = engrave::Format::MSCZ, .capture = {.max_bytes = archive->size() + 1, .max_working_bytes = 16 * 1024 * 1024}});
    }
    REQUIRE(bounded_archive);
    CHECK(*bounded_archive == *archive);
}

TEST("Read/StandaloneExcerptKeepsLinksBetweenItsOwnStaves") {
    auto document = open_path(corpus_named("linked_parts.mscx"));
    REQUIRE(document);
    const auto full = (*document)->outline();
    REQUIRE(full);
    REQUIRE(!full->excerpts.empty());
    const engrave::ScoreSel selection{full->excerpts.front().id};
    const auto exported = (*document)->export_score({.format = engrave::Format::MSCX, .score = selection});
    REQUIRE(exported);
    const loia::StrView xml = as_text(*exported);
    loia::HashSet<loia::String> seen;
    loia::usize cursor = 0, links = 0;
    while (cursor < xml.size()) {
        const auto eid = xml.find("<eid>", cursor);
        const auto link = xml.find("<linkedTo>", cursor);
        if (!eid && !link) break;
        if (eid && (!link || *eid < *link)) {
            const auto end = xml.find("</eid>", *eid);
            REQUIRE(end.has_value());
            seen.insert(loia::String(xml.substr(*eid + 5, *end - *eid - 5)));
            cursor = *end + 6;
        } else {
            const auto end = xml.find("</linkedTo>", *link);
            REQUIRE(end.has_value());
            CHECK(seen.contains(xml.substr(*link + 10, *end - *link - 10)), "a standalone link points outside the score or forward");
            ++links;
            cursor = *end + 11;
        }
    }
    REQUIRE(links > 0u);
    auto reopened = g_engine->open(*exported, {.format = engrave::Format::MSCX});
    REQUIRE(reopened);
    const auto outline = (*reopened)->outline();
    REQUIRE(outline);
    REQUIRE(outline->parts.size() == 1u);
    CHECK(outline->parts.front().staves.size() == 2u);
    const auto notes = (*reopened)->query({.types = loia::Vec<loia::String>::of("Note")});
    REQUIRE(notes);
    CHECK(loia::any_of(notes->elements.begin(), notes->elements.end(), [](const auto &note) { return note.links.size() >= 2; }));
}

TEST("Read/MatchesTheSemanticOracle") {
    REQUIRE(!g_corpus.empty());
    int scores = 0;
    loia::usize rows = 0;
    for (const auto &path : g_corpus) {
        auto document = open_path(path);
        if (!document) continue;
        INFO("{}", path.c_str());
        MasterScore &master = master_of(**document);
        const engrave::runtime::Json dump = engrave::runtime::semantic_dump(&master);

        const auto outline = (*document)->outline();
        REQUIRE(outline, "{}", outline.error().message.c_str());
        const loia::usize measures = outline->measures.size();

        loia::BTreeMultiSet<Row> expected;
        oracle_rows(dump, expected);
        loia::BTreeMultiSet<Row> actual;
        query_rows(read_all(**document, {}, measures), actual);
        expect_same_rows(expected, actual, "the master score");
        rows += expected.size();
        ++scores;

        // Every outline part/staff/measure ID must resolve cleanly and keep score order.
        for (loia::usize i = 0; i < outline->parts.size(); ++i) {
            const engrave::PartInfo &part = outline->parts[i];
            CHECK((*document)->get(part.id).has_value(), "the part id does not resolve");
            REQUIRE(!part.staves.empty());
            for (const engrave::StaffInfo &staff : part.staves) {
                CHECK((*document)->get(staff.id).has_value(), "the staff id does not resolve");
                CHECK(staff.part == (static_cast<loia::i32>(i)));
                CHECK(staff.lines >= 0);
            }
        }
        REQUIRE(outline->measures.size() == master.nmeasures());
        for (loia::usize i = 0; i < outline->measures.size(); ++i) {
            const engrave::MeasureInfo &measure = outline->measures[i];
            CHECK(measure.index == (static_cast<loia::i32>(i)));
            CHECK(measure.duration.num > 0);
            if (i > 0) CHECK(ticks_of(outline->measures[i - 1].tick) <= ticks_of(measure.tick));
            const auto read = (*document)->get(measure.id);
            REQUIRE(read, "measure {}: {}", i, read.error().message.c_str());
        }

        // Compare outline signatures and tempi against the independent semantic_dump walker.
        loia::BTreeMultiSet<loia::String> expected_sigs;
        for (const engrave::runtime::Json &signature : engrave::runtime::json_at(dump, "signatures").elements()) {
            const loia::String type = engrave::runtime::json_as<loia::String>(engrave::runtime::json_at(signature, "type"));
            if (type == "Clef") continue;
            expected_sigs.insert(loia::format("{} tick={} staff={}", type,
                                              engrave::runtime::json_as<int>(engrave::runtime::json_at(signature, "tick")),
                                              engrave::runtime::json_as<loia::usize>(engrave::runtime::json_at(signature, "staff"))));
        }
        loia::BTreeMultiSet<loia::String> actual_sigs;
        for (const engrave::SignatureInfo &signature : outline->signatures) {
            if (signature.type == "Tempo") continue;
            actual_sigs.insert(
                loia::format("{} tick={} staff={}", signature.type, static_cast<int>(ticks_of(signature.tick)), signature.staff));
        }
        CHECK(expected_sigs == actual_sigs, "the outline's signatures are not the dump's");

        loia::BTreeMultiSet<loia::String> expected_tempi;
        for (const engrave::runtime::Json &annotation : engrave::runtime::json_at(dump, "annotations").elements()) {
            if (engrave::runtime::json_as<loia::StrView>(engrave::runtime::json_at(annotation, "type")) != "Tempo") continue;
            // The semantic dump records font glyphs. Outline exposes readable metronome symbols.
            auto text = engrave::runtime::json_as<loia::String>(engrave::runtime::json_at(annotation, "text"));
            engrave::base::text_ops::replace_in_place(text, "\uECA2", "𝅝");
            engrave::base::text_ops::replace_in_place(text, "\uECA3", "𝅗𝅥");
            engrave::base::text_ops::replace_in_place(text, "\uECA5", "♩");
            engrave::base::text_ops::replace_in_place(text, "\uECA7", "♪");
            engrave::base::text_ops::replace_in_place(text, "\uECA9", "𝅘𝅥𝅯");
            engrave::base::text_ops::replace_in_place(text, "\uECB7", ".");
            expected_tempi.insert(loia::format("tick={} bpm={} text={}",
                                               engrave::runtime::json_as<int>(engrave::runtime::json_at(annotation, "tick")),
                                               engrave::runtime::json_as<double>(engrave::runtime::json_at(annotation, "bpm")), text));
        }
        loia::BTreeMultiSet<loia::String> actual_tempi;
        for (const engrave::SignatureInfo &signature : outline->signatures) {
            if (signature.type != "Tempo") continue;
            actual_tempi.insert(
                loia::format("tick={} bpm={} text={}", static_cast<int>(ticks_of(signature.tick)), signature.bpm, signature.text));
        }
        CHECK(expected_tempi == actual_tempi, "the outline's tempo markings are not the dump's");

        // The excerpts are separate scores with ids of their own; the dump lists each
        // one's body under its name, in master order.  Two excerpts of one part name are
        // told apart by their order, which both lists keep.
        loia::usize next = 0;
        for (const engrave::runtime::Json &listed : engrave::runtime::json_at(dump, "excerpts").elements()) {
            if (!listed.contains("score")) continue;
            const loia::String name = engrave::runtime::json_as<loia::String>(engrave::runtime::json_at(listed, "name"));
            while (next < outline->excerpts.size() && outline->excerpts[next].name != name) ++next;
            if (next == outline->excerpts.size()) {
                CHECK(false, "the outline has no excerpt named '{}'", name.c_str());
                continue;
            }
            const engrave::ExcerptInfo &excerpt = outline->excerpts[next++];
            const auto excerpt_outline = (*document)->outline(engrave::ScoreSel{excerpt.id});
            REQUIRE(excerpt_outline, "{}", excerpt_outline.error().message.c_str());
            loia::BTreeMultiSet<Row> excerpt_expected;
            oracle_rows(engrave::runtime::json_at(listed, "score"), excerpt_expected);
            loia::BTreeMultiSet<Row> excerpt_actual;
            query_rows(read_all(**document, engrave::ScoreSel{excerpt.id}, excerpt_outline->measures.size()), excerpt_actual);
            expect_same_rows(excerpt_expected, excerpt_actual, "the excerpt '" + excerpt.name + "'");
            rows += excerpt_expected.size();
        }
    }
    REQUIRE(scores > 0, "no corpus score opens");
    loia::io::println("corpus: {} score(s), {} compared row(s)", scores, rows);
    REQUIRE(rows > 0u, "the corpus comparison saw no element");
}

TEST("Read/FiltersAndPagingAgree") {
    auto document = open_path(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/golden/layout_elements.mscx"));
    REQUIRE(document);
    const auto outline = (*document)->outline();
    REQUIRE(outline, "{}", outline.error().message.c_str());
    const auto measures = static_cast<loia::usize>(outline->measures.size());
    REQUIRE(measures > 1u);

    // Every element of the score, in one call.
    engrave::Query all;
    all.limit = engrave::max_query_results;
    const auto full = (*document)->query(all);
    REQUIRE(full, "{}", full.error().message.c_str());
    REQUIRE(full->total == full->elements.size());
    REQUIRE(full->total > 20u, "the corpus score is too small to page");
    CHECK(!full->next_cursor);

    const auto ids = [](loia::Span<const engrave::ElementInfo> elements) {
        loia::Vec<loia::String> result;
        for (const auto &element : elements) result.push_back(engrave::to_string(element.id));
        return result;
    };
    const loia::Vec<loia::String> order = ids(full->elements);

    // The same query twice is the same answer, in the same order.
    const auto again = (*document)->query(all);
    REQUIRE(again, "{}", again.error().message.c_str());
    CHECK(ids(again->elements) == order, "a repeated query reordered its results");

    // Page by page, the results concatenate to the one call's, in the same order.
    engrave::Query paged;
    paged.limit = 7;
    loia::Vec<engrave::ElementInfo> pages;
    loia::usize calls = 0;
    for (loia::usize cursor = 0;;) {
        paged.cursor = cursor;
        const auto page = (*document)->query(paged);
        REQUIRE(page, "{}", page.error().message.c_str());
        CHECK(page->total == full->total, "paging changed the total");
        for (const auto &element : page->elements) pages.push_back(element);
        if (!page->next_cursor) break;
        CHECK(*page->next_cursor == pages.size(), "the next cursor is not where the page ended");
        cursor = *page->next_cursor;
        if (++calls > full->total) CHECK(false, "paging does not end");
    }
    CHECK(ids(pages) == order, "the pages are not the whole query");

    // A type filter selects exactly the rows of that type.
    engrave::Query typed;
    typed.types = loia::Vec<loia::String>::of("Note");
    typed.limit = engrave::max_query_results;
    const auto notes = (*document)->query(typed);
    REQUIRE(notes, "{}", notes.error().message.c_str());
    loia::usize notes_in_full = 0;
    for (const auto &element : full->elements) notes_in_full += element.type == "Note";
    CHECK(notes->total == notes_in_full);
    for (const auto &element : notes->elements) CHECK(element.type == "Note");

    // Adjacent measure windows tile the score.
    loia::Vec<loia::String> tiled;
    for (loia::usize first = 0; first < measures; ++first) {
        engrave::Query window;
        window.first_measure = static_cast<loia::i32>(first);
        window.measure_count = 1;
        window.limit = engrave::max_query_results;
        const auto part = (*document)->query(window);
        REQUIRE(part, "{}", part.error().message.c_str());
        for (const auto &element : part->elements) {
            CHECK(element.measure_index == (static_cast<loia::i32>(first)));
            tiled.push_back(engrave::to_string(element.id));
        }
    }
    // Every element the whole-score query reported for a measure is in exactly one
    // window; the score and its parts and staves are in none.
    loia::Vec<loia::String> in_measures;
    for (const auto &element : full->elements) {
        if (element.measure_index >= 0) in_measures.push_back(engrave::to_string(element.id));
    }
    loia::sort(in_measures.begin(), in_measures.end());
    loia::sort(tiled.begin(), tiled.end());
    CHECK(tiled == in_measures, "the measure windows do not tile the score");

    // A staff or a voice filter keeps the elements of that staff or voice and drops
    // the rest.
    if (master_of(**document).nstaves() > 1) {
        engrave::Query staff;
        staff.staves = loia::Vec<loia::i32>::of(1);
        staff.limit = engrave::max_query_results;
        const auto on_staff = (*document)->query(staff);
        REQUIRE(on_staff, "{}", on_staff.error().message.c_str());
        loia::usize expected = 0;
        for (const auto &element : full->elements) expected += element.staff == 1;
        CHECK(on_staff->total == expected);
        for (const auto &element : on_staff->elements) CHECK(element.staff == 1);
    }
    engrave::Query voice;
    voice.voices = loia::Vec<loia::i32>::of(2);
    voice.limit = engrave::max_query_results;
    const auto in_voice = (*document)->query(voice);
    REQUIRE(in_voice, "{}", in_voice.error().message.c_str());
    for (const auto &element : in_voice->elements) CHECK(element.voice == 2);

    // A tick range keeps the elements that start inside it.
    engrave::Query ticks;
    ticks.from_tick = engrave::Fraction{1, 4};
    ticks.to_tick = engrave::Fraction{1, 2};
    ticks.limit = engrave::max_query_results;
    const auto in_ticks = (*document)->query(ticks);
    REQUIRE(in_ticks, "{}", in_ticks.error().message.c_str());
    loia::usize expected = 0;
    for (const auto &element : full->elements) {
        const double start = static_cast<double>(element.tick.num) / static_cast<double>(element.tick.den);
        expected += start >= 0.25 && start < 0.5;
    }
    CHECK(in_ticks->total == expected);
}

TEST("Read/ExtremeTickRangesAndMeasureWindows") {
    auto document = open_path(corpus_named("linked_parts.mscx"));
    REQUIRE(document);
    const auto max = loia::max_value<loia::i64>();
    const auto min = loia::min_value<loia::i64>();

    engrave::Query request;
    request.types = loia::Vec<loia::String>::of("Note");
    const auto all = (*document)->query(request);
    REQUIRE(all);
    REQUIRE(all->total > 0u);

    // Zero with an extreme denominator must select the same notes as zero/1.
    request.from_tick = engrave::Fraction{0, max};
    const auto zero = (*document)->query(request);
    REQUIRE(zero);
    CHECK(zero->total == all->total);
    request.from_tick = engrave::Fraction{min, max};
    request.to_tick = engrave::Fraction{max, 1};
    const auto wide = (*document)->query(request);
    REQUIRE(wide);
    CHECK(wide->total == all->total);
    request.from_tick = engrave::Fraction{max, 1};
    request.to_tick.reset();
    const auto beyond = (*document)->query(request);
    REQUIRE(beyond);
    CHECK(beyond->total == 0u);

    // Bounds within one unit in the last place of 1 straddle exactly the
    // notes at tick 1, even though cross products would require 128 bits.
    request.from_tick = engrave::Fraction{max - 1, max};
    request.to_tick = engrave::Fraction{max, max - 1};
    const auto narrow = (*document)->query(request);
    REQUIRE(narrow);
    const auto at_one = loia::count_if(all->elements.begin(), all->elements.end(),
                                       [](const auto &element) { return element.tick.num == element.tick.den; });
    REQUIRE(at_one > 0);
    CHECK(narrow->total == (static_cast<loia::usize>(at_one)));
    loia::swap(request.from_tick, request.to_tick);
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "reversed extreme bounds");

    request.from_tick = engrave::Fraction{1, 2};
    request.to_tick.reset();
    const auto reduced = (*document)->query(request);
    REQUIRE(reduced);
    request.from_tick = engrave::Fraction{(max - 1) / 2, max - 1};
    const auto unreduced = (*document)->query(request);
    REQUIRE(unreduced);
    CHECK(unreduced->total == reduced->total);

    for (const loia::i64 denominator : {loia::i64{0}, loia::i64{-1}, min}) {
        request.from_tick = engrave::Fraction{0, denominator};
        expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "invalid lower denominator");
        request.from_tick.reset();
        request.to_tick = engrave::Fraction{0, denominator};
        expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "invalid upper denominator");
        request.to_tick.reset();
    }
    const auto max32 = loia::max_value<loia::i32>();
    const auto min32 = loia::min_value<loia::i32>();
    for (const auto [first, count] :
         {loia::Pair{max32, loia::i32{1}}, loia::Pair{max32, max32}, loia::Pair{min32, min32}, loia::Pair{loia::i32{0}, min32}}) {
        request.first_measure = first;
        request.measure_count = count;
        expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "out-of-range measure window");
    }
}

TEST("Read/SubTickPositionStaysInTheMeasureBeforeTheBarline") {
    auto made = g_engine->create_document({.template_id = "Treble_Clef"});
    REQUIRE(made);
    auto &document = **made;
    auto &master = master_of(document);
    auto *first = master.first_measure();
    REQUIRE(first->next_measure() != nullptr);
    const auto first_id = engrave::from_engine(first->eid());
    const engrave::SegmentAddress at{first_id, 0, 0, {3, 4}, "ChordRest"};
    const auto entered = document.edit(
        {loia::Vec<engrave::Op>::of(engrave::EnterNotes{at, {1, 4}, loia::Vec<engrave::Pitch>::of(engrave::Pitch{60, loia::nullopt})})});
    REQUIRE(entered, "{}", entered.error().message.c_str());
    REQUIRE(!entered->rejection, "{}", entered->rejection->error.message.c_str());
    auto *chord = master.find_cr({3, 4}, 0);
    REQUIRE((chord && chord->is_chord()));
    chord->segment()->set_rtick({7679, 7680});

    const auto query = document.query({.types = loia::Vec<loia::String>::of("Chord"), .first_measure = 0, .measure_count = 1});
    REQUIRE(query);
    REQUIRE(query->elements.size() == 1u);
    CHECK(query->elements.front().tick == (engrave::Fraction{7679, 7680}));
    CHECK(query->elements.front().measure == first_id);
    CHECK(query->elements.front().measure_index == 0);
}

TEST("Read/FractionPropertyDefaultsKeepWrittenTerms") {
    auto document = open_path(corpus_named("linked_parts.mscx"));
    REQUIRE(document);
    engrave::Query request;
    request.types = loia::Vec<loia::String>::of("TimeSig");
    const auto signatures = (*document)->query(request);
    REQUIRE(signatures);
    REQUIRE(!signatures->elements.empty());
    const auto id = signatures->elements.front().id;
    const auto found = engrave::resolve(master_of(**document), id);
    REQUIRE(found);
    auto *signature = static_cast<engrave::score::TimeSig *>(found->object);
    signature->set_sig(engrave::score::Fraction(2, 2));
    const auto written = (*document)->get(id, loia::Vec<loia::String>::of("timesig"));
    REQUIRE(written);
    REQUIRE(written->size() == 1u);
    const auto actual = loia::get<engrave::Fraction>(written->front().value);
    CHECK(actual.num == 2);
    CHECK(actual.den == 2);
    CHECK(!written->front().is_default); // the default is written as 4/4

    signature->set_sig(engrave::score::Fraction(4, 4));
    const auto default_value = (*document)->get(id, loia::Vec<loia::String>::of("timesig"));
    REQUIRE(default_value);
    REQUIRE(default_value->size() == 1u);
    CHECK(default_value->front().is_default);
}

TEST("Read/LimitsAreEnforced") {
    auto document = open_path(corpus_file({".mscx"}));
    REQUIRE(document);
    MasterScore &master = master_of(**document);
    const auto outline = (*document)->outline();
    REQUIRE(outline, "{}", outline.error().message.c_str());
    const auto measures = static_cast<loia::i32>(outline->measures.size());

    engrave::Query request;
    request.limit = 0;
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "a limit of 0");
    request.limit = engrave::max_query_results + 1;
    expect_code((*document)->query(request), ErrorCode::RESOURCE_LIMIT, "a limit over the cap");
    request.limit = engrave::max_query_results;
    request.types = loia::Vec<loia::String>::of("NoSuchType");
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "an unknown type");
    request.types = {};
    request.props = loia::Vec<loia::String>::of("noSuchProperty");
    expect_code((*document)->query(request), ErrorCode::NOT_FOUND, "an unknown property name");
    request.props = {};
    request.staves = loia::Vec<loia::i32>::of(99);
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "a staff the score has not");
    request.staves = {};
    request.voices = loia::Vec<loia::i32>::of(4);
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "a voice over 3");
    request.voices = {};
    request.first_measure = 0;
    request.measure_count = static_cast<loia::i32>(engrave::max_query_measures) + 1;
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "a window over the measure cap");
    request.measure_count = measures + 1;
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "a window past the last measure");
    request.measure_count.reset();
    request.first_measure = measures + 1;
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "a window that starts past the end");
    request.first_measure.reset();
    request.from_tick = engrave::Fraction{1, 2};
    request.to_tick = engrave::Fraction{1, 4};
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "a reversed tick range");
    request.from_tick.reset();
    request.to_tick.reset();
    request.cursor = 100000;
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "a cursor past the end");
    request.cursor = 0;

    // A score with more elements than one query may report is a ResourceLimit, not a
    // partial answer.  Measures are appended through the engine's own command; the
    // batch API that would do this for a client is S6's.
    {
        Command command(master);
        for (loia::usize i = 0; i <= engrave::max_query_results; ++i) {
            const auto inserted = master.Score::insert_measure(engrave::score::ElementType::MEASURE, nullptr);
            if (!inserted || !*inserted) {
                SKIP("the engine did not append a measure");
            }
        }
        command.commit();
    }
    engrave::Query everything;
    everything.types = loia::Vec<loia::String>::of("Measure");
    const auto too_many = (*document)->query(everything);
    REQUIRE(!too_many, "a query over {} elements succeeded", everything.types.front().c_str());
    CHECK(too_many.error().code == ErrorCode::RESOURCE_LIMIT);
    CHECK(!too_many.error().message.empty());

    // The same score narrowed to a measure window fits again.
    everything.first_measure = 0;
    everything.measure_count = 16;
    const auto window = (*document)->query(everything);
    REQUIRE(window, "{}", window.error().message.c_str());
    CHECK(window->total <= 16u);
}

TEST("Read/GetReadsProperties") {
    auto document = open_with("Dynamic");
    REQUIRE(document, "no corpus score has a dynamic");
    MasterScore &master = master_of(**document);

    // A note: the properties the catalogue lists for its type, and pitch among them.
    engrave::Query notes;
    notes.types = loia::Vec<loia::String>::of("Note");
    const auto found = (*document)->query(notes);
    REQUIRE(found, "{}", found.error().message.c_str());
    REQUIRE(!found->elements.empty(), "no note in the corpus score");
    const ElementId note_id = found->elements.front().id;

    const auto all = (*document)->get(note_id);
    REQUIRE(all, "{}", all.error().message.c_str());
    loia::HashSet<loia::String> names;
    for (const PropertyRead &read : *all) names.insert(read.name);
    CHECK(names.size() == all->size(), "a property is reported twice");
    CHECK(names.contains("pitch"));
    const auto pitch = (*document)->get(note_id, loia::Vec<loia::String>::of("pitch"));
    REQUIRE(pitch, "{}", pitch.error().message.c_str());
    REQUIRE(pitch->size() == 1u);
    CHECK((*pitch)[0].name == "pitch");
    CHECK(loia::holds_alternative<loia::i64>((*pitch)[0].value));
    CHECK(!(*pitch)[0].styled);
    CHECK(!(*pitch)[0].is_default, "pitch has no default to be");

    // A dynamic: minDistance is a style's value until the element sets one.
    engrave::Query dynamics;
    dynamics.types = loia::Vec<loia::String>::of("Dynamic");
    const auto dynamic_found = (*document)->query(dynamics);
    REQUIRE(dynamic_found, "{}", dynamic_found.error().message.c_str());
    REQUIRE(!dynamic_found->elements.empty(), "no dynamic in the corpus score");
    const ElementId dynamic_id = dynamic_found->elements.front().id;
    {
        // Whatever the file holds, start from the style's value.
        Command command(master);
        const auto dynamic = engrave::resolve(master, dynamic_id);
        REQUIRE(dynamic, "{}", dynamic.error().message.c_str());
        dynamic->object->reset_property_linked(engrave::score::Pid::MIN_DISTANCE);
        command.commit();
    }
    auto styled = (*document)->get(dynamic_id, loia::Vec<loia::String>::of("minDistance"));
    REQUIRE(styled, "{}", styled.error().message.c_str());
    REQUIRE(styled->size() == 1u);
    CHECK((*styled)[0].styled, "minDistance is not reported as styled");
    CHECK((*styled)[0].is_default, "an untouched style value is not the default");

    {
        Command command(master);
        const auto dynamic = engrave::resolve(master, dynamic_id);
        REQUIRE(dynamic, "{}", dynamic.error().message.c_str());
        dynamic->object->change_property(engrave::score::Pid::MIN_DISTANCE, engrave::score::PropertyValue(engrave::score::Spatium(2.5)),
                                         engrave::score::PropertyFlags::UNSTYLED);
        command.commit();
    }
    auto changed = (*document)->get(dynamic_id, loia::Vec<loia::String>::of("minDistance"));
    REQUIRE(changed, "{}", changed.error().message.c_str());
    CHECK(!(*changed)[0].styled, "a value the element sets is still reported as styled");
    CHECK(!(*changed)[0].is_default, "a value the element sets is reported as the default");
    CHECK((loia::get<double>((*changed)[0].value)) == 2.5);

    {
        Command command(master);
        const auto dynamic = engrave::resolve(master, dynamic_id);
        REQUIRE(dynamic, "{}", dynamic.error().message.c_str());
        dynamic->object->reset_property_linked(engrave::score::Pid::MIN_DISTANCE);
        command.commit();
    }
    auto reset = (*document)->get(dynamic_id, loia::Vec<loia::String>::of("minDistance"));
    REQUIRE(reset, "{}", reset.error().message.c_str());
    CHECK((*reset)[0].styled, "a reset property did not go back to its style");
    CHECK((*reset)[0].is_default, "a reset property is not the default again");

    // A property name the catalogue does not know, and one the type does not have.
    const auto unknown = (*document)->get(note_id, loia::Vec<loia::String>::of("noSuchProperty"));
    expect_code(unknown, ErrorCode::NOT_FOUND, "an unknown property name");
    const auto foreign = (*document)->get(dynamic_id, loia::Vec<loia::String>::of("concertClefType"));
    expect_code(foreign, ErrorCode::INVALID_ARGUMENT, "a property of another type");
    // A reference only a batch can use.
    expect_code((*document)->get(engrave::OpRef{}), ErrorCode::INVALID_ARGUMENT, "an OpRef");
}

TEST("Read/LayoutBoxesComeFromTheLayout") {
    auto document = open_path(corpus_file({".mscx"}));
    REQUIRE(document);
    const auto outline = (*document)->outline();
    REQUIRE(outline, "{}", outline.error().message.c_str());
    REQUIRE(outline->pages.has_value());
    REQUIRE(*outline->pages > 0);

    engrave::Query request;
    request.types = loia::Vec<loia::String>::of("Measure");
    request.layout_boxes = true;
    const auto measures = (*document)->query(request);
    REQUIRE(measures, "{}", measures.error().message.c_str());
    REQUIRE(measures->total == outline->measures.size());

    loia::i32 page = 0;
    for (const auto &measure : measures->elements) {
        REQUIRE(measure.box, "a laid-out measure has no box");
        CHECK(measure.box->page >= page, "the pages of the measures go backwards");
        page = measure.box->page;
        CHECK(measure.box->page < *outline->pages);
        CHECK(measure.box->width > 0.0);
        CHECK(measure.box->height >= 0.0);
        CHECK(measure.box->x >= 0.0);
        CHECK(measure.box->y >= 0.0);
    }

    // Without the flag, no box is filled in.
    engrave::Query plain;
    plain.types = loia::Vec<loia::String>::of("Measure");
    const auto bare = (*document)->query(plain);
    REQUIRE(bare, "{}", bare.error().message.c_str());
    for (const auto &measure : bare->elements) CHECK(!measure.box);
}

TEST("Read/ErrorsForStaleAndMissingReferences") {
    const auto path = corpus_file({".mscx"});
    REQUIRE(!path.empty());
    auto document = open_path(path);
    REQUIRE(document);
    const auto outline = (*document)->outline();
    REQUIRE(outline, "{}", outline.error().message.c_str());

    engrave::Query notes;
    notes.types = loia::Vec<loia::String>::of("Note");
    const auto found = (*document)->query(notes);
    REQUIRE(found, "{}", found.error().message.c_str());
    REQUIRE(!found->elements.empty());
    const ElementId note_id = found->elements.front().id;

    // An id that names nothing is NotFound, in get() and in a measure window alike.
    const ElementId missing{0x1234, 0x5678};
    expect_code((*document)->get(missing), ErrorCode::NOT_FOUND, "an id nothing has");
    engrave::Query window;
    window.from_measure = missing;
    expect_code((*document)->query(window), ErrorCode::NOT_FOUND, "a measure id nothing has");
    // A selection has to name a score.
    engrave::Query wrong_score;
    wrong_score.score = engrave::ScoreSel{note_id};
    expect_code((*document)->query(wrong_score), ErrorCode::INVALID_ARGUMENT, "a selection that names a note");
    wrong_score.score = engrave::ScoreSel{missing};
    expect_code((*document)->query(wrong_score), ErrorCode::NOT_FOUND, "a selection nothing has");
    expect_code((*document)->outline(engrave::ScoreSel{missing}), ErrorCode::NOT_FOUND, "an outline of nothing");
    expect_code((*document)->outline(engrave::ScoreSel{note_id}), ErrorCode::INVALID_ARGUMENT, "an outline of a note");
    // A measure window names a measure of this score.
    engrave::Query not_a_measure;
    not_a_measure.from_measure = note_id;
    expect_code((*document)->query(not_a_measure), ErrorCode::INVALID_ARGUMENT, "a window that names a note");
    engrave::Query both_forms;
    both_forms.first_measure = 0;
    both_forms.from_measure = outline->measures.front().id;
    expect_code((*document)->query(both_forms), ErrorCode::INVALID_ARGUMENT, "a window named twice");

    // A page, a system and a segment that the layout does not have are stale.
    expect_code((*document)->get(engrave::Address{engrave::PageAddress{.score = {}, .index = 9999}}), ErrorCode::STALE_HANDLE,
                "a page past the end");
    expect_code((*document)->get(engrave::Address{engrave::SystemAddress{.score = {}, .page = 9999, .index = 0}}), ErrorCode::STALE_HANDLE,
                "a system on no page");
    expect_code((*document)->get(engrave::Address{engrave::SegmentAddress{
                    .measure = outline->measures.front().id, .tick = engrave::Fraction{1000, 1}, .kind = "ChordRest"}}),
                ErrorCode::STALE_HANDLE, "a segment at no tick");
    // The first page and the first measure's own segment do resolve.
    const auto first_page = (*document)->get(engrave::Address{engrave::PageAddress{.score = {}, .index = 0}});
    REQUIRE(first_page, "{}", first_page.error().message.c_str());
    CHECK(!first_page->empty());
    const auto first_segment = (*document)->get(engrave::Address{
        engrave::SegmentAddress{.measure = outline->measures.front().id, .tick = engrave::Fraction{0, 1}, .kind = "ChordRest"}});
    REQUIRE(first_segment, "{}", first_segment.error().message.c_str());

    // An id of a document that is gone names nothing in another one.
    const auto other = corpus_file({".musicxml"});
    REQUIRE(!other.empty());
    auto second = open_path(other);
    REQUIRE(second);
    expect_code((*second)->get(note_id), ErrorCode::NOT_FOUND, "an id of another document");
}
