#include <loia/hash_map.h>

#include "importexport/midi/internal/midishared/midifile.h"
#include "read_test_fixture.h"

using namespace read_test;

namespace {

loia::String corpus_named(loia::StrView name) {
    const auto it = std::ranges::find_if(g_corpus, [&](const auto &path) { return engrave::fs::filename(path) == name; });
    EXPECT_NE(it, g_corpus.end()) << to_std_view(name);
    return it == g_corpus.end() ? loia::String() : *it;
}

} // namespace

TEST(Read, RepeatChangeAndTieInOneBatchMatchSeparateBatches) {
    using namespace mu::engraving;
    std::vector<loia::Tuple<int, bool, bool>> expected;
    loia::Vec<loia::u8> expected_midi;
    for (bool combined : {false, true}) {
        auto opened = g_engine->open(as_bytes(repeat_edit_xml), {.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *repeat_measure = master.first_measure()->next_measure();
        auto *note = to_chord(repeat_measure->first(SegmentType::CHORD_REST)->element(0))->up_note();
        const auto repeat_ref = engrave::Ref{engrave::from_engine(repeat_measure->eid())};
        const auto note_ref = engrave::Ref{engrave::from_engine(note->eid())};
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{repeat_ref, "repeatEnd", false})}));
        if (combined) {
            ASSERT_TRUE(document.edit(
                {loia::Vec<engrave::Op>::of(engrave::SetProperty{repeat_ref, "repeatEnd", true}, engrave::AddTie{note_ref})}));
        } else {
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{repeat_ref, "repeatEnd", true})}));
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::AddTie{note_ref})}));
        }
        ASSERT_NE(note->tie_for(), nullptr);
        ASSERT_NE(note->tie_for()->tie_jump_points(), nullptr);
        std::vector<loia::Tuple<int, bool, bool>> actual;
        for (const auto *point : *note->tie_for()->tie_jump_points()) {
            actual.emplace_back(point->note()->tick().ticks(), point->active(), point->following_note());
        }
        ASSERT_EQ(actual.size(), 2u);
        EXPECT_NE(to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0))->up_note()->incoming_partial_tie(), nullptr);
        const auto midi = document.export_score({.format = engrave::Format::MIDI});
        ASSERT_TRUE(midi);
        if (!combined) {
            expected = actual;
            expected_midi = *midi;
        } else {
            EXPECT_EQ(actual, expected);
            EXPECT_EQ(*midi, expected_midi);
        }
        const auto saved = document.export_score({.format = engrave::Format::MSCX});
        ASSERT_TRUE(saved);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        ASSERT_TRUE(reopened);
        auto &reloaded = master_of(**reopened);
        EXPECT_NE(to_chord(reloaded.first_measure()->first(SegmentType::CHORD_REST)->element(0))->up_note()->incoming_partial_tie(),
                  nullptr);
    }
}

TEST(Read, ActualMeasureLengthRefreshesFollowingTempo) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(repeat_edit_xml), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *measure = master.first_measure()->next_measure();
    auto *following = measure->next_measure();
    EXPECT_EQ(following->tick().ticks(), 3840);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).tempo(3839).val, 2.0);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).tempo(3840).val, 1.0);
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
        engrave::SetProperty{engrave::Ref{engrave::from_engine(measure->eid())}, "timesigActual", engrave::Fraction{1, 2}})}));
    EXPECT_EQ(following->tick().ticks(), 2880);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).tempo(2879).val, 2.0);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).tempo(2880).val, 1.0);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(true).tempo(5760).val, 1.0);
}

TEST(Read, PlaybackFinalizationPublishesStableReadsAndReplay) {
    using namespace mu::engraving;
    constexpr std::string_view xml = R"(<score-partwise version="4.0">
<part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list>
<part id="P1"><measure number="1"><attributes><divisions>1</divisions>
<time><beats>4</beats><beat-type>4</beat-type></time></attributes>
<direction><sound tempo="120"/></direction>
<barline location="left"><repeat direction="forward"/></barline>
<note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note>
<barline location="right"><repeat direction="backward"/></barline></measure></part>
</score-partwise>)";
    auto opened = g_engine->open(as_bytes(xml), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *session = master.mutation_session();
    const auto before = music::dump_json(music::semantic_dump(&master), 1);
    const AutomationCurveMap automation = (*master.automation_data())->curves();
    const auto count = layout_count(master);
    const auto *first = master.repeat_list(true).front();
    for (int i = 0; i < 4; ++i) {
        for (bool expand : {false, true}) {
            const auto &repeats = master.repeat_list(expand);
            const auto &tempo = master.tempo_timeline(expand);
            EXPECT_EQ(repeats.utick2tick(1920), expand ? 0 : 1920);
            EXPECT_DOUBLE_EQ(tempo.utick2utime(1920), 2.0);
            EXPECT_EQ(tempo.utime2utick(2.0), 1920);
            EXPECT_DOUBLE_EQ(tempo.tempo(0).val, 2.0);
        }
    }
    EXPECT_EQ(master.repeat_list(true).front(), first);
    EXPECT_TRUE((*master.automation_data())->curves() == automation);
    EXPECT_EQ(layout_count(master), count);
    EXPECT_EQ(music::dump_json(music::semantic_dump(&master), 1), before);

    session->begin();
    mutate_property(master.first_measure(), Pid::REPEAT_COUNT, 3);
    session->end();
    EXPECT_EQ(master.repeat_list(true).ticks(), 5760);
    EXPECT_EQ(master.repeat_list(false).ticks(), 1920);

    TempoText *mark = nullptr;
    master.scan_elements([&mark](EngravingItem *item) {
        if (item->is_tempo_text()) mark = to_tempo_text(item);
    });
    ASSERT_NE(mark, nullptr);
    const auto midi_before = document.export_score({.format = engrave::Format::MIDI});
    ASSERT_TRUE(midi_before);
    session->begin();
    mutate_property(mark, Pid::TEMPO, BeatsPerSecond(1.0));
    session->end();
    EXPECT_DOUBLE_EQ(master.tempo_timeline(true).utick2utime(1920), 4.0);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).utick2utime(1920), 4.0);
    const auto midi_after = document.export_score({.format = engrave::Format::MIDI});
    ASSERT_TRUE(midi_after);
    EXPECT_NE(*midi_after, *midi_before);
    ASSERT_TRUE(master.set_tempo_multiplier(BeatsPerSecond(2.0)));
    master.init_automation();
    EXPECT_DOUBLE_EQ(master.tempo_timeline(true).utick2utime(1920), 2.0);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).utick2utime(1920), 2.0);
    TempoTimeline override;
    override.rebuild(TempoValues::of(loia::Pair{0, 4.0}), {});
    master.set_tempo_timeline_override(override);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(true).utick2utime(1920), 1.0);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).utick2utime(1920), 1.0);
    master.set_tempo_timeline_override(loia::nullopt);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(true).utick2utime(1920), 2.0);
    AutomationPoint point;
    point.value.out_value = normalize_tempo(BeatsPerSecond(3.0));
    auto edits = AutomationPointEdits::of(AutomationPointEdit{480, AutomationPointEdit::SetPoint{point}});
    master.apply_automation_points(tempo_key, edits);
    const auto authored = (*master.automation_data())->curve(tempo_key).at(480);
    master.init_automation();
    EXPECT_EQ((*master.automation_data())->curve(tempo_key).at(480), authored);
    EXPECT_FALSE((*master.automation_data())->curve(tempo_key).at(480).generated);
    const auto measures = document.query({.types = loia::Vec<loia::String>::of("Measure")});
    ASSERT_TRUE(measures);
    ASSERT_FALSE(measures->elements.empty());
    ASSERT_TRUE(document.edit(
        {loia::Vec<engrave::Op>::of(engrave::InsertMeasures{.before = engrave::Ref{measures->elements.front().id}, .count = 1})}));
    const auto shifted_data = master.automation_data();
    const auto &shifted = (*shifted_data)->curve(tempo_key);
    ASSERT_TRUE(shifted.contains(2400));
    EXPECT_EQ(shifted.at(2400), authored);
}

TEST(Read, VoltaAndJumpReplayPublishesRepeatState) {
    using namespace mu::engraving;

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
                     "src/engraving/tests/playback/playbackmodel_data/da_capo_al_fine/da_capo_al_fine.mscx"}}) {
        auto document = open_path(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, fixture));
        ASSERT_TRUE(document) << type;
        auto &master = master_of(**document);
        EngravingItem *target = nullptr;
        master.scan_elements([&](EngravingItem *item) {
            if ((std::string_view(type) == "Volta" && item->is_volta()) || (std::string_view(type) == "Jump" && item->is_jump()))
                target = item;
        });
        if (std::string_view(type) == "Volta") {
            for (const auto &[tick, spanner] : master.spanner()) {
                if (spanner->is_volta() && (!target || spanner->tick() < target->tick())) target = spanner;
            }
        }
        ASSERT_NE(target, nullptr) << type;
        auto signature = [&master] {
            std::vector<int> result;
            for (const auto *segment : master.repeat_list(true)) {
                result.insert(result.end(), {segment->tick, segment->utick, segment->len(), segment->playback_count});
            }
            return result;
        };
        const auto before = signature();
        auto *session = master.mutation_session();
        session->begin();
        mutate_property(target, property, replacement);
        session->end();
        const auto after = signature();
        EXPECT_NE(after, before) << type;
        // An explicit independent rebuild must agree with the already published state.
        master.invalidate_repeat_list();
        master.update_repeat_list(false);
        EXPECT_EQ(signature(), after) << type;
    }
}

TEST(Read, GeometryBoundaryReusesFreshLayout) {
    auto document = open_path(corpus_file({".mscx"}));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    master.invalidate_layout(mu::engraving::Fraction(0, 1), mu::engraving::Fraction(-1, 1));
    const auto count = layout_count(master);
    ASSERT_TRUE((*document)->render({}));
    EXPECT_EQ(layout_count(master), count + 1);
    for (int i = 0; i < 2; ++i) {
        ASSERT_TRUE((*document)->render({}));
        ASSERT_TRUE((*document)->page_count());
        ASSERT_TRUE((*document)->positions(engrave::PositionKind::MEASURE));
        ASSERT_TRUE((*document)->query({.types = loia::Vec<loia::String>::of("Note"), .layout_boxes = true}));
        ASSERT_TRUE((*document)->export_score({.format = engrave::Format::MSCX}));
    }
    EXPECT_EQ(layout_count(master), count + 1);
    ASSERT_TRUE((*document)->edit({loia::Vec<engrave::Op>::of(engrave::SetStyle{{}, "staffDistance", 9.0})}));
    const auto after_edit = layout_count(master);
    EXPECT_EQ(after_edit, count + 1); // Edits preserve pending geometry until the boundary.
    ASSERT_TRUE((*document)->render({}));
    ASSERT_TRUE((*document)->page_count());
    EXPECT_EQ(layout_count(master), after_edit + 1);
}

TEST(Read, DirtyLayoutRangeSurvivesCommandReset) {
    auto document = open_path(corpus_file({".mscx"}));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    ASSERT_TRUE((*document)->page_count());
    using mu::engraving::Fraction;
    master.set_layout(Fraction(1, 4), 0);
    master.cmd_state().reset();
    master.set_layout(Fraction(3, 4), 0);
    master.cmd_state().reset();
    EXPECT_TRUE(master.layout_state.dirty);
    EXPECT_EQ(master.layout_state.start, Fraction(1, 4));
    EXPECT_EQ(master.layout_state.end, Fraction(3, 4));
    const auto count = layout_count(master);
    ASSERT_TRUE((*document)->page_count());
    EXPECT_EQ(layout_count(master), count + 1);
    EXPECT_FALSE(master.layout_state.dirty);
    ASSERT_TRUE((*document)->page_count());
    EXPECT_EQ(layout_count(master), count + 1);
}

TEST(Read, LayoutRangeIncludesEveryOverlappingSpanner) {
    auto document = open_path(corpus_file({".mscx"}));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    using mu::engraving::Fraction;
    // Neither endpoint of the union belongs to every spanner. The previous
    // loop discarded the earlier interval's extension on every iteration.
    for (const auto &range : {std::pair{Fraction(0, 1), Fraction(3, 4)}, std::pair{Fraction(1, 4), Fraction(1, 1)}}) {
        auto *hairpin = mu::engraving::Factory::create_hairpin(master.dummy());
        hairpin->set_track(0);
        hairpin->set_tick(range.first);
        hairpin->set_tick2(range.second);
        master.add_spanner(hairpin);
    }
    master.layout_state.dirty = false; // Isolate expansion from insertion dirtiness.
    master.do_layout_range(Fraction(1, 2), Fraction(5, 8));
    EXPECT_EQ(master.layout_state.last_start, Fraction(0, 1));
    EXPECT_GE(master.layout_state.last_end, Fraction(1, 1));
}

TEST(Read, PositionsExpandRepeatsInRawPageUnitsWithoutEditing) {
    constexpr std::string_view xml = R"(<score-partwise version="4.0">
<part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list>
<part id="P1"><measure number="1"><attributes><divisions>1</divisions>
<time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef>
</attributes><barline location="left"><repeat direction="forward"/></barline>
<note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note>
<barline location="right"><repeat direction="backward"/></barline></measure></part>
</score-partwise>)";
    auto opened = g_engine->open(as_bytes(xml), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    const auto revision = document.revision();
    for (const auto kind : {engrave::PositionKind::MEASURE, engrave::PositionKind::SEGMENT}) {
        const auto positions = document.positions(kind);
        ASSERT_TRUE(positions);
        ASSERT_EQ(positions->elements.size(), 1u);
        ASSERT_EQ(positions->events.size(), 2u);
        EXPECT_EQ(positions->elements[0].id, 0);
        EXPECT_EQ(positions->elements[0].page, 0);
        EXPECT_EQ(positions->events[0].elid, 0);
        EXPECT_EQ(positions->events[0].position, 0);
        EXPECT_EQ(positions->events[1].elid, 0);
        EXPECT_EQ(positions->events[1].position, 2000);
        EXPECT_GT(positions->page_width, 9000.0);
        EXPECT_LT(positions->page_width, 11000.0);
        EXPECT_GT(positions->page_height, 12000.0);
        EXPECT_GT(positions->elements[0].sy, 0.0);
        if (kind == engrave::PositionKind::SEGMENT) {
            EXPECT_EQ(positions->elements[0].x, loia::trunc(positions->elements[0].x));
            EXPECT_EQ(positions->elements[0].y, loia::trunc(positions->elements[0].y));
        }
    }
    EXPECT_EQ(document.revision(), revision);
}

TEST(Read, PositionsUsePageLocalCoordinatesOnLaterPages) {
    auto document = open_path(corpus_named("slurs.mscz"));
    ASSERT_TRUE(document);
    const auto pages = (*document)->page_count();
    ASSERT_TRUE(pages);
    ASSERT_GE(*pages, 2);
    const auto positions = (*document)->positions(engrave::PositionKind::MEASURE);
    ASSERT_TRUE(positions);
    EXPECT_NEAR(positions->page_width, 9921.264, 1.0);
    EXPECT_NEAR(positions->page_height, 1417.32, 1.0);
    const auto second_page = std::ranges::find_if(positions->elements, [](const auto &e) { return e.page == 1; });
    ASSERT_NE(second_page, positions->elements.end());
    EXPECT_NEAR(second_page->x, 708.6612, 1.0);
    EXPECT_NEAR(second_page->y, 578.6674, 1.0);
    EXPECT_LT(second_page->y, positions->page_height);
    for (const auto &element : positions->elements) {
        EXPECT_GE(element.page, 0);
        EXPECT_LT(element.page, *pages);
    }
    EXPECT_EQ((*document)->revision(), 1u);
}

TEST(Read, PositionCaptureLimitsAndCancellation) {
    auto document = open_path(corpus_file({".mscx"}));
    ASSERT_TRUE(document);
    for (const auto kind : {engrave::PositionKind::MEASURE, engrave::PositionKind::SEGMENT}) {
        const auto original = (*document)->positions(kind);
        ASSERT_TRUE(original);
        ASSERT_FALSE(original->elements.empty());
        const auto size = engrave::position_payload_bytes(*original);
        ASSERT_GT(size, 0u);
        const auto rejected = (*document)->positions(kind, {}, {.max_bytes = size - 1});
        expect_code(rejected, ErrorCode::RESOURCE_LIMIT, "position payload limit");
        const auto bounded = (*document)->positions(kind, {}, {.max_bytes = size + 1});
        ASSERT_TRUE(bounded);
        EXPECT_EQ(bounded->page_width, original->page_width);
        EXPECT_EQ(bounded->page_height, original->page_height);
        ASSERT_EQ(bounded->elements.size(), original->elements.size());
        ASSERT_EQ(bounded->events.size(), original->events.size());
        for (std::size_t i = 0; i < bounded->elements.size(); ++i) {
            const auto &a = bounded->elements[i];
            const auto &b = original->elements[i];
            EXPECT_EQ(a.id, b.id);
            EXPECT_EQ(a.page, b.page);
            EXPECT_DOUBLE_EQ(a.x, b.x);
            EXPECT_DOUBLE_EQ(a.y, b.y);
            EXPECT_DOUBLE_EQ(a.sx, b.sx);
            EXPECT_DOUBLE_EQ(a.sy, b.sy);
        }
        for (std::size_t i = 0; i < bounded->events.size(); ++i) {
            EXPECT_EQ(bounded->events[i].elid, original->events[i].elid);
            EXPECT_EQ(bounded->events[i].position, original->events[i].position);
        }
        ASSERT_FALSE(original->events.empty());
        const std::size_t elements = original->elements.size();
        const auto pass = elements + original->events.size();
        for (const std::size_t stop : {3uz, 3 + elements, 3 + pass, 3 + pass + elements, 3 + 2 * pass}) {
            std::size_t checks = 0;
            const auto cancelled = (*document)->positions(kind, {}, {.cancelled = [&] { return ++checks == stop; }});
            ASSERT_FALSE(cancelled);
            EXPECT_EQ(cancelled.error().code, ErrorCode::CANCELLED);
            EXPECT_EQ(cancelled.error().message, "position capture cancelled");
            EXPECT_EQ(checks, stop);
        }
    }
}

TEST(Read, ExcerptPositionsMatchTheLegacyWriterAndSelectionErrors) {
    auto document = open_path(corpus_named("linked_parts.mscx"));
    ASSERT_TRUE(document);
    const auto outline = (*document)->outline();
    ASSERT_TRUE(outline);
    ASSERT_FALSE(outline->excerpts.empty());
    const engrave::ScoreSel excerpt{outline->excerpts.front().id};
    const auto revision = (*document)->revision();
    for (const auto kind : {engrave::PositionKind::MEASURE, engrave::PositionKind::SEGMENT}) {
        const auto positions = (*document)->positions(kind, excerpt);
        ASSERT_TRUE(positions);
        ASSERT_FALSE(positions->elements.empty());
        const auto pages = (*document)->page_count(excerpt);
        ASSERT_TRUE(pages);
        auto selected = engrave::select_score(master_of(**document), excerpt);
        ASSERT_TRUE(selected);
        const auto legacy = music::score_positions(*selected, kind == engrave::PositionKind::SEGMENT);
        EXPECT_DOUBLE_EQ(positions->page_width, music::json_as<double>(music::json_at(music::json_at(legacy, "pageSize"), "width")));
        EXPECT_DOUBLE_EQ(positions->page_height, music::json_as<double>(music::json_at(music::json_at(legacy, "pageSize"), "height")));
        EXPECT_NEAR(positions->page_width, 9921.2598, 0.1);
        EXPECT_NEAR(positions->page_height, 14031.4961, 0.1);
        const auto &legacy_elements = music::json_at(legacy, "elements");
        const auto &legacy_events = music::json_at(legacy, "events");
        ASSERT_EQ(positions->elements.size(), legacy_elements.size());
        ASSERT_EQ(positions->events.size(), legacy_events.size());
        for (std::size_t i = 0; i < positions->elements.size(); ++i) {
            const auto &element = positions->elements[i];
            const auto &expected = legacy_elements[i];
            EXPECT_EQ(element.id, static_cast<int>(i));
            EXPECT_GE(element.page, 0);
            EXPECT_LT(element.page, *pages);
            EXPECT_DOUBLE_EQ(element.x, music::json_as<double>(music::json_at(expected, "x")));
            EXPECT_DOUBLE_EQ(element.y, music::json_as<double>(music::json_at(expected, "y")));
            EXPECT_DOUBLE_EQ(element.sx, music::json_as<double>(music::json_at(expected, "sx")));
            EXPECT_DOUBLE_EQ(element.sy, music::json_as<double>(music::json_at(expected, "sy")));
            EXPECT_EQ(element.page, music::json_as<int>(music::json_at(expected, "page")));
            if (kind == engrave::PositionKind::SEGMENT) {
                EXPECT_EQ(element.x, loia::trunc(element.x));
                EXPECT_EQ(element.y, loia::trunc(element.y));
            }
        }
        for (std::size_t i = 0; i < positions->events.size(); ++i) {
            EXPECT_EQ(positions->events[i].elid, music::json_as<int>(music::json_at(legacy_events[i], "elid")));
            EXPECT_EQ(positions->events[i].position, music::json_as<int>(music::json_at(legacy_events[i], "position")));
        }
    }
    EXPECT_EQ((*document)->revision(), revision);
    const ElementId missing{0x1234, 0x5678};
    expect_code((*document)->positions(engrave::PositionKind::MEASURE, {missing}), ErrorCode::NOT_FOUND, "missing score");
    const auto notes = (*document)->query({.types = loia::Vec<loia::String>::of("Note"), .limit = 1});
    ASSERT_TRUE(notes);
    ASSERT_FALSE(notes->elements.empty());
    expect_code((*document)->positions(engrave::PositionKind::MEASURE, {notes->elements.front().id}), ErrorCode::INVALID_ARGUMENT,
                "note is not a score");
    expect_code((*document)->positions(static_cast<engrave::PositionKind>(99)), ErrorCode::INVALID_ARGUMENT, "unknown kind");

    // Keep the removed score alive in the engine's id registry while checking
    // that it is no longer reachable from the document, then restore ownership.
    MasterScore &master = master_of(**document);
    auto *removed = master.excerpts().front();
    master.remove_excerpt(removed);
    expect_code((*document)->outline(excerpt), ErrorCode::STALE_HANDLE, "stale outline");
    expect_code((*document)->positions(engrave::PositionKind::MEASURE, excerpt), ErrorCode::STALE_HANDLE, "stale score");
    master.add_excerpt(removed);
}

TEST(Read, ExcerptExportsReopenAsIndependentScores) {
    auto document = open_path(corpus_named("chordline_path.mscx"));
    ASSERT_TRUE(document);
    const auto full = (*document)->outline();
    ASSERT_TRUE(full);
    ASSERT_GE(full->parts.size(), 2u);
    const engrave::Batch create{loia::Vec<engrave::Op>::of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(full->parts[1].id)})};
    ASSERT_TRUE((*document)->edit(create));
    const auto with_excerpt = (*document)->outline();
    ASSERT_TRUE(with_excerpt);
    ASSERT_EQ(with_excerpt->excerpts.size(), 1u);
    const engrave::ScoreSel selection{with_excerpt->excerpts.front().id};
    ASSERT_TRUE((*document)->edit({loia::Vec<engrave::Op>::of(engrave::SetStyle{selection, "staffDistance", 9.0})}));
    const auto source = (*document)->outline(selection);
    ASSERT_TRUE(source);
    ASSERT_EQ(source->parts.size(), 1u);
    const auto source_notes = (*document)->query(
        {.score = selection, .types = loia::Vec<loia::String>::of("Note"), .props = loia::Vec<loia::String>::of("pitch")});
    ASSERT_TRUE(source_notes);
    ASSERT_FALSE(source_notes->elements.empty());
    const auto pitches = [](const engrave::QueryResult &notes) {
        std::vector<std::int64_t> result;
        for (const auto &note : notes.elements) {
            if (!note.props.empty()) result.push_back(loia::get<std::int64_t>(note.props.front().value));
        }
        std::ranges::sort(result);
        return result;
    };
    const auto revision = (*document)->revision();
    for (const auto format :
         {engrave::Format::MSCX, engrave::Format::MSCZ, engrave::Format::MUSIC_XML, engrave::Format::MXL, engrave::Format::MIDI}) {
        SCOPED_TRACE(to_std_view(engrave::to_string(format)));
        const auto exported = (*document)->export_score({.format = format, .score = selection});
        ASSERT_TRUE(exported);
        if (format == engrave::Format::MSCX) {
            const std::string xml(reinterpret_cast<const char *>(exported->data()), exported->size());
            EXPECT_EQ(xml.find("<linkedTo>"), std::string::npos) << "this one-staff excerpt must not refer to master-score elements";
            const auto bounded =
                (*document)->export_score({.format = format, .score = selection, .capture = {.max_bytes = exported->size() + 1}});
            ASSERT_TRUE(bounded);
            EXPECT_EQ(*bounded, *exported);
            expect_code((*document)->export_score({.format = format, .score = selection, .capture = {.max_bytes = exported->size() - 1}}),
                        ErrorCode::RESOURCE_LIMIT, "standalone excerpt output limit");
        }
        auto reopened = g_engine->open(*exported, {.format = format});
        ASSERT_TRUE(reopened) << reopened.error().message.c_str();
        const auto part = (*reopened)->outline();
        ASSERT_TRUE(part);
        EXPECT_EQ(part->parts.size(), 1u);
        EXPECT_TRUE(part->excerpts.empty());
        if (format != engrave::Format::MIDI) {
            EXPECT_EQ(part->parts.front().name, source->parts.front().name);
            EXPECT_EQ(part->measure_count, source->measure_count);
            EXPECT_EQ(part->title, source->title);
        }
        const auto notes =
            (*reopened)->query({.types = loia::Vec<loia::String>::of("Note"), .props = loia::Vec<loia::String>::of("pitch")});
        ASSERT_TRUE(notes);
        EXPECT_EQ(pitches(*notes), pitches(*source_notes));
        if (format == engrave::Format::MSCX || format == engrave::Format::MSCZ) {
            EXPECT_DOUBLE_EQ(master_of(**reopened).style().style_s(mu::engraving::Sid::STAFF_DISTANCE).val(), 9.0);
            EXPECT_EQ(master_of(**reopened).meta_tag("workTitle"), master_of(**document).meta_tag("workTitle"));
            EXPECT_EQ(master_of(**reopened).meta_tag("partName"), with_excerpt->excerpts.front().name);
        }
    }
    EXPECT_EQ((*document)->revision(), revision);
    const ElementId missing{0x1234, 0x5678};
    expect_code((*document)->export_score({.format = engrave::Format::MSCZ, .score = {missing}}), ErrorCode::NOT_FOUND,
                "missing excerpt export");
    const auto master_notes = (*document)->query({.types = loia::Vec<loia::String>::of("Note"), .limit = 1});
    ASSERT_TRUE(master_notes);
    ASSERT_FALSE(master_notes->elements.empty());
    expect_code((*document)->export_score({.format = engrave::Format::MUSIC_XML, .score = {master_notes->elements.front().id}}),
                ErrorCode::INVALID_ARGUMENT, "note is not an excerpt");
    auto *removed = master_of(**document).excerpts().front();
    master_of(**document).remove_excerpt(removed);
    expect_code((*document)->export_score({.format = engrave::Format::MSCZ, .score = selection}), ErrorCode::STALE_HANDLE,
                "stale excerpt export");
    master_of(**document).add_excerpt(removed);
}

TEST(Read, MscxMasterExportRetainsStyle) {
    auto document = open_path(corpus_named("linked_parts.mscx"));
    ASSERT_TRUE(document);
    const auto original = (*document)->outline();
    ASSERT_TRUE(original);
    ASSERT_FALSE(original->excerpts.empty());
    ASSERT_TRUE((*document)->edit({loia::Vec<engrave::Op>::of(engrave::SetStyle{{}, "staffDistance", 9.0})}));
    const auto exported = (*document)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(exported);
    auto reopened = g_engine->open(*exported, {.format = engrave::Format::MSCX});
    ASSERT_TRUE(reopened);
    EXPECT_DOUBLE_EQ(master_of(**reopened).style().style_s(mu::engraving::Sid::STAFF_DISTANCE).val(), 9.0);
    const auto outline = (*reopened)->outline();
    ASSERT_TRUE(outline);
    ASSERT_EQ(outline->excerpts.size(), original->excerpts.size());
    EXPECT_EQ(outline->excerpts.front().name, original->excerpts.front().name);
}

TEST(Read, ScoreCaptureLimitsAndCancellation) {
    auto document = open_path(corpus_file({".mscx"}));
    ASSERT_TRUE(document);
    for (const auto format :
         {engrave::Format::MSCX, engrave::Format::MSCZ, engrave::Format::MUSIC_XML, engrave::Format::MXL, engrave::Format::MIDI}) {
        SCOPED_TRACE(to_std_view(engrave::to_string(format)));
        auto tick = std::time(nullptr) / 2;
        auto original = (*document)->export_score({.format = format});
        ASSERT_TRUE(original);
        ASSERT_FALSE(original->empty());
        auto bounded = (*document)->export_score({.format = format, .capture = {.max_bytes = original->size() + 1}});
        // ZIP stores the current time in two-second units. Retry a pair that
        // happened to straddle that boundary, so identical writers compare
        // exactly without masking any archive bytes.
        for (int attempt = 0;
             attempt < 2 && (format == engrave::Format::MSCZ || format == engrave::Format::MXL) && tick != std::time(nullptr) / 2;
             ++attempt) {
            tick = std::time(nullptr) / 2;
            original = (*document)->export_score({.format = format});
            ASSERT_TRUE(original);
            bounded = (*document)->export_score({.format = format, .capture = {.max_bytes = original->size() + 1}});
        }
        ASSERT_TRUE(bounded) << bounded.error().message.c_str();
        EXPECT_EQ(*bounded, *original);
        const auto rejected = (*document)->export_score({.format = format, .capture = {.max_bytes = original->size() - 1}});
        expect_code(rejected, ErrorCode::RESOURCE_LIMIT, "score output limit");
        const auto workspace = (*document)->export_score({.format = format, .capture = {.max_working_bytes = 64}});
        expect_code(workspace, ErrorCode::RESOURCE_LIMIT, "score workspace limit");
        int checks = 0;
        const auto cancelled = (*document)->export_score({.format = format, .capture = {.cancelled = [&] { return ++checks == 20; }}});
        expect_code(cancelled, ErrorCode::CANCELLED, "cancelled score capture");
        EXPECT_EQ(checks, 20);
    }
    int checks = 0;
    EXPECT_THROW(std::ignore = (*document)->export_score({.format = engrave::Format::MSCZ, .capture = {.cancelled = [&]() -> bool {
                                                                                               if (++checks == 20)
                                                                                                   throw std::runtime_error(
                                                                                                       "capture callback failure");
                                                                                               return false;
                                                                                           }}}),
                 std::runtime_error);
    EXPECT_EQ(checks, 20);
    EXPECT_TRUE((*document)->export_score({.format = engrave::Format::MSCZ}));
}

TEST(Read, MpeMidiExportRendersGuitarBendAndHonorsOptions) {
    using namespace mu::engraving;
    using namespace mu::iex::midi;
    const auto parse_smf = [](loia::Span<const loia::u8> bytes) {
        auto raw = loia::Vec<loia::u8>::from_span(bytes);
        muse::io::Buffer buf(&raw);
        EXPECT_TRUE(buf.open(muse::io::IODevice::READ_ONLY));
        MidiFile mf;
        EXPECT_TRUE(mf.read(&buf));
        return mf;
    };

    // Defect 032: modern GuitarBend renders pitch-bend curves in MIDI export too.
    {
        auto opened = g_engine->open(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/bend.gp"));
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        auto &doc = **opened;
        const auto rpn_on = doc.export_score({.format = engrave::Format::MIDI, .midi_rpns = true});
        const auto rpn_off = doc.export_score({.format = engrave::Format::MIDI, .midi_rpns = false});
        ASSERT_TRUE(rpn_on && rpn_off);
        EXPECT_NE(*rpn_on, *rpn_off);

        const MidiFile mf_on = parse_smf(*rpn_on);
        const MidiFile mf_off = parse_smf(*rpn_off);
        ASSERT_EQ(mf_on.tracks().size(), master_of(doc).nstaves());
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
        EXPECT_GT(non_center_bends, 0) << "GuitarBend must emit non-center SMF pitch-bend events";
        EXPECT_GT(center_resets, 0) << "GuitarBend must reset pitch bend back to center";
        EXPECT_TRUE(saw_rpn_range_12);
        EXPECT_GT(note_ons_on, 0);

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
        EXPECT_EQ(rpn_ccs_off, 0);
        EXPECT_EQ(note_ons_off, note_ons_on);
    }

    // Repeat expansion toggle.
    {
        auto opened = g_engine->open(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/hairpins_and_repeats.mscx"));
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        const auto exp = (*opened)->export_score({.format = engrave::Format::MIDI, .midi_expand_repeats = true});
        const auto unexp = (*opened)->export_score({.format = engrave::Format::MIDI, .midi_expand_repeats = false});
        ASSERT_TRUE(exp && unexp);
        const auto count_notes = [&](loia::Span<const loia::u8> b) {
            int n = 0;
            for (const MidiTrack &tr : parse_smf(b).tracks()) {
                for (const auto &[tick, ev] : tr.events()) {
                    if (ev.type() == ME_NOTEON && ev.velo() > 0) ++n;
                }
            }
            return n;
        };
        EXPECT_GT(count_notes(*exp), count_notes(*unexp));
        EXPECT_GT(count_notes(*unexp), 0);
    }
}

TEST(Read, LargeScoreCaptureStopsBeforeMaterializingTheOutput) {
    auto document = open_path(corpus_file({".mscx"}));
    ASSERT_TRUE(document);
    master_of(**document).set_meta_tag("workTitle", loia::String::repeated('x', 512 * 1024));
    const auto rejected = (*document)->export_score({.format = engrave::Format::MSCX, .capture = {.max_bytes = 1024}});
    expect_code(rejected, ErrorCode::RESOURCE_LIMIT, "large score output limit");
    const auto success = (*document)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(success);
    ASSERT_GT(success->size(), 512u * 1024u);
    const auto bounded = (*document)->export_score({.format = engrave::Format::MSCX, .capture = {.max_bytes = success->size() + 1}});
    ASSERT_TRUE(bounded);
    EXPECT_EQ(*bounded, *success);
    auto tick = std::time(nullptr) / 2;
    auto archive = (*document)->export_score({.format = engrave::Format::MSCZ});
    ASSERT_TRUE(archive);
    auto bounded_archive = (*document)->export_score(
        {.format = engrave::Format::MSCZ, .capture = {.max_bytes = archive->size() + 1, .max_working_bytes = 16 * 1024 * 1024}});
    for (int attempt = 0; attempt < 2 && tick != std::time(nullptr) / 2; ++attempt) {
        tick = std::time(nullptr) / 2;
        archive = (*document)->export_score({.format = engrave::Format::MSCZ});
        ASSERT_TRUE(archive);
        bounded_archive = (*document)->export_score(
            {.format = engrave::Format::MSCZ, .capture = {.max_bytes = archive->size() + 1, .max_working_bytes = 16 * 1024 * 1024}});
    }
    ASSERT_TRUE(bounded_archive);
    EXPECT_EQ(*bounded_archive, *archive);
}

TEST(Read, StandaloneExcerptKeepsLinksBetweenItsOwnStaves) {
    auto document = open_path(corpus_named("linked_parts.mscx"));
    ASSERT_TRUE(document);
    const auto full = (*document)->outline();
    ASSERT_TRUE(full);
    ASSERT_FALSE(full->excerpts.empty());
    const engrave::ScoreSel selection{full->excerpts.front().id};
    const auto exported = (*document)->export_score({.format = engrave::Format::MSCX, .score = selection});
    ASSERT_TRUE(exported);
    const std::string xml(reinterpret_cast<const char *>(exported->data()), exported->size());
    loia::HashSet<std::string> seen;
    std::size_t cursor = 0, links = 0;
    while (cursor < xml.size()) {
        const auto eid = xml.find("<eid>", cursor);
        const auto link = xml.find("<linkedTo>", cursor);
        if (eid == std::string::npos && link == std::string::npos) break;
        if (eid < link) {
            const auto end = xml.find("</eid>", eid);
            ASSERT_NE(end, std::string::npos);
            seen.insert(xml.substr(eid + 5, end - eid - 5));
            cursor = end + 6;
        } else {
            const auto end = xml.find("</linkedTo>", link);
            ASSERT_NE(end, std::string::npos);
            EXPECT_TRUE(seen.contains(xml.substr(link + 10, end - link - 10))) << "a standalone link points outside the score or forward";
            ++links;
            cursor = end + 11;
        }
    }
    ASSERT_GT(links, 0u);
    auto reopened = g_engine->open(*exported, {.format = engrave::Format::MSCX});
    ASSERT_TRUE(reopened);
    const auto outline = (*reopened)->outline();
    ASSERT_TRUE(outline);
    ASSERT_EQ(outline->parts.size(), 1u);
    EXPECT_EQ(outline->parts.front().staves.size(), 2u);
    const auto notes = (*reopened)->query({.types = loia::Vec<loia::String>::of("Note")});
    ASSERT_TRUE(notes);
    EXPECT_TRUE(std::ranges::any_of(notes->elements, [](const auto &note) { return note.links.size() >= 2; }));
}

TEST(Read, MatchesTheSemanticOracle) {
    ASSERT_FALSE(g_corpus.empty());
    int scores = 0;
    std::size_t rows = 0;
    for (const auto &path : g_corpus) {
        auto document = open_path(path);
        if (!document) continue;
        SCOPED_TRACE(path.c_str());
        MasterScore &master = master_of(**document);
        const music::Json dump = music::semantic_dump(&master);

        const auto outline = (*document)->outline();
        ASSERT_TRUE(outline) << outline.error().message.c_str();
        const std::size_t measures = outline->measures.size();

        loia::BTreeMultiSet<Row> expected;
        oracle_rows(dump, expected);
        loia::BTreeMultiSet<Row> actual;
        query_rows(read_all(**document, {}, measures), actual);
        expect_same_rows(expected, actual, "the master score");
        rows += expected.size();
        ++scores;

        // Every outline part/staff/measure ID must resolve cleanly and keep score order.
        for (std::size_t i = 0; i < outline->parts.size(); ++i) {
            const engrave::PartInfo &part = outline->parts[i];
            EXPECT_TRUE((*document)->get(part.id).has_value()) << "the part id does not resolve";
            ASSERT_FALSE(part.staves.empty());
            for (const engrave::StaffInfo &staff : part.staves) {
                EXPECT_TRUE((*document)->get(staff.id).has_value()) << "the staff id does not resolve";
                EXPECT_EQ(staff.part, static_cast<std::int32_t>(i));
                EXPECT_GE(staff.lines, 0);
            }
        }
        ASSERT_EQ(outline->measures.size(), master.nmeasures());
        for (std::size_t i = 0; i < outline->measures.size(); ++i) {
            const engrave::MeasureInfo &measure = outline->measures[i];
            EXPECT_EQ(measure.index, static_cast<std::int32_t>(i));
            EXPECT_GT(measure.duration.num, 0);
            if (i > 0) EXPECT_LE(ticks_of(outline->measures[i - 1].tick), ticks_of(measure.tick));
            const auto read = (*document)->get(measure.id);
            ASSERT_TRUE(read) << "measure " << i << ": " << read.error().message.c_str();
        }

        // Compare outline signatures and tempi against the independent semantic_dump walker.
        loia::BTreeMultiSet<std::string> expected_sigs;
        for (const music::Json &signature : music::json_at(dump, "signatures").elements()) {
            const loia::String type = music::json_as<loia::String>(music::json_at(signature, "type"));
            if (type == "Clef") continue;
            expected_sigs.insert(
                to_std_string(loia::format("{} tick={} staff={}", type, music::json_as<int>(music::json_at(signature, "tick")),
                                           music::json_as<std::size_t>(music::json_at(signature, "staff")))));
        }
        loia::BTreeMultiSet<std::string> actual_sigs;
        for (const engrave::SignatureInfo &signature : outline->signatures) {
            if (signature.type == "Tempo") continue;
            actual_sigs.insert(to_std_string(
                loia::format("{} tick={} staff={}", signature.type, static_cast<int>(ticks_of(signature.tick)), signature.staff)));
        }
        EXPECT_EQ(expected_sigs, actual_sigs) << "the outline's signatures are not the dump's";

        loia::BTreeMultiSet<std::string> expected_tempi;
        for (const music::Json &annotation : music::json_at(dump, "annotations").elements()) {
            if (music::json_as<loia::StrView>(music::json_at(annotation, "type")) != "Tempo") continue;
            expected_tempi.insert(
                to_std_string(loia::format("tick={} bpm={} text={}", music::json_as<int>(music::json_at(annotation, "tick")),
                                           music::json_as<double>(music::json_at(annotation, "bpm")),
                                           music::json_as<loia::StrView>(music::json_at(annotation, "text")))));
        }
        loia::BTreeMultiSet<std::string> actual_tempi;
        for (const engrave::SignatureInfo &signature : outline->signatures) {
            if (signature.type != "Tempo") continue;
            actual_tempi.insert(to_std_string(
                loia::format("tick={} bpm={} text={}", static_cast<int>(ticks_of(signature.tick)), signature.bpm, signature.text)));
        }
        EXPECT_EQ(expected_tempi, actual_tempi) << "the outline's tempo markings are not the dump's";

        // The excerpts are separate scores with ids of their own; the dump lists each
        // one's body under its name, in master order.  Two excerpts of one part name are
        // told apart by their order, which both lists keep.
        std::size_t next = 0;
        for (const music::Json &listed : music::json_at(dump, "excerpts").elements()) {
            if (!listed.contains("score")) continue;
            const loia::String name = music::json_as<loia::String>(music::json_at(listed, "name"));
            while (next < outline->excerpts.size() && outline->excerpts[next].name != name) ++next;
            if (next == outline->excerpts.size()) {
                ADD_FAILURE() << "the outline has no excerpt named '" << name.c_str() << "'";
                continue;
            }
            const engrave::ExcerptInfo &excerpt = outline->excerpts[next++];
            const auto excerpt_outline = (*document)->outline(engrave::ScoreSel{excerpt.id});
            ASSERT_TRUE(excerpt_outline) << excerpt_outline.error().message.c_str();
            loia::BTreeMultiSet<Row> excerpt_expected;
            oracle_rows(music::json_at(listed, "score"), excerpt_expected);
            loia::BTreeMultiSet<Row> excerpt_actual;
            query_rows(read_all(**document, engrave::ScoreSel{excerpt.id}, excerpt_outline->measures.size()), excerpt_actual);
            expect_same_rows(excerpt_expected, excerpt_actual, "the excerpt '" + excerpt.name + "'");
            rows += excerpt_expected.size();
        }
    }
    ASSERT_GT(scores, 0) << "no corpus score opens";
    std::printf("corpus: %d score(s), %zu compared row(s)\n", scores, rows);
    ASSERT_GT(rows, 0u) << "the corpus comparison saw no element";
}

TEST(Read, FiltersAndPagingAgree) {
    auto document = open_path(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/layout_elements.mscx"));
    ASSERT_TRUE(document);
    const auto outline = (*document)->outline();
    ASSERT_TRUE(outline) << outline.error().message.c_str();
    const auto measures = static_cast<std::size_t>(outline->measures.size());
    ASSERT_GT(measures, 1u);

    // Every element of the score, in one call.
    engrave::Query all;
    all.limit = engrave::max_query_results;
    const auto full = (*document)->query(all);
    ASSERT_TRUE(full) << full.error().message.c_str();
    ASSERT_EQ(full->total, full->elements.size());
    ASSERT_GT(full->total, 20u) << "the corpus score is too small to page";
    EXPECT_FALSE(full->next_cursor);

    const auto ids = [](loia::Span<const engrave::ElementInfo> elements) {
        std::vector<loia::String> result;
        for (const auto &element : elements) result.push_back(engrave::to_string(element.id));
        return result;
    };
    const std::vector<loia::String> order = ids(full->elements);

    // The same query twice is the same answer, in the same order.
    const auto again = (*document)->query(all);
    ASSERT_TRUE(again) << again.error().message.c_str();
    EXPECT_EQ(ids(again->elements), order) << "a repeated query reordered its results";

    // Page by page, the results concatenate to the one call's, in the same order.
    engrave::Query paged;
    paged.limit = 7;
    std::vector<engrave::ElementInfo> pages;
    std::size_t calls = 0;
    for (std::size_t cursor = 0;;) {
        paged.cursor = cursor;
        const auto page = (*document)->query(paged);
        ASSERT_TRUE(page) << page.error().message.c_str();
        EXPECT_EQ(page->total, full->total) << "paging changed the total";
        pages.insert(pages.end(), page->elements.begin(), page->elements.end());
        if (!page->next_cursor) break;
        EXPECT_EQ(*page->next_cursor, pages.size()) << "the next cursor is not where the page ended";
        cursor = *page->next_cursor;
        if (++calls > full->total) ADD_FAILURE() << "paging does not end";
    }
    EXPECT_EQ(ids(pages), order) << "the pages are not the whole query";

    // A type filter selects exactly the rows of that type.
    engrave::Query typed;
    typed.types = loia::Vec<loia::String>::of("Note");
    typed.limit = engrave::max_query_results;
    const auto notes = (*document)->query(typed);
    ASSERT_TRUE(notes) << notes.error().message.c_str();
    std::size_t notes_in_full = 0;
    for (const auto &element : full->elements) notes_in_full += element.type == "Note";
    EXPECT_EQ(notes->total, notes_in_full);
    for (const auto &element : notes->elements) EXPECT_EQ(element.type, "Note");

    // Adjacent measure windows tile the score.
    std::vector<loia::String> tiled;
    for (std::size_t first = 0; first < measures; ++first) {
        engrave::Query window;
        window.first_measure = static_cast<std::int32_t>(first);
        window.measure_count = 1;
        window.limit = engrave::max_query_results;
        const auto part = (*document)->query(window);
        ASSERT_TRUE(part) << part.error().message.c_str();
        for (const auto &element : part->elements) {
            EXPECT_EQ(element.measure_index, static_cast<std::int32_t>(first));
            tiled.push_back(engrave::to_string(element.id));
        }
    }
    // Every element the whole-score query reported for a measure is in exactly one
    // window; the score and its parts and staves are in none.
    std::vector<loia::String> in_measures;
    for (const auto &element : full->elements) {
        if (element.measure_index >= 0) in_measures.push_back(engrave::to_string(element.id));
    }
    std::ranges::sort(in_measures);
    std::ranges::sort(tiled);
    EXPECT_EQ(tiled, in_measures) << "the measure windows do not tile the score";

    // A staff or a voice filter keeps the elements of that staff or voice and drops
    // the rest.
    if (master_of(**document).nstaves() > 1) {
        engrave::Query staff;
        staff.staves = loia::Vec<loia::i32>::of(1);
        staff.limit = engrave::max_query_results;
        const auto on_staff = (*document)->query(staff);
        ASSERT_TRUE(on_staff) << on_staff.error().message.c_str();
        std::size_t expected = 0;
        for (const auto &element : full->elements) expected += element.staff == 1;
        EXPECT_EQ(on_staff->total, expected);
        for (const auto &element : on_staff->elements) EXPECT_EQ(element.staff, 1);
    }
    engrave::Query voice;
    voice.voices = loia::Vec<loia::i32>::of(2);
    voice.limit = engrave::max_query_results;
    const auto in_voice = (*document)->query(voice);
    ASSERT_TRUE(in_voice) << in_voice.error().message.c_str();
    for (const auto &element : in_voice->elements) EXPECT_EQ(element.voice, 2);

    // A tick range keeps the elements that start inside it.
    engrave::Query ticks;
    ticks.from_tick = engrave::Fraction{1, 4};
    ticks.to_tick = engrave::Fraction{1, 2};
    ticks.limit = engrave::max_query_results;
    const auto in_ticks = (*document)->query(ticks);
    ASSERT_TRUE(in_ticks) << in_ticks.error().message.c_str();
    std::size_t expected = 0;
    for (const auto &element : full->elements) {
        const double start = static_cast<double>(element.tick.num) / static_cast<double>(element.tick.den);
        expected += start >= 0.25 && start < 0.5;
    }
    EXPECT_EQ(in_ticks->total, expected);
}

TEST(Read, ExtremeTickRangesAndMeasureWindows) {
    auto document = open_path(corpus_named("linked_parts.mscx"));
    ASSERT_TRUE(document);
    const auto max = loia::max_value<std::int64_t>();
    const auto min = loia::min_value<std::int64_t>();

    engrave::Query request;
    request.types = loia::Vec<loia::String>::of("Note");
    const auto all = (*document)->query(request);
    ASSERT_TRUE(all);
    ASSERT_GT(all->total, 0u);

    // Zero with an extreme denominator must select the same notes as zero/1.
    request.from_tick = engrave::Fraction{0, max};
    const auto zero = (*document)->query(request);
    ASSERT_TRUE(zero);
    EXPECT_EQ(zero->total, all->total);
    request.from_tick = engrave::Fraction{min, max};
    request.to_tick = engrave::Fraction{max, 1};
    const auto wide = (*document)->query(request);
    ASSERT_TRUE(wide);
    EXPECT_EQ(wide->total, all->total);
    request.from_tick = engrave::Fraction{max, 1};
    request.to_tick.reset();
    const auto beyond = (*document)->query(request);
    ASSERT_TRUE(beyond);
    EXPECT_EQ(beyond->total, 0u);

    // Bounds within one unit in the last place of 1 straddle exactly the
    // notes at tick 1, even though cross products would require 128 bits.
    request.from_tick = engrave::Fraction{max - 1, max};
    request.to_tick = engrave::Fraction{max, max - 1};
    const auto narrow = (*document)->query(request);
    ASSERT_TRUE(narrow);
    const auto at_one = std::ranges::count_if(all->elements, [](const auto &element) { return element.tick.num == element.tick.den; });
    ASSERT_GT(at_one, 0);
    EXPECT_EQ(narrow->total, static_cast<std::size_t>(at_one));
    std::swap(request.from_tick, request.to_tick);
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "reversed extreme bounds");

    request.from_tick = engrave::Fraction{1, 2};
    request.to_tick.reset();
    const auto reduced = (*document)->query(request);
    ASSERT_TRUE(reduced);
    request.from_tick = engrave::Fraction{(max - 1) / 2, max - 1};
    const auto unreduced = (*document)->query(request);
    ASSERT_TRUE(unreduced);
    EXPECT_EQ(unreduced->total, reduced->total);

    for (const std::int64_t denominator : {std::int64_t{0}, std::int64_t{-1}, min}) {
        request.from_tick = engrave::Fraction{0, denominator};
        expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "invalid lower denominator");
        request.from_tick.reset();
        request.to_tick = engrave::Fraction{0, denominator};
        expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "invalid upper denominator");
        request.to_tick.reset();
    }
    const auto max32 = loia::max_value<std::int32_t>();
    const auto min32 = loia::min_value<std::int32_t>();
    for (const auto [first, count] :
         {std::pair{max32, std::int32_t{1}}, std::pair{max32, max32}, std::pair{min32, min32}, std::pair{std::int32_t{0}, min32}}) {
        request.first_measure = first;
        request.measure_count = count;
        expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "out-of-range measure window");
    }
}

TEST(Read, SubTickPositionStaysInTheMeasureBeforeTheBarline) {
    auto made = g_engine->create_document({.template_id = "Treble_Clef"});
    ASSERT_TRUE(made);
    auto &document = **made;
    auto &master = master_of(document);
    auto *first = master.first_measure();
    ASSERT_NE(first->next_measure(), nullptr);
    const auto first_id = engrave::from_engine(first->eid());
    const engrave::SegmentAddress at{first_id, 0, 0, {3, 4}, "ChordRest"};
    const auto entered = document.edit(
        {loia::Vec<engrave::Op>::of(engrave::EnterNotes{at, {1, 4}, loia::Vec<engrave::Pitch>::of(engrave::Pitch{60, loia::nullopt})})});
    ASSERT_TRUE(entered) << entered.error().message.c_str();
    ASSERT_FALSE(entered->rejection) << entered->rejection->error.message.c_str();
    auto *chord = master.find_cr({3, 4}, 0);
    ASSERT_TRUE(chord && chord->is_chord());
    chord->segment()->set_rtick({7679, 7680});

    const auto query = document.query({.types = loia::Vec<loia::String>::of("Chord"), .first_measure = 0, .measure_count = 1});
    ASSERT_TRUE(query);
    ASSERT_EQ(query->elements.size(), 1u);
    EXPECT_EQ(query->elements.front().tick, (engrave::Fraction{7679, 7680}));
    EXPECT_EQ(query->elements.front().measure, first_id);
    EXPECT_EQ(query->elements.front().measure_index, 0);
}

TEST(Read, FractionPropertyDefaultsKeepWrittenTerms) {
    auto document = open_path(corpus_named("linked_parts.mscx"));
    ASSERT_TRUE(document);
    engrave::Query request;
    request.types = loia::Vec<loia::String>::of("TimeSig");
    const auto signatures = (*document)->query(request);
    ASSERT_TRUE(signatures);
    ASSERT_FALSE(signatures->elements.empty());
    const auto id = signatures->elements.front().id;
    const auto found = engrave::resolve(master_of(**document), id);
    ASSERT_TRUE(found);
    auto *signature = static_cast<mu::engraving::TimeSig *>(found->object);
    signature->set_sig(mu::engraving::Fraction(2, 2));
    const auto written = (*document)->get(id, loia::Vec<loia::String>::of("timesig"));
    ASSERT_TRUE(written);
    ASSERT_EQ(written->size(), 1u);
    const auto actual = loia::get<engrave::Fraction>(written->front().value);
    EXPECT_EQ(actual.num, 2);
    EXPECT_EQ(actual.den, 2);
    EXPECT_FALSE(written->front().is_default); // the default is written as 4/4

    signature->set_sig(mu::engraving::Fraction(4, 4));
    const auto default_value = (*document)->get(id, loia::Vec<loia::String>::of("timesig"));
    ASSERT_TRUE(default_value);
    ASSERT_EQ(default_value->size(), 1u);
    EXPECT_TRUE(default_value->front().is_default);
}

TEST(Read, LimitsAreEnforced) {
    auto document = open_path(corpus_file({".mscx"}));
    ASSERT_TRUE(document);
    MasterScore &master = master_of(**document);
    const auto outline = (*document)->outline();
    ASSERT_TRUE(outline) << outline.error().message.c_str();
    const auto measures = static_cast<std::int32_t>(outline->measures.size());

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
    request.measure_count = static_cast<std::int32_t>(engrave::max_query_measures) + 1;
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
        for (std::size_t i = 0; i <= engrave::max_query_results; ++i) {
            if (!master.Score::insert_measure(mu::engraving::ElementType::MEASURE, nullptr)) {
                GTEST_SKIP() << "the engine did not append a measure";
            }
        }
        command.commit();
    }
    engrave::Query everything;
    everything.types = loia::Vec<loia::String>::of("Measure");
    const auto too_many = (*document)->query(everything);
    ASSERT_FALSE(too_many) << "a query over " << everything.types.front().c_str() << " elements succeeded";
    EXPECT_EQ(too_many.error().code, ErrorCode::RESOURCE_LIMIT);
    EXPECT_FALSE(too_many.error().message.empty());

    // The same score narrowed to a measure window fits again.
    everything.first_measure = 0;
    everything.measure_count = 16;
    const auto window = (*document)->query(everything);
    ASSERT_TRUE(window) << window.error().message.c_str();
    EXPECT_LE(window->total, 16u);
}

TEST(Read, GetReadsProperties) {
    auto document = open_with("Dynamic");
    ASSERT_TRUE(document) << "no corpus score has a dynamic";
    MasterScore &master = master_of(**document);

    // A note: the properties the catalogue lists for its type, and pitch among them.
    engrave::Query notes;
    notes.types = loia::Vec<loia::String>::of("Note");
    const auto found = (*document)->query(notes);
    ASSERT_TRUE(found) << found.error().message.c_str();
    ASSERT_FALSE(found->elements.empty()) << "no note in the corpus score";
    const ElementId note_id = found->elements.front().id;

    const auto all = (*document)->get(note_id);
    ASSERT_TRUE(all) << all.error().message.c_str();
    loia::HashSet<std::string> names;
    for (const PropertyRead &read : *all) names.insert(to_std_string(read.name));
    EXPECT_EQ(names.size(), all->size()) << "a property is reported twice";
    EXPECT_TRUE(names.contains("pitch"));
    const auto pitch = (*document)->get(note_id, loia::Vec<loia::String>::of("pitch"));
    ASSERT_TRUE(pitch) << pitch.error().message.c_str();
    ASSERT_EQ(pitch->size(), 1u);
    EXPECT_EQ((*pitch)[0].name, "pitch");
    EXPECT_TRUE(loia::holds_alternative<std::int64_t>((*pitch)[0].value));
    EXPECT_FALSE((*pitch)[0].styled);
    EXPECT_FALSE((*pitch)[0].is_default) << "pitch has no default to be";

    // A dynamic: minDistance is a style's value until the element sets one.
    engrave::Query dynamics;
    dynamics.types = loia::Vec<loia::String>::of("Dynamic");
    const auto dynamic_found = (*document)->query(dynamics);
    ASSERT_TRUE(dynamic_found) << dynamic_found.error().message.c_str();
    ASSERT_FALSE(dynamic_found->elements.empty()) << "no dynamic in the corpus score";
    const ElementId dynamic_id = dynamic_found->elements.front().id;
    {
        // Whatever the file holds, start from the style's value.
        Command command(master);
        const auto dynamic = engrave::resolve(master, dynamic_id);
        ASSERT_TRUE(dynamic) << dynamic.error().message.c_str();
        dynamic->object->reset_property_linked(mu::engraving::Pid::MIN_DISTANCE);
        command.commit();
    }
    auto styled = (*document)->get(dynamic_id, loia::Vec<loia::String>::of("minDistance"));
    ASSERT_TRUE(styled) << styled.error().message.c_str();
    ASSERT_EQ(styled->size(), 1u);
    EXPECT_TRUE((*styled)[0].styled) << "minDistance is not reported as styled";
    EXPECT_TRUE((*styled)[0].is_default) << "an untouched style value is not the default";

    {
        Command command(master);
        const auto dynamic = engrave::resolve(master, dynamic_id);
        ASSERT_TRUE(dynamic) << dynamic.error().message.c_str();
        dynamic->object->change_property(mu::engraving::Pid::MIN_DISTANCE, mu::engraving::PropertyValue::from_value(2.5),
                                         mu::engraving::PropertyFlags::UNSTYLED);
        command.commit();
    }
    auto changed = (*document)->get(dynamic_id, loia::Vec<loia::String>::of("minDistance"));
    ASSERT_TRUE(changed) << changed.error().message.c_str();
    EXPECT_FALSE((*changed)[0].styled) << "a value the element sets is still reported as styled";
    EXPECT_FALSE((*changed)[0].is_default) << "a value the element sets is reported as the default";
    EXPECT_EQ(loia::get<double>((*changed)[0].value), 2.5);

    {
        Command command(master);
        const auto dynamic = engrave::resolve(master, dynamic_id);
        ASSERT_TRUE(dynamic) << dynamic.error().message.c_str();
        dynamic->object->reset_property_linked(mu::engraving::Pid::MIN_DISTANCE);
        command.commit();
    }
    auto reset = (*document)->get(dynamic_id, loia::Vec<loia::String>::of("minDistance"));
    ASSERT_TRUE(reset) << reset.error().message.c_str();
    EXPECT_TRUE((*reset)[0].styled) << "a reset property did not go back to its style";
    EXPECT_TRUE((*reset)[0].is_default) << "a reset property is not the default again";

    // A property name the catalogue does not know, and one the type does not have.
    const auto unknown = (*document)->get(note_id, loia::Vec<loia::String>::of("noSuchProperty"));
    expect_code(unknown, ErrorCode::NOT_FOUND, "an unknown property name");
    const auto foreign = (*document)->get(dynamic_id, loia::Vec<loia::String>::of("concertClefType"));
    expect_code(foreign, ErrorCode::INVALID_ARGUMENT, "a property of another type");
    // A reference only a batch can use.
    expect_code((*document)->get(engrave::OpRef{}), ErrorCode::INVALID_ARGUMENT, "an OpRef");
}

TEST(Read, LayoutBoxesComeFromTheLayout) {
    auto document = open_path(corpus_file({".mscx"}));
    ASSERT_TRUE(document);
    const auto outline = (*document)->outline();
    ASSERT_TRUE(outline) << outline.error().message.c_str();
    ASSERT_TRUE(outline->pages.has_value());
    ASSERT_GT(*outline->pages, 0);

    engrave::Query request;
    request.types = loia::Vec<loia::String>::of("Measure");
    request.layout_boxes = true;
    const auto measures = (*document)->query(request);
    ASSERT_TRUE(measures) << measures.error().message.c_str();
    ASSERT_EQ(measures->total, outline->measures.size());

    std::int32_t page = 0;
    for (const auto &measure : measures->elements) {
        ASSERT_TRUE(measure.box) << "a laid-out measure has no box";
        EXPECT_GE(measure.box->page, page) << "the pages of the measures go backwards";
        page = measure.box->page;
        EXPECT_LT(measure.box->page, *outline->pages);
        EXPECT_GT(measure.box->width, 0.0);
        EXPECT_GE(measure.box->height, 0.0);
        EXPECT_GE(measure.box->x, 0.0);
        EXPECT_GE(measure.box->y, 0.0);
    }

    // Without the flag, no box is filled in.
    engrave::Query plain;
    plain.types = loia::Vec<loia::String>::of("Measure");
    const auto bare = (*document)->query(plain);
    ASSERT_TRUE(bare) << bare.error().message.c_str();
    for (const auto &measure : bare->elements) EXPECT_FALSE(measure.box);
}

TEST(Read, ErrorsForStaleAndMissingReferences) {
    const auto path = corpus_file({".mscx"});
    ASSERT_FALSE(path.empty());
    auto document = open_path(path);
    ASSERT_TRUE(document);
    const auto outline = (*document)->outline();
    ASSERT_TRUE(outline) << outline.error().message.c_str();

    engrave::Query notes;
    notes.types = loia::Vec<loia::String>::of("Note");
    const auto found = (*document)->query(notes);
    ASSERT_TRUE(found) << found.error().message.c_str();
    ASSERT_FALSE(found->elements.empty());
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
    ASSERT_TRUE(first_page) << first_page.error().message.c_str();
    EXPECT_FALSE(first_page->empty());
    const auto first_segment = (*document)->get(engrave::Address{
        engrave::SegmentAddress{.measure = outline->measures.front().id, .tick = engrave::Fraction{0, 1}, .kind = "ChordRest"}});
    ASSERT_TRUE(first_segment) << first_segment.error().message.c_str();

    // An id of a document that is gone names nothing in another one.
    const auto other = corpus_file({".musicxml"});
    ASSERT_FALSE(other.empty());
    auto second = open_path(other);
    ASSERT_TRUE(second);
    expect_code((*second)->get(note_id), ErrorCode::NOT_FOUND, "an id of another document");
}
