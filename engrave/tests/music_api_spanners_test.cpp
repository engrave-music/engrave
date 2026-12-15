#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.score.dom;
import engrave.test_core;
import engrave.test_music_api;

using namespace engrave;
using namespace music_api_test;

namespace {

TEST("MusicRead/OverlappingSpansRetainEndpointsInLinkedPart") {
    auto document = open_fixture(clarinet_fixture);
    REQUIRE(document);
    const auto outline = (*document)->outline();
    REQUIRE(outline);
    const auto &bars = outline->measures;
    const auto start = (*document)->read_music({})->measures[0].voices[0].events[0].id;
    const auto next = (*document)->read_music({.first_measure = 1})->measures[0].voices[0].events[0].id;
    const auto edits =
        (*document)->edit(make_batch(AddSpannerToBarEnd{"Ottava", start, {bars[2].id}, {}}, AddSpanner{"Slur", start, next, {}},
                                     AddVolta{bars[1].id, bars[1].id, loia::Vec<int>::of(1, 2), false},
                                     GenerateExcerpts{loia::Vec<Ref>::of(Ref{outline->parts[0].id})}),
                          EditOptions{});
    REQUIRE((edits && !edits->rejection));
    const ScoreSel excerpt{(*document)->outline()->excerpts[0].id};
    const auto master_window = (*document)->read_music({.first_measure = 1});
    const auto part_window = (*document)->read_music({.score = excerpt, .first_measure = 1});
    const auto secondary = (*document)->read_music({.first_measure = 1, .voices = loia::Vec<int>::of(1)});
    REQUIRE((master_window && part_window && secondary));
    REQUIRE(secondary->spanners.size() == 1u);
    CHECK(secondary->spanners[0].type == "Ottava");
    const auto part_bars = (*document)->outline(excerpt)->measures;
    for (const auto *window : {&*master_window, &*part_window}) {
        const auto &score_bars = window == &*master_window ? bars : part_bars;
        REQUIRE(window->voltas.size() == 1u);
        const auto &volta = window->voltas[0];
        CHECK(volta.endings == (loia::Vec<int>::of(1, 2)));
        CHECK(!volta.closed);
        CHECK(volta.span.start.measure == score_bars[1].id);
        CHECK(volta.span.end.measure == score_bars[1].id);
        CHECK(volta.span.start.measure_index == 1);
        CHECK(volta.span.end.measure_index == 1);
        expect_fraction(volta.span.end.offset, 3, 4);
        const auto line = find_member(window->spanners, loia::String("Ottava"), &SpanMusic::type);
        REQUIRE(line != window->spanners.end());
        CHECK(line->start.measure == score_bars[0].id);
        CHECK(line->end.measure == score_bars[2].id);
        expect_fraction(line->end.offset, 3, 4);
        const auto slur = find_member(window->spanners, loia::String("Slur"), &SpanMusic::type);
        REQUIRE(slur != window->spanners.end());
        CHECK(slur->end_element == window->measures[0].voices[0].events[0].id);
        const auto &notes = loia::get<ChordMusic>(window->measures[0].voices[0].events[0].body).notes;
        const auto &pitch = loia::get<PitchedNote>(notes[0].pitch);
        CHECK(pitch.midi == 72);
        expect_pitch(pitch.concert, StepName::B, 1, 4);
        expect_pitch(pitch.written, StepName::C, 2, 4);
    }
    REQUIRE((*document)->page_count());
    const auto laid_out = (*document)->read_music({.first_measure = 1});
    REQUIRE(laid_out);
    REQUIRE(laid_out->spanners.size() == master_window->spanners.size());
    for (loia::usize i = 0; i < laid_out->spanners.size(); ++i) {
        CHECK(laid_out->spanners[i].id == master_window->spanners[i].id);
        CHECK(laid_out->spanners[i].start_element == master_window->spanners[i].start_element);
        CHECK(laid_out->spanners[i].end_element == master_window->spanners[i].end_element);
    }
}

TEST("MusicRead/NarrowWindowKeepsDistantEndpointsWithoutReadingTheirTempoText") {
    constexpr int bar_count = 64;
    constexpr int tempos_per_bar = 33;
    constexpr int tempo_bytes = 4096;
    static_assert((bar_count - 1) * tempos_per_bar * tempo_bytes > 8 * 1024 * 1024);
    loia::String bars;
    for (int bar = 0; bar < bar_count; ++bar)
        bars += "<Measure><voice><Chord><durationType>whole</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord></voice></"
                "Measure>";
    auto document = open_fixture(piano_score_xml(bars));
    REQUIRE(document);
    const auto edited = (*document)->edit(make_batch(AddSpanner{"Slur", RelativePosition{{0}}, RelativePosition{{bar_count - 1}}, {}}));
    REQUIRE((edited && !edited->rejection));

    const auto content = loia::String::repeated('a', tempo_bytes);
    auto *measure = read_test::master_of(**document).first_measure();
    for (int bar = 0; measure; ++bar, measure = measure->next_measure()) {
        if (bar == 1) continue;
        auto *segment = measure->first(engrave::score::SegmentType::CHORD_REST);
        REQUIRE(segment != nullptr);
        for (int row = 0; row < tempos_per_bar; ++row) {
            auto *tempo = engrave::score::Factory::create_tempo_text(segment);
            tempo->set_track(0);
            tempo->set_xml_text(content);
            segment->add(tempo);
        }
    }
    const auto window = (*document)->read_music({.first_measure = 1});
    REQUIRE(window);
    REQUIRE(window->measures.size() == 1u);
    CHECK(window->measures.front().signature_changes.empty());
    REQUIRE(window->spanners.size() == 1u);
    CHECK(window->spanners.front().type == "Slur");
    CHECK(window->spanners.front().start.measure_index == 0);
    CHECK(window->spanners.front().end.measure_index == bar_count - 1);
}

TEST("MusicRead/NoteOwnedLineCrossesAWindowWithoutEitherAnchor") {
    const loia::String source = piano_score_xml(R"(<Measure><voice><Chord><durationType>whole</durationType>
<Note><eid>A_B</eid><pitch>60</pitch><tpc>14</tpc></Note></Chord></voice></Measure>
<Measure><voice><MeasureRepeat><subtype>1</subtype><durationType>measure</durationType><duration>4/4</duration></MeasureRepeat></voice></Measure>
<Measure><voice><Chord><durationType>whole</durationType><Note><eid>A_C</eid><pitch>67</pitch><tpc>15</tpc>
<Glissando><eid>A_D</eid><startElement>A_B</startElement><endElement>A_C</endElement><track>0</track><diagonal>1</diagonal></Glissando>
</Note></Chord></voice></Measure>)");
    auto document = open_fixture(source);
    REQUIRE(document);
    const auto window = (*document)->read_music({.first_measure = 1});
    REQUIRE(window);
    REQUIRE(window->spanners.size() == 1u);
    const auto &line = window->spanners[0];
    CHECK(line.type == "Glissando");
    CHECK(line.subtype == "straight");
    CHECK(line.start_element == element_id_from_string("A_B"));
    CHECK(line.end_element == element_id_from_string("A_C"));
    CHECK(line.start.measure_index == 0);
    CHECK(line.end.measure_index == 2);
    CHECK((loia::get<RestMusic>(window->measures[0].voices[0].events[0].body).measure_repeat_count) == 1);

    const auto full = (*document)->read_music({.measure_count = 3});
    REQUIRE(full);
    const auto start = full->measures[0].voices[0].events[0].id;
    const auto end = full->measures[2].voices[0].events[0].id;
    const auto edit = (*document)->edit(make_batch(
        SetProperty{line.id, "GLISS_TYPE", Enum{"1"}}, SetProperty{line.id, "GLISS_TEXT", loia::String("<i>glide</i>")},
        AddSpanner{"Slur", start, end, make_props(Prop{"up", Enum{"down"}})},
        AddSpanner{"HairPin", start, end,
                   make_props(Prop{"hairpinCircledTip", true}, Prop{"beginText", loia::String("grow")},
                              Prop{"continueText", loia::String("(grow)")})},
        AddSpanner{"Ottava", start, end, make_props(Prop{"OTTAVA_TYPE", 2})},
        AddSpanner{"Trill", start, end, make_props(Prop{"TRILL_TYPE", 3})},
        AddSpanner{"Pedal", start, end,
                   make_props(Prop{"beginText", loia::String("<sym>keyboardPedalPed</sym>")},
                              Prop{"continueText", loia::String("<i>hold</i>")},
                              Prop{"endText", loia::String("<sym>keyboardPedalUp</sym>")}, Prop{"beginHookType", Enum{"1"}},
                              Prop{"endHookType", Enum{"2"}})},
        AddSpanner{"TextLine", start, end,
                   make_props(Prop{"beginText", loia::String("<b>rit.</b>")}, Prop{"continueText", loia::String("slow &amp; clear")},
                              Prop{"endText", loia::String("ord.")}, Prop{"beginHookType", Enum{"2"}}, Prop{"endHookType", Enum{"1"}})}));
    REQUIRE((edit && !edit->rejection));
    const auto crossing = (*document)->read_music({.first_measure = 1});
    REQUIRE(crossing);
    REQUIRE(crossing->spanners.size() == 7u);
    for (const auto &span : crossing->spanners) {
        INFO("{}", span.type.c_str());
        CHECK(span.start.measure == full->measures[0].measure.id);
        CHECK(span.end.measure == full->measures[2].measure.id);
        expect_fraction(span.start.offset, 0, 1);
        expect_fraction(span.end.offset, 0, 1);
        if (span.type == "Slur") {
            REQUIRE(span.detail);
            CHECK(span.detail->direction == "down");
            CHECK(span.start_element == start);
            CHECK(span.end_element == end);
        } else if (span.type == "Glissando") {
            CHECK(span.subtype == "wavy");
            REQUIRE(span.detail);
            CHECK(span.detail->text == "glide");
            CHECK(span.start_element == element_id_from_string("A_B"));
            CHECK(span.end_element == element_id_from_string("A_C"));
        } else if (span.type == "HairPin") {
            CHECK(span.subtype == "crescendo");
            REQUIRE(span.detail);
            CHECK(span.detail->niente);
            CHECK(span.detail->begin_text == "grow");
            CHECK(span.detail->continue_text == "(grow)");
        } else if (span.type == "Ottava") {
            CHECK(span.subtype == "15ma");
            CHECK(!span.detail);
        } else if (span.type == "Trill") {
            CHECK(span.subtype == "prallprall");
            CHECK(!span.detail);
        } else {
            REQUIRE(span.detail);
            if (span.type == "Pedal") {
                CHECK(span.detail->begin_text == "Ped.");
                CHECK(span.detail->continue_text == "hold");
                CHECK(span.detail->end_text == "*");
                CHECK(span.detail->begin_hook == "hook_90");
                CHECK(span.detail->end_hook == "hook_45");
            } else {
                CHECK(span.type == "TextLine");
                CHECK(span.detail->begin_text == "rit.");
                CHECK(span.detail->continue_text == "slow & clear");
                CHECK(span.detail->end_text == "ord.");
                CHECK(span.detail->begin_hook == "hook_45");
                CHECK(span.detail->end_hook == "hook_90");
            }
        }
    }
}

TEST("MusicRead/OttavaSelectorsResolveSoundingMidiToTheSameNote") {
    for (const int shift : {12, -12}) {
        auto doc = blank_pair();
        REQUIRE(doc);
        REQUIRE(!refused((*doc)->edit(
            make_batch(EnterNotes{onset(0).at, {1, 4}, loia::Vec<Pitch>::of(Pitch{60}, Pitch{72})},
                       AddMarking{.type = "ottava", .start = onset(0), .end = MeasureIndex{0}, .subtype = shift > 0 ? "8va" : "8vb"}))));
        const auto music = (*doc)->read_music({});
        REQUIRE(music);
        const auto &notes = loia::get<ChordMusic>(music->measures[0].voices[0].events[0].body).notes;
        REQUIRE(notes.size() == 2u);
        for (const auto &note : notes) {
            auto selector = onset(0);
            const auto &pitch = loia::get<PitchedNote>(note.pitch);
            selector.pitch = Pitch{pitch.midi};
            const auto props = (*doc)->get(selector, loia::Vec<loia::String>::of("pitch"));
            REQUIRE(props);
            CHECK(props->front().value == Value{loia::i64(pitch.midi - shift)});
            selector.pitch = Pitch{.spelled = pitch.concert};
            const auto spelled = (*doc)->get(selector, loia::Vec<loia::String>::of("pitch"));
            REQUIRE(spelled);
            CHECK(spelled->front().value == props->front().value);
        }
    }
}

TEST("MusicRead/SimultaneousSpannersHaveCanonicalOrderAcrossNativeVersions") {
    auto doc = blank_pair();
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(single(0, 60), single(1, 62), AddSpanner{"Pedal", onset(0), onset(1), {}},
                                             AddSpanner{"HairPin", onset(0), onset(1), {}}))));
    for (const auto *version : {"5.00", "4.70"}) {
        const auto bytes = (*doc)->export_score({.format = Format::MSCX, .native_version = version});
        REQUIRE(bytes, "{}", bytes.error().message);
        auto copy = test::core_env().engine->open(*bytes);
        REQUIRE(copy);
        const auto window = (*copy)->read_music({});
        REQUIRE((window && window->spanners.size() == 2u));
        CHECK(window->spanners[0].type == "HairPin");
        CHECK(window->spanners[1].type == "Pedal");
    }
}

TEST("MusicRead/OttavaConcertPitchRoundTripAndOverlappingSpans") {
    // Concert pitch read -> select -> write -> read is idempotent under 8va, and phrase write does not double-shift.
    {
        auto doc = blank_pair();
        REQUIRE(doc);
        REQUIRE(
            !refused((*doc)->edit(make_batch(EnterNotes{onset(0).at, {1, 4}, loia::Vec<Pitch>::of(Pitch{60})},
                                             AddMarking{.type = "ottava", .start = onset(0), .end = MeasureIndex{0}, .subtype = "8va"}))));
        const auto before = (*doc)->read_music({.measure_count = 1});
        REQUIRE(before);
        const auto &note = loia::get<PitchedNote>(loia::get<ChordMusic>(before->measures[0].voices[0].events[0].body).notes[0].pitch);
        const auto same_spelled = [](const SpelledPitch &a, const SpelledPitch &b) {
            return a.step == b.step && a.alter == b.alter && a.octave == b.octave;
        };
        CHECK(note.midi == 72);
        CHECK(same_spelled(note.concert, SpelledPitch{StepName::C, 0, 5}));
        auto selector = onset(0);
        selector.pitch = Pitch{.spelled = note.concert};
        // Writing back the read concert pitch C5 keeps stored C4 (60) and sounding C5 (72).
        REQUIRE(
            !refused((*doc)->edit(make_batch(SetPitch{.note = selector, .spelled = note.concert, .pitch_mode = PitchDomain::Concert}))));
        CHECK(chord_at(read_test::master_of(**doc), {0, 1}, 0)->up_note()->pitch() == 60);
        // Writing D5 (concert) stores D4 (62) and reads back D5 (74).
        const SpelledPitch d5{StepName::D, 0, 5};
        REQUIRE(!refused((*doc)->edit(make_batch(SetPitch{.note = selector, .spelled = d5, .pitch_mode = PitchDomain::Concert}))));
        CHECK(chord_at(read_test::master_of(**doc), {0, 1}, 0)->up_note()->pitch() == 62);
        const auto after = (*doc)->read_music({.measure_count = 1});
        REQUIRE(after);
        const auto &updated = loia::get<PitchedNote>(loia::get<ChordMusic>(after->measures[0].voices[0].events[0].body).notes[0].pitch);
        CHECK(updated.midi == 74);
        CHECK(same_spelled(updated.concert, d5));
        // Phrase write at offset 1/4 under the existing 8va writes C5 concert -> stored 60 -> sounding 72.
        const auto bar = (*doc)->outline()->measures.front().id;
        const SpelledPitch c5{StepName::C, 0, 5};
        REQUIRE(!refused((*doc)->write_phrase({.lanes = loia::Vec<PhraseLane>::of(lane_of(bar, {1, 4}, note_ev({1, 4}, c5)))})));
        CHECK(chord_at(read_test::master_of(**doc), {1, 4}, 0)->up_note()->pitch() == 60);
        const auto after_phrase = (*doc)->read_music({.measure_count = 1});
        REQUIRE(after_phrase);
        const auto &second =
            loia::get<PitchedNote>(loia::get<ChordMusic>(after_phrase->measures[0].voices[0].events[1].body).notes[0].pitch);
        CHECK(second.midi == 72);
        CHECK(same_spelled(second.concert, c5));
    }
    // Overlapping ottavas preserve the outer ottava after the inner span ends.
    {
        auto doc = blank_pair();
        REQUIRE(doc);
        REQUIRE(!refused((*doc)->edit(make_batch(single(0, 60), single(1, 60), single(2, 60), single(3, 60),
                                                 AddMarking{.type = "ottava", .start = onset(0), .end = MeasureIndex{0}, .subtype = "8va"},
                                                 AddMarking{.type = "ottava", .start = onset(1), .end = onset(2), .subtype = "15ma"}))));
        const auto *staff = read_test::master_of(**doc).staff(0);
        CHECK(staff->pitch_offset({0, 1}) == 12);
        CHECK(staff->pitch_offset({1, 4}) == 24);
        CHECK(staff->pitch_offset({1, 2}) == 12);
        CHECK(staff->pitch_offset({3, 4}) == 12);
    }
}

TEST("MusicWrite/BarEndHairpinKeepsTheAnchorVoice") {
    auto document = open_fixture(clarinet_fixture);
    REQUIRE(document);
    const auto bar = (*document)->outline()->measures[1].id;
    const auto start = (*document)->read_music({.first_measure = 1, .voices = loia::Vec<int>::of(1)})->measures[0].voices[0].events[0].id;
    const auto edit = (*document)->edit(
        make_batch(AddSpannerToBarEnd{"HairPin", start, {bar}, make_props(Prop{"voiceAssignment", Enum{"currentVoiceOnly"}})}));
    REQUIRE((edit && !edit->rejection));
    const auto voice_two = (*document)->read_music({.first_measure = 1, .voices = loia::Vec<int>::of(1)});
    REQUIRE((voice_two && voice_two->spanners.size() == 1u));
    CHECK(voice_two->spanners[0].type == "HairPin");
    CHECK(voice_two->spanners[0].start.voice == 1);
    CHECK((*document)->read_music({.first_measure = 1, .voices = loia::Vec<int>::of(0)})->spanners.empty());
}

TEST("MusicWrite/ExpandingAndResettingAPopulatedPickupFillsLinkedFirstVoices") {
    auto doc = blank_pair();
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(SetPickup{{1, 4}}, single(0, 60), GenerateExcerpts{loia::Vec<Ref>::of(PartIndex{0})}))));
    const auto verify = [&](int quarter, int end) {
        for (auto *score : read_test::master_of(**doc).score_list()) {
            auto *bar = score->first_measure();
            CHECK(bar->next_measure()->tick() == engrave::score::Fraction(end, 4));
            auto tick = engrave::score::Fraction(quarter, 4);
            while (tick < bar->end_tick()) {
                const auto *rest = bar->find_chord_rest(tick, 0);
                REQUIRE((rest && rest->is_rest() && rest->end_tick() > tick));
                tick = rest->end_tick();
            }
            CHECK(tick == bar->end_tick());
        }
    };
    REQUIRE(!refused((*doc)->edit(make_batch(SetPickup{{1, 2}}))));
    verify(1, 2);
    REQUIRE(!refused((*doc)->edit(make_batch(single(1, 62), ResetProperty{MeasureIndex{0}, "timesigActual"}))));
    verify(2, 4);
    REQUIRE(!refused((*doc)->edit(make_batch(single(2, 64)))));
}

TEST("MusicWrite/ActualLengthRequiresMasterForSetAndReset") {
    auto doc = blank_pair();
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(GenerateExcerpts{loia::Vec<Ref>::of(PartIndex{0})}))));
    const ScoreSel part{(*doc)->outline()->excerpts[0].id};
    const auto id = (*doc)->outline(part)->measures[0].id;
    for (const auto &target : loia::Array{Ref{MeasureIndex{0}}, Ref{id}}) {
        for (auto batch :
             {make_batch(SetProperty{target, "timesigActual", Fraction{1, 4}}), make_batch(ResetProperty{target, "timesigActual"})}) {
            if (loia::holds_alternative<ElementId>(target)) expect_refusal(**doc, batch, ErrorCode::INVALID_ARGUMENT, "master score");
            batch.scope = part;
            expect_refusal(**doc, batch, ErrorCode::INVALID_ARGUMENT, "master score");
        }
    }
}

TEST("MusicWrite/PickupResizesLinkedRestsAndKeepsCrossBarTies") {
    auto doc = blank_pair();
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(GenerateExcerpts{loia::Vec<Ref>::of(PartIndex{0})}, SetPickup{{1, 4}}))));
    auto &master = read_test::master_of(**doc);
    REQUIRE(master.score_list().size() == 2u);
    for (auto *score : master.score_list()) {
        auto *bar = score->first_measure();
        CHECK(bar->exclude_from_numbering());
        CHECK(bar->timesig() == engrave::score::Fraction(4, 4));
        CHECK(bar->next_measure()->tick() == engrave::score::Fraction(1, 4));
        auto *rest = score->find_cr({0, 1}, 0);
        REQUIRE((rest && rest->is_full_measure_rest()));
        CHECK(rest->ticks() == bar->stretched_len(rest->staff()));
    }
    REQUIRE(!refused((*doc)->edit(make_batch(EnterNotes{onset(0).at, {1, 2}, loia::Vec<Pitch>::of(Pitch{60})}))));
    const auto *chord = chord_at(master, {0, 1}, 0);
    REQUIRE((chord && chord->up_note()->tie_for()));
    CHECK(chord->up_note()->tie_for()->end_note()->tick() == engrave::score::Fraction(1, 4));
    expect_refusal(**doc, make_batch(SetPickup{{1, 8}}), ErrorCode::EDIT_REJECTED, "truncate");
    expect_refusal(**doc, make_batch(SetPickup{{0, 1}}));
}

TEST("MusicWrite/ResizeChecksIndependentExcerptMusicBeforeChangingMaster") {
    auto doc = blank_pair();
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(single(0, 60), GenerateExcerpts{loia::Vec<Ref>::of(PartIndex{0})}))));
    auto *part = read_test::master_of(**doc).excerpts().front()->excerpt_score();
    // Only the excerpt's chord would cross the proposed barline.
    part->first_measure()->find_chord_rest({0, 1}, 0)->set_ticks({3, 4});
    expect_refusal(**doc, make_batch(SetPickup{{1, 2}}), ErrorCode::EDIT_REJECTED, "truncate");
    CHECK(read_test::master_of(**doc).first_measure()->ticks() == engrave::score::Fraction(1, 1));
}

TEST("MusicWrite/ActualLengthAndStaleSourceGuards") {
    auto doc = blank_pair();
    REQUIRE(doc);
    const auto bar = (*doc)->outline()->measures[0].id;
    expect_refusal(**doc, make_batch(SetProperty{bar, "timesigActual", Fraction{0, 1}}));
    REQUIRE(!refused((*doc)->edit(make_batch(SetProperty{bar, "timesigActual", Fraction{1, 4}}))));
    auto &master = read_test::master_of(**doc);
    CHECK(!master.first_measure()->exclude_from_numbering());
    auto *rest = master.find_cr({0, 1}, 0);
    REQUIRE((rest && rest->is_full_measure_rest()));
    CHECK(rest->ticks() == engrave::score::Fraction(1, 4));
    expect_refusal(**doc, make_batch(SetDuration{onset(0), {1, 2}}), ErrorCode::EDIT_REJECTED, "beyond");
    // Simulate an old document whose full rest still carries the nominal meter.
    read_test::master_of(**doc).find_cr({0, 1}, 0)->set_ticks({1, 1});
    expect_refusal(**doc, make_batch(SetDuration{onset(0), {1, 4}}), ErrorCode::EDIT_REJECTED, "source");
    expect_refusal(**doc, make_batch(single(0, 60)), ErrorCode::EDIT_REJECTED, "source");
    REQUIRE(!refused((*doc)->edit(make_batch(SetProperty{bar, "timesigActual", Fraction{1, 4}}, single(0, 60)))));
    expect_refusal(**doc, make_batch(SetProperty{bar, "timesigActual", Fraction{1, 8}}), ErrorCode::EDIT_REJECTED, "truncate");
    const auto *next = read_test::master_of(**doc).find_cr({1, 4}, 0);
    REQUIRE((next && next->is_full_measure_rest()));
    CHECK(next->ticks() == engrave::score::Fraction(1, 1));
}

TEST("MusicWrite/ResizeKeepsNotesAndTrimsTrailingRests") {
    auto doc = blank_pair();
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(single(0, 60, 1), SetPickup{{1, 2}, MeasureIndex{1}}))));
    const auto &master = read_test::master_of(**doc);
    auto *bar = master.first_measure()->next_measure();
    CHECK(bar->exclude_from_numbering());
    REQUIRE(chord_at(master, {1, 1}, 0));
    const auto *rest = bar->find_chord_rest({5, 4}, 0);
    REQUIRE((rest && rest->is_rest()));
    CHECK(rest->end_tick() == bar->end_tick());
    CHECK(bar->end_tick() == engrave::score::Fraction(3, 2));
    expect_refusal(**doc, make_batch(SetDuration{onset(0, 1), {1, 1}}), ErrorCode::EDIT_REJECTED, "past the end");
}

TEST("MusicWrite/StructuralPropertyBypassesAndExcerptPickupAreRejected") {
    auto doc = blank_pair();
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(GenerateExcerpts{loia::Vec<Ref>::of(PartIndex{0})}, SetPickup{{1, 4}}))));
    expect_refusal(**doc, make_batch(SetProperty{onset(0), "DURATION", Fraction{1, 1}}), ErrorCode::INVALID_ARGUMENT, "structural");
    expect_refusal(**doc, make_batch(SetProperty{onset(0), "GAP", true}), ErrorCode::INVALID_ARGUMENT, "structural");
    expect_refusal(**doc, make_batch(SetProperty{onset(0), "voice", loia::i64(1)}), ErrorCode::INVALID_ARGUMENT, "structural");
    const auto bar = (*doc)->outline()->measures.front().id;
    expect_refusal(**doc, make_batch(SetProperty{bar, "timesigNominal", Fraction{3, 4}}), ErrorCode::INVALID_ARGUMENT, "structural");
    auto &master = read_test::master_of(**doc);
    REQUIRE(master.excerpts().size() == 1u);
    const auto excerpt_bar = from_engine(master.excerpts().front()->excerpt_score()->first_measure()->eid());
    expect_refusal(**doc, make_batch(SetPickup{{1, 2}, excerpt_bar}), ErrorCode::INVALID_ARGUMENT, "master score");
    CHECK(master.first_measure()->ticks() == engrave::score::Fraction(1, 4));
    CHECK(master.find_cr({0, 1}, 0)->ticks() == engrave::score::Fraction(1, 4));
}

TEST("MusicWrite/Phase0AuditP1Guards") {
    // 1. SetDuration rejects grace chords without touching the principal or following chord.
    {
        auto doc = blank_pair();
        REQUIRE(doc);
        const auto added = (*doc)->edit(
            make_batch(EnterNotes{onset(0).at, {1, 8}, loia::Vec<Pitch>::of(Pitch{60})},
                       EnterNotes{ElementAt{.at = {MeasureIndex{0}, 0, 0, {1, 8}}}.at, {1, 8}, loia::Vec<Pitch>::of(Pitch{62})},
                       AddGraceChord{OpRef{0, 0}, {GraceKind::Appoggiatura, {1, 4}, loia::Vec<Pitch>::of(Pitch{64})}}));
        REQUIRE((added && !added->rejection && added->ops[2].created.front()));
        const auto grace_id = *added->ops[2].created.front();
        expect_refusal(**doc, make_batch(SetDuration{grace_id, {1, 8}}), ErrorCode::EDIT_REJECTED, "grace chord");
        CHECK(chord_at(read_test::master_of(**doc), {1, 8}, 0) != nullptr);
    }
    // 2. MeasureRepeat.SUBTYPE and duration-changing TimeSig.TIMESIG writes are rejected.
    {
        auto doc = open_fixture(
            piano_score_xml("<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig><Chord><durationType>whole</durationType>"
                            "<Note><pitch>60</pitch><tpc>14</tpc></Note></Chord></voice></Measure>"
                            "<Measure><voice><MeasureRepeat><subtype>1</subtype><durationType>measure</durationType><duration>4/4</"
                            "duration></MeasureRepeat>"
                            "</voice></Measure>"));
        REQUIRE(doc);
        const ElementAt repeat_bar{.at = {MeasureIndex{1}, 0, 0, {0, 1}}};
        expect_refusal(**doc, make_batch(SetProperty{repeat_bar, "subtype", loia::i64(4)}), ErrorCode::INVALID_ARGUMENT, "structural");
        const auto ts = (*doc)->read_music({.measure_count = 1})->measures.front().signature_changes.front().id;
        REQUIRE(ts);
        expect_refusal(**doc, make_batch(SetProperty{*ts, "timesig", Fraction{3, 4}}), ErrorCode::INVALID_ARGUMENT, "SetTimeSig");
        REQUIRE(!refused((*doc)->edit(make_batch(SetProperty{*ts, "timesig", Fraction{2, 2}}))));
    }
    // 3. Linked ottava offset is applied when entering concert pitch in an excerpt where master's 8va is excluded.
    {
        auto doc = blank_pair();
        REQUIRE(doc);
        REQUIRE(
            !refused((*doc)->edit(make_batch(single(0, 60), GenerateExcerpts{loia::Vec<Ref>::of(PartIndex{0})},
                                             AddMarking{.type = "ottava", .start = onset(0), .end = MeasureIndex{0}, .subtype = "8va"}))));
        auto &master = read_test::master_of(**doc);
        auto *excerpt = master.excerpts().front()->excerpt_score();
        const auto excerpt_id = from_engine(excerpt->eid());
        // Remove the excerpt's own ottava so only master carries 8va (simulating excluded ottava).
        loia::Vec<engrave::score::Spanner *> excerpt_ottavas;
        for (auto entry : excerpt->spanner())
            if (entry.second->is_ottava()) excerpt_ottavas.push_back(entry.second);
        REQUIRE(!excerpt_ottavas.empty());
        for (auto *sp : excerpt_ottavas) excerpt->remove_spanner(sp);
        excerpt->staff(0)->update_ottava();
        REQUIRE(excerpt->staff(0)->pitch_offset({1, 4}) == 0);
        REQUIRE(master.staff(0)->pitch_offset({1, 4}) == 12);
        // Entering concert C5 (72) in the excerpt stores 60 so the linked note reads back as concert C5 (72), not C6 (84).
        const SpelledPitch c5{StepName::C, 0, 5};
        const auto entered = (*doc)->edit(Batch{
            .ops = loia::Vec<Op>::of(EnterNotes{onset(1).at, {1, 4}, loia::Vec<Pitch>::of(Pitch{.spelled = c5}), PitchDomain::Concert}),
            .scope = ScoreSel{excerpt_id}});
        REQUIRE((entered && !entered->rejection));
        CHECK(chord_at(*excerpt, {1, 4}, 0)->up_note()->pitch() == 60);
        const auto window = (*doc)->read_music({.score = ScoreSel{excerpt_id}, .measure_count = 1});
        REQUIRE(window);
        const auto &second = loia::get<PitchedNote>(loia::get<ChordMusic>(window->measures[0].voices[0].events[1].body).notes[0].pitch);
        CHECK(second.midi == 72);
    }
}

TEST("Symmetry/PartOrdinalsAreLiveAndBarOffsetsRepeat") {
    auto doc = blank_pair();
    REQUIRE(doc);
    auto edit =
        (*doc)->edit(make_batch(AddPart{"violin", PartIndex{0}}, AddStaff{PartIndex{0}}, RemovePart{PartIndex{1}},
                                GenerateExcerpts{loia::Vec<Ref>::of(PartIndex{0})}, single(0, 60), single(1, 62), single(1, 64, 1)));
    REQUIRE(edit, "{}", edit.error().message);
    REQUIRE(!edit->rejection, "{}", edit->rejection->error.message);
    const auto outline = (*doc)->outline();
    REQUIRE(outline);
    REQUIRE(outline->parts.size() == 1u);
    CHECK(outline->parts[0].staves.size() == 2u);
    CHECK(outline->excerpts.size() == 1u);
    CHECK((*doc)->get(PartIndex{0}, {}));
    Query query{.types = loia::Vec<loia::String>::of("Note"), .from_offset = Fraction{1, 4}, .to_offset = Fraction{1, 2}};
    auto notes = (*doc)->query(query);
    REQUIRE(notes);
    REQUIRE(notes->total == 2u);
    for (const auto &note : notes->elements) CHECK((note.offset == Fraction{1, 4}));
    query.from_tick = Fraction{};
    CHECK(!(*doc)->query(query));
    CHECK(refused((*doc)->edit(make_batch(SetDuration{ElementAt{.at = {{0}, 0, 0, {1, 8}}}, {1, 8}}))));
}

TEST("Symmetry/LinesUseLiveNotesAndMeasureEnds") {
    auto doc = blank_pair();
    REQUIRE(doc);
    const auto a = onset(0);
    const auto b = onset(1);
    const auto c = onset(2);
    const auto d = onset(3);
    auto high = c;
    high.note_index = 1;
    auto edit = (*doc)->edit(make_batch(
        single(0, 60), single(1, 62), EnterNotes{c.at, {1, 4}, loia::Vec<Pitch>::of(Pitch{60}, Pitch{67})}, single(3, 65),
        AddMarking{.type = "glissando", .start = a, .end = b, .subtype = "wavy", .text = "slide"}, AddSpanner{"Glissando", high, d},
        AddMarking{.type = "slur", .start = a, .end = b}, AddMarking{.type = "diminuendo_line", .start = b, .end = MeasureIndex{0}},
        AddMarking{.type = "Ottava", .start = b, .end = d, .subtype = "8vb"},
        AddMarking{.type = "trill", .start = b, .end = c, .subtype = "downprall"},
        AddMarking{.type = "Pedal", .start = a, .end = MeasureIndex{0}},
        AddMarking{.type = "text_line", .start = c, .end = d, .text = "rit."}));
    REQUIRE(edit, "{}", edit.error().message);
    REQUIRE(!edit->rejection, "{}", edit->rejection->error.message);
    CHECK(refused((*doc)->edit(make_batch(AddSpanner{"Glissando", c, d}))));
    CHECK(refused((*doc)->edit(make_batch(AddSpannerToBarEnd{"Glissando", a, {MeasureIndex{1}}}))));
    auto copy = reload(**doc);
    REQUIRE(copy, "{}", copy.error().message);
    for (auto *score : {doc->get(), copy->get()}) {
        auto window = score->read_music({.measure_count = 2});
        REQUIRE(window);
        const auto &lines = window->spanners;
        CHECK(lines.size() == 8u);
        for (auto name : {"Slur", "HairPin", "Ottava", "Pedal", "TextLine", "Trill", "Glissando"})
            CHECK(any_of_in(lines, [&](const auto &line) { return line.type == name; }), "{}", name);
        CHECK(any_of_in(lines, [](const auto &line) { return line.subtype == "wavy" && line.detail && line.detail->text == "slide"; }));
        CHECK(any_of_in(lines, [](const auto &line) {
            return line.subtype == "diminuendo_line" && line.end.measure_index == 1 && line.end.offset.num == 0;
        }));
        CHECK(any_of_in(lines, [](const auto &line) { return line.subtype == "8vb"; }));
        CHECK(any_of_in(lines, [](const auto &line) { return line.subtype == "downprall"; }));
        for (auto name : {"glissando", "slur", "pedal"}) {
            auto target = a;
            target.type = loia::String(name);
            CHECK(score->get(target, loia::Vec<loia::String>::of("visible")), "{}", name);
        }
    }
}

TEST("Symmetry/ArpeggioSpanCountsTracksWithinTheAnchoredPart") {
    auto doc = blank_pair();
    REQUIRE(doc);
    auto a = onset(0);
    a.at.voice = 1;
    auto bottom = a;
    bottom.at.voice = 3;
    REQUIRE(!refused((*doc)->edit(make_batch(AddPart{"violin"}, single(0, 60), EnterNotes{a.at, {1, 4}, loia::Vec<Pitch>::of(Pitch{64})},
                                             EnterNotes{bottom.at, {1, 4}, loia::Vec<Pitch>::of(Pitch{55})},
                                             GenerateExcerpts{loia::Vec<Ref>::of(PartIndex{0})}))));
    for (auto span : {-1, 0, 4, loia::max_value<int>()}) {
        const auto props = make_props(Prop{"arpeggioSpan", loia::i64(span)});
        expect_refusal(**doc, make_batch(Add{a, "Arpeggio", props}));
        expect_refusal(**doc, make_batch(AddMarking{.type = "arpeggio", .anchor = a, .props = props}));
    }
    auto added = (*doc)->edit(make_batch(Add{a, "Arpeggio", make_props(Prop{"arpeggioSpan", loia::i64(3)})}));
    REQUIRE(!refused(added));
    auto &score = read_test::master_of(**doc);
    score.do_layout();
    auto *top_chord = chord_at(score, {0, 1}, 1);
    auto *bottom_chord = chord_at(score, {0, 1}, 3);
    REQUIRE((top_chord && bottom_chord && top_chord->arpeggio()));
    CHECK(top_chord->arpeggio()->span() == 3);
    CHECK(bottom_chord->span_arpeggio() == top_chord->arpeggio());
    auto ref = a;
    ref.type = "arpeggio";
    for (auto span : {0, 4, loia::max_value<int>()}) expect_refusal(**doc, make_batch(SetProperty{ref, "arpeggioSpan", loia::i64(span)}));
    expect_refusal(**doc, make_batch(SetProperty{ref, "ARPEGGIO_TYPE", loia::i64(6)}));
    REQUIRE(!refused((*doc)->edit(make_batch(SetProperty{ref, "arpeggioSpan", loia::i64(1)}))));
}

TEST("Symmetry/GlissandoTextFollowsStyleBeforeAndAfterCreation") {
    auto doc = blank_pair();
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(
        make_batch(single(0, 60), single(1, 62), single(2, 64), AddMarking{.type = "glissando", .start = onset(0), .end = onset(1)}))));
    const auto check = [&](int quarter, bool visible) {
        const auto props = (*doc)->get(marking_at("glissando", quarter), loia::Vec<loia::String>::of("glissandoShowText"));
        REQUIRE(props);
        CHECK(props->front().styled);
        CHECK(props->front().value == Value{visible});
    };
    check(0, true);
    REQUIRE(!refused((*doc)->edit(
        make_batch(SetStyle{{}, "glissandoShowText", false}, AddMarking{.type = "glissando", .start = onset(1), .end = onset(2)}))));
    check(0, false);
    check(1, false);
}

TEST("Symmetry/MeasureEndDoesNotSelectFollowingSpanners") {
    auto doc = blank_pair();
    REQUIRE(doc);
    const auto a = onset(0, 1);
    auto result = (*doc)->edit(make_batch(single(0, 60, 1), single(1, 62, 1), AddMarking{.type = "hairpin", .start = a, .end = onset(1, 1)},
                                          AddVolta{MeasureIndex{1}, MeasureIndex{1}, loia::Vec<int>::of(1)},
                                          AddMarking{.type = "barline", .anchor = MeasureIndex{0}, .subtype = "double"}));
    REQUIRE(!refused(result));
    for (const auto *type : {"hairpin", "volta"}) {
        expect_refusal(**doc, make_batch(Remove{marking_at(type, 4)}), ErrorCode::EDIT_REJECTED, "offset");
        CHECK((*doc)->get(marking_at(type, 0, 1), {}), "{}", type);
    }
    CHECK((*doc)->get(marking_at("BarLine", 4), {}));
}

TEST("Symmetry/LayoutBoundsMalformedImportedSpansAndSparseVerses") {
    auto doc = open_fixture(expressive_fixture);
    REQUIRE(doc);
    auto &score = read_test::master_of(**doc);
    auto lyric = resolve(score, *element_id_from_string("B_T"));
    auto arp = resolve(score, *element_id_from_string("B_U"));
    REQUIRE((lyric && arp));
    auto *arpeggio = engrave::score::to_arpeggio(arp->object);
    for (int span : {-1, 0, loia::max_value<int>()}) {
        arpeggio->set_span(span);
        arpeggio->find_and_attach_to_chords();
        CHECK(arpeggio->span() >= 1);
        CHECK(arpeggio->end_track() < arpeggio->part()->track_range().end_track);
    }
    auto *lyrics = engrave::score::to_lyrics(lyric->object);
    lyrics->set_verse(loia::max_value<int>());
    score.do_layout();
    CHECK(lyrics->verse() == loia::max_value<int>());
}

} // namespace
