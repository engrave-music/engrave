#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.score.dom;
import engrave.test_core;
import engrave.test_music_api;

using namespace engrave;
using namespace music_api_test;

namespace {

constexpr loia::StrView piano_fixture = R"(<museScore version="4.70"><Score><Division>480</Division>
<Part id="1"><Staff/><Staff/><trackName>Piano</trackName>
<Instrument id="piano"><instrumentId>keyboard.piano</instrumentId><Channel><program value="0"/></Channel></Instrument>
</Part>
<Staff id="1"><Measure len="1/8"><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>eighth</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>
<Measure><voice><TimeSig><sigN>6</sigN><sigD>8</sigD></TimeSig>
<Rest><durationType>measure</durationType></Rest></voice></Measure></Staff>
<Staff id="2"><Measure len="1/8"><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Rest><durationType>measure</durationType></Rest></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>
<Measure><voice><TimeSig><sigN>6</sigN><sigD>8</sigD></TimeSig>
<Rest><durationType>measure</durationType></Rest></voice></Measure></Staff>
</Score></museScore>)";

TEST("MusicWrite/BarChecksFollowPickupAndMeasureBoundaries") {
    auto document = open_fixture(piano_fixture);
    REQUIRE(document);
    const auto bar0 = (*document)->outline()->measures[0].id;
    Phrase phrase{.lanes = loia::Vec<PhraseLane>::of(lane_of(bar0, {0, 1}, note_ev({1, 8}, c4), BarCheck{}, note_ev({1, 1}, e4), BarCheck{},
                                                             note_ev({3, 4}, g4), BarCheck{}))};
    const auto written = (*document)->write_phrase(phrase);
    REQUIRE((written && !written->rejection));

    phrase.lanes[0].items = loia::Vec<PhraseItem>::of(BarCheck{});
    const auto bar_only = (*document)->write_phrase(phrase);
    REQUIRE(!bar_only);
    CHECK(bar_only.error().message == "lane 0: a lane needs at least one musical event or tuplet");

    phrase.lanes[0].items = loia::Vec<PhraseItem>::of(note_ev({1, 8}, c4), BarCheck{}, note_ev({0, 1}, e4));
    const auto bad_duration = (*document)->write_phrase(phrase);
    REQUIRE(!bad_duration);
    CHECK(bad_duration.error().message.starts_with("lane 0, item 2: "));
}

TEST("MusicWrite/BarChecksUseTheStretchedStaffCursor") {
    constexpr loia::StrView source = R"(<museScore version="4.70"><Score><Division>480</Division>
<Part id="1"><Staff/><Staff/><trackName>Piano</trackName><Instrument id="piano"/></Part>
<Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Rest><durationType>measure</durationType></Rest></voice></Measure></Staff>
<Staff id="2"><Measure><voice><TimeSig><sigN>8</sigN><sigD>4</sigD><stretchN>2</stretchN><stretchD>1</stretchD></TimeSig>
<Rest><durationType>measure</durationType></Rest></voice></Measure></Staff>
</Score></museScore>)";
    auto document = open_fixture(source);
    REQUIRE(document);
    REQUIRE(read_test::master_of(**document).staff(1)->time_stretch({0, 1}) == engrave::score::Fraction(2, 1));
    const auto outline = (*document)->outline();
    REQUIRE(outline);
    CHECK(outline->measures[0].duration == (Fraction{1, 1}));
    Phrase phrase{.lanes = loia::Vec<PhraseLane>::of(
                      lane_of(outline->measures[0].id, {0, 1}, 1, 1, PitchDomain::Concert, note_ev({1, 1}, c4), BarCheck{}))};
    auto pickup = open_fixture(source);
    REQUIRE(pickup);
    const auto resized = (*pickup)->edit(make_batch(SetPickup{{1, 4}}));
    REQUIRE((resized && !resized->rejection));
    const auto *stretched = read_test::master_of(**pickup).first_measure()->find_chord_rest({0, 1}, 4);
    REQUIRE((stretched && stretched->is_full_measure_rest()));
    CHECK(stretched->ticks() == engrave::score::Fraction(1, 2));
    CHECK(stretched->actual_ticks() == engrave::score::Fraction(1, 4));

    const auto halfway = (*document)->write_phrase(phrase);
    REQUIRE(!halfway);
    CHECK(halfway.error().message == "lane 0, item 1: bar check is not at a measure boundary");

    phrase.lanes[0].items.insert(phrase.lanes[0].items.begin() + 1, note_ev({1, 1}, e4));
    const auto written = (*document)->write_phrase(phrase);
    REQUIRE((written && !written->rejection));
}

TEST("MusicWrite/PianoPhraseCrossesPickupAndMeterChangeWithSelectiveTies") {
    auto document = open_fixture(piano_fixture);
    REQUIRE(document);
    const auto outline = (*document)->outline();
    REQUIRE(outline);
    const auto &bars = outline->measures;
    const Phrase phrase{
        .lanes = loia::Vec<PhraseLane>::of(
            lane_of(bars[0].id, {0, 1}, PhraseEvent{{1, 2}, loia::Vec<PhraseNote>::of(PhraseNote{c4, true}, PhraseNote{e4})},
                    PhraseEvent{{1, 4}, loia::Vec<PhraseNote>::of(PhraseNote{c4}, PhraseNote{e4})}, PhraseEvent{{1, 8}},
                    PhraseEvent{{1, 2},
                                loia::Vec<PhraseNote>::of(PhraseNote{g4}),
                                {},
                                loia::Vec<PhraseGrace>::of(
                                    PhraseGrace{GraceKind::Grace8After, {1, 8}, loia::Vec<PhraseNote>::of(PhraseNote{e4})})}),
            lane_of(bars[1].id, {1, 8}, 0, 1, PitchDomain::Concert, note_ev({1, 4}, g4)),
            lane_of(bars[1].id, {1, 4}, 1, 0, PitchDomain::Concert, note_ev({1, 4}, c4))),
    };
    const auto revision = (*document)->revision();
    const auto written = (*document)->write_phrase(phrase, {.expected_revision = revision});
    REQUIRE((written && !written->rejection));
    CHECK(written->revision == revision + 1);

    auto reopened = reload(**document);
    REQUIRE(reopened);
    for (auto *copy : {document->get(), reopened->get()}) {
        const auto window = copy->read_music({.measure_count = 3});
        REQUIRE(window);
        const auto &voices = window->measures[1].voices;
        REQUIRE(voices.size() == 3u);
        CHECK(voices[1].staff == 0);
        CHECK(voices[1].voice == 1);
        expect_fraction(voices[1].events[1].offset, 1, 8);
        CHECK((loia::holds_alternative<RestMusic>(voices[1].events[0].body)));
        CHECK(voices[2].staff == 1);
        CHECK(voices[2].voice == 0);
        expect_fraction(voices[2].events[1].offset, 1, 4);
        expect_fraction(voices[0].events[0].written_duration, 3, 8);
        expect_fraction(window->measures[2].measure.duration, 3, 4);

        const auto &score = read_test::master_of(*copy);
        const auto *pickup = chord_at(score, {0, 1}, 0);
        const auto *continued = chord_at(score, {1, 8}, 0);
        const auto *next = chord_at(score, {1, 2}, 0);
        REQUIRE((pickup && continued && next));
        for (int midi : {60, 64}) {
            const auto *a = pickup->find_note(midi);
            const auto *b = continued->find_note(midi);
            REQUIRE((a && b && a->tie_for()));
            CHECK(a->tie_for()->end_note() == b);
        }
        REQUIRE(continued->find_note(60)->tie_for());
        CHECK(continued->find_note(60)->tie_for()->end_note() == next->find_note(60));
        CHECK(continued->find_note(64)->tie_for() == nullptr);
        const auto *crossing = chord_at(score, {7, 8}, 0);
        const auto *crossed = chord_at(score, {9, 8}, 0);
        REQUIRE((crossing && crossed && crossing->find_note(67)->tie_for()));
        CHECK(crossing->find_note(67)->tie_for()->end_note() == crossed->find_note(67));
        CHECK(crossing->grace_notes_after().empty());
        REQUIRE(crossed->grace_notes_after().size() == 1u);
        CHECK(crossed->grace_notes_after().front()->find_note(64) != nullptr);
    }
}

TEST("MusicWrite/ConcertAndWrittenEnharmonicsRoundTripOnClarinet") {
    auto document = open_fixture(clarinet_fixture);
    REQUIRE(document);
    const auto bar = (*document)->outline()->measures[2].id;
    constexpr SpelledPitch b_sharp{StepName::B, 1, 3};
    constexpr SpelledPitch c_flat{StepName::C, -1, 4};
    const auto edit = (*document)->write_phrase(
        {.lanes = loia::Vec<PhraseLane>::of(
             lane_of(bar, {0, 1}, 0, 0, PitchDomain::Concert, note_ev({1, 8}, b_sharp), note_ev({1, 8}, c_flat)),
             lane_of(bar, {1, 4}, 0, 0, PitchDomain::Written, note_ev({1, 8}, b_sharp), note_ev({1, 8}, c_flat)))});
    REQUIRE((edit && !edit->rejection));
    auto reopened = reload(**document);
    REQUIRE(reopened);
    for (auto *copy : {document->get(), reopened->get()}) {
        const auto window = copy->read_music({.first_measure = 2});
        REQUIRE(window);
        const auto &events = window->measures[0].voices[0].events;
        auto pitch_at = [&](loia::usize index) { return loia::get<PitchedNote>(loia::get<ChordMusic>(events[index].body).notes[0].pitch); };
        const auto concert_sharp = pitch_at(0);
        CHECK(concert_sharp.midi == 60);
        expect_pitch(concert_sharp.concert, StepName::B, 1, 3);
        expect_pitch(concert_sharp.written, StepName::C, 2, 4);
        const auto concert_flat = pitch_at(1);
        CHECK(concert_flat.midi == 59);
        expect_pitch(concert_flat.concert, StepName::C, -1, 4);
        expect_pitch(concert_flat.written, StepName::D, -1, 4);
        const auto written_sharp = pitch_at(2);
        CHECK(written_sharp.midi == 58);
        expect_pitch(written_sharp.concert, StepName::A, 1, 3);
        expect_pitch(written_sharp.written, StepName::B, 1, 3);
        const auto written_flat = pitch_at(3);
        CHECK(written_flat.midi == 57);
        expect_pitch(written_flat.concert, StepName::B, -2, 3);
        expect_pitch(written_flat.written, StepName::C, -1, 4);
    }
}

TEST("MusicWrite/TupletMembersAndOrderedGracesSurviveNativeSave") {
    auto document = open_fixture(piano_fixture);
    REQUIRE(document);
    const auto bar = (*document)->outline()->measures[1].id;
    const TupletGroup triplet{
        .members = loia::Vec<TupletMember>::of(
            PhraseEvent{
                {1, 8},
                loia::Vec<PhraseNote>::of(PhraseNote{c4, true}, PhraseNote{g4}),
                loia::Vec<PhraseGrace>::of(PhraseGrace{GraceKind::Appoggiatura, {1, 8}, loia::Vec<PhraseNote>::of(PhraseNote{e4})},
                                           PhraseGrace{GraceKind::Acciaccatura, {1, 16}, loia::Vec<PhraseNote>::of(PhraseNote{g4})}),
                loia::Vec<PhraseGrace>::of(PhraseGrace{GraceKind::Grace8After, {1, 8}, loia::Vec<PhraseNote>::of(PhraseNote{c4})},
                                           PhraseGrace{GraceKind::Grace16After, {1, 16}, loia::Vec<PhraseNote>::of(PhraseNote{e4})})},
            PhraseEvent{
                {1, 8},
                loia::Vec<PhraseNote>::of(PhraseNote{c4}),
                loia::Vec<PhraseGrace>::of(PhraseGrace{GraceKind::Appoggiatura, {1, 8}, loia::Vec<PhraseNote>::of(PhraseNote{c4})})},
            PhraseEvent{{1, 8}}),
    };
    const auto edit = (*document)->write_phrase({.lanes = loia::Vec<PhraseLane>::of(lane_of(bar, {1, 8}, triplet))});
    REQUIRE((edit && !edit->rejection));

    auto reopened = reload(**document);
    REQUIRE(reopened);
    for (auto *copy : {document->get(), reopened->get()}) {
        const auto window = copy->read_music({.first_measure = 1, .staves = loia::Vec<int>::of(0)});
        REQUIRE(window);
        REQUIRE(window->tuplets.size() == 1u);
        const auto &events = window->measures[0].voices[0].events;
        REQUIRE(events.size() >= 4u);
        for (loia::usize i = 1; i <= 3; ++i) {
            CHECK(events[i].tuplet_path == (loia::Vec<ElementId>::of(window->tuplets[0].id)));
            expect_fraction(events[i].written_duration, 1, 8);
            expect_fraction(events[i].elapsed_duration, 1, 12);
        }
        expect_fraction(events[1].offset, 1, 8);
        expect_fraction(events[2].offset, 5, 24);
        expect_fraction(events[3].offset, 7, 24);
        CHECK((loia::holds_alternative<RestMusic>(events[3].body)));
        const auto &first = loia::get<ChordMusic>(events[1].body);
        REQUIRE(first.before.size() == 2u);
        REQUIRE(first.after.size() == 2u);
        CHECK(first.before[0].kind == GraceKind::Appoggiatura);
        CHECK(first.before[1].kind == GraceKind::Acciaccatura);
        CHECK(first.after[0].kind == GraceKind::Grace8After);
        CHECK(first.after[1].kind == GraceKind::Grace16After);
        const auto &dom = read_test::master_of(*copy);
        const auto *from = chord_at(dom, {1, 4}, 0);
        const auto *to = chord_at(dom, {1, 3}, 0);
        REQUIRE((from && to && from->tuplet()));
        CHECK(from->tuplet() == to->tuplet());
        REQUIRE(from->find_note(60)->tie_for());
        CHECK(from->find_note(60)->tie_for()->end_note() == to->find_note(60));
        CHECK(from->find_note(67)->tie_for() == nullptr);
    }
}

TEST("MusicWrite/CustomKitAcceptsKeysAndRejectsMixedPitches") {
    auto document = open_fixture(drum_fixture);
    REQUIRE(document);
    Phrase phrase{.lanes = loia::Vec<PhraseLane>::of(lane_of((*document)->outline()->measures[0].id, {1, 4},
                                                             PhraseEvent{{1, 8}, loia::Vec<PhraseNote>::of(PhraseNote{DrumKey{36}})}))};
    const auto edit = (*document)->write_phrase(phrase);
    REQUIRE((edit && !edit->rejection));
    auto reopened = reload(**document);
    REQUIRE(reopened);
    const auto window = (*reopened)->read_music({});
    REQUIRE(window);
    const auto &entered = loia::get<ChordMusic>(window->measures[0].voices[0].events[1].body);
    REQUIRE(entered.notes.size() == 1u);
    CHECK((loia::get<DrumNote>(entered.notes[0].pitch).kit_name) == "Custom low drum");
    const auto revision = (*document)->revision();
    auto &notes = loia::get<PhraseEvent>(phrase.lanes[0].items[0]).notes;
    notes.push_back(PhraseNote{c4});
    const auto mixed = (*document)->write_phrase(phrase);
    read_test::expect_code(mixed, ErrorCode::INVALID_ARGUMENT, "mixed pitched and drum notes");
    CHECK(mixed.error().message.contains("lane 0, item 0"));
    notes = loia::Vec<PhraseNote>::of(PhraseNote{DrumKey{72}});
    read_test::expect_code((*document)->write_phrase(phrase), ErrorCode::INVALID_ARGUMENT, "unmapped kit key");
    CHECK((*document)->revision() == revision);
}

TEST("MusicWrite/RejectionLeavesEarlierLanesUnchanged") {
    auto document = open_fixture(piano_fixture);
    REQUIRE(document);
    const auto bars = (*document)->outline()->measures;
    const auto pickup = bars[0].id;
    const auto bar = bars[1].id;
    const auto setup = (*document)->edit(
        make_batch(EnterNotes{SegmentAddress{pickup, 1, 0, {1, 16}, "ChordRest"}, {1, 16}, loia::Vec<Pitch>::of(Pitch{60})}));
    REQUIRE((setup && !setup->rejection));
    const PhraseLane bass = lane_of(bar, {0, 1}, 1, 0, PitchDomain::Concert, note_ev({1, 8}, c4));
    const auto revision = (*document)->revision();
    const auto rejected =
        (*document)->write_phrase({.lanes = loia::Vec<PhraseLane>::of(bass, lane_of(pickup, {1, 16}, note_ev({1, 16}, g4)))});
    REQUIRE((rejected && rejected->rejection));
    CHECK(rejected->applied == 0u);
    CHECK(rejected->created.empty());
    CHECK(rejected->revision == revision);
    CHECK(rejected->rejection->error.message.contains("lane 1, item 0"));
    CHECK(rejected->rejection->error.message.contains("inside a sounding event"));
    CHECK(chord_at(read_test::master_of(**document), {1, 8}, 4) == nullptr);

    const auto invalid = (*document)->write_phrase(
        {.lanes = loia::Vec<PhraseLane>::of(bass, lane_of(bar, {0, 1}, note_ev({1, 8}, g4), PhraseEvent{{1, 8}}, note_ev({0, 1}, c4)))});
    read_test::expect_code(invalid, ErrorCode::INVALID_ARGUMENT, "late invalid duration");
    CHECK(invalid.error().message.contains("lane 1, item 2"));
    CHECK((*document)->revision() == revision);
    CHECK(chord_at(read_test::master_of(**document), {1, 8}, 4) == nullptr);
}

TEST("MusicWrite/LinkedStaffLanesCannotOverlap") {
    auto document =
        test::core_env().engine->open(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/golden/linked_parts.mscx"));
    REQUIRE(document);
    auto &master = read_test::master_of(**document);
    REQUIRE(master.staff(0)->has_links());
    REQUIRE(master.staff(0)->link_group_id() == master.staff(1)->link_group_id());
    const auto bar = (*document)->outline()->measures[0].id;
    const auto revision = (*document)->revision();
    const auto *original = master.find_cr({0, 1}, 0);
    REQUIRE(original != nullptr);
    const auto edit = (*document)->write_phrase(
        {.lanes = loia::Vec<PhraseLane>::of(lane_of(bar, {0, 1}, 0, 0, PitchDomain::Concert, note_ev({1, 4}, c4)),
                                            lane_of(bar, {0, 1}, 1, 0, PitchDomain::Concert, note_ev({1, 4}, g4)))});
    read_test::expect_code(edit, ErrorCode::INVALID_ARGUMENT, "overlapping linked tracks");
    CHECK(edit.error().message.contains("lane 1: the lane overlaps"));
    CHECK((*document)->revision() == revision);
    CHECK(master.find_cr({0, 1}, 0) == original);
}

TEST("MusicWrite/OverlapSweepReportsEarliestConflictingLaneInInputOrder") {
    auto document = open_fixture(piano_score_xml("<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></"
                                                 "TimeSig><Rest><durationType>measure</durationType></Rest></voice></Measure>"));
    REQUIRE(document);
    const auto bar = (*document)->outline()->measures[0].id;
    const auto revision = (*document)->revision();

    // Nested reverse-tick overlap -> lane 1 earliest in input order.
    const auto nested = (*document)->write_phrase(
        {.lanes = loia::Vec<PhraseLane>::of(lane_of(bar, {2, 4}, note_ev({1, 4}, c4)), lane_of(bar, {0, 1}, note_ev({4, 4}, e4)),
                                            lane_of(bar, {1, 4}, note_ev({1, 4}, g4)))});
    read_test::expect_code(nested, ErrorCode::INVALID_ARGUMENT, "nested reverse-tick overlap");
    CHECK(nested.error().message.contains("lane 1: the lane overlaps"));

    // Overlap after an expired earlier lane -> lane 2.
    const auto after_expired = (*document)->write_phrase(
        {.lanes = loia::Vec<PhraseLane>::of(lane_of(bar, {0, 1}, note_ev({1, 4}, c4)), lane_of(bar, {2, 4}, note_ev({2, 4}, e4)),
                                            lane_of(bar, {3, 4}, note_ev({1, 4}, g4)))});
    read_test::expect_code(after_expired, ErrorCode::INVALID_ARGUMENT, "overlap after expired lane");
    CHECK(after_expired.error().message.contains("lane 2: the lane overlaps"));

    // Earlier overlap between lanes 0 & 1 reported ahead of invalid lane 2.
    const auto before_invalid = (*document)->write_phrase(
        {.lanes = loia::Vec<PhraseLane>::of(lane_of(bar, {0, 1}, note_ev({1, 4}, c4)), lane_of(bar, {0, 1}, note_ev({1, 4}, e4)),
                                            lane_of(bar, {2, 4}, note_ev({0, 1}, g4)))});
    read_test::expect_code(before_invalid, ErrorCode::INVALID_ARGUMENT, "overlap before invalid lane");
    CHECK(before_invalid.error().message.contains("lane 1: the lane overlaps"));
    CHECK((*document)->revision() == revision);
}

TEST("MusicWrite/RestSplitWithLyricsRejectsAtomically") {
    auto document = open_fixture(piano_score_xml(
        "<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>"
        "<Measure><voice><Rest><durationType>measure</durationType><Lyrics><text>onset</text></Lyrics></Rest></voice></Measure>"));
    REQUIRE(document);
    const auto bars = (*document)->outline()->measures;
    const auto revision = (*document)->revision();
    const auto check_lyrics = [&] {
        const auto *rest = read_test::master_of(**document).find_cr({1, 1}, 0);
        REQUIRE((rest && rest->is_rest() && rest->lyrics().size() == 1u));
        CHECK(rest->lyrics().front()->plain_text() == "onset");
    };
    check_lyrics();
    const auto attempts =
        loia::Vec<PhraseLane>::of(lane_of(bars[1].id, {1, 4}, note_ev({1, 4}, g4)), lane_of(bars[1].id, {0, 1}, note_ev({1, 4}, c4)),
                                  lane_of(bars[1].id, {0, 1}, PhraseEvent{{1, 4}, {}}));
    for (const auto &attempt : attempts) {
        const auto edit =
            (*document)->write_phrase({.lanes = loia::Vec<PhraseLane>::of(lane_of(bars[0].id, {0, 1}, note_ev({1, 4}, c4)), attempt)});
        REQUIRE((edit && edit->rejection));
        CHECK(edit->rejection->error.message.contains("rest with authored attachments"));
        CHECK(edit->applied == 0u);
        CHECK((*document)->revision() == revision);
        CHECK(chord_at(read_test::master_of(**document), {0, 1}, 0) == nullptr);
        check_lyrics();
    }
}

TEST("MusicWrite/GraceDurationUsesAnExactNotatedFraction") {
    auto document = open_fixture(clarinet_fixture);
    REQUIRE(document);
    const auto principal = (*document)->read_music({})->measures[0].voices[0].events[0].id;
    const auto revision = (*document)->revision();
    for (const auto &invalid : loia::Vec<GraceEntry>::of(GraceEntry{GraceKind::Acciaccatura, {1, 3}, loia::Vec<Pitch>::of(Pitch{74})},
                                                         GraceEntry{GraceKind::Acciaccatura, {1, 12}, loia::Vec<Pitch>::of(Pitch{74})},
                                                         GraceEntry{GraceKind::Grace16, {1, 4}, loia::Vec<Pitch>::of(Pitch{74})})) {
        read_test::expect_code((*document)->edit(make_batch(AddGraceChord{principal, invalid})), ErrorCode::INVALID_ARGUMENT,
                               "invalid grace duration");
        CHECK((*document)->revision() == revision);
    }
    const auto edit =
        (*document)->edit(make_batch(AddGraceChord{principal, {GraceKind::Acciaccatura, {3, 256}, loia::Vec<Pitch>::of(Pitch{74})}}));
    REQUIRE((edit && !edit->rejection));
    const auto music = (*document)->read_music({});
    REQUIRE(music);
    const auto &chord = loia::get<ChordMusic>(music->measures[0].voices[0].events[0].body);
    REQUIRE(chord.before.size() == 1u);
    CHECK(chord.before[0].kind == GraceKind::Acciaccatura);
    expect_fraction(chord.before[0].written_duration, 3, 256);
}

TEST("MusicWrite/StaleRevisionTakesPrecedenceOverInvalidLane") {
    auto document = open_fixture(piano_fixture);
    REQUIRE(document);
    const auto revision = (*document)->revision();
    const Phrase phrase{.lanes = loia::Vec<PhraseLane>::of(
                            lane_of((*document)->outline()->measures[0].id, {0, 1}, -1, 0, PitchDomain::Concert, note_ev({1, 8}, c4)))};
    read_test::expect_code((*document)->write_phrase(phrase), ErrorCode::INVALID_ARGUMENT, "invalid staff at the current revision");
    read_test::expect_code((*document)->write_phrase(phrase, {.expected_revision = revision + 1}), ErrorCode::REVISION_CONFLICT,
                           "invalid staff at a stale revision");
    CHECK((*document)->revision() == revision);
}

TEST("MusicWrite/APrincipalCannotSustainPastAnInternalInstrumentChange") {
    auto document = open_fixture(
        piano_score_xml("<Measure><voice><Rest><durationType>quarter</durationType></Rest>"
                        "<InstrumentChange><Instrument id=\"drumset\"><useDrumset>1</useDrumset></Instrument></InstrumentChange>"
                        "<Rest><durationType>half</durationType><dots>1</dots><duration>3/4</duration></Rest></voice></Measure>"));
    REQUIRE(document);
    const auto &score = read_test::master_of(**document);
    CHECK(!score.staff(0)->is_drum_staff({0, 1}));
    REQUIRE(score.staff(0)->is_drum_staff({1, 4}));
    const auto bar = (*document)->outline()->measures[0].id;
    const auto revision = (*document)->revision();
    const auto result = (*document)->write_phrase({.lanes = loia::Vec<PhraseLane>::of(lane_of(bar, {0, 1}, note_ev({1, 2}, c4)))});
    read_test::expect_code(result, ErrorCode::INVALID_ARGUMENT, "instrument change inside a principal duration");
    CHECK(result.error().message.contains("lane 0, item 0"));
    CHECK((*document)->revision() == revision);
}

TEST("MusicWrite/HugeFractionTermsAreRejectedBeforeComparingLanes") {
    auto document = open_fixture(piano_fixture);
    REQUIRE(document);
    const auto bar = (*document)->outline()->measures[1].id;
    const auto revision = (*document)->revision();
    const auto result =
        (*document)->write_phrase({.lanes = loia::Vec<PhraseLane>::of(lane_of(bar, {1073741823, 2147483647}, note_ev({1, 1024}, c4)),
                                                                      lane_of(bar, {1610612735, 2147483647}, note_ev({1, 1024}, g4)))});
    read_test::expect_code(result, ErrorCode::INVALID_ARGUMENT, "engine fraction range");
    CHECK(result.error().message.contains("fraction range"));
    CHECK((*document)->revision() == revision);
}

TEST("Symmetry/LiveSpellingAndExactNoteSelection") {
    auto doc = open_fixture(clarinet_fixture);
    REQUIRE(doc);
    const auto at = onset(0, 2);
    auto low = at;
    low.note_index = 0;
    auto high = at;
    high.pitch = Pitch{.spelled = e4};
    const auto edit = (*doc)->edit(make_batch(
        EnterNotes{at.at, {1, 4}, loia::Vec<Pitch>::of(Pitch{.spelled = e4}, Pitch{.spelled = c4})},
        SetPitch{.note = low, .spelled = c4, .pitch_mode = PitchDomain::Written}, SetPitch{.note = high, .spelled = g4},
        AddGraceChord{.principal = at,
                      .grace = {GraceKind::Appoggiatura, {1, 8}, loia::Vec<Pitch>::of(Pitch{.spelled = e4})},
                      .pitch_mode = PitchDomain::Written},
        EnterNotes{onset(1, 2).at, {1, 4}, loia::Vec<Pitch>::of(Pitch{.spelled = c4}), PitchDomain::Written},
        AddGraceChord{.principal = onset(1, 2), .grace = {GraceKind::Appoggiatura, {1, 8}, loia::Vec<Pitch>::of(Pitch{.spelled = e4})}}));
    REQUIRE(edit, "{}", edit.error().message);
    REQUIRE(!edit->rejection, "{}", edit->rejection->error.message);
    auto ambiguous = (*doc)->edit(make_batch(SetPitch{at, 61}));
    REQUIRE((ambiguous && ambiguous->rejection));
    CHECK(ambiguous->rejection->error.code == ErrorCode::EDIT_REJECTED);
    CHECK(ambiguous->rejection->error.message.contains("[Bb3, G4]"), "{}", ambiguous->rejection->error.message);
    CHECK(ambiguous->rejection->error.message.contains("by index or pitch"));
    high.pitch = Pitch{67};
    const auto props = (*doc)->get(high, loia::Vec<loia::String>::of("pitch"));
    REQUIRE(props);
    CHECK(props->front().value == Value{loia::i64(67)});
    high.note_index = 1;
    CHECK(!(*doc)->get(high, {}));
    CHECK(refused((*doc)->edit(make_batch(SetPitch{low, 67}))));
    CHECK(refused((*doc)->edit(make_batch(SetPitch{low, 60, 15}))));
    CHECK(refused((*doc)->edit(make_batch(SetPitch{.note = low, .tpc = 14, .spelled = c4}))));
    CHECK(refused((*doc)->edit(make_batch(EnterNotes{at.at, {1, 4}, loia::Vec<Pitch>::of(Pitch{60}, Pitch{.spelled = c4})}))));
    auto copy = reload(**doc);
    REQUIRE(copy);
    for (auto *score : {doc->get(), copy->get()}) {
        const auto window = score->read_music({.first_measure = 2});
        REQUIRE(window);
        const auto &events = window->measures[0].voices[0].events;
        const auto &first = loia::get<ChordMusic>(events[0].body);
        const auto &second = loia::get<ChordMusic>(events[1].body);
        REQUIRE(first.notes.size() == 2u);
        CHECK(loia::get<PitchedNote>(first.notes[0].pitch).midi == 58);
        CHECK(loia::get<PitchedNote>(first.notes[1].pitch).midi == 67);
        CHECK(loia::get<PitchedNote>(second.notes[0].pitch).midi == 58);
        REQUIRE((!first.before.empty() && !second.before.empty()));
        CHECK(loia::get<PitchedNote>(first.before[0].notes[0].pitch).midi == 62);
        CHECK(loia::get<PitchedNote>(second.before[0].notes[0].pitch).midi == 64);
    }
}

TEST("Symmetry/PhraseRunsTiesAndMarkingsAreAtomic") {
    auto doc = blank_pair();
    REQUIRE(doc);
    auto bars = (*doc)->outline()->measures;
    REQUIRE(!refused((*doc)->edit(make_batch(single(3, 60)))));
    auto incoming = note_ev({1, 4}, c4);
    incoming.expected_elapsed = Fraction{2, 8};
    incoming.notes.front().tie_from_prev = true;
    auto both = incoming;
    both.notes.front().tie_to_next = true;
    Phrase phrase{.lanes = loia::Vec<PhraseLane>::of(lane_of(bars[1].id, {}, both, incoming, OffsetSeek{{3, 4}}, note_ev({1, 4}, g4)),
                                                     lane_of(bars[1].id, {1, 2}, note_ev({1, 4}, e4))),
                  .markings = loia::Vec<Mark>::of(mark_at(DynamicMark{"ff"}, bars[1].id))};
    auto edit = (*doc)->write_phrase(phrase);
    REQUIRE(edit, "{}", edit.error().message);
    REQUIRE(!edit->rejection, "{}", edit->rejection->error.message);
    auto copy = reload(**doc);
    REQUIRE(copy);
    for (auto *score : {doc->get(), copy->get()}) {
        auto window = score->read_music({.first_measure = 1});
        REQUIRE(window);
        const auto &bar = window->measures[0];
        REQUIRE(bar.voices[0].events.size() == 4u);
        const auto &first = loia::get<ChordMusic>(bar.voices[0].events[0].body).notes.front();
        CHECK((first.incoming && first.outgoing));
        CHECK(has_mark<DynamicMark>(bar, [](const auto &m) { return m.value == "ff"; }));
    }
    auto revision = (*doc)->revision();
    auto mismatch = note_ev({1, 4}, c4);
    mismatch.expected_elapsed = Fraction{1, 8};
    auto bad = (*doc)->write_phrase({.lanes = loia::Vec<PhraseLane>::of(lane_of(bars[0].id, {}, mismatch))});
    REQUIRE(!bad);
    CHECK(bad.error().message.contains("expected_elapsed"));
    CHECK(!(*doc)->write_phrase({.lanes = loia::Vec<PhraseLane>::of(lane_of(bars[0].id, {}, OffsetSeek{{1, 4}}))}));
    CHECK(!(*doc)->write_phrase({.lanes = loia::Vec<PhraseLane>::of(lane_of(bars[0].id, {}, incoming))}));
    CHECK(!(*doc)->write_phrase({.lanes = loia::Vec<PhraseLane>::of(lane_of(bars[0].id, {}, note_ev({1, 4}, c4), OffsetSeek{{1, 8}}))}));
    auto rollback =
        (*doc)->write_phrase({.lanes = loia::Vec<PhraseLane>::of(lane_of(bars[0].id, {}, note_ev({1, 4}, g4))),
                              .markings = loia::Vec<Mark>::of(mark_at(ArpeggioMark{}, bars[0].id), mark_at(ArpeggioMark{}, bars[0].id))});
    REQUIRE((rollback && rollback->rejection));
    CHECK(rollback->rejection->error.message.starts_with("markings[1]: "));
    CHECK((*doc)->revision() == revision);
    CHECK(chord_at(read_test::master_of(**doc), {0, 1}, 0) == nullptr);
}

TEST("Symmetry/NestedTupletsAndIncomingTiesWithinRun") {
    auto doc = blank_pair();
    REQUIRE(doc);
    const auto bar = (*doc)->outline()->measures[0].id;
    auto sixteenth = note_ev({1, 16}, c4);
    sixteenth.expected_elapsed = Fraction{1, 36};
    TupletGroup inner{.members = loia::Vec<TupletMember>::of(sixteenth, sixteenth, sixteenth)};
    auto tied = note_ev({1, 8}, c4);
    tied.notes[0].tie_from_prev = true;
    TupletGroup group{.members =
                          loia::Vec<TupletMember>::of(note_ev({1, 8}, c4), tied, loia::make_arc<const TupletGroup>(loia::move(inner)))};
    auto edit = (*doc)->write_phrase({.lanes = loia::Vec<PhraseLane>::of(lane_of(bar, {}, group))});
    REQUIRE(edit, "{}", edit.error().message);
    REQUIRE(!edit->rejection, "{}", edit->rejection->error.message);
    auto copy = reload(**doc);
    REQUIRE(copy);
    for (auto *score : {doc->get(), copy->get()}) {
        auto window = score->read_music({});
        REQUIRE(window);
        REQUIRE(window->tuplets.size() == 2u);
        const auto &events = window->measures[0].voices[0].events;
        REQUIRE(events.size() >= 5u);
        CHECK(loia::get<ChordMusic>(events[0].body).notes[0].outgoing.has_value());
        for (int i = 2; i < 5; ++i) {
            CHECK(events[i].tuplet_path.size() == 2u);
            expect_fraction(events[i].elapsed_duration, 1, 36);
        }
    }
}

TEST("Symmetry/SetPitchResolvesWrittenSelectorOnClarinet") {
    auto doc = open_fixture(clarinet_fixture);
    REQUIRE(doc);
    auto a = onset(0, 2);
    const SpelledPitch c5{StepName::C, 0, 5}, e5{StepName::E, 0, 5};
    a.pitch = Pitch{.spelled = c5};
    const auto result = (*doc)->edit(make_batch(EnterNotes{a.at, {1, 4}, loia::Vec<Pitch>::of(Pitch{.spelled = c5}), PitchDomain::Written},
                                                SetPitch{.note = a, .spelled = e5, .pitch_mode = PitchDomain::Written}));
    REQUIRE(!refused(result));
    a.pitch = Pitch{74};
    CHECK((*doc)->get(a, {}));
    a.pitch = Pitch{.spelled = e5};
    CHECK(!(*doc)->get(a, {}));
}

TEST("Symmetry/PhraseTiesToExistingNextMeasureAndLabelsPreflightErrors") {
    auto doc = blank_pair();
    REQUIRE(doc);
    const auto bar = (*doc)->outline()->measures.front().id;
    REQUIRE(!refused((*doc)->edit(make_batch(single(0, 60, 1)))));
    Phrase phrase{.lanes = loia::Vec<PhraseLane>::of(lane_of(bar, {3, 4}, note_ev({1, 4}, e4, true)))};
    CHECK(!(*doc)->write_phrase(phrase));
    phrase.lanes.front() = lane_of(bar, {3, 4}, note_ev({1, 4}, c4, true));
    phrase.markings.push_back(mark_at(ArpeggioMark{"sideways"}, bar, {3, 4}));
    const auto bad = (*doc)->write_phrase(phrase);
    REQUIRE(!bad);
    CHECK(bad.error().message.starts_with("markings[0]: "), "{}", bad.error().message);
    phrase.markings.clear();
    const auto result = (*doc)->write_phrase(phrase);
    REQUIRE(!refused(result));
    const auto window = (*doc)->read_music({.first_measure = 1});
    REQUIRE(window);
    const auto &chord = loia::get<ChordMusic>(window->measures.front().voices.front().events.front().body);
    CHECK(chord.notes.front().incoming.has_value());
}

TEST("MusicWrite/RejectsUnnotatableCrossBarRemainderBeforeChangingMusic") {
    auto doc = blank_pair();
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(single(0, 60)))));
    for (const auto numerator : {2049, 2561}) {
        expect_refusal(**doc, make_batch(SetDuration{onset(0), {numerator, 2048}}), ErrorCode::EDIT_REJECTED, "notated");
    }
    REQUIRE(!refused((*doc)->edit(make_batch(SetDuration{onset(0), {5, 4}}))));
}

TEST("MusicWrite/RemoveRejectsFirstVoiceAndTupletRestsAndRollsBack") {
    auto doc = blank_pair();
    REQUIRE(doc);
    expect_refusal(**doc, make_batch(single(0, 60, 1), Remove{onset(0)}), ErrorCode::EDIT_REJECTED, "first-voice");
    CHECK(read_test::master_of(**doc).find_cr({1, 1}, 0)->is_rest());

    auto second = onset(1);
    second.at.voice = 1;
    auto note = single(0, 60);
    loia::get<RelativePosition>(note.at).voice = 1;
    REQUIRE(!refused((*doc)->edit(make_batch(note, EnterNotes{second.at, {1, 4}, {}}, Remove{second}))));
    const auto *gap = read_test::master_of(**doc).first_measure()->find_chord_rest({1, 4}, 1);
    REQUIRE((gap && gap->is_rest()));
    CHECK(engrave::score::to_rest(gap)->is_gap());
    REQUIRE(!refused((*doc)->edit(make_batch(EnterNotes{second.at, {1, 4}, {}}, AddTuplet{second, second, 3, 2}))));
    expect_refusal(**doc, make_batch(Remove{second}), ErrorCode::EDIT_REJECTED, "tuplet");
}

TEST("MusicWrite/ChordPropertyErrorPointsToNoteSelector") {
    auto doc = blank_pair();
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(single(0, 60)))));
    expect_refusal(**doc, make_batch(SetProperty{onset(0), "dead", true}), ErrorCode::INVALID_ARGUMENT,
                   "a Chord has no property 'dead' (select a Note inside this Chord by index or pitch)");
}

TEST("MusicWrite/SetDurationRealizesCompoundShorteningAndRejectsImpossibleEdits") {
    // 1. Shorten a half-note chord to 5/16 -> tied quarter + 16th (sounded 5/16) + 3/16 rest.
    {
        auto doc = blank_pair();
        REQUIRE(doc);
        REQUIRE(!refused((*doc)->edit(make_batch(EnterNotes{onset(0).at, {1, 2}, loia::Vec<Pitch>::of(Pitch{60})}))));
        REQUIRE(!refused((*doc)->edit(make_batch(SetDuration{onset(0), {5, 16}}))));
        const auto window = (*doc)->read_music({.measure_count = 1});
        REQUIRE(window);
        const auto &events = window->measures.front().voices.front().events;
        REQUIRE(events.size() >= 3u);
        REQUIRE(loia::holds_alternative<ChordMusic>(events[0].body));
        REQUIRE(loia::holds_alternative<ChordMusic>(events[1].body));
        CHECK((events[0].written_duration == Fraction{1, 4}));
        CHECK((events[1].written_duration == Fraction{1, 16}));
        CHECK(loia::get<ChordMusic>(events[0].body).notes.front().outgoing.has_value());
        CHECK(loia::get<ChordMusic>(events[1].body).notes.front().incoming.has_value());
        CHECK(loia::holds_alternative<RestMusic>(events[2].body));
    }
    // 2. Shorten a whole note to unnotatable 1/3 -> rejected atomically.
    {
        auto doc = blank_pair();
        REQUIRE(doc);
        REQUIRE(!refused((*doc)->edit(make_batch(EnterNotes{onset(0).at, {1, 1}, loia::Vec<Pitch>::of(Pitch{60})}))));
        const auto rev = (*doc)->revision();
        expect_refusal(**doc, make_batch(SetDuration{onset(0), {1, 3}}), ErrorCode::EDIT_REJECTED, "notated");
        CHECK((*doc)->revision() == rev);
        CHECK(chord_at(read_test::master_of(**doc), {0, 1}, 0)->ticks() == engrave::score::Fraction(1, 1));
    }
    // 3. Lengthen last eighth of a triplet to a quarter -> rejected atomically (tuplet overflow).
    {
        auto doc = blank_pair();
        REQUIRE(doc);
        const auto bar = (*doc)->outline()->measures.front().id;
        PhraseLane lane{.start = {bar, {0, 1}, 0, 0},
                        .items = loia::Vec<PhraseItem>::of(PhraseItem{
                            TupletGroup{3, 2,
                                        loia::Vec<TupletMember>::of(TupletMember{note_ev({1, 8}, c4)}, TupletMember{note_ev({1, 8}, e4)},
                                                                    TupletMember{note_ev({1, 8}, g4)})}})};
        REQUIRE(!refused((*doc)->write_phrase({.lanes = loia::Vec<PhraseLane>::of(lane)})));
        const ElementAt last_triplet{.at = {MeasureIndex{0}, 0, 0, {1, 6}}};
        const auto rev = (*doc)->revision();
        expect_refusal(**doc, make_batch(SetDuration{last_triplet, {1, 4}}), ErrorCode::EDIT_REJECTED, "tuplet");
        CHECK((*doc)->revision() == rev);
        CHECK(chord_at(read_test::master_of(**doc), {1, 6}, 0)->ticks() == engrave::score::Fraction(1, 8));
    }
    // 4. MeasureRepeat cannot have its duration changed.
    {
        auto doc = open_fixture(piano_score_xml(
            "<Measure><voice><Chord><durationType>whole</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord></voice></Measure>"
            "<Measure><voice><MeasureRepeat><subtype>1</subtype><durationType>measure</durationType><duration>4/4</duration></"
            "MeasureRepeat></voice></Measure>"));
        REQUIRE(doc);
        const ElementAt repeat_bar{.at = {MeasureIndex{1}, 0, 0, {0, 1}}};
        expect_refusal(**doc, make_batch(SetDuration{repeat_bar, {1, 2}}), ErrorCode::EDIT_REJECTED, "measure repeat");
    }
}

TEST("MusicWrite/PitchedEntryAndLengthenCannotCrossTupletBoundary") {
    auto doc = blank_pair();
    REQUIRE(doc);
    const auto bar = (*doc)->outline()->measures.front().id;
    PhraseLane lane{.start = {bar, {1, 4}, 0, 0},
                    .items = loia::Vec<PhraseItem>::of(PhraseItem{
                        TupletGroup{3, 2,
                                    loia::Vec<TupletMember>::of(TupletMember{note_ev({1, 8}, c4)}, TupletMember{note_ev({1, 8}, e4)},
                                                                TupletMember{note_ev({1, 8}, g4)})}})};
    REQUIRE(!refused((*doc)->write_phrase({.lanes = loia::Vec<PhraseLane>::of(lane)})));
    REQUIRE(!refused((*doc)->edit(make_batch(EnterNotes{onset(0).at, {1, 4}, loia::Vec<Pitch>::of(Pitch{60})}))));
    const auto rev = (*doc)->revision();
    expect_refusal(**doc, make_batch(EnterNotes{onset(0).at, {1, 2}, loia::Vec<Pitch>::of(Pitch{62})}), ErrorCode::INVALID_ARGUMENT,
                   "tuplet boundary");
    expect_refusal(**doc, make_batch(SetDuration{onset(0), {1, 2}}), ErrorCode::INVALID_ARGUMENT, "tuplet boundary");
    CHECK((*doc)->revision() == rev);
    auto *tri_first = chord_at(read_test::master_of(**doc), {1, 4}, 0);
    REQUIRE((tri_first && tri_first->tuplet()));
    CHECK(tri_first->tuplet()->elements().size() == 3u);
}

TEST("MusicWrite/EmptyRestDotCarrierDoesNotBlockSplit") {
    auto doc =
        open_fixture(piano_score_xml("<Measure><voice><Rest><durationType>measure</durationType><NoteDot/></Rest></voice></Measure>"));
    REQUIRE(doc);
    auto *rest = read_test::master_of(**doc).find_cr({0, 1}, 0);
    REQUIRE((rest && rest->is_rest()));
    CHECK(!engrave::score::to_rest(rest)->authored_overrides.carriers().empty());
    CHECK(engrave::score::to_rest(rest)->authored_overrides.entries().empty());
    REQUIRE(!refused((*doc)->edit(make_batch(EnterNotes{onset(1).at, {1, 4}, loia::Vec<Pitch>::of(Pitch{60})}))));
    REQUIRE(chord_at(read_test::master_of(**doc), {1, 4}, 0) != nullptr);
}

TEST("MusicWrite/RewriteDoesNotCloneLyricsOntoSplitOrTiedChords") {
    // Reproduces City Blue m33: a half-note chord with lyric "moon" and melisma 1/2
    // overwritten with dotted-8th + tied 16th + tied quarter + 16th.
    auto doc = open_fixture(piano_score_xml("<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>"
                                            "<Chord><durationType>half</durationType>"
                                            "<Lyrics><ticks_f>1/2</ticks_f><text>moon</text></Lyrics>"
                                            "<Note><pitch>70</pitch><tpc>12</tpc></Note></Chord>"
                                            "<Chord><durationType>half</durationType>"
                                            "<Note><pitch>71</pitch><tpc>19</tpc></Note></Chord></voice></Measure>"));
    REQUIRE(doc);

    const auto bar = (*doc)->outline()->measures.front().id;
    const Phrase phrase{.lanes = loia::Vec<PhraseLane>::of(
                            lane_of(bar, {0, 1}, PhraseEvent{{3, 16}, loia::Vec<PhraseNote>::of(PhraseNote{c4}, PhraseNote{e4})},
                                    PhraseEvent{{1, 16}, loia::Vec<PhraseNote>::of(PhraseNote{e4, true}, PhraseNote{g4, true})},
                                    PhraseEvent{{1, 4}, loia::Vec<PhraseNote>::of(PhraseNote{e4, true}, PhraseNote{g4, true})},
                                    PhraseEvent{{1, 16}, loia::Vec<PhraseNote>::of(PhraseNote{e4}, PhraseNote{g4})}))};
    const auto written = (*doc)->write_phrase(phrase);
    REQUIRE((written && !written->rejection));

    const auto &master = read_test::master_of(**doc);
    loia::Vec<engrave::score::Fraction> lyric_ticks;
    for (const auto *seg = master.first_segment(engrave::score::SegmentType::CHORD_REST); seg;
         seg = seg->next1(engrave::score::SegmentType::CHORD_REST)) {
        const auto *cr = engrave::score::to_chord_rest(seg->element(0));
        if (!cr) continue;
        for (const auto *lyric : cr->lyrics()) {
            CHECK(lyric->plain_text() == "moon");
            lyric_ticks.push_back(seg->tick());
        }
    }
    REQUIRE(lyric_ticks.size() == 1u);
    CHECK(lyric_ticks[0] == engrave::score::Fraction(0, 1));
    // Melisma end tick (1/2) still lands on a surviving chord at 1/2, so ticks_f stays intact.
    const auto *onset_chord = chord_at(master, {0, 1}, 0);
    REQUIRE((onset_chord && onset_chord->lyrics().size() == 1u));
    CHECK(onset_chord->lyrics().front()->ticks() == engrave::score::Fraction(1, 2));
}

TEST("MusicWrite/RewriteClearsStaleMelismaTicks") {
    // Reproduces City Blue m58: dotted-16th ("shamed," with ticks_f=3/32) + 32nd overwritten by a single 8th.
    auto doc = open_fixture(piano_score_xml("<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>"
                                            "<Chord><durationType>16th</durationType><dots>1</dots>"
                                            "<Lyrics><ticks_f>3/32</ticks_f><text>shamed,</text></Lyrics>"
                                            "<Note><pitch>71</pitch><tpc>19</tpc></Note></Chord>"
                                            "<Chord><durationType>32nd</durationType>"
                                            "<Note><pitch>69</pitch><tpc>17</tpc></Note></Chord>"
                                            "<Rest><durationType>eighth</durationType></Rest>"
                                            "<Rest><durationType>quarter</durationType></Rest>"
                                            "<Rest><durationType>half</durationType></Rest></voice></Measure>"));
    REQUIRE(doc);

    const auto bar = (*doc)->outline()->measures.front().id;
    const auto written = (*doc)->write_phrase({.lanes = loia::Vec<PhraseLane>::of(lane_of(bar, {0, 1}, note_ev({1, 8}, g4)))});
    REQUIRE((written && !written->rejection));

    const auto &master = read_test::master_of(**doc);
    const auto *onset_chord = chord_at(master, {0, 1}, 0);
    REQUIRE((onset_chord && onset_chord->lyrics().size() == 1u));
    CHECK(onset_chord->lyrics().front()->plain_text() == "shamed,");
    CHECK(onset_chord->lyrics().front()->ticks() == engrave::score::Fraction(0, 1));
    CHECK(onset_chord->lyrics().front()->separator() == nullptr);

    // Overwriting a melisma's target chord with a rest also clears stale ticks_f.
    auto doc2 = open_fixture(piano_score_xml("<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>"
                                             "<Chord><durationType>quarter</durationType>"
                                             "<Lyrics><ticks_f>1/4</ticks_f><text>hold</text></Lyrics>"
                                             "<Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>"
                                             "<Chord><durationType>quarter</durationType>"
                                             "<Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>"
                                             "<Rest><durationType>half</durationType></Rest></voice></Measure>"));
    REQUIRE(doc2);
    const auto bar2 = (*doc2)->outline()->measures.front().id;
    const auto rest_over_target =
        (*doc2)->write_phrase({.lanes = loia::Vec<PhraseLane>::of(lane_of(bar2, {1, 4}, PhraseEvent{{1, 4}, {}}))});
    REQUIRE((rest_over_target && !rest_over_target->rejection));
    const auto *c0 = chord_at(read_test::master_of(**doc2), {0, 1}, 0);
    REQUIRE((c0 && c0->lyrics().size() == 1u));
    CHECK(c0->lyrics().front()->ticks() == engrave::score::Fraction(0, 1));
}

TEST("MusicWrite/RewritePreservesSurvivingSlursAndWarnsOnDroppedSlurs") {
    constexpr loia::StrView four_quarters_xml =
        "<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>"
        "<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>"
        "<Chord><durationType>quarter</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>"
        "<Chord><durationType>quarter</durationType><Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>"
        "<Chord><durationType>quarter</durationType><Note><pitch>72</pitch><tpc>14</tpc></Note></Chord></voice></Measure>";

    // Test both before layout (Segment::ticks() == 0) and after layout.
    for (const bool with_layout : {false, true}) {
        auto doc = open_fixture(piano_score_xml(four_quarters_xml));
        REQUIRE(doc);
        REQUIRE(!refused((*doc)->edit(make_batch(AddSpanner{"Slur", onset(0), onset(1), {}}, AddSpanner{"Slur", onset(2), onset(3), {}}))));
        if (with_layout) REQUIRE((*doc)->layout());
        const auto bar = (*doc)->outline()->measures.front().id;

        // Replace slur start chord (tick 0) and second slur end chord (tick 3/4) with new chords at the same onsets.
        const Phrase preserve_phrase{
            .lanes = loia::Vec<PhraseLane>::of(lane_of(bar, {0, 1}, note_ev({1, 4}, e4)), lane_of(bar, {3, 4}, note_ev({1, 4}, g4)))};
        const auto preserved = (*doc)->write_phrase(preserve_phrase);
        REQUIRE((preserved && !preserved->rejection));
        CHECK(none_of_in(preserved->diagnostics, [](const auto &d) { return d.severity == Severity::WARNING; }));

        const auto &master = read_test::master_of(**doc);
        loia::Vec<const engrave::score::Slur *> slurs;
        for (const auto &[_, sp] : master.spanner()) {
            if (sp && sp->is_slur()) slurs.push_back(engrave::score::to_slur(sp));
        }
        REQUIRE(slurs.size() == 2u);
        for (const auto *slur : slurs) {
            CHECK(slur->start_cr() == chord_at(master, slur->tick(), 0));
            CHECK(slur->end_cr() == chord_at(master, slur->tick2(), 0));
        }

        // Overwrite first slur's start chord with a rest -> slur is dropped and a warning diagnostic is reported.
        const auto rest_drop = (*doc)->write_phrase({.lanes = loia::Vec<PhraseLane>::of(lane_of(bar, {0, 1}, PhraseEvent{{1, 4}, {}}))});
        REQUIRE((rest_drop && !rest_drop->rejection));
        CHECK(
            any_of_in(rest_drop->diagnostics, [](const auto &d) { return d.severity == Severity::WARNING && d.message.contains("Slur"); }));
        loia::usize remaining_slurs = 0;
        for (const auto &[_, sp] : master.spanner()) {
            if (sp && sp->is_slur()) ++remaining_slurs;
        }
        CHECK(remaining_slurs == 1u);
    }
}

TEST("MusicWrite/ReplaceTupletsReplacesOverlapsAndReportsLocationWhenDisabled") {
    auto doc = open_fixture(piano_fixture);
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(SetPickup{{1, 8}}))));
    const auto bars = (*doc)->outline()->measures;
    REQUIRE(bars.size() >= 2u);
    // bars[0] is a 1/8 irregular pickup; bars[1] is printed bar 1 / physical measure 2.
    const Phrase initial_triplet{.lanes = loia::Vec<PhraseLane>::of(PhraseLane{
                                     .start = {bars[1].id, {0, 1}, 1, 0},
                                     .items = loia::Vec<PhraseItem>::of(PhraseItem{TupletGroup{
                                         3, 2,
                                         loia::Vec<TupletMember>::of(TupletMember{note_ev({1, 8}, c4)}, TupletMember{note_ev({1, 8}, e4)},
                                                                     TupletMember{note_ev({1, 8}, g4)})}})})};
    REQUIRE(!refused((*doc)->write_phrase(initial_triplet)));

    const Phrase replacement{.lanes = loia::Vec<PhraseLane>::of(
                                 lane_of(bars[1].id, {0, 1}, 1, 0, PitchDomain::Concert, note_ev({1, 4}, g4), note_ev({1, 4}, e4)))};

    // With replace_tuplets = false (default), overlap fails with staff, printed bar, physical measure, and hint.
    const auto rev = (*doc)->revision();
    const auto rejected = (*doc)->edit(make_batch(WritePhrase{replacement, /*replace_tuplets=*/false}));
    REQUIRE(!rejected);
    CHECK(rejected.error().reason == Reason::TUPLET_BOUNDARY);
    CHECK(rejected.error().message.contains("staff 2"));
    CHECK(rejected.error().message.contains("bar 1"));
    CHECK(rejected.error().message.contains("measure 2"));
    CHECK(rejected.error().message.contains("replace_tuplets"));
    CHECK((*doc)->revision() == rev);

    // With replace_tuplets = true, the overlapping tuplet is removed and replaced atomically.
    const auto replaced = (*doc)->edit(make_batch(WritePhrase{replacement, /*replace_tuplets=*/true}));
    REQUIRE((replaced && !replaced->rejection));
    const auto &master = read_test::master_of(**doc);
    const auto *first = chord_at(master, {1, 8}, 4);
    const auto *second = chord_at(master, {3, 8}, 4);
    REQUIRE((first && second));
    CHECK(first->tuplet() == nullptr);
    CHECK(second->tuplet() == nullptr);
    CHECK(first->ticks() == engrave::score::Fraction(1, 4));
    CHECK(second->ticks() == engrave::score::Fraction(1, 4));
    // Pickup bar chord on staff 0 is untouched.
    CHECK(chord_at(master, {0, 1}, 0) != nullptr);
}

TEST("MusicWrite/ReplaceTupletsPreservesStartingSlursAndRejectsPartialOverlap") {
    auto doc = blank_pair();
    REQUIRE(doc);
    const auto bar = (*doc)->outline()->measures.front().id;
    const Phrase triplet_and_rest{
        .lanes = loia::Vec<PhraseLane>::of(PhraseLane{
            .start = {bar, {0, 1}, 0, 0},
            .items = loia::Vec<PhraseItem>::of(
                PhraseItem{TupletGroup{3, 2,
                                       loia::Vec<TupletMember>::of(TupletMember{note_ev({1, 8}, c4)}, TupletMember{note_ev({1, 8}, e4)},
                                                                   TupletMember{note_ev({1, 8}, g4)})}},
                PhraseItem{note_ev({1, 4}, c4)}, PhraseItem{note_ev({1, 2}, e4)})})};
    REQUIRE(!refused((*doc)->write_phrase(triplet_and_rest)));

    // Add two slurs starting inside the triplet:
    // 1. tick 0 -> 1/4 (start onset survives replacement with a quarter note at 0)
    // 2. tick 1/12 -> 1/2 (start onset disappears when replaced with a quarter note at 0)
    const ElementAt mid_triplet{.at = {MeasureIndex{0}, 0, 0, {1, 12}}, .offset_explicit = true};
    REQUIRE(!refused((*doc)->edit(make_batch(AddSpanner{"Slur", onset(0), onset(1), {}}, AddSpanner{"Slur", mid_triplet, onset(2), {}}))));

    // Partial overlap with replace_tuplets=true must be rejected atomically.
    const auto rev = (*doc)->revision();
    const Phrase partial{.lanes = loia::Vec<PhraseLane>::of(lane_of(bar, {0, 1}, note_ev({1, 8}, g4)))};
    const auto partial_err = (*doc)->edit(make_batch(WritePhrase{partial, /*replace_tuplets=*/true}));
    REQUIRE(!partial_err);
    CHECK(partial_err.error().reason == Reason::TUPLET_BOUNDARY);
    CHECK(partial_err.error().message.contains("partially overlaps"));
    CHECK((*doc)->revision() == rev);

    // Full coverage [0, 1/4) with replace_tuplets=true preserves slur #1 (re-anchored to new chord at 0)
    // and drops slur #2 (from 1/12) with an explicit warning diagnostic.
    const Phrase full_cover{.lanes = loia::Vec<PhraseLane>::of(lane_of(bar, {0, 1}, note_ev({1, 4}, g4)))};
    const auto replaced = (*doc)->edit(make_batch(WritePhrase{full_cover, /*replace_tuplets=*/true}));
    REQUIRE((replaced && !replaced->rejection));
    CHECK(any_of_in(replaced->diagnostics, [](const auto &d) {
        return d.severity == Severity::WARNING && d.message.contains("Slur") && d.message.contains("1/12");
    }));

    const auto &master = read_test::master_of(**doc);
    loia::Vec<const engrave::score::Slur *> slurs;
    for (const auto &[_, sp] : master.spanner()) {
        if (sp && sp->is_slur()) slurs.push_back(engrave::score::to_slur(sp));
    }
    REQUIRE(slurs.size() == 1u);
    CHECK(slurs[0]->tick() == engrave::score::Fraction(0, 1));
    CHECK(slurs[0]->tick2() == engrave::score::Fraction(1, 4));
    CHECK(slurs[0]->start_cr() == chord_at(master, {0, 1}, 0));
    CHECK(slurs[0]->end_cr() == chord_at(master, {1, 4}, 0));
}

TEST("MusicWrite/RewritePreservesGraceNoteSlursAndExclusiveBoundary") {
    auto doc = blank_pair();
    REQUIRE(doc);
    const auto bar = (*doc)->outline()->measures.front().id;
    const Phrase initial{.lanes = loia::Vec<PhraseLane>::of(lane_of(
                             bar, {0, 1},
                             PhraseEvent{{1, 4},
                                         loia::Vec<PhraseNote>::of(PhraseNote{c4}),
                                         loia::Vec<PhraseGrace>::of(
                                             PhraseGrace{GraceKind::Acciaccatura, {1, 8}, loia::Vec<PhraseNote>::of(PhraseNote{e4})})},
                             PhraseEvent{{1, 4},
                                         loia::Vec<PhraseNote>::of(PhraseNote{g4}),
                                         loia::Vec<PhraseGrace>::of(
                                             PhraseGrace{GraceKind::Acciaccatura, {1, 8}, loia::Vec<PhraseNote>::of(PhraseNote{e4})})}))};
    REQUIRE(!refused((*doc)->write_phrase(initial)));

    // Attach grace-to-principal slurs at tick 0 (rewritten onset) and tick 1/4 (exclusive end boundary).
    auto &master = read_test::master_of(**doc);
    auto *c0 = chord_at(master, {0, 1}, 0);
    auto *c1 = chord_at(master, {1, 4}, 0);
    REQUIRE((c0 && !c0->grace_notes().empty() && c1 && !c1->grace_notes().empty()));
    const auto g0_id = from_engine(c0->grace_notes().front()->eid());
    const auto c0_id = from_engine(c0->eid());
    const auto g1_id = from_engine(c1->grace_notes().front()->eid());
    const auto c1_id = from_engine(c1->eid());
    REQUIRE(!refused((*doc)->edit(make_batch(AddSpanner{"Slur", g0_id, c0_id, {}}, AddSpanner{"Slur", g1_id, c1_id, {}}))));

    // 1. EnterNotes (KEEP_ON_SUCCESSOR) replaces the principal chord at tick 0 -> grace chord survives by identity
    // and the grace-to-principal slur stays anchored from the grace chord to the new principal chord (not collapsed).
    const auto kept = (*doc)->edit(make_batch(EnterNotes{onset(0).at, {1, 4}, loia::Vec<Pitch>::of(Pitch{67})}));
    REQUIRE((kept && !kept->rejection));
    CHECK(none_of_in(kept->diagnostics, [](const auto &d) { return d.severity == Severity::WARNING; }));

    auto *new_c0 = chord_at(master, {0, 1}, 0);
    auto *same_c1 = chord_at(master, {1, 4}, 0);
    REQUIRE((new_c0 && !new_c0->grace_notes().empty() && same_c1 && !same_c1->grace_notes().empty()));

    loia::usize found_0 = 0;
    loia::usize found_1 = 0;
    for (const auto &[_, sp] : master.spanner()) {
        if (!sp || !sp->is_slur()) continue;
        if (sp->tick() == engrave::score::Fraction(0, 1)) {
            ++found_0;
            REQUIRE((sp->start_element() && sp->start_element()->is_chord()));
            CHECK(engrave::score::to_chord(sp->start_element())->is_grace());
            CHECK(sp->end_element() == new_c0);
        } else if (sp->tick() == engrave::score::Fraction(1, 4)) {
            ++found_1;
            REQUIRE((sp->start_element() && sp->start_element()->is_chord()));
            CHECK(engrave::score::to_chord(sp->start_element())->is_grace());
            CHECK(sp->end_element() == same_c1);
        }
    }
    CHECK(found_0 == 1u);
    CHECK(found_1 == 1u);

    // 2. write_phrase [0, 1/4) without graces removes tick 0's grace chord (dropping its grace slur with a warning),
    // while leaving the untouched grace-to-principal slur at the exclusive end boundary tick 1/4 completely intact!
    const auto edited = (*doc)->write_phrase({.lanes = loia::Vec<PhraseLane>::of(lane_of(bar, {0, 1}, note_ev({1, 4}, e4)))});
    REQUIRE((edited && !edited->rejection));
    CHECK(any_of_in(edited->diagnostics, [](const auto &d) { return d.severity == Severity::WARNING && d.message.contains("Slur"); }));

    loia::usize after_0 = 0;
    loia::usize after_1 = 0;
    for (const auto &[_, sp] : master.spanner()) {
        if (!sp || !sp->is_slur()) continue;
        if (sp->tick() == engrave::score::Fraction(0, 1)) ++after_0;
        if (sp->tick() == engrave::score::Fraction(1, 4)) {
            ++after_1;
            REQUIRE((sp->start_element() && sp->start_element()->is_chord()));
            CHECK(engrave::score::to_chord(sp->start_element())->is_grace());
            CHECK(sp->end_element() == same_c1);
        }
    }
    CHECK(after_0 == 0u);
    CHECK(after_1 == 1u);
}

TEST("MusicWrite/RewriteClearsMelismaEndingOnNextSyllableAndWarnsOnInteriorLyrics") {
    auto doc =
        open_fixture(piano_score_xml("<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>"
                                     "<Chord><durationType>eighth</durationType><Lyrics><ticks_f>1/4</ticks_f><text>hold</text></Lyrics>"
                                     "<Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>"
                                     "<Chord><durationType>eighth</durationType><Lyrics><text>inner</text></Lyrics>"
                                     "<Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>"
                                     "<Chord><durationType>quarter</durationType><Lyrics><text>next</text></Lyrics>"
                                     "<Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>"
                                     "<Rest><durationType>half</durationType></Rest></voice></Measure>"));
    REQUIRE(doc);

    const auto bar = (*doc)->outline()->measures.front().id;
    const auto edited = (*doc)->write_phrase({.lanes = loia::Vec<PhraseLane>::of(lane_of(bar, {0, 1}, note_ev({1, 4}, g4)))});
    REQUIRE((edited && !edited->rejection));
    // Overwriting the interior chord at 1/8 with a longer quarter note warns about its dropped lyric.
    CHECK(any_of_in(edited->diagnostics, [](const auto &d) {
        return d.severity == Severity::WARNING && d.message.contains("lyric") && d.message.contains("1/8");
    }));
    // Melisma on "hold" originally spanned to 1/4 which carries the next syllable "next", so ticks_f is cleared.
    const auto *c0 = chord_at(read_test::master_of(**doc), {0, 1}, 0);
    REQUIRE((c0 && c0->lyrics().size() == 1u));
    CHECK(c0->lyrics().front()->plain_text() == "hold");
    CHECK(c0->lyrics().front()->ticks() == engrave::score::Fraction(0, 1));
}

TEST("MusicWrite/TupletOverChordsPreservesOnsetLyricAndSlurAndWarnsOnDroppedMarks") {
    // Pickup measure (bar 0, 1/8) + full 4/4 measure (printed bar 1, physical measure 2) with straight chords at
    // 5/8, 3/4, 13/16 carrying verse-2 lyrics, two staccatos, and an onset slur to 7/8 (City Blue m34 pattern).
    auto doc = open_fixture(piano_score_xml("<Measure len=\"1/8\"><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>"
                                            "<Rest><durationType>eighth</durationType></Rest></voice></Measure>"
                                            "<Measure><voice>"
                                            "<Rest><durationType>half</durationType></Rest>"
                                            "<Rest><durationType>eighth</durationType></Rest>"
                                            "<Chord><durationType>eighth</durationType>"
                                            "<Articulation><subtype>articStaccatoAbove</subtype></Articulation>"
                                            "<Lyrics><no>1</no><syllabic>begin</syllabic><text>(ha</text></Lyrics>"
                                            "<Note><pitch>75</pitch><tpc>11</tpc></Note></Chord>"
                                            "<Chord><durationType>16th</durationType>"
                                            "<Articulation><subtype>articStaccatoAbove</subtype></Articulation>"
                                            "<Lyrics><no>1</no><syllabic>middle</syllabic><text>ha</text></Lyrics>"
                                            "<Note><pitch>70</pitch><tpc>12</tpc></Note></Chord>"
                                            "<Chord><durationType>16th</durationType>"
                                            "<Lyrics><no>1</no><syllabic>end</syllabic><text>ha)</text></Lyrics>"
                                            "<Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>"
                                            "<Chord><durationType>eighth</durationType>"
                                            "<Note><pitch>65</pitch><tpc>13</tpc></Note></Chord>"
                                            "</voice></Measure>"));
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(SetPickup{{1, 8}}))));
    const auto bars = (*doc)->outline()->measures;
    REQUIRE(bars.size() == 2u);
    CHECK(bars[0].printed_measure == 0);
    CHECK(bars[1].printed_measure == 1);

    // Attach an onset slur from bar 1 offset 5/8 to bar 1 offset 7/8.
    const ElementAt slur_start{.at = {MeasureIndex{1}, 0, 0, {5, 8}}, .offset_explicit = true};
    const ElementAt slur_end{.at = {MeasureIndex{1}, 0, 0, {7, 8}}, .offset_explicit = true};
    REQUIRE(!refused((*doc)->edit(make_batch(AddSpanner{"Slur", slur_start, slur_end, {}}))));

    const SpelledPitch f5{StepName::F, 0, 5};
    const SpelledPitch bb4{StepName::B, -1, 4};
    const Phrase triplet_phrase{.lanes = loia::Vec<PhraseLane>::of(PhraseLane{
                                    .start = {bars[1].id, {5, 8}, 0, 0},
                                    .items = loia::Vec<PhraseItem>::of(PhraseItem{TupletGroup{
                                        3, 2,
                                        loia::Vec<TupletMember>::of(TupletMember{note_ev({1, 8}, f5)}, TupletMember{note_ev({1, 8}, bb4)},
                                                                    TupletMember{note_ev({1, 8}, g4)})}})})};
    const auto written = (*doc)->write_phrase(triplet_phrase);
    REQUIRE((written && !written->rejection));

    // 1. Onset lyric "(ha" (verse 2 -> no=1) is preserved on the tuplet's first pitched chord (tick 1/8 + 5/8 = 3/4).
    const auto &master = read_test::master_of(**doc);
    const auto *first_tuplet_chord = chord_at(master, {3, 4}, 0);
    REQUIRE((first_tuplet_chord && first_tuplet_chord->tuplet()));
    REQUIRE(first_tuplet_chord->lyrics().size() == 1u);
    CHECK(first_tuplet_chord->lyrics().front()->plain_text() == "(ha");
    CHECK(first_tuplet_chord->lyrics().front()->verse() == 1);

    // 2. Onset slur is preserved and re-anchored onto the tuplet's first chord.
    loia::Vec<const engrave::score::Slur *> slurs;
    for (const auto &[_, sp] : master.spanner()) {
        if (sp && sp->is_slur()) slurs.push_back(engrave::score::to_slur(sp));
    }
    REQUIRE(slurs.size() == 1u);
    CHECK(slurs[0]->start_cr() == first_tuplet_chord);
    CHECK(slurs[0]->end_cr() == chord_at(master, {1, 1}, 0));

    // 3. Diagnostics: NO misleading "by a rest"; interior lyrics warned with printed bar+offset and "tuplet";
    // both dropped staccatos explicitly warned with symbol and printed bar+offset.
    CHECK(none_of_in(written->diagnostics, [](const auto &d) { return d.message.contains("by a rest"); }));
    CHECK(any_of_in(written->diagnostics, [](const auto &d) {
        return d.severity == Severity::WARNING && d.message.contains("lyric") && d.message.contains("bar 1 offset 3/4") &&
               d.message.contains("tuplet");
    }));
    CHECK(any_of_in(written->diagnostics, [](const auto &d) {
        return d.severity == Severity::WARNING && d.message.contains("lyric") && d.message.contains("bar 1 offset 13/16") &&
               d.message.contains("tuplet");
    }));
    CHECK(any_of_in(written->diagnostics, [](const auto &d) {
        return d.severity == Severity::WARNING && d.message.contains("articulation") && d.message.contains("articStaccatoAbove") &&
               d.message.contains("bar 1 offset 5/8") && d.message.contains("tuplet");
    }));
    CHECK(any_of_in(written->diagnostics, [](const auto &d) {
        return d.severity == Severity::WARNING && d.message.contains("articulation") && d.message.contains("articStaccatoAbove") &&
               d.message.contains("bar 1 offset 3/4") && d.message.contains("tuplet");
    }));
}

TEST("MusicWrite/RestOverwriteWarnsByRestAndDroppedArticulation") {
    auto doc = open_fixture(piano_score_xml("<Measure len=\"1/8\"><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>"
                                            "<Rest><durationType>eighth</durationType></Rest></voice></Measure>"
                                            "<Measure><voice>"
                                            "<Rest><durationType>quarter</durationType></Rest>"
                                            "<Chord><durationType>quarter</durationType>"
                                            "<Articulation><subtype>articAccentAbove</subtype></Articulation>"
                                            "<Lyrics><text>la</text></Lyrics>"
                                            "<Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>"
                                            "<Chord><durationType>quarter</durationType>"
                                            "<Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>"
                                            "<Rest><durationType>quarter</durationType></Rest>"
                                            "</voice></Measure>"));
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(SetPickup{{1, 8}}))));
    const auto bars = (*doc)->outline()->measures;
    REQUIRE(bars.size() == 2u);

    const ElementAt slur_start{.at = {MeasureIndex{1}, 0, 0, {1, 4}}, .offset_explicit = true};
    const ElementAt slur_end{.at = {MeasureIndex{1}, 0, 0, {1, 2}}, .offset_explicit = true};
    REQUIRE(!refused((*doc)->edit(make_batch(AddSpanner{"Slur", slur_start, slur_end, {}}))));

    const auto overwritten =
        (*doc)->write_phrase({.lanes = loia::Vec<PhraseLane>::of(lane_of(bars[1].id, {1, 4}, PhraseEvent{{1, 4}, {}}))});
    REQUIRE((overwritten && !overwritten->rejection));

    CHECK(any_of_in(overwritten->diagnostics, [](const auto &d) {
        return d.severity == Severity::WARNING && d.message.contains("lyric") && d.message.contains("bar 1 offset 1/4") &&
               d.message.contains("overwritten by a rest");
    }));
    CHECK(any_of_in(overwritten->diagnostics, [](const auto &d) {
        return d.severity == Severity::WARNING && d.message.contains("articulation") && d.message.contains("articAccentAbove") &&
               d.message.contains("bar 1 offset 1/4") && d.message.contains("overwritten by a rest");
    }));
    CHECK(any_of_in(overwritten->diagnostics, [](const auto &d) {
        return d.severity == Severity::WARNING && d.message.contains("Slur") && d.message.contains("bar 1 offset 1/4") &&
               d.message.contains("overwritten by a rest");
    }));
}

TEST("MusicWrite/CarryRestAttachmentsRejectsInteriorLyricRestAndNonTupletRest") {
    // 1. Inside a tuplet, carry_rest_attachments must reject spanning an interior lyric-bearing rest.
    {
        auto doc = open_fixture(
            piano_score_xml("<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>"
                            "<Tuplet><normalNotes>2</normalNotes><actualNotes>3</actualNotes><baseNote>eighth</baseNote></Tuplet>"
                            "<Rest><durationType>eighth</durationType></Rest>"
                            "<Rest><durationType>eighth</durationType><Lyrics><text>inner</text></Lyrics></Rest>"
                            "<Rest><durationType>eighth</durationType></Rest>"
                            "<endTuplet/>"
                            "<Rest><durationType>quarter</durationType></Rest>"
                            "<Rest><durationType>half</durationType></Rest>"
                            "</voice></Measure>"));
        REQUIRE(doc);
        EnterNotes enter{.at = RelativePosition{MeasureIndex{0}, 0, 0, {0, 1}},
                         .duration = {1, 4},
                         .pitches = loia::Vec<Pitch>::of(Pitch{60}),
                         .carry_rest_attachments = true};
        expect_refusal(**doc, make_batch(loia::move(enter)), ErrorCode::INVALID_ARGUMENT, "rest with authored attachments");
        const auto *interior = read_test::master_of(**doc).find_cr({1, 12}, 0);
        REQUIRE((interior && interior->is_rest() && interior->lyrics().size() == 1u));
        CHECK(interior->lyrics().front()->plain_text() == "inner");
    }

    // 2. Outside a tuplet, carry_rest_attachments must not bypass rejection on an authored rest.
    {
        auto doc = open_fixture(piano_score_xml("<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>"
                                                "<Rest><durationType>quarter</durationType><Lyrics><text>solo</text></Lyrics></Rest>"
                                                "<Rest><durationType>quarter</durationType></Rest>"
                                                "<Rest><durationType>half</durationType></Rest>"
                                                "</voice></Measure>"));
        REQUIRE(doc);
        EnterNotes enter{.at = RelativePosition{MeasureIndex{0}, 0, 0, {0, 1}},
                         .duration = {1, 4},
                         .pitches = loia::Vec<Pitch>::of(Pitch{60}),
                         .carry_rest_attachments = true};
        expect_refusal(**doc, make_batch(loia::move(enter)), ErrorCode::INVALID_ARGUMENT, "rest with authored attachments");
        const auto *rest = read_test::master_of(**doc).find_cr({0, 1}, 0);
        REQUIRE((rest && rest->is_rest() && rest->lyrics().size() == 1u));
        CHECK(rest->lyrics().front()->plain_text() == "solo");
    }

    // 3. WritePhrase creating a tuplet over a span containing an interior lyric-bearing rest rejects cleanly.
    {
        auto doc =
            open_fixture(piano_score_xml("<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>"
                                         "<Chord><durationType>eighth</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>"
                                         "<Rest><durationType>eighth</durationType><Lyrics><text>keep</text></Lyrics></Rest>"
                                         "<Rest><durationType>quarter</durationType></Rest>"
                                         "<Rest><durationType>half</durationType></Rest>"
                                         "</voice></Measure>"));
        REQUIRE(doc);
        const auto bar = (*doc)->outline()->measures.front().id;
        const Phrase triplet{.lanes = loia::Vec<PhraseLane>::of(PhraseLane{
                                 .start = {bar, {0, 1}, 0, 0},
                                 .items = loia::Vec<PhraseItem>::of(PhraseItem{TupletGroup{
                                     3, 2,
                                     loia::Vec<TupletMember>::of(TupletMember{note_ev({1, 8}, c4)}, TupletMember{note_ev({1, 8}, e4)},
                                                                 TupletMember{note_ev({1, 8}, g4)})}})})};
        expect_refusal(**doc, make_batch(WritePhrase{triplet}), ErrorCode::INVALID_ARGUMENT, "rest with authored attachments");
        const auto *rest = read_test::master_of(**doc).find_cr({1, 8}, 0);
        REQUIRE((rest && rest->is_rest() && rest->lyrics().size() == 1u));
        CHECK(rest->lyrics().front()->plain_text() == "keep");
    }
}

} // namespace
