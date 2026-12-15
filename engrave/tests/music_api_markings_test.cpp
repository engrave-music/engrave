#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.score.dom;
import engrave.test_core;
import engrave.test_music_api;

using namespace engrave;
using namespace music_api_test;

namespace {

TEST("MusicWrite/ShrinkProtectsHarmonyOnOtherwiseEmptySegment") {
    auto doc = blank_pair();
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(AddMarking{.type = "harmony", .anchor = onset(2), .text = "F7"}))));
    for (const int quarter : {1, 2}) expect_refusal(**doc, make_batch(SetPickup{{quarter, 4}}), ErrorCode::EDIT_REJECTED, "annotation");
    REQUIRE(!refused((*doc)->edit(make_batch(SetPickup{{3, 4}}))));
}

TEST("MusicWrite/InvalidHarmonyInPrefixModeLeavesNoSegment") {
    auto doc = blank_pair();
    REQUIRE(doc);
    const auto before = (*doc)->revision();
    const auto result = (*doc)->edit(make_batch(AddMarking{.type = "harmony", .anchor = onset(2), .text = "<b></b>", .rich = true}),
                                     {.mode = EditMode::Prefix});
    REQUIRE((result && result->rejection));
    CHECK(result->applied == 0u);
    CHECK(!result->rejection->error.poisoned);
    CHECK((*doc)->revision() == before);
    CHECK(!read_test::master_of(**doc).first_measure()->find_segment_r(engrave::score::SegmentType::CHORD_REST, {1, 2}));
    REQUIRE(!refused((*doc)->edit(make_batch(single(2, 60)))));
}

TEST("MusicWrite/TempoFollowsTextUnlessDisabled") {
    auto doc = blank_pair();
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(AddText{onset(0).at, "tempo", "♩ = 102"}))));
    const auto tempo = [&] { return read_test::master_of(**doc).tempo_timeline(false).tempo(0).val; };
    CHECK_NEAR(tempo(), 1.7, 1e-9);
    const auto target = marking_at("Tempo");
    const auto check_mark = [&](loia::StrView xml, loia::StrView readable) {
        const auto props = (*doc)->get(target, loia::Vec<loia::String>::of("text"));
        REQUIRE((props && props->size() == 1u));
        CHECK(props->front().value == Value{loia::String(xml)});
        const auto outline = (*doc)->outline();
        const auto music = (*doc)->read_music({});
        REQUIRE((outline && music));
        for (const auto *rows : {&outline->signatures, &music->measures.front().signature_changes}) {
            const auto it = find_member(*rows, loia::String("Tempo"), &SignatureInfo::type);
            REQUIRE(it != rows->end());
            CHECK(it->text == readable);
        }
    };
    check_mark("<sym>metNoteQuarterUp</sym> = 102", "♩ = 102");
    REQUIRE(!refused((*doc)->edit(
        make_batch(SetProperty{target, "text", loia::String("Swing <sym>metNote8thUp</sym><sym>metAugmentationDot</sym> = 120")}))));
    check_mark("Swing <sym>metNote8thUp</sym><sym>metAugmentationDot</sym> = 120", "Swing ♪. = 120");
    CHECK_NEAR(tempo(), 1.5, 1e-9);
    REQUIRE(!refused((*doc)->edit(make_batch(SetProperty{target, "text", loia::String("<sym>metNoteQuarterUp</sym> = 90")}))));
    CHECK_NEAR(tempo(), 1.5, 1e-9);
    check_mark("<sym>metNoteQuarterUp</sym> = 90", "♩ = 90");
    const auto unparseable = (*doc)->edit(make_batch(SetProperty{target, "text", loia::String("Allegro")}));
    REQUIRE(!refused(unparseable));
    CHECK(!unparseable->diagnostics.empty());
    CHECK_NEAR(tempo(), 1.5, 1e-9);
    REQUIRE(!refused((*doc)->edit(make_batch(SetProperty{target, "followText", false}, SetProperty{target, "tempo", 2.0},
                                             SetProperty{target, "text", loia::String("♩ = 72")}))));
    CHECK_NEAR(tempo(), 2.0, 1e-9);
}

TEST("MusicWrite/TripletLyricMelismaSurvivesNormalization") {
    auto doc = blank_pair();
    REQUIRE(doc);
    const auto bar = (*doc)->outline()->measures.front().id;
    PhraseLane lane{.start = {bar, {0, 1}, 0, 0},
                    .items = loia::Vec<PhraseItem>::of(PhraseItem{
                        TupletGroup{3, 2,
                                    loia::Vec<TupletMember>::of(TupletMember{note_ev({1, 8}, c4)}, TupletMember{note_ev({1, 8}, e4)},
                                                                TupletMember{note_ev({1, 8}, g4)})}})};
    REQUIRE(!refused((*doc)->write_phrase({.lanes = loia::Vec<PhraseLane>::of(lane)})));
    // Melisma from beat 0 to beat 1/12 (second triplet eighth): score-time 1/12 < written 1/8, must survive normalization.
    REQUIRE(!refused((*doc)->edit(
        make_batch(AddMarking{.type = "lyric", .anchor = onset(0), .text = "ah", .syllabic = "single", .melisma = Fraction{1, 12}}))));
    // Trigger another edit + normalization pass on the same score.
    REQUIRE(!refused((*doc)->edit(make_batch(single(2, 62)))));
    const auto *chord = chord_at(read_test::master_of(**doc), {0, 1}, 0);
    REQUIRE((chord && chord->lyrics().size() == 1u));
    CHECK(chord->lyrics().front()->ticks() == engrave::score::Fraction(1, 12));
    CHECK(chord->lyrics().front()->plain_text() == "ah");
}

TEST("Symmetry/PointMarkingsAndLyricsSurviveNativeSave") {
    auto doc = blank_pair();
    REQUIRE(doc);
    auto a = onset(0);
    auto b = onset(1);
    auto c = onset(2);
    auto d = onset(3);
    auto result = (*doc)->edit(make_batch(
        single(0, 60), single(1, 62), single(2, 64), single(3, 65), AddMarking{"mf", a},
        AddMarking{.type = "dynamic", .anchor = b, .value = "sotto voce"}, AddMarking{"staccato", a}, AddMarking{"mordent", a},
        AddMarking{.type = "articulation", .anchor = b, .symbol = "trill", .ornament = true},
        AddMarking{.type = "articulation", .anchor = c, .symbol = "Slap"}, AddMarking{"fermata", c},
        AddMarking{.type = "harmony", .anchor = a, .text = "Cm7"}, AddMarking{.type = "expression", .anchor = b, .text = "dolce"},
        AddMarking{.type = "staff_text", .anchor = c, .text = "solo"}, AddMarking{.type = "system_text", .anchor = c, .text = "tutti"},
        AddMarking{.type = "rehearsal_mark", .anchor = a, .text = "A"},
        AddMarking{.type = "lyric", .anchor = a, .text = "hel", .verse = 1, .syllabic = "begin", .melisma = Fraction{1, 4}},
        AddText{b.at, "lyric", "lo", LyricOptions{1, "end"}}, AddMarking{.type = "arpeggio", .anchor = a, .subtype = "up_straight"},
        AddMarking{.type = "tremolo", .anchor = b, .subtype = "r16"}, AddMarking{.type = "tremolo", .start = c, .end = d, .subtype = "c16"},
        AddMarking{.type = "clef", .anchor = b, .value = "F"}));
    REQUIRE(result, "{}", result.error().message);
    REQUIRE(!result->rejection, "{}", result->rejection->error.message);
    CHECK(refused((*doc)->edit(make_batch(AddText{a.at, "lyric", "duplicate", LyricOptions{1}}))));
    CHECK(refused((*doc)->edit(make_batch(AddMarking{"arpeggio", a}))));
    CHECK(refused((*doc)->edit(make_batch(AddMarking{.type = "tremolo", .anchor = d, .subtype = "r8"}))));
    auto copy = reload(**doc);
    REQUIRE(copy, "{}", copy.error().message);
    for (auto *score : {doc->get(), copy->get()}) {
        auto window = score->read_music({});
        REQUIRE(window);
        const auto &bar = window->measures[0];
        CHECK(has_mark<DynamicMark>(bar, [](const auto &m) { return m.value == "mf"; }));
        CHECK(has_mark<DynamicMark>(bar, [](const auto &m) { return m.value == "sotto voce"; }));
        CHECK(has_mark<ArticulationMark>(bar, [](const auto &m) { return !m.ornament && m.symbol == "articStaccatoAbove"; }));
        CHECK(has_mark<ArticulationMark>(bar, [](const auto &m) { return m.ornament && m.symbol == "ornamentMordent"; }));
        CHECK(has_mark<ArticulationMark>(bar, [](const auto &m) { return m.ornament && m.symbol == "ornamentTrill"; }));
        CHECK(has_mark<ArticulationMark>(bar, [](const auto &m) { return m.symbol == "Slap"; }));
        CHECK(has_mark<FermataMark>(bar, [](const auto &m) { return m.symbol == "fermataAbove"; }));
        CHECK(has_mark<HarmonyMark>(bar, [](const auto &m) { return m.text == "Cm7"; }));
        for (auto kind : {TextMark::Kind::EXPRESSION, TextMark::Kind::STAFF, TextMark::Kind::SYSTEM, TextMark::Kind::REHEARSAL})
            CHECK(has_mark<TextMark>(bar, [kind](const auto &m) { return m.kind == kind && !m.text.empty(); }));
        CHECK(has_mark<LyricMark>(bar, [](const auto &m) {
            return m.text == "hel" && m.verse == 1 && m.syllabic == "begin" && m.melisma_ticks == Fraction{1, 4};
        }));
        CHECK(has_mark<ArpeggioMark>(bar, [](const auto &m) { return m.subtype == "up_straight"; }));
        CHECK(has_mark<TremoloMark>(bar, [](const auto &m) { return m.subtype == "r16" && !m.two_chord; }));
        CHECK(has_mark<TremoloMark>(bar, [](const auto &m) { return m.subtype == "c16" && m.two_chord && m.end_event; }));
        CHECK(has_mark<ClefMark>(bar, [](const auto &m) { return m.clef == "F"; }));
    }
}

TEST("Symmetry/OccurrenceSelectorsAndBarlines") {
    auto doc = blank_pair();
    REQUIRE(doc);
    auto a = onset(0);
    auto mark = a;
    mark.type = "staff_text";
    auto second = mark;
    second.index = 1;
    auto result = (*doc)->edit(make_batch(
        single(0, 60), single(1, 62), AddMarking{.type = "staff_text", .anchor = a, .text = "first"},
        AddMarking{.type = "text", .anchor = a, .text = "second"}, SetProperty{second, "text", loia::String("edited")},
        ResetProperty{second, "visible"}, AddMarking{.type = "barline", .anchor = MeasureIndex{0}, .subtype = "reverse_end"},
        AddMarking{.type = "barline", .anchor = onset(1), .subtype = "double_heavy"}, SetRepeatBarlines{MeasureIndex{1}, true, true, 3},
        AddMarking{.type = "barline",
                   .anchor = MeasureIndex{1},
                   .subtype = "double",
                   .props = make_props(Prop{"BARLINE_TYPE", Enum{"final"}}, Prop{"visible", true})}));
    REQUIRE(result, "{}", result.error().message);
    REQUIRE(!result->rejection, "{}", result->rejection->error.message);
    CHECK(!(*doc)->get(mark, {}));
    auto props = (*doc)->get(second, loia::Vec<loia::String>::of("text"));
    REQUIRE(props);
    CHECK(props->front().value == Value{loia::String("edited")});
    REQUIRE((*doc)->edit(make_batch(Remove{second})));
    CHECK((*doc)->get(mark, {}));
    auto copy = reload(**doc);
    REQUIRE(copy);
    for (auto *score : {doc->get(), copy->get()}) {
        auto window = score->read_music({.measure_count = 2});
        REQUIRE(window);
        const auto &bar = window->measures[0];
        CHECK(has_mark<BarlineMark>(bar, [](const auto &m) { return m.subtype == "reverse-end"; }));
        CHECK(has_mark<BarlineMark>(bar, [](const auto &m) { return m.subtype == "double-heavy"; }));
        const auto &last = window->measures[1];
        CHECK((last.repeat_start && last.repeat_end && last.repeat_count == 3));
        auto lines = score->query(
            {.types = loia::Vec<loia::String>::of("BarLine"), .first_measure = 0, .measure_count = 1, .from_offset = Fraction{1, 1}});
        REQUIRE(lines);
        REQUIRE(lines->total == 1u);
        CHECK((lines->elements[0].offset == Fraction{1, 1}));
    }
}

TEST("Symmetry/LinkedMarkingsRespectScopeAndRollback") {
    auto doc = blank_pair();
    REQUIRE(doc);
    const auto a = onset(0);
    const auto b = onset(1);
    const auto c = onset(2);
    const auto d = onset(3);
    auto result = (*doc)->edit(
        make_batch(
            single(0, 60), single(1, 62), single(2, 64), single(3, 65), GenerateExcerpts{loia::Vec<Ref>::of(PartIndex{0})},
            AddMarking{.type = "dynamic", .anchor = a, .value = "sfz", .text = "subito", .props = make_props(Prop{"visible", false})},
            AddMarking{.type = "glissando", .start = a, .end = b, .subtype = "wavy"},
            AddMarking{.type = "trill", .start = a, .end = c, .subtype = "upprall"},
            AddMarking{.type = "tremolo", .start = c, .end = d, .subtype = "c32"},
            AddMarking{.type = "barline", .anchor = MeasureIndex{0}, .subtype = "double"}, AddMarking{"trill", a},
            AddMarking{.type = "lyric", .anchor = a, .text = "one", .verse = 0}),
        EditOptions{});
    REQUIRE(result, "{}", result.error().message);
    REQUIRE(!result->rejection, "{}", result->rejection->error.message);
    auto dynamic = a;
    dynamic.type = "dynamic";
    auto props = (*doc)->get(dynamic, loia::Vec<loia::String>::of("visible"));
    REQUIRE(props);
    CHECK(props->front().value == Value{false});
    auto selection = ScoreSel{(*doc)->outline()->excerpts[0].id};
    auto batch = make_batch(SetPitch{a, 59}, AddMarking{.type = "lyric", .anchor = a, .text = "duplicate", .verse = 0});
    batch.scope = selection;
    const auto revision = (*doc)->revision();
    auto failed = (*doc)->edit(batch, EditOptions{});
    REQUIRE((failed && failed->rejection));
    CHECK(failed->rejection->op_index == 1u);
    CHECK((*doc)->revision() == revision);
    auto copy = reload(**doc);
    REQUIRE(copy, "{}", copy.error().message);
    for (auto *score : {doc->get(), copy->get()}) {
        auto info = score->outline();
        REQUIRE((info && info->excerpts.size() == 1u));
        for (auto sel : {ScoreSel{}, ScoreSel{info->excerpts.front().id}}) {
            auto window = score->read_music({.score = sel});
            REQUIRE(window);
            const auto &bar = window->measures.front();
            const auto &chord = loia::get<ChordMusic>(bar.voices.front().events.front().body);
            CHECK(loia::get<PitchedNote>(chord.notes.front().pitch).midi == 60);
            CHECK(has_mark<LyricMark>(bar, [](const auto &m) { return m.text == "one"; }));
            CHECK(has_mark<DynamicMark>(bar, [](const auto &m) { return m.value == "sfz" && m.custom_text == "subito"; }));
            CHECK(has_mark<TremoloMark>(bar, [](const auto &m) { return m.two_chord && m.subtype == "c32"; }));
            CHECK(has_mark<BarlineMark>(bar, [](const auto &m) { return m.subtype == "double"; }));
            CHECK(has_mark<ArticulationMark>(bar, [](const auto &m) { return m.ornament && m.symbol == "ornamentTrill"; }));
            CHECK(any_of_in(window->spanners, [](const auto &line) { return line.subtype == "wavy"; }));
            CHECK(any_of_in(window->spanners, [](const auto &line) { return line.subtype == "upprall"; }));
        }
    }
}

TEST("Symmetry/RawOpsAndInvalidMarkings") {
    auto doc = blank_pair();
    REQUIRE(doc);
    auto a = onset(0);
    auto b = onset(1);
    auto c = onset(2);
    auto applied = (*doc)->edit(make_batch(single(0, 60), single(1, 60), single(2, 64), AddTie{a, b},
                                           Add{a, "Ornament", make_props(Prop{"symbol", Enum{"ornamentTurn"}})}, Add{b, "Arpeggio", {}},
                                           Add{c, "TremoloSingleChord", {}}, AddText{a.at, "rehearsal_mark", "B"}, SetDuration{c, {1, 8}},
                                           AddTuplet{onset(0, 1), onset(0, 1), 3, 2}));
    REQUIRE(applied, "{}", applied.error().message);
    REQUIRE(!applied->rejection, "{}", applied->rejection->error.message);
    const auto revision = (*doc)->revision();
    for (const auto &mark : {AddMarking{.type = "barline", .anchor = a, .subtype = "end-repeat"},
                             AddMarking{.type = "tremolo", .start = a, .end = c, .subtype = "c8"},
                             AddMarking{.type = "tremolo", .anchor = a, .subtype = "c16"},
                             AddMarking{.type = "lyric", .anchor = a, .text = "a", .melisma = Fraction{-1, 4}},
                             AddMarking{.type = "arpeggio", .anchor = a, .subtype = "other"},
                             AddMarking{.type = "ornament", .anchor = a, .symbol = "missingSym"},
                             AddMarking{.type = "fermata", .anchor = a, .props = make_props(Prop{"pitch", loia::i64(64)})},
                             AddMarking{.type = "glissando", .start = a, .end = MeasureIndex{0}},
                             AddMarking{.type = "arpeggio", .anchor = a, .props = make_props(Prop{"ARPEGGIO_TYPE", loia::i64(75)})}}) {
        CHECK(refused((*doc)->edit(make_batch(mark), EditOptions{})), "{}", mark.type);
        CHECK((*doc)->revision() == revision);
    }
    auto copy = reload(**doc);
    REQUIRE(copy, "{}", copy.error().message);
    const auto window = (*copy)->read_music({.measure_count = 2});
    REQUIRE(window);
    CHECK(window->tuplets.size() == 1u);
    auto &bar = window->measures[0];
    CHECK(has_mark<ArticulationMark>(bar, [](const auto &m) { return m.ornament && m.symbol == "ornamentTurn"; }));
    CHECK(has_mark<TremoloMark>(bar, [](const auto &m) { return m.subtype == "r8"; }));
    CHECK(has_mark<TextMark>(bar, [](const auto &m) { return m.kind == TextMark::Kind::REHEARSAL && m.text == "B"; }));
}

TEST("Symmetry/BarlineStaffAndOffsetPresenceAreIndependent") {
    auto doc = blank_pair();
    REQUIRE(doc);
    auto middle = onset(2);
    middle.at.staff = 1;
    middle.staff_explicit = true;
    auto end = onset(4);
    auto edit = (*doc)->edit(make_batch(AddPart{"violin"}, AddMarking{.type = "barline", .anchor = middle, .subtype = "dashed"},
                                        AddMarking{.type = "barline", .anchor = end, .subtype = "double-heavy"}),
                             EditOptions{});
    REQUIRE(edit, "{}", edit.error().message);
    REQUIRE(!edit->rejection, "{}", edit->rejection->error.message);
    auto copy = reload(**doc);
    REQUIRE(copy, "{}", copy.error().message);
    for (auto *score : {doc->get(), copy->get()}) {
        auto query = score->query({.types = loia::Vec<loia::String>::of("BarLine"), .measure_count = 1});
        REQUIRE(query);
        CHECK(query->total == 3u);
        auto selected = middle;
        selected.type = "barline";
        CHECK(score->get(selected, loia::Vec<loia::String>::of("BARLINE_TYPE")));
        selected.at.staff = 0;
        CHECK(!score->get(selected, {}));
        selected.offset_explicit = false;
        auto bar = score->get(selected, loia::Vec<loia::String>::of("BARLINE_TYPE"));
        REQUIRE(bar);
        CHECK(bar->front().value == Value{Enum{"double-heavy"}});
    }
}

TEST("Symmetry/GraceAnchorsCannotReplacePrincipalMarkings") {
    auto doc = open_fixture(expressive_fixture);
    REQUIRE(doc);
    const auto grace = *element_id_from_string("B_L");
    for (const auto &mark : {AddMarking{.type = "lyric", .anchor = grace, .text = "bad"}, AddMarking{"arpeggio", grace},
                             AddMarking{.type = "tremolo", .anchor = grace, .subtype = "r32"}})
        expect_refusal(**doc, make_batch(mark), ErrorCode::EDIT_REJECTED, "grace chord");
    for (const auto *type : {"Arpeggio", "TremoloSingleChord"})
        expect_refusal(**doc, make_batch(Add{grace, type, {}}), ErrorCode::EDIT_REJECTED, "grace chord");
    const auto window = (*doc)->read_music({});
    REQUIRE(window);
    CHECK(find_mark(window->measures.front(), "B_U"));
    CHECK(find_mark(window->measures.front(), "B_V"));
}

TEST("Symmetry/LyricSyllablesSurviveIndividualEditsAndBatches") {
    auto doc = blank_pair();
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(single(0, 60), single(1, 62), single(2, 64), single(3, 65)))));
    constexpr const char *names[] = {"begin", "middle", "end", "single"};
    constexpr const char *words[] = {"glo", "ri", "a", "blue"};
    for (int i = 0; i < 4; ++i) {
        REQUIRE(!refused((*doc)->edit(make_batch(AddText{onset(i).at, "lyric", words[i], LyricOptions{0, names[i]}}))));
        const auto window = (*doc)->read_music({});
        REQUIRE(window);
        CHECK(loia::get<LyricMark>(window->measures.front().markings.back().payload).syllabic == names[i]);
    }
    const auto mark = [&](int i) {
        return AddMarking{.type = "lyric", .anchor = onset(i), .text = words[i], .verse = 1, .syllabic = names[i]};
    };
    REQUIRE(!refused((*doc)->edit(make_batch(mark(0), mark(1), mark(2), mark(3)))));
    auto copy = reload(**doc);
    REQUIRE(copy);
    for (auto *score : {doc->get(), copy->get()}) {
        const auto window = score->read_music({});
        REQUIRE(window);
        const auto &marks = window->measures.front().markings;
        REQUIRE(marks.size() == 8u);
        for (int i = 0; i < 8; ++i) {
            const auto &lyric = loia::get<LyricMark>(marks[i].payload);
            CHECK(lyric.verse == i % 2);
            CHECK(lyric.text == words[i / 2]);
            CHECK(lyric.syllabic == names[i / 2]);
        }
    }
}

TEST("Symmetry/LyricStylesFillHolesAndSelectorsFollowVerseOrder") {
    auto doc = blank_pair();
    REQUIRE(doc);
    const auto a = onset(0);
    auto result = (*doc)->edit(make_batch(single(0, 60), GenerateExcerpts{loia::Vec<Ref>::of(PartIndex{0})},
                                          AddMarking{.type = "lyric", .anchor = a, .text = "last", .verse = 63},
                                          AddText{a.at, "lyrics_odd", "third", LyricOptions{2}}, AddText{a.at, "lyric", "first"},
                                          AddText{a.at, "lyrics_even", "second"}, AddText{a.at, "lyrics_odd", "fourth"}),
                               EditOptions{});
    REQUIRE((result && !result->rejection));
    const int verses[] = {0, 1, 2, 3, 63};
    const loia::StrView words[] = {"first", "second", "third", "fourth", "last"};
    for (auto selection : {ScoreSel{}, ScoreSel{(*doc)->outline()->excerpts.front().id}}) {
        auto window = (*doc)->read_music({.score = selection});
        REQUIRE(window);
        const auto &marks = window->measures.front().markings;
        REQUIRE(marks.size() == 5u);
        for (int i = 0; i < 5; ++i) {
            const auto &lyric = loia::get<LyricMark>(marks[i].payload);
            CHECK(lyric.verse == verses[i]);
            CHECK(lyric.text == words[i]);
            auto ref = marking_at("lyric");
            ref.index = i;
            auto props = (*doc)->get(ref, loia::Vec<loia::String>::of("no"));
            REQUIRE(props);
            CHECK(props->front().value == Value{loia::i64(verses[i])});
        }
    }
    auto lyric = marking_at("lyric");
    lyric.index = 0;
    for (const auto verse : {-1, 64, loia::max_value<int>()}) {
        expect_refusal(**doc, make_batch(AddText{a.at, "lyric", "bad", LyricOptions{verse}}));
        expect_refusal(**doc, make_batch(AddMarking{.type = "lyric", .anchor = a, .text = "bad", .verse = verse}));
        expect_refusal(
            **doc, make_batch(AddMarking{.type = "lyric", .anchor = a, .text = "bad", .props = make_props(Prop{"no", loia::i64(verse)})}));
        expect_refusal(**doc, make_batch(SetProperty{lyric, "no", loia::i64(verse)}));
    }
    expect_refusal(**doc, make_batch(SetProperty{lyric, "syllabic", loia::i64(4)}));
    expect_refusal(**doc, make_batch(SetProperty{lyric, "ticks_f", Fraction{-1, 4}}));
    expect_refusal(**doc, make_batch(SetProperty{lyric, "ticks_f", Fraction{1, 0}}));
}

TEST("Symmetry/LivePropertyValidationChecksEachMarkingFamily") {
    auto doc = blank_pair();
    REQUIRE(doc);
    const auto a = onset(0), b = onset(1), c = onset(2), d = onset(3);
    auto added = (*doc)->edit(make_batch(
        single(0, 60), single(1, 62), single(2, 64), single(3, 65), AddMarking{"ff", a},
        AddMarking{.type = "tremolo", .anchor = a, .subtype = "r8"}, AddMarking{.type = "tremolo", .start = c, .end = d, .subtype = "c16"},
        AddMarking{.type = "ottava", .start = a, .end = b}, AddMarking{.type = "trill", .start = a, .end = b},
        AddMarking{.type = "hairpin", .start = a, .end = b}, AddMarking{.type = "glissando", .start = a, .end = b},
        AddMarking{.type = "barline", .anchor = MeasureIndex{0}, .subtype = "double"}));
    REQUIRE(!refused(added));
    for (const auto &op :
         {SetProperty{marking_at("ottava"), "OTTAVA_TYPE", loia::i64(6)}, SetProperty{marking_at("trill"), "TRILL_TYPE", loia::i64(4)},
          SetProperty{marking_at("hairpin"), "HAIRPIN_TYPE", loia::i64(-1)}, SetProperty{marking_at("glissando"), "GLISS_TYPE", Enum{"2"}},
          SetProperty{marking_at("dynamic"), "DYNAMIC_TYPE", Enum{"unknown"}},
          SetProperty{marking_at("barline", 4), "BARLINE_TYPE", Enum{"123"}},
          SetProperty{marking_at("tremolo"), "TREMOLO_TYPE", loia::i64(7)},
          SetProperty{marking_at("tremolo", 2), "TREMOLO_TYPE", loia::i64(6)}})
        expect_refusal(**doc, make_batch(op));
    expect_refusal(**doc, make_batch(AddSpanner{"Ottava", a, b, make_props(Prop{"OTTAVA_TYPE", loia::i64(6)})}));
    expect_refusal(**doc, make_batch(AddMarking{"arpeggio", b}, SetProperty{OpRef{0, 0}, "arpeggioSpan", loia::i64(0)}));
    CHECK(!(*doc)->get(marking_at("arpeggio", 1), {}));
    REQUIRE(!refused((*doc)->edit(make_batch(SetProperty{marking_at("tremolo", 2), "TREMOLO_TYPE", loia::i64(7)}))));
}

TEST("Symmetry/MarkingPropsCannotRedirectLinkedEndpointsOrRepeatProperties") {
    auto doc = blank_pair();
    REQUIRE(doc);
    const auto a = onset(0), b = onset(1);
    REQUIRE(!refused((*doc)->edit(make_batch(single(0, 60), single(1, 62), GenerateExcerpts{loia::Vec<Ref>::of(PartIndex{0})}))));
    for (const auto *name : {"voice", "track", "TRACK"}) {
        const auto props = make_props(Prop{name, loia::i64(1)});
        for (const auto *type : {"Articulation", "Ornament", "Arpeggio", "TremoloSingleChord"})
            expect_refusal(**doc, make_batch(Add{a, type, props}), ErrorCode::INVALID_ARGUMENT, "selector");
        for (const auto &op :
             {AddMarking{.type = "mf", .anchor = a, .props = props}, AddMarking{.type = "hairpin", .start = a, .end = b, .props = props},
              AddMarking{.type = "tremolo", .start = a, .end = b, .subtype = "c8", .props = props}})
            expect_refusal(**doc, make_batch(op), ErrorCode::INVALID_ARGUMENT, "selector");
    }
    expect_refusal(**doc,
                   make_batch(AddMarking{.type = "barline",
                                         .anchor = MeasureIndex{0},
                                         .props = make_props(Prop{"BARLINE_TYPE", Enum{"double"}}, Prop{"BARLINE_TYPE", Enum{"normal"}})}),
                   ErrorCode::INVALID_ARGUMENT, "duplicate");
    expect_refusal(**doc, make_batch(Add{a, "Arpeggio", make_props(Prop{"visible", true}, Prop{"visible", false})}),
                   ErrorCode::INVALID_ARGUMENT, "duplicate");
}

TEST("Symmetry/TextEditsKeepBareAmpersandsAndRichText") {
    auto doc = blank_pair();
    REQUIRE(doc);
    constexpr auto symbol = "<sym>metNoteQuarterUp</sym> = 102";
    auto added =
        (*doc)->edit(make_batch(AddText{onset(0).at, "staff", "A & B"}, AddText{onset(0, 1).at, "staff", symbol, loia::nullopt, true},
                                AddMarking{.type = "lyric", .anchor = onset(0), .text = "A & B"}));
    REQUIRE(!refused(added));
    const auto check = [&](const Ref &target, loia::StrView expected) {
        const auto props = (*doc)->get(target, loia::Vec<loia::String>::of("text"));
        REQUIRE(props);
        CHECK(loia::get<loia::String>(props->front().value) == expected);
    };
    const auto first = marking_at("staff_text"), second = marking_at("staff_text", 0, 1);
    check(first, "A &amp; B");
    check(second, symbol);
    check(marking_at("lyric"), "A &amp; B");
    REQUIRE(!refused((*doc)->edit(
        make_batch(SetProperty{first, "text", loia::String(symbol)}, SetProperty{second, "text", loia::String("A &amp; B")}))));
    check(first, symbol);
    check(second, "A &amp; B");
    expect_refusal(**doc, make_batch(SetProperty{second, "text", loia::String("A & B")}), ErrorCode::INVALID_ARGUMENT, "XML");
    expect_refusal(**doc, make_batch(SetProperty{second, "text", loia::String("1 < 2")}), ErrorCode::INVALID_ARGUMENT, "XML");
    expect_refusal(**doc, make_batch(SetProperty{second, "text", loia::String("<b>unclosed")}), ErrorCode::INVALID_ARGUMENT, "XML");
    expect_refusal(**doc, make_batch(AddText{onset(0).at, "staff", "A & B", loia::nullopt, true}), ErrorCode::INVALID_ARGUMENT, "XML");
}

TEST("Symmetry/RichTextAndCustomHarmonyRoundTripAmpersands") {
    auto doc = blank_pair();
    REQUIRE(doc);
    const auto edited = (*doc)->edit(
        make_batch(single(0, 60), single(1, 62), AddText{onset(0).at, "staff", "A & B &apos; &#65; &#x41;"},
                   AddMarking{.type = "harmony", .anchor = onset(0), .text = "R&B"},
                   AddSpanner{"TextLine", onset(0), onset(1),
                              make_props(Prop{"beginText", loia::String("slow &amp; clear")},
                                         Prop{"continueText", loia::String("A &amp; B")}, Prop{"endText", loia::String("C &amp; D")})}));
    REQUIRE(!refused(edited));
    const auto verify = [](Document &score, bool native) {
        const auto window = score.read_music({});
        REQUIRE(window);
        const auto &bar = window->measures.front();
        CHECK(has_mark<TextMark>(bar, [](const auto &m) { return m.text == "A & B &apos; &#65; &#x41;"; }));
        CHECK(has_mark<HarmonyMark>(bar, [](const auto &m) { return m.text == "R&B"; }));
        REQUIRE((window->spanners.size() == 1u && window->spanners.front().detail));
        const auto &line = *window->spanners.front().detail;
        CHECK(line.begin_text == "slow & clear");
        if (native) {
            CHECK(line.continue_text == "A & B");
            CHECK(line.end_text == "C & D");
        }
    };
    verify(**doc, true);
    REQUIRE(!refused((*doc)->edit(make_batch(SetProperty{marking_at("harmony"), "text", loia::String("R&amp;B")},
                                             SetProperty{marking_at("text_line"), "beginText", loia::String("slow &amp; clear")}))));
    expect_refusal(**doc, make_batch(SetProperty{marking_at("harmony"), "text", loia::String("R&B")}), ErrorCode::INVALID_ARGUMENT, "XML");
    expect_refusal(**doc, make_batch(SetProperty{marking_at("text_line"), "beginText", loia::String("slow & clear")}),
                   ErrorCode::INVALID_ARGUMENT, "XML");
    for (const auto &options :
         loia::Array{ExportOptions{.format = Format::MSCX}, ExportOptions{.format = Format::MSCX, .native_version = "4.70"},
                     ExportOptions{.format = Format::MUSIC_XML}}) {
        INFO("{}", to_string(options.format));
        const auto bytes = (*doc)->export_score(options);
        REQUIRE(bytes, "{}", bytes.error().message);
        auto copy = test::core_env().engine->open(*bytes, {.format = options.format});
        REQUIRE(copy, "{}", copy.error().message);
        verify(**copy, options.format == Format::MSCX);
    }
}

TEST("Symmetry/MidBarHarmonyKeepsTheWholeNoteAndRoundTrips") {
    auto doc = blank_pair();
    REQUIRE(doc);
    const auto edit = (*doc)->edit(make_batch(EnterNotes{onset(0).at, {1, 1}, loia::Vec<Pitch>::of(Pitch{60})},
                                              AddMarking{.type = "harmony", .anchor = onset(2), .text = "G7"}));
    REQUIRE(!refused(edit));
    CHECK(edit->diagnostics.empty());
    const auto verify = [](Document &score) {
        const auto window = score.read_music({});
        REQUIRE(window);
        const auto &bar = window->measures.front();
        REQUIRE(bar.voices.front().events.size() == 1u);
        CHECK((bar.voices.front().events.front().written_duration == Fraction{1, 1}));
        REQUIRE(bar.markings.size() == 1u);
        CHECK((bar.markings.front().offset == Fraction{1, 2}));
        CHECK(has_mark<HarmonyMark>(bar, [](const auto &m) { return m.text == "G7"; }));
    };
    verify(**doc);
    const auto pdf = (*doc)->render({.format = RenderFormat::PDF});
    REQUIRE((pdf && !pdf->document.empty()));
    const auto png = (*doc)->render({.format = RenderFormat::PNG, .dpi = 72});
    REQUIRE((png && !png->pages.empty() && !png->pages.front().empty()));
    for (const auto &options :
         loia::Array{ExportOptions{.format = Format::MSCX}, ExportOptions{.format = Format::MSCX, .native_version = "4.70"},
                     ExportOptions{.format = Format::MUSIC_XML}}) {
        const auto bytes = (*doc)->export_score(options);
        REQUIRE(bytes, "{}", bytes.error().message);
        auto copy = test::core_env().engine->open(*bytes, {.format = options.format});
        REQUIRE(copy, "{}", copy.error().message);
        verify(**copy);
    }
}

TEST("Symmetry/HarmonyDiagnosticsPermitCustomTextAndDuplicates") {
    auto doc = blank_pair();
    REQUIRE(doc);
    auto typo = (*doc)->edit(make_batch(AddMarking{.type = "harmony", .anchor = onset(0), .text = "Xyz#qq"}));
    REQUIRE(!refused(typo));
    REQUIRE(typo->diagnostics.size() == 1u);
    CHECK(typo->diagnostics.front().message.contains("Xyz#qq"));
    auto duplicate = (*doc)->edit(make_batch(AddMarking{.type = "harmony", .anchor = onset(0), .text = "C"}));
    REQUIRE(!refused(duplicate));
    REQUIRE(duplicate->diagnostics.size() == 1u);
    CHECK(duplicate->diagnostics.front().message.contains("Duplicate harmony"));
    CHECK((*doc)->read_music({})->measures.front().markings.size() == 2u);
}

TEST("Symmetry/RemovingSegmentTextDoesNotConsumeAReplacementSlot") {
    auto doc = blank_pair();
    REQUIRE(doc);
    auto tempo = (*doc)->edit(make_batch(AddText{onset(0).at, "tempo", "Allegro"}));
    REQUIRE(!refused(tempo));
    const auto id = *tempo->ops.front().created.front();
    auto edit = (*doc)->edit(make_batch(Remove{id}, single(0, 60)));
    REQUIRE(!refused(edit));
    CHECK(loia::contains(edit->removed.as_span(), id));
    CHECK(!loia::contains(edit->replaced.as_span(), id));
    const auto missing = (*doc)->get(marking_at("tempo"), {});
    REQUIRE(!missing);
    CHECK(missing.error().message.contains("index 0"));
}

TEST("Symmetry/SelectorScopeAndOccurrenceMatchReadMusic") {
    auto doc = open_fixture(expressive_fixture);
    REQUIRE(doc);
    for (const auto *type : {"system_text", "rehearsal_mark", "tempo"}) {
        auto ref = marking_at(type);
        ref.at.staff = 1;
        ref.at.voice = 2;
        ref.voice_explicit = true;
        CHECK((*doc)->get(ref, {}), "{}", type);
    }
    for (const auto *type : {"staff_text", "fermata", "expression", "harmony", "dynamic"}) {
        auto ref = marking_at(type);
        ref.at.voice = 3;
        ref.index = 0;
        CHECK((*doc)->get(ref, {}), "{}", type);
        ref.voice_explicit = true;
        CHECK(!(*doc)->get(ref, {}), "{}", type);
    }
    const auto window = (*doc)->read_music({});
    REQUIRE(window);
    int index = 0;
    for (const auto &row : window->measures.front().markings) {
        if (row.offset != Fraction{} || row.staff > 0 || !loia::holds_alternative<TextMark>(row.payload)) continue;
        auto ref = marking_at("text");
        ref.index = index++;
        REQUIRE(row.id);
        const auto by_index = (*doc)->get(ref, loia::Vec<loia::String>::of("text"));
        const auto by_id = (*doc)->get(*row.id, loia::Vec<loia::String>::of("text"));
        REQUIRE((by_index && by_id));
        CHECK(by_index->front().value == by_id->front().value);
    }
    CHECK(index == 4);
    auto chord = blank_pair();
    REQUIRE(chord);
    auto a = onset(0);
    REQUIRE(!refused((*chord)->edit(make_batch(single(0, 60), AddMarking{"mordent", a}, AddMarking{"accent", a},
                                               AddMarking{.type = "staff_text", .anchor = a, .text = "z"},
                                               AddMarking{.type = "staff_text", .anchor = a, .text = "a"}))));
    REQUIRE(!refused((*chord)->edit(make_batch(Remove{marking_at("articulation")}))));
    CHECK((*chord)->get(marking_at("ornament"), {}));
    CHECK(!(*chord)->get(marking_at("articulation"), {}));
    const auto ordered = (*chord)->read_music({});
    REQUIRE(ordered);
    index = 0;
    for (const auto &row : ordered->measures.front().markings) {
        const auto *text = loia::get_if<TextMark>(&row.payload);
        if (!text) continue;
        auto ref = marking_at("staff_text");
        ref.index = index++;
        auto by_index = (*chord)->get(ref, loia::Vec<loia::String>::of("text"));
        REQUIRE(by_index);
        CHECK(by_index->front().value == Value{text->text});
    }
    CHECK(index == 2);
}

TEST("Symmetry/MarkingFieldsAreCheckedBeforeMutation") {
    auto doc = blank_pair();
    REQUIRE(doc);
    const auto a = onset(0), b = onset(1);
    REQUIRE(!refused((*doc)->edit(make_batch(single(0, 60), single(1, 62), AddMarking{.type = "clef", .anchor = b, .clef = "F"}))));
    const auto window = (*doc)->read_music({});
    REQUIRE(window);
    CHECK(has_mark<ClefMark>(window->measures.front(), [](const auto &mark) { return mark.clef == "F"; }));

    struct BadMark {
        AddMarking mark;
        loia::StrView field;
    };

    const BadMark cases[] = {{{.type = "mf", .anchor = a, .value = "pp"}, "value"},
                             {{.type = "staccato", .anchor = a, .symbol = "accent"}, "symbol"},
                             {{.type = "crescendo", .start = a, .end = b, .subtype = "crescendo"}, "subtype"},
                             {{.type = "rehearsal_mark", .anchor = a, .kind = "staff_text", .text = "A"}, "kind"},
                             {{.type = "clef", .anchor = a, .value = "F", .clef = "F"}, "clef"},
                             {{.type = "clef", .anchor = a, .value = "F", .subtype = "G"}, "subtype"},
                             {{.type = "ornament", .anchor = a, .symbol = "turn", .ornament = false}, "ornament"},
                             {{.type = "articulation", .anchor = a, .symbol = "accent", .text = "bad"}, "text"},
                             {{.type = "fermata", .anchor = a, .ornament = false}, "ornament"},
                             {{.type = "barline", .anchor = a, .value = "double"}, "value"},
                             {{.type = "hairpin", .start = a, .end = b, .value = "crescendo"}, "value"},
                             {{.type = "slur", .start = a, .end = b, .subtype = "bad"}, "subtype"},
                             {{.type = "pedal", .start = a, .end = b, .text = "bad"}, "text"},
                             {{.type = "text_line", .anchor = a, .start = a, .end = b}, "anchor"},
                             {{.type = "ottava", .start = a, .end = b, .clef = "F"}, "clef"},
                             {{.type = "trill", .start = a, .end = b, .verse = 0}, "verse"},
                             {{.type = "glissando", .start = a, .end = b, .melisma = Fraction{1, 4}}, "melisma"},
                             {{.type = "harmony", .anchor = a, .kind = "expression", .text = "C"}, "kind"},
                             {{.type = "text", .anchor = a, .text = "A", .syllabic = "end"}, "syllabic"},
                             {{.type = "lyric", .anchor = a, .start = b, .text = "A"}, "start"},
                             {{.type = "dynamic", .anchor = a, .end = b, .value = "p"}, "end"},
                             {{.type = "arpeggio", .anchor = a, .symbol = "accent"}, "symbol"},
                             {{.type = "tremolo", .anchor = a, .start = a, .end = b, .subtype = "c8"}, "anchor"},
                             {{.type = "tremolo", .anchor = a, .start = a, .subtype = "r8"}, "start"}};
    for (const auto &entry : cases) expect_refusal(**doc, make_batch(entry.mark), ErrorCode::INVALID_ARGUMENT, entry.field);
}

} // namespace
