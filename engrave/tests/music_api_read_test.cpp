#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.score.dom;
import engrave.test_core;
import engrave.test_music_api;

using namespace engrave;
using namespace music_api_test;

namespace {

constexpr loia::StrView scoped_piano_fixture = R"(<museScore version="5.00"><Score><Division>480</Division>
<Part id="1"><Staff/><Staff/><trackName>Piano</trackName><Instrument id="piano"/></Part>
<Staff id="1"><Measure><voice>
<Dynamic><eid>A_A</eid><subtype>p</subtype></Dynamic>
<Dynamic><eid>A_B</eid><subtype>mf</subtype><voiceAssignment>allInStaff</voiceAssignment></Dynamic>
<Expression><eid>A_C</eid><text>dolce</text><voiceAssignment>allInInstrument</voiceAssignment></Expression>
<Expression><eid>A_D</eid><text>espressivo</text><voiceAssignment>allInStaff</voiceAssignment></Expression>
<StaffText><eid>A_I</eid><text>simile</text></StaffText>
<Chord><eid>B_A</eid><durationType>whole</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note>
<Articulation><eid>B_B</eid><subtype>articStaccatoAbove</subtype></Articulation>
<Lyrics><eid>B_C</eid><text>ah</text></Lyrics></Chord>
</voice><voice>
<Dynamic><eid>A_E</eid><subtype>sfz</subtype><voiceAssignment>currentVoiceOnly</voiceAssignment></Dynamic>
<Expression><eid>A_F</eid><text>marcato</text><voiceAssignment>currentVoiceOnly</voiceAssignment></Expression>
<Chord><durationType>whole</durationType><Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>
</voice></Measure></Staff>
<Staff id="2"><Measure><voice>
<StaffText><eid>A_J</eid><text>simile</text></StaffText>
<Chord><eid>C_A</eid><durationType>whole</durationType><Note><pitch>48</pitch><tpc>14</tpc></Note>
<Articulation><eid>C_B</eid><subtype>articStaccatoAbove</subtype></Articulation>
<Lyrics><eid>C_C</eid><text>ah</text></Lyrics></Chord>
</voice></Measure></Staff>
</Score></museScore>)";

TEST("MusicRead/ExpressiveMarksCarryTheirAuthoredValuesAndAnchors") {
    auto document = open_fixture(expressive_fixture);
    REQUIRE(document, "{}", document.error().message.c_str());
    const auto courtesy = resolve(read_test::master_of(**document), *element_id_from_string("B_g"));
    REQUIRE(courtesy);
    engrave::score::to_clef(courtesy->object)->set_is_courtesy(true);
    const auto window = (*document)->read_music({.measure_count = 2});
    REQUIRE(window, "{}", window.error().message.c_str());
    const auto &bar = window->measures[0];
    const auto &second = window->measures[1];
    CHECK(window->staves[0].clef == "G");
    const auto later = (*document)->read_music({.first_measure = 1});
    REQUIRE(later);
    CHECK(later->staves[0].clef == "F");
    CHECK(bar.repeat_start);
    CHECK(second.repeat_end);
    CHECK(count_if_in(bar.markings, [](const auto &mark) { return loia::holds_alternative<BarlineMark>(mark.payload); }) == 1);
    CHECK(second.markings.size() == 2u);
    CHECK(find_mark(second, "B_g") == nullptr);

    auto mark = [&](loia::StrView id) -> const MarkMusic & {
        const auto *row = find_mark(bar, id);
        if (!row) CHECK(false, "Missing marking {}", id);
        if (row) return *row;
        static const MarkMusic empty;
        return empty;
    };
    CHECK((loia::get<DynamicMark>(mark("B_J").payload).value) == "p");
    const auto &modified = loia::get<DynamicMark>(mark("B_X").payload);
    CHECK(modified.value == "mf");
    CHECK(modified.custom_text == "mezzoforte");
    CHECK((loia::get<DynamicMark>(mark("B_b").payload).value) == "sfz");
    REQUIRE(find_mark(second, "B_c") != nullptr);
    CHECK((loia::get<DynamicMark>(find_mark(second, "B_c")->payload).value) == "quasi niente");
    CHECK((loia::get<FermataMark>(mark("B_K").payload).symbol) == "fermataAbove");
    CHECK((loia::get<HarmonyMark>(mark("B_I").payload).text) == "Cm7");

    struct TextCase {
        const char *id;
        TextMark::Kind kind;
        const char *text;
    };

    for (const auto &[id, kind, text] : {
             TextCase{"B_E", TextMark::Kind::SYSTEM, "With motion"},
             TextCase{"B_F", TextMark::Kind::REHEARSAL, "A"},
             TextCase{"B_G", TextMark::Kind::STAFF, "leggiero & clear"},
             TextCase{"B_H", TextMark::Kind::EXPRESSION, "dolce"},
         }) {
        CHECK(!mark(id).attachment);
        const auto &value = loia::get<TextMark>(mark(id).payload);
        CHECK(value.kind == kind);
        CHECK(value.text == text);
    }

    struct ArticCase {
        const char *id;
        const char *symbol;
        bool ornament;
    };

    for (const auto &[id, symbol, ornament] : {
             ArticCase{"B_M", "articStaccatoAbove", false},
             ArticCase{"B_O", "ornamentTurn", true},
             ArticCase{"B_j", "articTenutoAbove", false},
             ArticCase{"B_Q", "articAccentAbove", false},
             ArticCase{"B_R", "ornamentMordent", true},
         }) {
        const auto &row = mark(id);
        expect_fraction(row.offset, 0, 1);
        CHECK(row.scope == MarkScope::VOICE);
        REQUIRE(row.attachment);
        CHECK(row.attachment->event == element_id_from_string("B_P"));
        const auto &value = loia::get<ArticulationMark>(row.payload);
        CHECK(value.symbol == symbol);
        CHECK(value.ornament == ornament);
    }

    struct GraceCase {
        const char *id;
        int ordinal;
        const char *chord;
    };

    for (const auto &[id, ordinal, chord] : {GraceCase{"B_M", 0, "B_L"}, GraceCase{"B_O", 1, "B_N"}}) {
        const auto &grace = mark(id).attachment->grace;
        REQUIRE(grace);
        CHECK(!grace->after);
        CHECK(grace->ordinal == ordinal);
        CHECK(grace->chord == element_id_from_string(chord));
    }
    const auto &after_grace = mark("B_j").attachment->grace;
    REQUIRE(after_grace);
    CHECK(after_grace->after);
    CHECK(after_grace->ordinal == 0);
    CHECK(after_grace->chord == element_id_from_string("B_i"));
    CHECK(!mark("B_Q").attachment->grace);

    struct LyricCase {
        const char *id;
        int verse;
        const char *syllabic;
        const char *text;
    };

    for (const auto &[id, verse, syllabic, text] : {
             LyricCase{"B_S", 0, "begin", "glo"},
             LyricCase{"B_T", 1, "single", "light"},
             LyricCase{"B_Y", 0, "middle", "ri"},
             LyricCase{"B_Z", 0, "end", "a"},
         }) {
        const auto &value = loia::get<LyricMark>(mark(id).payload);
        CHECK(value.verse == verse);
        CHECK(value.syllabic == syllabic);
        CHECK(value.text == text);
        if (loia::StrView(id) == "B_S") {
            REQUIRE(value.melisma_ticks);
            expect_fraction(*value.melisma_ticks, 1, 4);
        } else {
            CHECK(!value.melisma_ticks);
        }
    }
    CHECK((loia::get<ArpeggioMark>(mark("B_U").payload).subtype) == "up");
    CHECK((loia::get<TremoloMark>(mark("B_V").payload).subtype) == "r16");
    CHECK(!(loia::get<TremoloMark>(mark("B_V").payload).two_chord));
    const auto *pair = find_mark(second, "B_e");
    REQUIRE(pair != nullptr);
    const auto &tremolo = loia::get<TremoloMark>(pair->payload);
    CHECK(tremolo.two_chord);
    CHECK(tremolo.subtype == "c16");
    CHECK(pair->attachment->event == element_id_from_string("B_d"));
    CHECK(tremolo.end_event == element_id_from_string("B_f"));
    REQUIRE(tremolo.end);
    CHECK(tremolo.end->measure == second.measure.id);
    CHECK(tremolo.end->measure_index == 1);
    expect_fraction(tremolo.end->offset, 1, 2);

    CHECK(find_mark(bar, "B_A") == nullptr);
    CHECK((loia::get<ClefMark>(mark("B_W").payload).clef) == "F");
    expect_fraction(mark("B_W").offset, 1, 4);
    CHECK((loia::get<BarlineMark>(mark("B_a").payload).subtype) == "double");
    expect_fraction(mark("B_a").offset, 1, 1);
    REQUIRE(bar.markings.size() >= 3u);
    CHECK(bar.markings[0].id == element_id_from_string("B_E"));
    CHECK(bar.markings[1].id == element_id_from_string("B_F"));
    CHECK(bar.markings[2].id == element_id_from_string("B_J"));

    const auto outline = (*document)->outline();
    REQUIRE(outline);
    for (const auto &[type, id] : {loia::Pair{"TimeSig", "B_B"}, loia::Pair{"KeySig", "B_C"}, loia::Pair{"Tempo", "B_D"}}) {
        for (const auto *signatures : {&bar.signature_changes, &outline->signatures}) {
            const auto row = find_member(*signatures, element_id_from_string(id), &SignatureInfo::id);
            REQUIRE(row != signatures->end(), "{}", type);
            CHECK(row->type == type);
        }
    }

    // Hairpin subtypes map to public tokens while Slur carries no subtype.
    const auto start_ev = bar.voices[0].events[0].id;
    const auto end_ev = second.voices[0].events[0].id;
    const loia::Array<loia::StrView, 4> hp_types{"crescendo", "diminuendo", "crescendo_line", "diminuendo_line"};
    Batch hp_batch;
    for (int t = 0; t < static_cast<int>(hp_types.size()); ++t)
        hp_batch.ops.push_back(AddSpanner{"HairPin", start_ev, end_ev, make_props(Prop{"HAIRPIN_TYPE", t})});
    hp_batch.ops.push_back(AddSpanner{"Slur", start_ev, end_ev, {}});
    const auto hp_edit = (*document)->edit(hp_batch);
    REQUIRE((hp_edit && !hp_edit->rejection));
    const auto with_spanners = (*document)->read_music({.measure_count = 2});
    REQUIRE(with_spanners);
    REQUIRE(with_spanners->spanners.size() == hp_types.size() + 1);
    for (const auto subtype : hp_types) {
        CHECK(count_if_in(with_spanners->spanners, [&](const SpanMusic &s) { return s.type == "HairPin" && s.subtype == subtype; }) == 1,
              "{}", subtype);
    }
    const auto slur = find_member(with_spanners->spanners, loia::String("Slur"), &SpanMusic::type);
    REQUIRE(slur != with_spanners->spanners.end());
    CHECK(!slur->subtype);

    // Opening header clef remains removable through its source id even though read_music omits it as a mark.
    const auto header_clef = *element_id_from_string("B_A");
    REQUIRE((*document)->get(header_clef));
    const auto rm_clef = (*document)->edit(make_batch(Remove{header_clef}));
    REQUIRE((rm_clef && !rm_clef->rejection));
    CHECK(!(*document)->get(header_clef));
}

TEST("MusicRead/CourtesySignaturesDoNotAppearInEitherReadView") {
    const loia::String source = piano_score_xml(R"(<Measure><voice>
<TimeSig><eid>A_A</eid><sigN>4</sigN><sigD>4</sigD><showCourtesySig>0</showCourtesySig></TimeSig>
<KeySig><eid>A_B</eid><concertKey>-1</concertKey></KeySig>
<Rest><durationType>measure</durationType><duration>1/1</duration></Rest>
<TimeSig><eid>A_C</eid><sigN>3</sigN><sigD>4</sigD><isCourtesy>1</isCourtesy></TimeSig>
<KeySig><eid>A_D</eid><concertKey>2</concertKey><isCourtesy>1</isCourtesy></KeySig>
</voice></Measure><Measure><voice>
<TimeSig><eid>A_E</eid><sigN>3</sigN><sigD>4</sigD></TimeSig>
<KeySig><eid>A_F</eid><concertKey>2</concertKey></KeySig>
<Rest><durationType>measure</durationType><duration>3/4</duration></Rest>
</voice></Measure>)");
    auto document = open_fixture(source);
    REQUIRE(document);
    const auto *measure = read_test::master_of(**document).first_measure();
    for (const auto [type, id] : {loia::Pair{engrave::score::SegmentType::TIME_SIG_ANNOUNCE, "A_C"},
                                  loia::Pair{engrave::score::SegmentType::KEY_SIG_ANNOUNCE, "A_D"}}) {
        const auto *item = measure->first(type) ? measure->first(type)->element(0) : nullptr;
        REQUIRE(item != nullptr);
        CHECK(!item->generated());
        CHECK(from_engine(item->eid()) == *element_id_from_string(id));
    }
    const auto outline = (*document)->outline();
    const auto window = (*document)->read_music({.measure_count = 2});
    REQUIRE((outline && window));
    REQUIRE(outline->signatures.size() == 4u);
    for (int bar = 0; bar < 2; ++bar) {
        const auto &changes = window->measures[bar].signature_changes;
        REQUIRE(changes.size() == 2u);
        for (auto id : bar == 0 ? loia::Array{"A_A", "A_B"} : loia::Array{"A_E", "A_F"}) {
            CHECK(find_member(changes, element_id_from_string(id), &SignatureInfo::id) != changes.end());
            CHECK(find_member(outline->signatures, element_id_from_string(id), &SignatureInfo::id) != outline->signatures.end());
        }
    }
}

TEST("MusicRead/MarksRespectStaffVoiceAndExcerptSelections") {
    auto document = open_fixture(expressive_fixture);
    REQUIRE(document);
    const auto system_count = [](const MeasureMusic &measure) {
        return count_if_in(measure.markings, [](const auto &mark) { return mark.scope == MarkScope::SYSTEM; });
    };
    const auto all = (*document)->read_music({});
    REQUIRE(all);
    CHECK(system_count(all->measures.front()) == 2);
    const auto voice = (*document)->read_music({.staves = loia::Vec<int>::of(0), .voices = loia::Vec<int>::of(1)});
    REQUIRE(voice);
    const auto &bar = voice->measures.front();
    CHECK(system_count(bar) == 2);
    CHECK(find_mark(bar, "B_J") != nullptr);
    CHECK(find_mark(bar, "B_K") != nullptr);
    CHECK(find_mark(bar, "B_Q") == nullptr);
    CHECK(find_mark(bar, "B_h") == nullptr);
    const auto *sfz = find_mark(bar, "B_b");
    REQUIRE(sfz != nullptr);
    CHECK(sfz->scope == MarkScope::VOICE);
    CHECK(sfz->voice == 1);
    const auto principal = (*document)->read_music({.voices = loia::Vec<int>::of(0)});
    REQUIRE(principal);
    CHECK(find_mark(principal->measures.front(), "B_b") == nullptr);
    const auto lower = (*document)->read_music({.staves = loia::Vec<int>::of(1), .voices = loia::Vec<int>::of(1)});
    REQUIRE(lower);
    CHECK(system_count(lower->measures.front()) == 2);
    CHECK(find_mark(lower->measures.front(), "B_h") != nullptr);
    CHECK(find_mark(lower->measures.front(), "B_J") == nullptr);
    for (const auto &mark : lower->measures.front().markings) {
        if (mark.scope == MarkScope::SYSTEM) {
            CHECK(mark.staff == -1);
            CHECK(mark.voice == -1);
        }
    }
    const auto outline = (*document)->outline();
    REQUIRE(outline);
    const auto edit = (*document)->edit(make_batch(GenerateExcerpts{loia::Vec<Ref>::of(Ref{outline->parts[1].id})}));
    REQUIRE((edit && !edit->rejection));
    const auto excerpt = (*document)->read_music({.score = {(*document)->outline()->excerpts[0].id}});
    REQUIRE(excerpt);
    const auto &excerpt_bar = excerpt->measures.front();
    CHECK(system_count(excerpt_bar) == 2);
    CHECK(any_of_in(excerpt_bar.markings, [](const auto &mark) {
        const auto *text = loia::get_if<TextMark>(&mark.payload);
        return text && text->text == "bass only" && mark.staff == 0 && mark.id;
    }));
    CHECK(!any_of_in(excerpt_bar.markings, [](const auto &mark) { return loia::holds_alternative<DynamicMark>(mark.payload); }));
}

TEST("MusicRead/ReturnedMarkIdsTargetTheirOwnObjectsAcrossNativeSave") {
    auto document = open_fixture(expressive_fixture);
    REQUIRE(document);
    const auto before = (*document)->read_music({});
    REQUIRE(before);
    const auto &bar = before->measures.front();
    const auto mark_id = [&](loia::StrView id) { return *find_mark(bar, id)->id; };
    for (auto id : {"B_G", "B_T", "B_K", "B_Q", "B_F", "B_H", "B_I", "B_J", "C_B"}) REQUIRE(find_mark(bar, id) != nullptr, "{}", id);
    CHECK(find_mark(bar, "C_A") == nullptr);
    CHECK((loia::get<HarmonyMark>(find_mark(bar, "C_B")->payload).text) == "G7");
    const auto signature = [](const MeasureMusic &measure, loia::StrView kind) -> const SignatureInfo * {
        const auto found = find_member(measure.signature_changes, loia::String(loia::StrView(kind)), &SignatureInfo::type);
        return found == measure.signature_changes.end() ? nullptr : &*found;
    };
    for (auto kind : {"TimeSig", "KeySig", "Tempo"}) REQUIRE((signature(bar, kind) && signature(bar, kind)->id));
    const auto edited = (*document)->edit(make_batch(
        SetProperty{*signature(bar, "TimeSig")->id, "timesig", Fraction{2, 2}}, SetProperty{*signature(bar, "KeySig")->id, "concertKey", 3},
        SetProperty{*signature(bar, "Tempo")->id, "tempo", 2.5}, SetProperty{mark_id("B_G"), "text", loia::String("sostenuto")},
        SetProperty{mark_id("B_T"), "text", loia::String("shine")}, SetProperty{mark_id("B_F"), "text", loia::String("B")},
        SetProperty{mark_id("B_H"), "text", loia::String("cantabile")}, SetProperty{mark_id("B_J"), "DYNAMIC_TYPE", Enum{"f"}},
        SetProperty{mark_id("B_I"), "text", loia::String("Dm7")}, SetProperty{mark_id("C_B"), "text", loia::String("A7")},
        Remove{mark_id("B_K")}, Remove{mark_id("B_Q")}));
    REQUIRE((edited && !edited->rejection));
    for (const auto format : {Format::MSCX, Format::MSCZ}) {
        const auto saved = (*document)->export_score({.format = format, .native_version = "5.00"});
        REQUIRE(saved);
        auto reopened = test::core_env().engine->open(*saved, {.format = format});
        REQUIRE(reopened);
        const auto after = (*reopened)->read_music({});
        REQUIRE(after);
        const auto &restored = after->measures.front();
        for (auto kind : {"TimeSig", "KeySig", "Tempo"}) {
            REQUIRE(signature(restored, kind) != nullptr);
            CHECK(signature(restored, kind)->id == signature(bar, kind)->id);
        }
        expect_fraction(*signature(restored, "TimeSig")->timesig, 2, 2);
        CHECK(signature(restored, "KeySig")->key == 3);
        CHECK_NEAR(signature(restored, "Tempo")->bpm, 150, 1e-9);
        for (auto id : {"B_G", "B_T", "B_F", "B_H", "B_R", "B_I", "B_J", "B_S", "C_B"})
            REQUIRE(find_mark(restored, id) != nullptr, "{}", id);
        CHECK((loia::get<TextMark>(find_mark(restored, "B_G")->payload).text) == "sostenuto");
        CHECK((loia::get<LyricMark>(find_mark(restored, "B_T")->payload).text) == "shine");
        CHECK((loia::get<TextMark>(find_mark(restored, "B_F")->payload).text) == "B");
        CHECK((loia::get<TextMark>(find_mark(restored, "B_H")->payload).text) == "cantabile");
        CHECK((loia::get<ArticulationMark>(find_mark(restored, "B_R")->payload).symbol) == "ornamentMordent");
        CHECK((loia::get<DynamicMark>(find_mark(restored, "B_J")->payload).value) == "f");
        CHECK((loia::get<LyricMark>(find_mark(restored, "B_S")->payload).text) == "glo");
        CHECK((loia::get<HarmonyMark>(find_mark(restored, "B_I")->payload).text) == "Dm7");
        CHECK((loia::get<HarmonyMark>(find_mark(restored, "C_B")->payload).text) == "A7");
        CHECK(find_mark(restored, "B_K") == nullptr);
        CHECK(find_mark(restored, "B_Q") == nullptr);

        const auto removed =
            (*reopened)->edit(make_batch(Remove{*find_mark(restored, "B_I")->id}, Remove{*find_mark(restored, "C_B")->id}));
        REQUIRE((removed && !removed->rejection));
        const auto remaining = (*reopened)->read_music({});
        REQUIRE(remaining);
        CHECK(find_mark(remaining->measures.front(), "B_I") == nullptr);
        CHECK(find_mark(remaining->measures.front(), "C_B") == nullptr);
        CHECK((*reopened)->get(*element_id_from_string("C_A")));
    }
}

TEST("MusicRead/LinkedAndGeneratedCopiesDoNotCreateEditableMarkings") {
    auto document = open_fixture(expressive_fixture);
    REQUIRE(document);
    auto &master = read_test::master_of(**document);
    const auto system = resolve(master, *element_id_from_string("B_E"));
    const auto staff = resolve(master, *element_id_from_string("B_G"));
    REQUIRE((system && staff));
    auto *original = engrave::score::to_engraving_item(system->object);
    auto *copy = original->clone();
    copy->set_track(engrave::score::staff2track(1));
    engrave::score::to_segment(original->ownership_parent())->add(copy);
    copy->link_to(original);
    const auto copy_id = from_engine(copy->assign_new_eid());

    auto *staff_text = engrave::score::to_engraving_item(staff->object);
    master.eid_register()->remove_item(staff_text);
    auto *generated = engrave::score::to_text_base(staff_text->clone());
    generated->set_plain_text(loia::String("layout copy"));
    generated->set_generated(true);
    engrave::score::to_segment(staff_text->ownership_parent())->add(generated);
    loia::ignore = generated->assign_new_eid();

    const auto window = (*document)->read_music({});
    REQUIRE(window);
    const auto &bar = window->measures.front();
    REQUIRE(find_mark(bar, "B_E") != nullptr);
    CHECK(none_of_in(bar.markings, [&](const auto &mark) { return mark.id == copy_id; }));
    const auto staff_mark = find_if_in(bar.markings, [](const auto &mark) {
        const auto *text = loia::get_if<TextMark>(&mark.payload);
        return text && text->text == "leggiero & clear";
    });
    REQUIRE(staff_mark != bar.markings.end());
    CHECK(!staff_mark->id);
    CHECK(none_of_in(bar.markings, [](const auto &mark) {
        const auto *text = loia::get_if<TextMark>(&mark.payload);
        return text && text->text == "layout copy";
    }));
}

TEST("MusicRead/VoiceAssignmentsCoverSelectedTracksAcrossThePart") {
    auto document = open_fixture(scoped_piano_fixture);
    REQUIRE(document);

    struct Case {
        MusicRange range;
        bool staff_wide;
        bool voice_only;
    };

    const auto cases =
        loia::Vec<Case>::of(Case{{.staves = loia::Vec<int>::of(0)}, true, true}, Case{{.staves = loia::Vec<int>::of(1)}, false, false},
                            Case{{.staves = loia::Vec<int>::of(0), .voices = loia::Vec<int>::of(0)}, true, false},
                            Case{{.staves = loia::Vec<int>::of(0), .voices = loia::Vec<int>::of(1)}, true, true},
                            Case{{.staves = loia::Vec<int>::of(1), .voices = loia::Vec<int>::of(1)}, false, false},
                            Case{{.staves = loia::Vec<int>::of(0, 1)}, true, true});
    for (const auto &test : cases) {
        const auto window = (*document)->read_music(test.range);
        REQUIRE(window);
        const auto &bar = window->measures.front();

        struct ScopeCase {
            const char *id;
            MarkScope scope;
            bool present;
        };

        for (const auto &[id, scope, present] : {
                 ScopeCase{"A_A", MarkScope::INSTRUMENT, true},
                 ScopeCase{"A_C", MarkScope::INSTRUMENT, true},
                 ScopeCase{"A_B", MarkScope::STAFF, test.staff_wide},
                 ScopeCase{"A_D", MarkScope::STAFF, test.staff_wide},
                 ScopeCase{"A_E", MarkScope::VOICE, test.voice_only},
                 ScopeCase{"A_F", MarkScope::VOICE, test.voice_only},
             }) {
            const auto *mark = find_mark(bar, id);
            CHECK((mark != nullptr) == present, "{}", id);
            if (!mark) continue;
            CHECK(mark->scope == scope);
            CHECK(mark->staff == 0);
            CHECK(mark->voice == (scope == MarkScope::VOICE ? 1 : -1));
        }
    }
}

TEST("MusicRead/LinkedStaffMarkingsRetainTheirOwnIdsAndAttachments") {
    auto document = open_fixture(scoped_piano_fixture);
    REQUIRE(document);
    auto &score = read_test::master_of(**document);
    score.staff(1)->link_to(score.staff(0));
    for (const auto &[upper, lower] :
         {loia::Pair{"B_A", "C_A"}, loia::Pair{"B_B", "C_B"}, loia::Pair{"B_C", "C_C"}, loia::Pair{"A_I", "A_J"}}) {
        const auto source = resolve(score, *element_id_from_string(upper));
        const auto copy = resolve(score, *element_id_from_string(lower));
        REQUIRE((source && copy));
        copy->object->link_to(source->object);
    }
    const auto dynamic = resolve(score, *element_id_from_string("A_A"));
    REQUIRE(dynamic);
    auto *original = engrave::score::to_engraving_item(dynamic->object);
    auto *copy = original->clone();
    copy->set_track(engrave::score::staff2track(1));
    engrave::score::to_segment(original->ownership_parent())->add(copy);
    copy->link_to(original);
    const auto copy_id = from_engine(copy->assign_new_eid());

    const auto combined = (*document)->read_music({.staves = loia::Vec<int>::of(0, 1)});
    REQUIRE(combined);
    for (int staff = 0; staff < 2; ++staff) {
        const auto single = (*document)->read_music({.staves = loia::Vec<int>::of(staff)});
        REQUIRE(single);
        CHECK(find_mark(single->measures.front(), "A_A") != nullptr);
        CHECK(find_member(single->measures.front().markings, loia::Optional<ElementId>(copy_id), &MarkMusic::id) ==
              single->measures.front().markings.end());
        const auto event = element_id_from_string(staff == 0 ? "B_A" : "C_A");
        const auto ids = staff == 0 ? loia::Array{"B_B", "B_C", "A_I"} : loia::Array{"C_B", "C_C", "A_J"};
        for (const auto *measure : {&single->measures.front(), &combined->measures.front()}) {
            for (const auto *id : ids) {
                const auto *mark = find_mark(*measure, id);
                REQUIRE(mark != nullptr, "{}", id);
                CHECK(mark->staff == staff);
                if (loia::holds_alternative<TextMark>(mark->payload)) {
                    CHECK(mark->scope == MarkScope::STAFF);
                    CHECK(!mark->attachment);
                } else {
                    CHECK(mark->scope == MarkScope::VOICE);
                    CHECK(mark->voice == 0);
                    REQUIRE(mark->attachment);
                    CHECK(mark->attachment->event == event);
                }
            }
        }
        CHECK(find_mark(single->measures.front(), staff == 0 ? "C_C" : "B_C") == nullptr);
    }
}

TEST("MusicRead/LinkedSystemTextCopiesConsumeTheScanBudget") {
    auto document = open_fixture(expressive_fixture);
    REQUIRE(document);
    auto &master = read_test::master_of(**document);
    const auto item = resolve(master, *element_id_from_string("B_E"));
    REQUIRE(item);
    auto *original = engrave::score::to_text_base(item->object);
    auto *segment = engrave::score::to_segment(original->ownership_parent());
    const loia::String text = loia::String::repeated('a', 8 * 1024);
    original->set_plain_text(loia::String(text.data(), text.size()));
    for (int i = 0; i < 1024; ++i) {
        auto *copy = original->clone();
        copy->set_track(engrave::score::staff2track(1));
        segment->add(copy);
        copy->link_to(original);
        loia::ignore = copy->assign_new_eid();
        if (i == 1) {
            const auto small = (*document)->read_music({});
            REQUIRE(small);
            CHECK(count_if_in(small->measures.front().markings, [&](const auto &m) {
                      const auto *v = loia::get_if<TextMark>(&m.payload);
                      return v && v->text == text;
                  }) == 1);
        }
    }
    read_test::expect_code((*document)->read_music({}), ErrorCode::RESOURCE_LIMIT, "linked text scan work");
    CHECK((*document)->read_music({.first_measure = 1}));
}

TEST("MusicRead/MarkingRowsAndUtf8TextConsumeTheWindowBudget") {
    loia::String bars;
    for (int bar = 0; bar < 128; ++bar)
        bars += "<Measure><voice><Rest><durationType>measure</durationType><duration>1/1</duration></Rest></voice></Measure>";
    const loia::String xml = piano_score_xml(bars);
    loia::String utf8;
    for (int i = 0; i < 2048; ++i) utf8 += "\xc3\xa9";
    for (const auto &[rows, text] : {loia::Pair{260, loia::String("marked")}, loia::Pair{17, loia::move(utf8)}}) {
        auto document = open_fixture(xml);
        REQUIRE(document);
        const auto content = loia::String(text.data(), text.size());
        for (auto *measure = read_test::master_of(**document).first_measure(); measure; measure = measure->next_measure()) {
            auto *segment = measure->first(engrave::score::SegmentType::CHORD_REST);
            REQUIRE(segment != nullptr);
            for (int row = 0; row < rows; ++row) {
                auto *mark = engrave::score::Factory::create_staff_text(segment);
                mark->set_track(0);
                mark->set_plain_text(content);
                segment->add(mark);
            }
        }
        const auto small = (*document)->read_music({});
        REQUIRE(small);
        CHECK(small->measures.front().markings.size() == (static_cast<loia::usize>(rows)));
        read_test::expect_code((*document)->read_music({.measure_count = 128}), ErrorCode::RESOURCE_LIMIT,
                               rows == 17 ? "UTF-8 marking bytes" : "marking rows");
    }
}

TEST("MusicRead/MidScoreContextAndExactNotatedEvents") {
    auto document = open_fixture(clarinet_fixture);
    REQUIRE(document);
    const auto revision = (*document)->revision();
    const read_test::ItemLayoutSpy layout;
    const auto pickup = (*document)->read_music({});
    const auto window = (*document)->read_music({.first_measure = 1, .measure_count = 2});
    REQUIRE((pickup && window));
    CHECK(read_test::ItemLayoutSpy::count == 0u);
    CHECK((*document)->revision() == revision);
    CHECK(window->revision == revision);
    CHECK((*document)->outline()->pages == loia::nullopt);

    REQUIRE(pickup->measures.size() == 1u);
    CHECK(pickup->measures[0].repeat_start);
    expect_fraction(pickup->measures[0].measure.duration, 1, 8);
    REQUIRE(window->staves.size() == 1u);
    const auto &staff = window->staves.front();
    CHECK(staff.transpose.diatonic == -1);
    CHECK(staff.transpose.chromatic == -2);
    CHECK(staff.key == -2);
    expect_fraction(staff.time_sig, 6, 8);
    REQUIRE(window->measures.size() == 2u);
    const auto &bar = window->measures.front();
    CHECK(bar.repeat_end);
    CHECK(bar.repeat_count == 3);
    expect_fraction(bar.measure.tick, 1, 8);
    expect_fraction(bar.measure.duration, 3, 4);
    CHECK(bar.signature_changes.empty());
    REQUIRE(bar.voices.size() == 2u);
    CHECK(bar.voices[1].voice == 1);
    REQUIRE(bar.voices[1].events.size() == 1u);
    const auto &events = bar.voices[0].events;
    REQUIRE(events.size() == 5u);
    const auto &principal = loia::get<ChordMusic>(events[0].body);
    expect_fraction(events[0].offset, 0, 1);
    const auto &pitch = loia::get<PitchedNote>(principal.notes[0].pitch);
    CHECK(pitch.midi == 60);
    expect_pitch(pitch.concert, StepName::B, 1, 3);
    expect_pitch(pitch.written, StepName::C, 2, 4);
    REQUIRE(principal.notes[0].incoming);
    const auto &prior = loia::get<ChordMusic>(pickup->measures[0].voices[0].events[0].body).notes[0];
    REQUIRE(prior.outgoing);
    CHECK(principal.notes[0].incoming->other_note == prior.id);
    CHECK(prior.outgoing->other_note == principal.notes[0].id);
    CHECK(principal.notes[0].incoming->tie == prior.outgoing->tie);
    REQUIRE(principal.before.size() == 1u);
    REQUIRE(principal.after.size() == 1u);
    CHECK(principal.before[0].kind == GraceKind::Acciaccatura);
    CHECK(principal.after[0].kind == GraceKind::Grace8After);
    expect_fraction(principal.before[0].written_duration, 1, 16);

    REQUIRE(window->tuplets.size() == 1u);
    const auto &tuplet = window->tuplets[0];
    CHECK(tuplet.actual == 3);
    CHECK(tuplet.normal == 2);
    expect_fraction(tuplet.base_duration, 1, 8);
    expect_fraction(events[1].offset, 1, 8);
    expect_fraction(events[1].written_duration, 1, 8);
    expect_fraction(events[1].elapsed_duration, 1, 12);
    CHECK(events[1].tuplet_path == (loia::Vec<ElementId>::of(tuplet.id)));
    CHECK(events[2].tuplet_path == (loia::Vec<ElementId>::of(tuplet.id)));
    expect_fraction(events[2].offset, 5, 24);
    CHECK(!(loia::get<RestMusic>(events[2].body).measure_rest));
    const auto &flat = loia::get<PitchedNote>(loia::get<ChordMusic>(events[1].body).notes[0].pitch);
    CHECK(flat.midi == 59);
    expect_pitch(flat.concert, StepName::C, -1, 4);
    expect_pitch(flat.written, StepName::D, -1, 4);
    REQUIRE(window->measures[1].voices.size() == 1u);
    CHECK((loia::get<RestMusic>(window->measures[1].voices[0].events[0].body).measure_rest));

    read_test::expect_code((*document)->read_music({.measure_count = 129}), ErrorCode::RESOURCE_LIMIT, "measure capture limit");
}

TEST("MusicRead/UnmappedPercussionKeysSurviveReadback") {
    auto document = open_fixture(drum_fixture);
    REQUIRE(document);
    const auto window = (*document)->read_music({});
    REQUIRE(window);
    CHECK(window->staves[0].uses_drumset);
    const auto &chord = loia::get<ChordMusic>(window->measures[0].voices[0].events[0].body);
    REQUIRE(chord.notes.size() == 2u);
    for (const auto &note : chord.notes) {
        const auto &drum = loia::get<DrumNote>(note.pitch);
        if (drum.key == 36) {
            CHECK(drum.kit_name == "Custom low drum");
        } else {
            CHECK(drum.key == 72);
            CHECK(drum.kit_name == loia::nullopt);
        }
    }
    CHECK((loia::get<DrumNote>(chord.notes[0].pitch).key) != (loia::get<DrumNote>(chord.notes[1].pitch).key));
}

TEST("MusicRead/HornAndOctaveTranspositionDoNotUsePlaybackPitch") {
    constexpr loia::StrView source = R"(<museScore version="4.70"><Score><Division>480</Division>
<Part id="1"><Staff/><trackName>Horn</trackName><Instrument id="horn">
<transposeDiatonic>-4</transposeDiatonic><transposeChromatic>-7</transposeChromatic>
<Channel><program value="60"/></Channel></Instrument></Part>
<Part id="2"><Staff/><trackName>Piccolo</trackName><Instrument id="piccolo">
<transposeDiatonic>7</transposeDiatonic><transposeChromatic>12</transposeChromatic>
<Channel><program value="72"/></Channel></Instrument></Part>
<Staff id="1"><Measure><voice>
<Chord><durationType>whole</durationType><Note><pitch>53</pitch><tpc>13</tpc><tpc2>14</tpc2></Note></Chord>
</voice></Measure></Staff>
<Staff id="2"><Measure><voice>
<Chord><durationType>whole</durationType><Note><pitch>72</pitch><tpc>14</tpc><tpc2>14</tpc2></Note></Chord>
</voice></Measure></Staff></Score></museScore>)";
    auto document = open_fixture(source);
    REQUIRE(document);
    const auto window = (*document)->read_music({});
    REQUIRE(window);
    const auto &voices = window->measures[0].voices;
    REQUIRE(voices.size() == 2u);
    const auto pitch_of = [](const VoiceEvents &v) {
        return loia::get<PitchedNote>(loia::get<ChordMusic>(v.events[0].body).notes[0].pitch);
    };
    const auto horn = pitch_of(voices[0]);
    CHECK(horn.midi == 53);
    expect_pitch(horn.concert, StepName::F, 0, 3);
    expect_pitch(horn.written, StepName::C, 0, 4);
    const auto piccolo = pitch_of(voices[1]);
    CHECK(piccolo.midi == 72);
    expect_pitch(piccolo.concert, StepName::C, 0, 5);
    expect_pitch(piccolo.written, StepName::C, 0, 4);
}

TEST("MusicRead/OnlyOptInWindowsClampAtTheEndOfTheSelectedScore") {
    auto document = open_fixture(clarinet_fixture);
    REQUIRE(document);
    const auto window = (*document)->read_music({.first_measure = 2, .measure_count = 4, .clamp_to_score_end = true});
    REQUIRE(window);
    REQUIRE(window->measures.size() == 1u);
    CHECK(window->measures[0].measure.index == 2);

    read_test::expect_code((*document)->read_music({.first_measure = 2, .measure_count = 4}), ErrorCode::INVALID_ARGUMENT,
                           "count past the end");
    read_test::expect_code((*document)->read_music({.first_measure = 3, .measure_count = 4, .clamp_to_score_end = true}),
                           ErrorCode::INVALID_ARGUMENT, "starting bar past the end");
}

TEST("MusicRead/DrumTemplatePreservesPercussionStaffGroup") {
    auto doc = blank_pair();
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(AddPart{"drum-kit-5"}))));
    auto copy = reload(**doc);
    REQUIRE(copy);
    for (auto *score : {doc->get(), copy->get()}) {
        const auto outline = score->outline();
        REQUIRE((outline && outline->parts.size() == 2u));
        REQUIRE(outline->parts.back().staves.size() == 1u);
        CHECK(outline->parts.back().staves.front().group == "percussion");
    }
}

} // namespace
