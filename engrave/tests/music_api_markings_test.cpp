#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.score.dom;
import engrave.test_core;
import engrave.test_music_api;

using namespace engrave;
using namespace music_api_test;

namespace {

TEST("MusicWrite/SpannerBatchSharesNormalization") {
    auto doc = blank_pair();
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(single(0, 60), single(1, 62)))));
    auto &master = read_test::master_of(**doc);
    const auto before = master.normalize_tracking.stats.full_runs;
    Batch batch;
    for (int i = 0; i < 24; ++i) batch.ops.push_back(AddSpanner{"HairPin", onset(0), onset(1), {}});
    const auto result = (*doc)->edit(batch);
    REQUIRE(!refused(result));
    CHECK(master.spanner_map().size() == 24u);
    CHECK(master.normalize_tracking.stats.full_runs - before <= 2u);
}

TEST("MusicWrite/LinkedPhraseMarksAndLiveSpanners") {
    auto doc = blank_pair();
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(GenerateExcerpts{loia::Vec<Ref>::of(PartIndex{0})}))));
    const auto outline = (*doc)->outline();
    REQUIRE(outline);
    const auto lane = lane_of(outline->measures.front().id, {}, note_ev({1, 4}, c4), note_ev({1, 4}, e4));
    auto mark = add_mark(DynamicMark{"p"}, onset(0));
    mark.start = Ref{OpRef{0, 0}};
    const auto edit = (*doc)->edit(
        make_batch(WritePhrase{{.lanes = loia::Vec<PhraseLane>::of(lane)}}, mark, AddSpanner{"Slur", OpRef{0, 0}, onset(1), {}},
                   SetProperty{OpRef{2, 0}, "color", Color{255, 0, 0}}, AddSpannerToBarEnd{"HairPin", OpRef{0, 0}, {MeasureIndex{0}}, {}},
                   SetProperty{OpRef{1, 0}, "color", Color{0, 255, 0}}));
    REQUIRE(!refused(edit));
    REQUIRE(edit->applied == 6u);
    for (const auto &scope : loia::Array{ScoreSel{}, ScoreSel{outline->excerpts.front().id}}) {
        const auto music = (*doc)->read_music({.score = scope});
        REQUIRE(music);
        CHECK(music->spanners.size() == 2u);
        CHECK(has_mark<DynamicMark>(music->measures.front(), [](const auto &dynamic) { return dynamic.value == "p"; }));
    }
}

TEST("MusicWrite/LivePhraseMeasureAfterInsertion") {
    for (const auto &ref : loia::Array{Ref{MeasureIndex{0}}, Ref{OpRef{0}}, Ref{MeasureIndex{4}}}) {
        auto doc = blank_pair();
        REQUIRE(doc);
        const auto original = (*doc)->outline()->measures.front().id;
        const bool append = loia::holds_alternative<MeasureIndex>(ref) && loia::get<MeasureIndex>(ref).index == 4;
        auto lane = lane_of(original, {}, note_ev({1, 4}, c4));
        lane.start_measure = ref;
        const auto insert = append ? InsertMeasures{.count = 28} : InsertMeasures{Ref{MeasureIndex{0}}, 1};
        auto edit = (*doc)->edit(make_batch(insert, WritePhrase{{.lanes = loia::Vec<PhraseLane>::of(lane)}}));
        REQUIRE(!refused(edit));
        auto &master = read_test::master_of(**doc);
        auto *bar = master.cr_measure(append ? 4 : 0);
        REQUIRE(bar);
        CHECK(from_engine(bar->eid()) != original);
        CHECK(bar->find_chord_rest(bar->tick(), 0)->is_chord());
        CHECK(master.cr_measure(append ? 0 : 1)->is_full_measure_rest());
    }
}

TEST("MusicWrite/LyricLaneWordsAndCommonVerse") {
    auto doc = blank_pair();
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(single(0, 60), single(1, 62), single(2, 64), single(3, 65), single(0, 67, 1), single(1, 69, 1),
                                             single(2, 71, 1), single(3, 72, 1), AddText{onset(2).at, "lyric", "existing"}))));
    auto edit = (*doc)->edit(make_batch(AddLyrics{.at = onset(0), .text = "Twin-kle  beau-ti-ful\nstar__"}));
    REQUIRE(!refused(edit));
    CHECK(edit->ops[0].created.size() == 6u);
    const auto verify = [](Document &document) {
        auto window = document.read_music({.measure_count = 2});
        REQUIRE(window);
        const char *words[] = {"Twin", "kle", "beau", "ti", "ful", "star"};
        const char *types[] = {"begin", "end", "begin", "middle", "end", "single"};
        int i = 0;
        for (const auto &bar : window->measures) {
            for (const auto &mark : bar.markings) {
                auto *lyric = loia::get_if<LyricMark>(&mark.body);
                if (!lyric || lyric->verse == 0) continue;
                REQUIRE(i < 6);
                CHECK(lyric->verse == 1);
                CHECK(lyric->text == words[i]);
                CHECK(lyric->syllabic == types[i]);
                if (i == 5) CHECK((lyric->melisma_ticks == Fraction{1, 2}));
                ++i;
            }
        }
        CHECK(i == 6);
    };
    verify(**doc);
    auto saved = reload(**doc);
    REQUIRE(saved);
    verify(**saved);
}

TEST("MusicWrite/LyricLaneSkipsRestsAndTiesAcrossBars") {
    auto doc = blank_pair();
    REQUIRE(doc);
    const EnterNotes tied{onset(3).at, {1, 2}, loia::Vec<Pitch>::of(Pitch{62})};
    auto result = (*doc)->edit(make_batch(single(1, 60), tied, single(2, 64, 1), single(3, 65, 1), AddLyrics{onset(0), 2, "Ah _ _ end"}));
    REQUIRE(!refused(result));
    auto &master = read_test::master_of(**doc);
    const auto *first = chord_at(master, {1, 4}, 0);
    REQUIRE((first && first->lyrics().size() == 1u));
    CHECK(first->lyrics().front()->ticks() == engrave::score::Fraction(5, 4));
    CHECK(chord_at(master, {1, 1}, 0)->lyrics().empty());
    CHECK(chord_at(master, {7, 4}, 0)->lyrics().front()->plain_text() == "end");
    const auto rev = (*doc)->revision();
    const auto failed = (*doc)->edit(make_batch(AddLyrics{.at = onset(0), .text = "one two three four five"}), {.mode = EditMode::Prefix});
    REQUIRE((failed && failed->rejection));
    CHECK((*doc)->revision() == rev);
    CHECK(first->lyrics().size() == 1u);
    auto rollback = (*doc)->edit(make_batch(single(0, 58), AddLyrics{.at = onset(3, 1), .text = "too_"}));
    REQUIRE((rollback && rollback->rejection));
    CHECK(rollback->applied == 0u);
    CHECK((*doc)->revision() == rev);
    CHECK(master.find_cr({0, 1}, 0)->is_rest());
}

TEST("MusicWrite/LyricLaneExplicitVerseOverwritesOccupiedVerse") {
    auto doc = blank_pair();
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(single(0, 60), single(1, 62), single(2, 64), single(3, 65),
                                             AddLyrics{onset(0), 0, "la-di da dum"}, AddLyrics{onset(0), 1, "keep verse two here"}))));
    auto overwrite = (*doc)->edit(make_batch(AddLyrics{onset(0), 0, "new words here now"}));
    REQUIRE(!refused(overwrite));
    const auto verify = [](Document &document) {
        auto window = document.read_music({.measure_count = 1});
        REQUIRE(window);
        const char *v0[] = {"new", "words", "here", "now"};
        const char *v1[] = {"keep", "verse", "two", "here"};
        int i0 = 0;
        int i1 = 0;
        for (const auto &mark : window->measures.front().markings) {
            const auto *lyric = loia::get_if<LyricMark>(&mark.body);
            if (!lyric) continue;
            if (lyric->verse == 0) {
                REQUIRE(i0 < 4);
                CHECK(lyric->text == v0[i0++]);
                CHECK(lyric->syllabic == "single");
            } else if (lyric->verse == 1) {
                REQUIRE(i1 < 4);
                CHECK(lyric->text == v1[i1++]);
            }
        }
        CHECK(i0 == 4);
        CHECK(i1 == 4);
    };
    verify(**doc);
    auto copy = reload(**doc);
    REQUIRE(copy);
    verify(**copy);
}

TEST("MusicWrite/ScoreInfoCreatesAndUpdatesPlainHeader") {
    auto doc = blank_pair();
    REQUIRE(doc);
    auto &master = read_test::master_of(**doc);
    REQUIRE(!master.first()->is_v_box());
    REQUIRE(!refused((*doc)->edit(make_batch(SetScoreInfo{"Original", "副题", "A & B", "L <P>", "© 2026"}))));
    REQUIRE(master.first()->is_v_box());
    auto *title = master.get_text(engrave::score::TextStyleType::TITLE);
    REQUIRE(title);
    const auto revision = (*doc)->revision();
    REQUIRE(!refused((*doc)->edit(make_batch(SetScoreInfo{.title = "A & B <Live>"}))));
    CHECK((*doc)->revision() == revision + 1);
    CHECK(master.get_text(engrave::score::TextStyleType::TITLE) == title);
    auto saved = reload(**doc);
    REQUIRE(saved);
    for (auto *score : {&master, &read_test::master_of(**saved)}) {
        using enum engrave::score::TextStyleType;
        CHECK(score->get_text(TITLE)->plain_text() == "A & B <Live>");
        CHECK(score->get_text(SUBTITLE)->plain_text() == "副题");
        CHECK(score->get_text(COMPOSER)->plain_text() == "A & B");
        CHECK(score->get_text(LYRICIST)->plain_text() == "L <P>");
        CHECK(score->get_text(COPYRIGHT)->plain_text() == "© 2026");
    }
}

TEST("MusicWrite/CreateScoreWithPartsMeterKeyTempoAndHeader") {
    auto doc = test::core_env().engine->create_document({.title = "Work",
                                                         .parts = loia::Vec<loia::String>::of("violin", "violoncello"),
                                                         .key = -2,
                                                         .meter = Fraction{3, 4},
                                                         .tempo = 96,
                                                         .measures = 7});
    REQUIRE(doc, "{}", doc.error().message);
    CHECK((*doc)->revision() == 1u);
    REQUIRE(!refused((*doc)->edit(make_batch(SetScoreInfo{.title = "A & B <Live>"}))));
    auto info = (*doc)->outline();
    REQUIRE(info);
    CHECK(info->title == "A & B <Live>");
    REQUIRE(info->parts.size() == 2u);
    CHECK(info->parts[0].instrument_id == "violin");
    CHECK(info->parts[1].instrument_id == "violoncello");
    CHECK(info->timesig == "3/4");
    CHECK(info->key == -2);
    CHECK(info->measure_count == 7);
    CHECK(any_of_in(info->signatures, [](const auto &s) { return s.type == "Tempo" && s.bpm == 96; }));
    for (const auto &bar : info->measures) CHECK((bar.duration == Fraction{3, 4}));
    auto saved = reload(**doc);
    REQUIRE(saved);
    const auto reopened = (*saved)->outline();
    REQUIRE(reopened);
    CHECK(reopened->title == info->title);
    CHECK(reopened->parts.size() == info->parts.size());
    CHECK(reopened->measure_count == info->measure_count);
    CHECK(reopened->timesig == info->timesig);
    CHECK(reopened->key == info->key);
    CHECK(any_of_in(reopened->signatures, [](const auto &s) { return s.type == "Tempo" && s.bpm == 96; }));
}

TEST("MusicWrite/TempoVisualProperties") {
    auto doc = blank_pair();
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(GenerateExcerpts{loia::Vec<Ref>::of(PartIndex{0})}))));
    SetTempo tempo{.at = onset(0).at,
                   .bpm = 84,
                   .props = make_props(Prop{"color", Color{20, 30, 40}}, Prop{"placement", Enum{"below"}}, Prop{"offset", Point{1.0, 2.0}},
                                       Prop{"visible", false})};
    auto edit = (*doc)->edit(make_batch(tempo));
    REQUIRE(!refused(edit));
    REQUIRE(edit->ops.size() == 1u);
    auto props = (*doc)->get(*edit->ops[0].created.front(), loia::Vec<loia::String>::of("color", "placement", "offset", "visible"));
    REQUIRE((props && props->size() == 4u));
    CHECK((*props)[3].value == Value{false});
    auto &master = read_test::master_of(**doc);
    REQUIRE(master.excerpts().size() == 1u);
    auto *excerpt = master.excerpts().front()->excerpt_score();
    auto *rest = excerpt->first_measure()->find_chord_rest({0, 1}, 0);
    REQUIRE(rest);
    bool found_tempo = false;
    for (auto *annotation : rest->segment()->annotations()) {
        if (!annotation->is_tempo_text()) continue;
        CHECK(!annotation->visible());
        found_tempo = true;
    }
    CHECK(found_tempo);
    CHECK(((*props)[0].value == Value{Color{20, 30, 40}}));
    CHECK((*props)[1].value == Value{Enum{"below"}});
    CHECK(((*props)[2].value == Value{Point{1.0, 2.0}}));
    tempo.props = make_props(Prop{"visible", 3.0});
    expect_refusal(**doc, make_batch(tempo));
    tempo.props = make_props(Prop{"visible", false}, Prop{"visible", true});
    expect_refusal(**doc, make_batch(tempo));
    tempo.props = make_props(Prop{"tempo", 3.0});
    expect_refusal(**doc, make_batch(tempo));
}

TEST("MusicWrite/TempoAcceptsRefAndCheckpointsList") {
    auto doc = blank_pair();
    REQUIRE(doc);
    CHECK((*doc)->checkpoints().empty());
    REQUIRE((*doc)->checkpoint("first"));
    REQUIRE((*doc)->checkpoint("second"));
    REQUIRE((*doc)->checkpoint("first"));
    CHECK((*doc)->checkpoints() == loia::Vec<loia::String>::of("first", "second"));
    REQUIRE((*doc)->drop_checkpoint("first"));
    CHECK((*doc)->checkpoints() == loia::Vec<loia::String>::of("second"));

    auto written = (*doc)->edit(make_batch(single(0, 60), SetTempo{.at = OpRef{0, 0}, .bpm = 104.0}));
    REQUIRE(!refused(written));
    REQUIRE(written->ops.size() == 2u);
    REQUIRE(!written->ops[1].created.empty());
    const auto elem_edit = (*doc)->edit(make_batch(SetTempo{.at = onset(1), .bpm = 92.0}));
    REQUIRE(!refused(elem_edit));
    const auto outline = (*doc)->outline();
    REQUIRE(outline);
    int tempo_count = 0;
    for (const auto &sig : outline->signatures) {
        if (sig.type == "Tempo") ++tempo_count;
    }
    CHECK(tempo_count == 2);
}

TEST("MusicWrite/ShrinkProtectsHarmonyOnOtherwiseEmptySegment") {
    auto doc = blank_pair();
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(add_mark(HarmonyMark{"F7"}, onset(2))))));
    for (const int quarter : {1, 2}) expect_refusal(**doc, make_batch(SetPickup{{quarter, 4}}), ErrorCode::EDIT_REJECTED, "annotation");
    REQUIRE(!refused((*doc)->edit(make_batch(SetPickup{{3, 4}}))));
}

TEST("MusicWrite/InvalidHarmonyInPrefixModeLeavesNoSegment") {
    auto doc = blank_pair();
    REQUIRE(doc);
    const auto before = (*doc)->revision();
    const auto result = (*doc)->edit(make_batch(rich(add_mark(HarmonyMark{"<b></b>"}, onset(2)))), {.mode = EditMode::Prefix});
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
    REQUIRE(!refused(
        (*doc)->edit(make_batch(add_mark(LyricMark{.text = "ah", .syllabic = "single", .melisma_ticks = Fraction{1, 12}}, onset(0))))));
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
    auto result = (*doc)->edit(
        make_batch(single(0, 60), single(1, 62), single(2, 64), single(3, 65), add_mark(DynamicMark{"mf"}, a),
                   add_mark(DynamicMark{"sotto voce"}, b), add_mark(ArticulationMark{"staccato"}, a),
                   add_mark(ArticulationMark{"mordent", true}, a), add_mark(ArticulationMark{"trill", true}, b),
                   add_mark(ArticulationMark{"Slap"}, c), add_mark(FermataMark{}, c), add_mark(HarmonyMark{"Cm7"}, a),
                   add_mark(TextMark{TextMark::Kind::EXPRESSION, "dolce"}, b), add_mark(TextMark{TextMark::Kind::STAFF, "solo"}, c),
                   add_mark(TextMark{TextMark::Kind::SYSTEM, "tutti"}, c), add_mark(TextMark{TextMark::Kind::REHEARSAL, "A"}, a),
                   add_mark(LyricMark{.verse = 1, .text = "hel", .syllabic = "begin", .melisma_ticks = Fraction{1, 4}}, a),
                   AddText{b.at, "lyric", "lo", LyricOptions{1, "end"}}, add_mark(ArpeggioMark{"up_straight"}, a),
                   add_mark(TremoloMark{"r16"}, b), add_mark(TremoloMark{"c16"}, c, d), add_mark(ClefMark{"F"}, b)));
    REQUIRE(result, "{}", result.error().message);
    REQUIRE(!result->rejection, "{}", result->rejection->error.message);
    CHECK(refused((*doc)->edit(make_batch(AddText{a.at, "lyric", "duplicate", LyricOptions{1}}))));
    CHECK(refused((*doc)->edit(make_batch(add_mark(ArpeggioMark{}, a)))));
    CHECK(refused((*doc)->edit(make_batch(add_mark(TremoloMark{"r8"}, d)))));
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
        CHECK(any_of_in(bar.markings,
                        [](const Mark &row) { return row.body == MarkBody{TremoloMark{"c16", true}} && row.end && row.end->event; }));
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
        single(0, 60), single(1, 62), add_mark(TextMark{TextMark::Kind::STAFF, "first"}, a),
        add_mark(TextMark{TextMark::Kind::STAFF, "second"}, a), SetProperty{second, "text", loia::String("edited")},
        ResetProperty{second, "visible"}, add_mark(BarlineMark{"reverse_end"}, MeasureIndex{0}),
        add_mark(BarlineMark{"double_heavy"}, onset(1)), SetRepeatBarlines{MeasureIndex{1}, true, true, 3},
        add_mark(BarlineMark{"double"}, MeasureIndex{1}, {}, make_props(Prop{"BARLINE_TYPE", Enum{"final"}}, Prop{"visible", true}))));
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
    auto result = (*doc)->edit(make_batch(single(0, 60), single(1, 62), single(2, 64), single(3, 65),
                                          GenerateExcerpts{loia::Vec<Ref>::of(PartIndex{0})},
                                          add_mark(DynamicMark{"sfz", "subito"}, a, {}, make_props(Prop{"visible", false})),
                                          add_mark(GlissandoMark{"wavy"}, a, b), add_mark(TrillMark{"upprall"}, a, c),
                                          add_mark(TremoloMark{"c32"}, c, d), add_mark(BarlineMark{"double"}, MeasureIndex{0}),
                                          add_mark(ArticulationMark{"trill", true}, a), add_mark(LyricMark{.verse = 0, .text = "one"}, a)),
                               EditOptions{});
    REQUIRE(result, "{}", result.error().message);
    REQUIRE(!result->rejection, "{}", result->rejection->error.message);
    auto dynamic = a;
    dynamic.type = "dynamic";
    auto props = (*doc)->get(dynamic, loia::Vec<loia::String>::of("visible"));
    REQUIRE(props);
    CHECK(props->front().value == Value{false});
    auto selection = ScoreSel{(*doc)->outline()->excerpts[0].id};
    auto batch = make_batch(SetPitch{a, 59}, add_mark(LyricMark{.verse = 0, .text = "duplicate"}, a));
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
            CHECK(any_of_in(window->spanners, [](const auto &line) { return line_subtype(line) == "wavy"; }));
            CHECK(any_of_in(window->spanners, [](const auto &line) { return line_subtype(line) == "upprall"; }));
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
    for (const auto &mark :
         {add_mark(BarlineMark{"end-repeat"}, a), add_mark(TremoloMark{"c8"}, a, c), add_mark(TremoloMark{"c16"}, a),
          add_mark(LyricMark{.text = "a", .melisma_ticks = Fraction{-1, 4}}, a), add_mark(ArpeggioMark{"other"}, a),
          add_mark(ArticulationMark{"missingSym", true}, a), add_mark(FermataMark{}, a, {}, make_props(Prop{"pitch", loia::i64(64)})),
          add_mark(GlissandoMark{}, a, MeasureIndex{0}),
          add_mark(ArpeggioMark{}, a, {}, make_props(Prop{"ARPEGGIO_TYPE", loia::i64(75)}))}) {
        CHECK(refused((*doc)->edit(make_batch(mark), EditOptions{})), "{}", mark_kind(mark.mark.body).kind);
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
    auto edit = (*doc)->edit(
        make_batch(AddPart{"violin"}, add_mark(BarlineMark{"dashed"}, middle), add_mark(BarlineMark{"double-heavy"}, end)), EditOptions{});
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
    for (const auto &mark :
         {add_mark(LyricMark{.text = "bad"}, grace), add_mark(ArpeggioMark{}, grace), add_mark(TremoloMark{"r32"}, grace)})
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
        CHECK(loia::get<LyricMark>(window->measures.front().markings.back().body).syllabic == names[i]);
    }
    const auto mark = [&](int i) {
        return add_mark(LyricMark{.verse = 1, .text = loia::String(words[i]), .syllabic = loia::String(names[i])}, onset(i));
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
            const auto &lyric = loia::get<LyricMark>(marks[i].body);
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
                                          add_mark(LyricMark{.verse = 63, .text = "last"}, a),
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
            const auto &lyric = loia::get<LyricMark>(marks[i].body);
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
        expect_refusal(**doc, make_batch(add_mark(LyricMark{.verse = verse, .text = "bad"}, a)));
        expect_refusal(**doc, make_batch(add_mark(LyricMark{.text = "bad"}, a, {}, make_props(Prop{"no", loia::i64(verse)}))));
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
    auto added = (*doc)->edit(make_batch(single(0, 60), single(1, 62), single(2, 64), single(3, 65), add_mark(DynamicMark{"ff"}, a),
                                         add_mark(TremoloMark{"r8"}, a), add_mark(TremoloMark{"c16"}, c, d), add_mark(OttavaMark{}, a, b),
                                         add_mark(TrillMark{}, a, b), add_mark(HairpinMark{}, a, b), add_mark(GlissandoMark{}, a, b),
                                         add_mark(BarlineMark{"double"}, MeasureIndex{0})));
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
    expect_refusal(**doc, make_batch(add_mark(ArpeggioMark{}, b), SetProperty{OpRef{0, 0}, "arpeggioSpan", loia::i64(0)}));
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
             {add_mark(DynamicMark{"mf"}, a, {}, props), add_mark(HairpinMark{}, a, b, props), add_mark(TremoloMark{"c8"}, a, b, props)})
            expect_refusal(**doc, make_batch(op), ErrorCode::INVALID_ARGUMENT, "selector");
    }
    expect_refusal(**doc,
                   make_batch(add_mark(BarlineMark{}, MeasureIndex{0}, {},
                                       make_props(Prop{"BARLINE_TYPE", Enum{"double"}}, Prop{"BARLINE_TYPE", Enum{"normal"}}))),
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
                                add_mark(LyricMark{.text = "A & B"}, onset(0))));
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
    const auto edited = (*doc)->edit(make_batch(
        single(0, 60), single(1, 62), AddText{onset(0).at, "staff", "A & B &apos; &#65; &#x41;"}, add_mark(HarmonyMark{"R&B"}, onset(0)),
        AddSpanner{"TextLine", onset(0), onset(1),
                   make_props(Prop{"beginText", loia::String("slow &amp; clear")}, Prop{"continueText", loia::String("A &amp; B")},
                              Prop{"endText", loia::String("C &amp; D")})}));
    REQUIRE(!refused(edited));
    const auto verify = [](Document &score, bool native) {
        const auto window = score.read_music({});
        REQUIRE(window);
        const auto &bar = window->measures.front();
        CHECK(has_mark<TextMark>(bar, [](const auto &m) { return m.text == "A & B &apos; &#65; &#x41;"; }));
        CHECK(has_mark<HarmonyMark>(bar, [](const auto &m) { return m.text == "R&B"; }));
        REQUIRE((window->spanners.size() == 1u && loia::holds_alternative<TextLineMark>(window->spanners.front().body)));
        const auto &line = loia::get<TextLineMark>(window->spanners.front().body);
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
    const auto edit =
        (*doc)->edit(make_batch(EnterNotes{onset(0).at, {1, 1}, loia::Vec<Pitch>::of(Pitch{60})}, add_mark(HarmonyMark{"G7"}, onset(2))));
    REQUIRE(!refused(edit));
    CHECK(edit->diagnostics.empty());
    const auto verify = [](Document &score) {
        const auto window = score.read_music({});
        REQUIRE(window);
        const auto &bar = window->measures.front();
        REQUIRE(bar.voices.front().events.size() == 1u);
        CHECK((bar.voices.front().events.front().written_duration == Fraction{1, 1}));
        REQUIRE(bar.markings.size() == 1u);
        CHECK((bar.markings.front().start.at.offset == Fraction{1, 2}));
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
    auto typo = (*doc)->edit(make_batch(add_mark(HarmonyMark{"Xyz#qq"}, onset(0))));
    REQUIRE(!refused(typo));
    REQUIRE(typo->diagnostics.size() == 1u);
    CHECK(typo->diagnostics.front().message.contains("Xyz#qq"));
    // Default AddMark upserts singleton harmony at the same onset without stacking.
    auto replaced = (*doc)->edit(make_batch(add_mark(HarmonyMark{"C"}, onset(0))));
    REQUIRE(!refused(replaced));
    CHECK(replaced->diagnostics.empty());
    CHECK((*doc)->read_music({})->measures.front().markings.size() == 1u);
    // Explicit stack=true stacks a second harmony and reports the duplicate diagnostic.
    auto stacked_mark = add_mark(HarmonyMark{"G7"}, onset(0));
    stacked_mark.stack = true;
    auto duplicate = (*doc)->edit(make_batch(stacked_mark));
    REQUIRE(!refused(duplicate));
    REQUIRE(duplicate->diagnostics.size() == 1u);
    CHECK(duplicate->diagnostics.front().message.contains("Duplicate harmony"));
    CHECK((*doc)->read_music({})->measures.front().markings.size() == 2u);
}

TEST("Symmetry/SetTempoUpsertsAndInheritsActiveBpm") {
    auto doc = test::core_env().engine->create_document({.parts = loia::Vec<loia::String>::of("bb-clarinet", "piano"),
                                                         .key = -3,
                                                         .meter = Fraction{3, 4},
                                                         .tempo = 96.0,
                                                         .measures = 4,
                                                         .pickup = Fraction{1, 4}});
    REQUIRE(doc);
    // 1 pickup + 4 full bars = 5 physical measures, zero inherited layout breaks.
    const auto outline = (*doc)->outline();
    REQUIRE(outline);
    CHECK(outline->measures.size() == 5u);
    CHECK(outline->measures[0].pickup);
    CHECK(outline->measures[0].printed_measure == 0);
    CHECK(!outline->measures[1].pickup);
    CHECK(outline->measures[1].printed_measure == 1);

    // Upsert tempo at onset 0 replaces the initial tempo rather than duplicating it.
    auto upsert = (*doc)->edit(make_batch(SetTempo{.at = RelativePosition{MeasureIndex{0, true}}, .text = loia::String("Andante")}));
    REQUIRE(!refused(upsert));
    const auto after_upsert = (*doc)->outline();
    REQUIRE(after_upsert);
    int tempo_count = 0;
    for (const auto &sig : after_upsert->signatures) {
        if (sig.type == "Tempo") {
            ++tempo_count;
            CHECK_NEAR(sig.bpm, 96.0, 1e-4);
            CHECK(sig.text == "Andante");
        }
    }
    CHECK(tempo_count == 1);

    // Omitting bpm at printed bar 2 inherits 96 BPM instead of jumping to 120 BPM.
    auto rit = (*doc)->edit(
        make_batch(SetTempo{.at = RelativePosition{MeasureIndex{2, true}}, .text = loia::String("Ritardando"), .follow_text = true}));
    REQUIRE(!refused(rit));
    CHECK(!rit->diagnostics.empty());
    CHECK_NEAR(
        read_test::master_of(**doc).tempo_timeline(false).tempo(outline->measures[2].tick.num * 1920 / outline->measures[2].tick.den).val,
        96.0 / 60.0, 1e-4);

    // Written pitch mode shows written key (-1 = F major for Bb clarinet in concert Eb) and written notes.
    auto wrote = (*doc)->edit(make_batch(EnterNotes{RelativePosition{MeasureIndex{0, true}}, {1, 4}, loia::Vec<Pitch>::of(Pitch{67})},
                                         EnterNotes{RelativePosition{MeasureIndex{1, true}}, {1, 4}, loia::Vec<Pitch>::of(Pitch{70})},
                                         add_mark(SlurMark{}, ElementAt{.at = RelativePosition{MeasureIndex{0, true}}},
                                                  ElementAt{.at = RelativePosition{MeasureIndex{1, true}}})));
    REQUIRE(!refused(wrote));
    auto written_page = (*doc)->read_music({.first_measure = 0, .measure_count = 2}, {.pitch_mode = ReadPitchMode::WRITTEN});
    REQUIRE(written_page);
    CHECK(written_page->window.staves[0].key == -3);
    CHECK(written_page->window.staves[0].written_key == -1);
    CHECK(written_page->text.text.contains("Bar 0 (pickup, m1)"));
    CHECK(written_page->text.text.contains("Bar 1 (m2)"));
    CHECK(written_page->text.text.contains("b0(m1)@"));
    CHECK(written_page->text.text.contains("b1(m2)@"));
    CHECK(written_page->text.text.contains("key=-1"));
    CHECK(written_page->text.text.contains("C5:1/4"));
    REQUIRE(written_page->window.spanners.size() == 1u);
    CHECK(written_page->window.spanners.front().start.at.printed_measure == 0);
    REQUIRE(written_page->window.spanners.front().end);
    CHECK(written_page->window.spanners.front().end->at.printed_measure == 1);

    // Query ElementInfo exposes printed_measure alongside physical measure_index.
    auto queried = (*doc)->query({.types = loia::Vec<loia::String>::of("Measure")});
    REQUIRE(queried);
    REQUIRE(queried->elements.size() == 5u);
    CHECK(queried->elements[0].measure_index == 0);
    CHECK(queried->elements[0].printed_measure == 0);
    CHECK(queried->elements[1].measure_index == 1);
    CHECK(queried->elements[1].printed_measure == 1);
    CHECK(queried->elements[2].measure_index == 2);
    CHECK(queried->elements[2].printed_measure == 2);

    // Instrument aliases resolve cleanly and Document::styles reads styles.
    auto alias_doc = test::core_env().engine->create_document({.parts = loia::Vec<loia::String>::of("cello", "drums"), .measures = 2});
    REQUIRE(alias_doc);
    CHECK((*alias_doc)->outline()->parts.size() == 2u);
    auto style_reads = (*doc)->styles({}, loia::Vec<loia::String>::of("measureNumberInterval"));
    REQUIRE(style_reads);
    CHECK(style_reads->size() == 1u);
}

TEST("Symmetry/PedalDefaultContinueTextRendersAsPlainAscii") {
    auto doc = blank_pair();
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(single(0, 60), single(1, 62), add_mark(PedalMark{}, onset(0), MeasureIndex{0})))));
    auto page = (*doc)->read_music({.measure_count = 1}, {});
    REQUIRE(page);
    REQUIRE(page->window.spanners.size() == 1u);
    const auto *pedal = loia::get_if<PedalMark>(&page->window.spanners.front().body);
    REQUIRE(pedal);
    CHECK(pedal->begin_text == "Ped.");
    CHECK(pedal->continue_text == "(Ped.)");
    CHECK(page->text.text.contains("continue_text=\"(Ped.)\""));
    CHECK(!page->text.text.contains("\xEE"));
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
    CHECK(missing.error().reason == Reason::INDEX_OUT_OF_RANGE);
    REQUIRE(missing.error().range);
    CHECK(missing.error().range->kind == IndexRange::Kind::ELEMENT);
    CHECK(missing.error().range->index == 0);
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
        if (row.start.at.offset != Fraction{} || row.start.at.staff > 0 || !loia::holds_alternative<TextMark>(row.body)) continue;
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
    REQUIRE(!refused(
        (*chord)->edit(make_batch(single(0, 60), add_mark(ArticulationMark{"mordent", true}, a), add_mark(ArticulationMark{"accent"}, a),
                                  add_mark(TextMark{TextMark::Kind::STAFF, "z"}, a), add_mark(TextMark{TextMark::Kind::STAFF, "a"}, a)))));
    REQUIRE(!refused((*chord)->edit(make_batch(Remove{marking_at("articulation")}))));
    CHECK((*chord)->get(marking_at("ornament"), {}));
    CHECK(!(*chord)->get(marking_at("articulation"), {}));
    const auto ordered = (*chord)->read_music({});
    REQUIRE(ordered);
    index = 0;
    for (const auto &row : ordered->measures.front().markings) {
        const auto *text = loia::get_if<TextMark>(&row.body);
        if (!text) continue;
        auto ref = marking_at("staff_text");
        ref.index = index++;
        auto by_index = (*chord)->get(ref, loia::Vec<loia::String>::of("text"));
        REQUIRE(by_index);
        CHECK(by_index->front().value == Value{text->text});
    }
    CHECK(index == 2);
}

TEST("Symmetry/MarksAreCheckedBeforeMutation") {
    auto doc = blank_pair();
    REQUIRE(doc);
    const auto a = onset(0), b = onset(1);
    REQUIRE(!refused((*doc)->edit(make_batch(single(0, 60), single(1, 62), add_mark(ClefMark{"F"}, b)))));
    const auto window = (*doc)->read_music({});
    REQUIRE(window);
    CHECK(has_mark<ClefMark>(window->measures.front(), [](const auto &mark) { return mark.clef == "F"; }));

    struct BadMark {
        AddMark mark;
        loia::StrView message;
        ErrorCode code = ErrorCode::INVALID_ARGUMENT;
    };

    const BadMark cases[] = {{add_mark(DynamicMark{"p"}, a, b), "no end"},
                             {add_mark(DynamicMark{}, a), "needs a value"},
                             {scoped(add_mark(DynamicMark{"p"}, a), MarkScope::SYSTEM), "scope"},
                             {add_mark(ArticulationMark{}, a), "needs a symbol"},
                             {add_mark(TextMark{TextMark::Kind::STAFF, ""}, a), "text is required"},
                             {add_mark(TremoloMark{}, a), "needs a subtype"},
                             {add_mark(TremoloMark{"c8"}, a), "start and end"},
                             {add_mark(SlurMark{"sideways"}, a, b), "direction"},
                             {add_mark(HairpinMark{"swell"}, a, b), "hairpin subtype"},
                             {add_mark(TrillMark{}, a), "start and end"},
                             {add_mark(PedalMark{.begin_hook = "barb"}, a, b), "begin_hook"},
                             {add_mark(BarlineMark{"double"}, a, b), "no end"},
                             {add_mark(OtherLineMark{"LetRing"}, a, b), "read-only", ErrorCode::UNSUPPORTED}};
    for (const auto &entry : cases) expect_refusal(**doc, make_batch(entry.mark), entry.code, entry.message);
}

} // namespace
