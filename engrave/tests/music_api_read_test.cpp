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
    CHECK(count_if_in(bar.markings, [](const auto &mark) { return loia::holds_alternative<BarlineMark>(mark.body); }) == 1);
    CHECK(second.markings.size() == 2u);
    CHECK(find_mark(second, "B_g") == nullptr);

    auto mark = [&](loia::StrView id) -> const Mark & {
        const auto *row = find_mark(bar, id);
        if (!row) CHECK(false, "Missing marking {}", id);
        if (row) return *row;
        static const Mark empty;
        return empty;
    };
    CHECK((loia::get<DynamicMark>(mark("B_J").body).value) == "p");
    const auto &modified = loia::get<DynamicMark>(mark("B_X").body);
    CHECK(modified.value == "mf");
    CHECK(modified.custom_text == "mezzoforte");
    CHECK((loia::get<DynamicMark>(mark("B_b").body).value) == "sfz");
    REQUIRE(find_mark(second, "B_c") != nullptr);
    CHECK((loia::get<DynamicMark>(find_mark(second, "B_c")->body).value) == "quasi niente");
    CHECK((loia::get<FermataMark>(mark("B_K").body).symbol) == "fermataAbove");
    CHECK((loia::get<HarmonyMark>(mark("B_I").body).text) == "Cm7");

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
        CHECK(!mark(id).start.event);
        const auto &value = loia::get<TextMark>(mark(id).body);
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
        expect_fraction(row.start.at.offset, 0, 1);
        CHECK(row.scope == MarkScope::VOICE);
        REQUIRE(row.start.event);
        CHECK(row.start.event == element_id_from_string("B_P"));
        const auto &value = loia::get<ArticulationMark>(row.body);
        CHECK(value.symbol == symbol);
        CHECK(value.ornament == ornament);
    }

    struct GraceCase {
        const char *id;
        int ordinal;
        const char *chord;
    };

    for (const auto &[id, ordinal, chord] : {GraceCase{"B_M", 0, "B_L"}, GraceCase{"B_O", 1, "B_N"}}) {
        const auto &grace = mark(id).start.grace;
        REQUIRE(grace);
        CHECK(!grace->after);
        CHECK(grace->ordinal == ordinal);
        CHECK(grace->chord == element_id_from_string(chord));
    }
    const auto &after_grace = mark("B_j").start.grace;
    REQUIRE(after_grace);
    CHECK(after_grace->after);
    CHECK(after_grace->ordinal == 0);
    CHECK(after_grace->chord == element_id_from_string("B_i"));
    CHECK(!mark("B_Q").start.grace);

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
        const auto &value = loia::get<LyricMark>(mark(id).body);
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
    CHECK((loia::get<ArpeggioMark>(mark("B_U").body).subtype) == "up");
    CHECK((loia::get<TremoloMark>(mark("B_V").body).subtype) == "r16");
    CHECK(!(loia::get<TremoloMark>(mark("B_V").body).two_chord));
    const auto *pair = find_mark(second, "B_e");
    REQUIRE(pair != nullptr);
    const auto &tremolo = loia::get<TremoloMark>(pair->body);
    CHECK(tremolo.two_chord);
    CHECK(tremolo.subtype == "c16");
    CHECK(pair->start.event == element_id_from_string("B_d"));
    REQUIRE(pair->end);
    CHECK(pair->end->event == element_id_from_string("B_f"));
    CHECK(pair->end->at.measure == second.measure.id);
    CHECK(pair->end->at.measure_index == 1);
    expect_fraction(pair->end->at.offset, 1, 2);

    CHECK(find_mark(bar, "B_A") == nullptr);
    CHECK((loia::get<ClefMark>(mark("B_W").body).clef) == "F");
    expect_fraction(mark("B_W").start.at.offset, 1, 4);
    CHECK((loia::get<BarlineMark>(mark("B_a").body).subtype) == "double");
    expect_fraction(mark("B_a").start.at.offset, 1, 1);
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
        CHECK(count_if_in(with_spanners->spanners, [&](const Mark &s) { return s.body == MarkBody{HairpinMark{loia::String(subtype)}}; }) ==
                  1,
              "{}", subtype);
    }
    const auto slur = find_line(with_spanners->spanners, "Slur");
    REQUIRE(slur != with_spanners->spanners.end());
    CHECK(slur->body == MarkBody{SlurMark{}});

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
    CHECK(sfz->start.at.voice == 1);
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
            CHECK(mark.start.at.staff == -1);
            CHECK(mark.start.at.voice == -1);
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
        const auto *text = loia::get_if<TextMark>(&mark.body);
        return text && text->text == "bass only" && mark.start.at.staff == 0 && mark.id;
    }));
    CHECK(!any_of_in(excerpt_bar.markings, [](const auto &mark) { return loia::holds_alternative<DynamicMark>(mark.body); }));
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
    CHECK((loia::get<HarmonyMark>(find_mark(bar, "C_B")->body).text) == "G7");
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
        CHECK((loia::get<TextMark>(find_mark(restored, "B_G")->body).text) == "sostenuto");
        CHECK((loia::get<LyricMark>(find_mark(restored, "B_T")->body).text) == "shine");
        CHECK((loia::get<TextMark>(find_mark(restored, "B_F")->body).text) == "B");
        CHECK((loia::get<TextMark>(find_mark(restored, "B_H")->body).text) == "cantabile");
        CHECK((loia::get<ArticulationMark>(find_mark(restored, "B_R")->body).symbol) == "ornamentMordent");
        CHECK((loia::get<DynamicMark>(find_mark(restored, "B_J")->body).value) == "f");
        CHECK((loia::get<LyricMark>(find_mark(restored, "B_S")->body).text) == "glo");
        CHECK((loia::get<HarmonyMark>(find_mark(restored, "B_I")->body).text) == "Dm7");
        CHECK((loia::get<HarmonyMark>(find_mark(restored, "C_B")->body).text) == "A7");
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
        const auto *text = loia::get_if<TextMark>(&mark.body);
        return text && text->text == "leggiero & clear";
    });
    REQUIRE(staff_mark != bar.markings.end());
    CHECK(!staff_mark->id);
    CHECK(none_of_in(bar.markings, [](const auto &mark) {
        const auto *text = loia::get_if<TextMark>(&mark.body);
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
            CHECK(mark->start.at.staff == 0);
            CHECK(mark->start.at.voice == (scope == MarkScope::VOICE ? 1 : -1));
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
        CHECK(find_member(single->measures.front().markings, loia::Optional<ElementId>(copy_id), &Mark::id) ==
              single->measures.front().markings.end());
        const auto event = element_id_from_string(staff == 0 ? "B_A" : "C_A");
        const auto ids = staff == 0 ? loia::Array{"B_B", "B_C", "A_I"} : loia::Array{"C_B", "C_C", "A_J"};
        for (const auto *measure : {&single->measures.front(), &combined->measures.front()}) {
            for (const auto *id : ids) {
                const auto *mark = find_mark(*measure, id);
                REQUIRE(mark != nullptr, "{}", id);
                CHECK(mark->start.at.staff == staff);
                if (loia::holds_alternative<TextMark>(mark->body)) {
                    CHECK(mark->scope == MarkScope::STAFF);
                    CHECK(!mark->start.event);
                } else {
                    CHECK(mark->scope == MarkScope::VOICE);
                    CHECK(mark->start.at.voice == 0);
                    REQUIRE(mark->start.event);
                    CHECK(mark->start.event == event);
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
                      const auto *v = loia::get_if<TextMark>(&m.body);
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

TEST("MusicRead/PagedReadOneBarOverflowCommitsFirstBar") {
    auto document = open_fixture(clarinet_fixture);
    REQUIRE(document);

    const auto first_bar = (*document)->read_music({.first_measure = 0, .measure_count = 1});
    REQUIRE(first_bar);
    const auto overflow = (*document)->read_music({.first_measure = 0, .measure_count = 3}, {.max_bytes = 1});
    REQUIRE(overflow, "{}", overflow.error().message.c_str());
    REQUIRE(overflow->window.measures.size() == 1u);
    CHECK(overflow->window.measures[0].measure.index == 0);
    CHECK(overflow->text.next_measure == 1);
    CHECK(overflow->text.text == print_window(*first_bar).text);

    // On the last bar, committing bar 0 leaves no remaining bars, so next_measure is unset.
    const auto last_bar = (*document)->read_music({.first_measure = 2, .measure_count = 1});
    REQUIRE(last_bar);
    for (bool clamp : {false, true}) {
        const auto last_page =
            (*document)->read_music({.first_measure = 2, .measure_count = clamp ? 10 : 1, .clamp_to_score_end = clamp}, {.max_bytes = 1});
        REQUIRE(last_page, "{}", last_page.error().message.c_str());
        REQUIRE(last_page->window.measures.size() == 1u);
        CHECK(last_page->window.measures[0].measure.index == 2);
        CHECK(!last_page->text.next_measure.has_value());
        CHECK(last_page->text.text == print_window(*last_bar).text);
    }
}

TEST("MusicRead/PagedReadExactByteBoundaryAndTailHeadingOverhead") {
    constexpr loia::StrView bar_quarters = "<Measure><voice>"
                                           "<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>"
                                           "<Chord><durationType>quarter</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>"
                                           "<Chord><durationType>quarter</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>"
                                           "<Chord><durationType>quarter</durationType><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord>"
                                           "</voice></Measure>";
    loia::String bars = "<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>"
                        "<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>"
                        "<Chord><durationType>quarter</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>"
                        "<Chord><durationType>quarter</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>"
                        "<Chord><durationType>quarter</durationType><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord>"
                        "</voice></Measure>";
    bars += bar_quarters;
    bars += bar_quarters;
    auto document = open_fixture(piano_score_xml(bars));
    REQUIRE(document);
    REQUIRE(!refused((*document)->edit(make_batch(add_mark(HairpinMark{"crescendo"}, onset(0, 1), onset(2, 1)),
                                                  AddVolta{MeasureIndex{2}, MeasureIndex{2}, loia::Vec<int>::of(1)}))));

    const auto full = (*document)->read_music({.measure_count = 3});
    const auto first_two = (*document)->read_music({.measure_count = 2});
    REQUIRE((full && first_two));
    const auto printed_01 = print_window(*first_two);
    const auto printed_012 = print_window(*full);

    constexpr loia::usize tail_heading_overhead = 17;
    constexpr loia::usize sep_bytes = 4; // " \xc2\xb7 "

    // Bar 1 introduces the first spanner, charging tail_heading_overhead (17) + separator (4) + label.
    const auto sp_pos_01 = printed_01.text.find("\nSpanners: ");
    REQUIRE(sp_pos_01.has_value());
    const loia::usize body_01 = *sp_pos_01 + 1;
    const loia::usize sp_label_len = printed_01.text.size() - (*sp_pos_01 + 1 + loia::StrView("Spanners: ").size());
    const loia::usize owned_1 = sep_bytes + sp_label_len;
    const loia::usize exact_1 = body_01 + tail_heading_overhead + owned_1;

    const auto fit_1 = (*document)->read_music({.measure_count = 3}, {.max_bytes = exact_1});
    const auto drop_1 = (*document)->read_music({.measure_count = 3}, {.max_bytes = exact_1 - 1});
    REQUIRE((fit_1 && drop_1));
    CHECK(fit_1->window.measures.size() == 2u);
    CHECK(fit_1->window.spanners.size() == 1u);
    CHECK(fit_1->window.voltas.empty());
    CHECK(fit_1->text.next_measure == 2);
    CHECK(fit_1->text.text == print_window(*full, {.max_bytes = exact_1}).text);
    CHECK(drop_1->window.measures.size() == 1u);
    CHECK(drop_1->window.spanners.empty());
    CHECK(drop_1->window.voltas.empty());
    CHECK(drop_1->text.next_measure == 1);
    CHECK(drop_1->text.text == print_window(*full, {.max_bytes = exact_1 - 1}).text);

    // Bar 2 introduces a volta after tail_ is already non-zero, so tail_heading_overhead is not charged again.
    const auto sp_pos_012 = printed_012.text.find("\nSpanners: ");
    const auto vo_pos_012 = printed_012.text.find("\nVoltas: ");
    REQUIRE((sp_pos_012.has_value() && vo_pos_012.has_value()));
    const loia::usize body_012 = *sp_pos_012 + 1;
    const loia::usize vo_label_len = printed_012.text.size() - (*vo_pos_012 + 1 + loia::StrView("Voltas: ").size());
    const loia::usize owned_2 = sep_bytes + vo_label_len;
    const loia::usize exact_2 = body_012 + tail_heading_overhead + owned_1 + owned_2;

    const auto fit_2 = (*document)->read_music({.measure_count = 3}, {.max_bytes = exact_2});
    const auto drop_2 = (*document)->read_music({.measure_count = 3}, {.max_bytes = exact_2 - 1});
    REQUIRE((fit_2 && drop_2));
    CHECK(fit_2->window.measures.size() == 3u);
    CHECK(fit_2->window.spanners.size() == 1u);
    CHECK(fit_2->window.voltas.size() == 1u);
    CHECK(!fit_2->text.next_measure.has_value());
    CHECK(fit_2->text.text == print_window(*full, {.max_bytes = exact_2}).text);
    CHECK(drop_2->window.measures.size() == 2u);
    CHECK(drop_2->window.spanners.size() == 1u);
    CHECK(drop_2->window.voltas.empty());
    CHECK(drop_2->text.next_measure == 2);
    CHECK(drop_2->text.text == print_window(*full, {.max_bytes = exact_2 - 1}).text);
}

TEST("MusicRead/PagedReadMultiPartLargeSparseAndDenseTruncation") {
    // Part A: 200-bar 2-part score with tuplets, crossing/mid-window/note-owned spanners, and voltas.
    {
        loia::String xml = R"(<museScore version="5.00"><Score><Division>480</Division>
<Part id="1"><Staff/><trackName>Violin</trackName><Instrument id="violin"/></Part>
<Part id="2"><Staff/><trackName>Cello</trackName><Instrument id="violoncello"/></Part>)";
        constexpr loia::StrView quarter_bar =
            "<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>"
            "<Chord><durationType>quarter</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>"
            "<Chord><durationType>quarter</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>"
            "<Chord><durationType>quarter</durationType><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord>";
        constexpr loia::StrView tuplet_bar =
            "<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>"
            "<Chord><durationType>quarter</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>"
            "<Chord><durationType>quarter</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>"
            "<Tuplet><normalNotes>2</normalNotes><actualNotes>3</actualNotes><baseNote>eighth</baseNote></Tuplet>"
            "<Chord><durationType>eighth</durationType><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord>"
            "<Chord><durationType>eighth</durationType><Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>"
            "<Chord><durationType>eighth</durationType><Note><pitch>69</pitch><tpc>17</tpc></Note></Chord><endTuplet/>";
        xml += "<Staff id=\"1\">";
        for (int bar = 0; bar < 200; ++bar) {
            xml += "<Measure><voice>";
            if (bar == 0) xml += "<TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>";
            if (bar == 2 || bar == 135 || bar == 190) {
                xml += tuplet_bar;
            } else if (bar == 1 || bar == 3 || bar == 127 || bar == 130 || bar == 185 || bar == 188) {
                xml += quarter_bar;
            } else {
                xml += "<Rest><durationType>measure</durationType><duration>1/1</duration></Rest>";
            }
            xml += "</voice></Measure>";
        }
        xml += "</Staff><Staff id=\"2\">";
        for (int bar = 0; bar < 200; ++bar) {
            xml += "<Measure><voice>";
            if (bar == 0) xml += "<TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>";
            xml += "<Rest><durationType>measure</durationType><duration>1/1</duration></Rest>";
            xml += "</voice></Measure>";
        }
        xml += "</Staff></Score></museScore>";

        auto document = open_fixture(xml);
        REQUIRE(document, "{}", document.error().message.c_str());
        REQUIRE(!refused((*document)->edit(make_batch(
            add_mark(HairpinMark{"crescendo"}, onset(0, 1), onset(0, 3)), add_mark(SlurMark{}, onset(0, 1), onset(0, 3)),
            add_mark(GlissandoMark{"wavy", "slide"}, onset(3, 1), onset(0, 2)),
            add_mark(HairpinMark{"diminuendo"}, onset(0, 127), onset(0, 130)), add_mark(GlissandoMark{}, onset(0, 135), onset(1, 135)),
            add_mark(HairpinMark{"crescendo"}, onset(0, 185), onset(0, 188)), add_mark(GlissandoMark{}, onset(0, 190), onset(1, 190)),
            AddVolta{MeasureIndex{5}, MeasureIndex{6}, loia::Vec<int>::of(1)},
            AddVolta{MeasureIndex{186}, MeasureIndex{187}, loia::Vec<int>::of(2)}))));

        // Build reference full 200-bar window from two unbudgeted chunks.
        auto c1 = (*document)->read_music({.first_measure = 0, .measure_count = 128});
        auto c2 = (*document)->read_music({.first_measure = 128, .measure_count = 72});
        REQUIRE((c1 && c2));
        MusicWindow merged = loia::move(*c1);
        for (auto &bar : c2->measures) merged.measures.push_back(loia::move(bar));
        for (auto &t : c2->tuplets) merged.tuplets.push_back(loia::move(t));
        for (auto &s : c2->spanners) {
            if (s.start.at.measure_index >= 128) merged.spanners.push_back(loia::move(s));
        }
        for (auto &v : c2->voltas) {
            if (v.start.measure_index >= 128) merged.voltas.push_back(loia::move(v));
        }

        for (bool ids : {false, true}) {
            // 1. Sparse >128 bars fits within large budget in one single pass.
            const auto all =
                (*document)->read_music({.first_measure = 0, .measure_count = loia::max_value<loia::i32>(), .clamp_to_score_end = true},
                                        {.ids = ids, .max_bytes = 256 * 1024});
            REQUIRE(all, "{}", all.error().message.c_str());
            CHECK(!all->text.next_measure.has_value());
            CHECK(all->window.measures.size() == 200u);
            CHECK(all->window.tuplets.size() == 3u);
            CHECK(all->window.spanners.size() == 7u);
            CHECK(all->window.voltas.size() == 2u);
            const auto ref_all = print_window(merged, {.ids = ids, .max_bytes = 256 * 1024});
            CHECK(all->text.text == ref_all.text);

            // 2. Truncation right on bar 135 (after bar 134 fits) forces bar 135 to be read and rolled back
            //    cleanly with its newly introduced tuplet and note-owned glissando discarded.
            const auto pre135 = (*document)->read_music({.first_measure = 0, .measure_count = 135}, {.ids = ids, .max_bytes = 256 * 1024});
            REQUIRE(pre135);
            const auto cut_135_budget = pre135->text.text.size() + 10;
            const auto cut =
                (*document)->read_music({.first_measure = 0, .measure_count = loia::max_value<loia::i32>(), .clamp_to_score_end = true},
                                        {.ids = ids, .max_bytes = cut_135_budget});
            REQUIRE(cut, "{}", cut.error().message.c_str());
            const auto ref_cut = print_window(merged, {.ids = ids, .max_bytes = cut_135_budget});
            REQUIRE(cut->text.next_measure.has_value());
            CHECK(*cut->text.next_measure == 135);
            CHECK(cut->text.next_measure == ref_cut.next_measure);
            CHECK(cut->text.text == ref_cut.text);
            CHECK(cut->window.measures.size() == 135u);
            CHECK(cut->window.tuplets.size() == 1u);
            CHECK(cut->window.tuplets[0].id == merged.tuplets[0].id);
            CHECK(cut->window.spanners.size() == 4u);
            CHECK(cut->window.voltas.size() == 1u);
            CHECK(cut->window.voltas[0].id == merged.voltas[0].id);

            // 3. Truncation between bar 136 and bar 185 keeps 2 tuplets and drops bar 185+ spanners/voltas/tuplets.
            const auto bar_160_pos = ref_all.text.find("\nBar 160");
            REQUIRE(bar_160_pos.has_value());
            const auto mid =
                (*document)->read_music({.first_measure = 0, .measure_count = loia::max_value<loia::i32>(), .clamp_to_score_end = true},
                                        {.ids = ids, .max_bytes = *bar_160_pos});
            REQUIRE(mid);
            const auto ref_mid = print_window(merged, {.ids = ids, .max_bytes = *bar_160_pos});
            REQUIRE(mid->text.next_measure.has_value());
            CHECK(mid->text.next_measure == ref_mid.next_measure);
            CHECK(mid->text.text == ref_mid.text);
            CHECK(*mid->text.next_measure > 135);
            CHECK(*mid->text.next_measure < 185);
            CHECK(mid->window.tuplets.size() == 2u);
            CHECK(mid->window.spanners.size() == 5u);
            CHECK(mid->window.voltas.size() == 1u);

            // 4. Mid-window start at bar 2 captures incoming crossing HairPin, Slur, and note-owned Glissando with "←".
            const auto unbudgeted_mid = (*document)->read_music({.first_measure = 2, .measure_count = 10});
            REQUIRE(unbudgeted_mid);
            const auto crossing = (*document)->read_music({.first_measure = 2, .measure_count = 10}, {.ids = ids, .max_bytes = 512});
            REQUIRE(crossing);
            const auto ref_crossing = print_window(*unbudgeted_mid, {.ids = ids, .max_bytes = 512});
            CHECK(crossing->text.next_measure == ref_crossing.next_measure);
            CHECK(crossing->text.text == ref_crossing.text);
            CHECK(crossing->text.text.contains("\xe2\x86\x90"
                                               "HairPin(crescendo)"));
            CHECK(crossing->text.text.contains("\xe2\x86\x90"
                                               "Slur"));
            CHECK(crossing->text.text.contains("\xe2\x86\x90"
                                               "Glissando(wavy)"));
        }
    }

    // Part B: Dense ReadBudget truncation on bar k > 0 stops cleanly and allows resuming; bar 0 still returns RESOURCE_LIMIT.
    {
        loia::String bars;
        for (int bar = 0; bar < 16; ++bar) {
            if (bar == 10) {
                bars += "<Measure><voice>"
                        "<Tuplet><normalNotes>2</normalNotes><actualNotes>3</actualNotes><baseNote>eighth</baseNote></Tuplet>"
                        "<Chord><durationType>eighth</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>"
                        "<Chord><durationType>eighth</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>"
                        "<Chord><durationType>eighth</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord><endTuplet/>"
                        "<Rest><durationType>half</durationType><dots>1</dots></Rest></voice></Measure>";
            } else {
                bars += "<Measure><voice><Rest><durationType>measure</durationType><duration>1/1</duration></Rest></voice></Measure>";
            }
        }
        auto document = open_fixture(piano_score_xml(bars));
        REQUIRE(document);
        for (auto *measure = read_test::master_of(**document).first_measure(); measure; measure = measure->next_measure()) {
            auto *segment = measure->first(engrave::score::SegmentType::CHORD_REST);
            REQUIRE(segment != nullptr);
            for (int row = 0; row < 3000; ++row) {
                auto *mark = engrave::score::Factory::create_staff_text(segment);
                mark->set_track(0);
                mark->set_plain_text(loia::String("m"));
                segment->add(mark);
            }
        }
        read_test::expect_code((*document)->read_music({.measure_count = 16}), ErrorCode::RESOURCE_LIMIT, "dense unbudgeted read");
        const auto page1 = (*document)->read_music({.measure_count = 16}, {.max_bytes = 64 * 1024 * 1024});
        REQUIRE(page1, "{}", page1.error().message.c_str());
        REQUIRE(page1->text.next_measure.has_value());
        CHECK(*page1->text.next_measure > 0);
        CHECK(*page1->text.next_measure <= 10);
        CHECK(page1->window.measures.size() == static_cast<loia::usize>(*page1->text.next_measure));
        CHECK(page1->window.tuplets.empty());

        const auto page2 = (*document)->read_music(
            {.first_measure = *page1->text.next_measure, .measure_count = 16 - *page1->text.next_measure}, {.max_bytes = 64 * 1024 * 1024});
        REQUIRE(page2, "{}", page2.error().message.c_str());
        CHECK(!page2->text.next_measure.has_value());
        CHECK(page2->window.measures.size() == static_cast<loia::usize>(16 - *page1->text.next_measure));
        CHECK(page2->window.tuplets.size() == 1u);

        // Bar 0 itself exceeding ReadBudget must still return RESOURCE_LIMIT.
        auto *bar0_seg = read_test::master_of(**document).first_measure()->first(engrave::score::SegmentType::CHORD_REST);
        REQUIRE(bar0_seg != nullptr);
        for (int row = 0; row < 31000; ++row) {
            auto *mark = engrave::score::Factory::create_staff_text(bar0_seg);
            mark->set_track(0);
            mark->set_plain_text(loia::String("x"));
            bar0_seg->add(mark);
        }
        read_test::expect_code((*document)->read_music({.measure_count = 16}, {.max_bytes = 64 * 1024 * 1024}), ErrorCode::RESOURCE_LIMIT,
                               "bar 0 dense read limit");
    }
}

TEST("MusicRead/PagedReadExplicitCountAndBoundsValidation") {
    auto document = open_fixture(clarinet_fixture);
    REQUIRE(document);

    // Explicit count that fits within budget leaves next_measure unset.
    const auto fits = (*document)->read_music({.first_measure = 0, .measure_count = 2}, {.max_bytes = 65536});
    const auto unbudgeted = (*document)->read_music({.first_measure = 0, .measure_count = 2});
    REQUIRE((fits && unbudgeted));
    CHECK(fits->window.measures.size() == 2u);
    CHECK(!fits->text.next_measure.has_value());
    CHECK(fits->text.text == print_window(*unbudgeted).text);

    // Explicit count that exceeds budget sets next_measure.
    const auto truncated = (*document)->read_music({.first_measure = 0, .measure_count = 3}, {.max_bytes = 1});
    REQUIRE(truncated);
    CHECK(truncated->window.measures.size() == 1u);
    CHECK(truncated->text.next_measure == 1);

    // Explicit count past EOF with clamp_to_score_end = false returns INVALID_ARGUMENT.
    read_test::expect_code(
        (*document)->read_music({.first_measure = 1, .measure_count = 5, .clamp_to_score_end = false}, {.max_bytes = 65536}),
        ErrorCode::INVALID_ARGUMENT, "paged count past score end");
    read_test::expect_code((*document)->read_music({.first_measure = 0, .measure_count = 0}, {.max_bytes = 65536}),
                           ErrorCode::INVALID_ARGUMENT, "paged zero count");

    // max_bytes == 0 still enforces the 128-measure cap and formats the full window otherwise.
    read_test::expect_code((*document)->read_music({.measure_count = 129}, {.max_bytes = 0}), ErrorCode::RESOURCE_LIMIT,
                           "unbudgeted paged measure limit");
    const auto full_zero = (*document)->read_music({.measure_count = 3}, {.max_bytes = 0});
    const auto full_raw = (*document)->read_music({.measure_count = 3});
    REQUIRE((full_zero && full_raw));
    CHECK(!full_zero->text.next_measure.has_value());
    CHECK(full_zero->text.text == print_window(*full_raw).text);
}

} // namespace
