
#include <loia/algo.h>
#include <loia/array.h>
#include <loia/box.h>
#include <loia/expected.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/test.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "engrave/tests/core_test_env.h"
#include "engrave/tests/read_test_fixture.h"
#include "engraving/dom/stafftext.h"
#include "engraving/dom/tempotext.h"

namespace {
using namespace engrave;

using Prop = loia::Pair<loia::String, Value>;

template <class Range, class Value, class Member>
auto find_member(Range &range, const Value &value, Member member) {
    return loia::find_if(range.begin(), range.end(), [&](const auto &item) noexcept { return item.*member == value; });
}

template <class Range, class Pred>
auto find_if_in(Range &range, Pred pred) {
    return loia::find_if(range.begin(), range.end(), pred);
}

template <class Range, class Pred>
loia::usize count_if_in(Range &range, Pred pred) {
    return loia::count_if(range.begin(), range.end(), pred);
}

template <class Range, class Pred>
bool any_of_in(Range &range, Pred pred) {
    return loia::any_of(range.begin(), range.end(), pred);
}

template <class Range, class Pred>
bool none_of_in(Range &range, Pred pred) {
    return loia::none_of(range.begin(), range.end(), pred);
}

template <typename... Args>
Batch make_batch(Args &&...ops) {
    return Batch{.ops = loia::Vec<Op>::of(Op(loia::forward<Args>(ops))...)};
}

template <typename... Args>
loia::Vec<Prop> make_props(Args &&...props) {
    return loia::Vec<Prop>::of(loia::forward<Args>(props)...);
}

Result<loia::Box<Document>> open_fixture(loia::StrView xml) {
    return test::core_env().engine->open(loia::as_bytes(loia::Span<const char>(xml.data(), xml.size())));
}

loia::String piano_score_xml(loia::StrView measures) {
    loia::String xml = R"(<museScore version="5.00"><Score><Division>480</Division>)"
                       R"(<Part id="1"><Staff/><trackName>Piano</trackName><Instrument id="piano"/></Part><Staff id="1">)";
    xml.append(measures);
    xml += "</Staff></Score></museScore>";
    return xml;
}

Result<loia::Box<Document>> reload(Document &document) {
    auto bytes = document.export_score({.format = Format::MSCZ});
    if (!bytes) return loia::Unexpected(loia::move(bytes.error()));
    return test::core_env().engine->open(*bytes);
}

void expect_fraction(Fraction fraction, loia::i64 num, loia::i64 den) {
    CHECK(fraction.num == num);
    CHECK(fraction.den == den);
}

void expect_pitch(const SpelledPitch &pitch, StepName step, int alter, int octave) {
    CHECK(pitch.step == step);
    CHECK(pitch.alter == alter);
    CHECK(pitch.octave == octave);
}

PhraseEvent note_ev(Fraction dur, SpelledPitch p, bool tie = false) {
    return PhraseEvent{dur, loia::Vec<PhraseNote>::of(PhraseNote{p, tie})};
}

template <typename... Items>
PhraseLane lane_of(ElementId bar, Fraction offset, int staff, int voice, PitchDomain domain, Items &&...items) {
    return PhraseLane{{bar, offset, staff, voice}, domain, loia::Vec<PhraseItem>::of(loia::forward<Items>(items)...)};
}

template <typename... Items>
PhraseLane lane_of(ElementId bar, Fraction offset, Items &&...items) {
    return lane_of(bar, offset, 0, 0, PitchDomain::Concert, loia::forward<Items>(items)...);
}

const mu::engraving::Chord *chord_at(const mu::engraving::Score &score, mu::engraving::Fraction tick, mu::engraving::track_idx_t track) {
    auto *rhythm = score.find_cr(tick, track);
    return rhythm && rhythm->is_chord() ? mu::engraving::to_chord(rhythm) : nullptr;
}

constexpr SpelledPitch c4{StepName::C, 0, 4};
constexpr SpelledPitch e4{StepName::E, 0, 4};
constexpr SpelledPitch g4{StepName::G, 0, 4};

constexpr loia::StrView expressive_fixture = R"(<museScore version="5.00"><Score><Division>480</Division>
<Part id="1"><Staff/><trackName>Upper</trackName><Instrument id="piano"/></Part>
<Part id="2"><Staff/><trackName>Lower</trackName><Instrument id="piano"/></Part>
<Staff id="1">
<Measure><startRepeat/><voice>
<BarLine><subtype>start-repeat</subtype></BarLine>
<Clef><eid>B_A</eid><concertClefType>G</concertClefType><transposingClefType>G</transposingClefType><isHeader>1</isHeader></Clef>
<TimeSig><eid>B_B</eid><sigN>4</sigN><sigD>4</sigD></TimeSig>
<KeySig><eid>B_C</eid><concertKey>-2</concertKey></KeySig>
<Tempo><eid>B_D</eid><tempo>2</tempo><text>Andante</text></Tempo>
<SystemText><eid>B_E</eid><text>With motion</text></SystemText>
<RehearsalMark><eid>B_F</eid><text>A</text></RehearsalMark>
<StaffText><eid>B_G</eid><text><b>leggiero</b> &amp; clear</text></StaffText>
<Expression><eid>B_H</eid><text>dolce</text></Expression>
<Harmony><eid>B_I</eid><harmonyInfo><root>14</root><name>m7</name></harmonyInfo></Harmony>
<FretDiagram><eid>C_A</eid><strings>6</strings><fretDiagram><string no="0"><dot fret="3">normal</dot></string></fretDiagram>
<Harmony><eid>C_B</eid><harmonyInfo><root>15</root><name>7</name></harmonyInfo></Harmony></FretDiagram>
<Dynamic><eid>B_J</eid><subtype>p</subtype></Dynamic>
<Fermata><eid>B_K</eid><subtype>fermataAbove</subtype></Fermata>
<Chord><eid>B_L</eid><durationType>16th</durationType><acciaccatura/>
<Note><pitch>62</pitch><tpc>16</tpc></Note><Articulation><eid>B_M</eid><subtype>articStaccatoAbove</subtype></Articulation></Chord>
<Chord><eid>B_N</eid><durationType>16th</durationType><acciaccatura/>
<Note><pitch>64</pitch><tpc>18</tpc></Note><Ornament><eid>B_O</eid><subtype>ornamentTurn</subtype></Ornament></Chord>
<Chord><eid>B_i</eid><durationType>eighth</durationType><grace8after/>
<Note><pitch>67</pitch><tpc>15</tpc></Note><Articulation><eid>B_j</eid><subtype>articTenutoAbove</subtype></Articulation></Chord>
<Chord><eid>B_P</eid><durationType>quarter</durationType>
<Note><pitch>65</pitch><tpc>13</tpc></Note><Note><pitch>69</pitch><tpc>17</tpc></Note>
<Articulation><eid>B_Q</eid><subtype>articAccentAbove</subtype></Articulation>
<Ornament><eid>B_R</eid><subtype>ornamentMordent</subtype></Ornament>
<Lyrics><eid>B_S</eid><syllabic>begin</syllabic><ticks_f>1/4</ticks_f><text>glo</text></Lyrics>
<Lyrics><eid>B_T</eid><no>1</no><text>light</text></Lyrics>
<Arpeggio><eid>B_U</eid><subtype>1</subtype></Arpeggio>
<TremoloSingleChord><eid>B_V</eid><subtype>r16</subtype></TremoloSingleChord>
</Chord>
<BarLine><subtype>normal</subtype></BarLine>
<Clef><eid>B_W</eid><concertClefType>F</concertClefType><transposingClefType>F</transposingClefType></Clef>
<Dynamic><eid>B_X</eid><subtype>mf</subtype><text>mezzoforte</text></Dynamic>
<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note>
<Lyrics><eid>B_Y</eid><syllabic>middle</syllabic><text>ri</text></Lyrics></Chord>
<Chord><durationType>half</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note>
<Lyrics><eid>B_Z</eid><syllabic>end</syllabic><text>a</text></Lyrics></Chord>
<BarLine><eid>B_a</eid><subtype>double</subtype></BarLine>
</voice><voice>
<Dynamic><eid>B_b</eid><subtype>sfz</subtype><voiceAssignment>currentVoiceOnly</voiceAssignment></Dynamic>
<Chord><durationType>whole</durationType><Note><pitch>55</pitch><tpc>15</tpc></Note></Chord>
</voice></Measure>
<Measure><endRepeat>2</endRepeat><voice>
<Dynamic><eid>B_c</eid><subtype>other</subtype><text>quasi niente</text></Dynamic>
<Chord><eid>B_d</eid><durationType>whole</durationType><duration>1/2</duration><Note><pitch>64</pitch><tpc>18</tpc></Note>
<TremoloTwoChord><eid>B_e</eid><subtype>c16</subtype></TremoloTwoChord></Chord>
<Chord><eid>B_f</eid><durationType>whole</durationType><duration>1/2</duration><Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>
<Clef><eid>B_g</eid><concertClefType>C3</concertClefType><transposingClefType>C3</transposingClefType></Clef>
<BarLine><subtype>end-repeat</subtype></BarLine>
</voice></Measure></Staff>
<Staff id="2"><Measure><voice><StaffText><eid>B_h</eid><text>bass only</text></StaffText>
<Rest><durationType>measure</durationType><duration>1/1</duration></Rest></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType><duration>1/1</duration></Rest></voice></Measure></Staff>
</Score></museScore>)";

const MarkMusic *find_mark(const MeasureMusic &measure, loia::StrView id) {
    const auto element = element_id_from_string(id);
    const auto found = find_member(measure.markings, element, &MarkMusic::id);
    return found == measure.markings.end() ? nullptr : &*found;
}

TEST("MusicRead/ExpressiveMarksCarryTheirAuthoredValuesAndAnchors") {
    auto document = open_fixture(expressive_fixture);
    REQUIRE(document, "{}", document.error().message.c_str());
    const auto courtesy = resolve(read_test::master_of(**document), *element_id_from_string("B_g"));
    REQUIRE(courtesy);
    mu::engraving::to_clef(courtesy->object)->set_is_courtesy(true);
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
    for (const auto [type, id] : {loia::Pair{mu::engraving::SegmentType::TIME_SIG_ANNOUNCE, "A_C"},
                                  loia::Pair{mu::engraving::SegmentType::KEY_SIG_ANNOUNCE, "A_D"}}) {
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
    auto *original = mu::engraving::to_engraving_item(system->object);
    auto *copy = original->clone();
    copy->set_track(mu::engraving::staff2track(1));
    mu::engraving::to_segment(original->ownership_parent())->add(copy);
    copy->link_to(original);
    const auto copy_id = from_engine(copy->assign_new_eid());

    auto *staff_text = mu::engraving::to_engraving_item(staff->object);
    master.eid_register()->remove_item(staff_text);
    auto *generated = mu::engraving::to_text_base(staff_text->clone());
    generated->set_plain_text(loia::String("layout copy"));
    generated->set_generated(true);
    mu::engraving::to_segment(staff_text->ownership_parent())->add(generated);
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
    auto *original = mu::engraving::to_engraving_item(dynamic->object);
    auto *copy = original->clone();
    copy->set_track(mu::engraving::staff2track(1));
    mu::engraving::to_segment(original->ownership_parent())->add(copy);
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
    auto *original = mu::engraving::to_text_base(item->object);
    auto *segment = mu::engraving::to_segment(original->ownership_parent());
    const loia::String text = loia::String::repeated('a', 8 * 1024);
    original->set_plain_text(loia::String(text.data(), text.size()));
    for (int i = 0; i < 1024; ++i) {
        auto *copy = original->clone();
        copy->set_track(mu::engraving::staff2track(1));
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
            auto *segment = measure->first(mu::engraving::SegmentType::CHORD_REST);
            REQUIRE(segment != nullptr);
            for (int row = 0; row < rows; ++row) {
                auto *mark = mu::engraving::Factory::create_staff_text(segment);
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

constexpr loia::StrView clarinet_fixture = R"(<museScore version="4.70">
<Score><Division>480</Division>
<Part id="1"><Staff/><trackName>Clarinet</trackName>
<Instrument id="clarinet"><instrumentId>wind.reed.clarinet.bflat</instrumentId>
<transposeDiatonic>-1</transposeDiatonic><transposeChromatic>-2</transposeChromatic>
<Channel><program value="71"/></Channel></Instrument></Part>
<Staff id="1">
<Measure len="1/8"><startRepeat/><voice>
<TimeSig><sigN>6</sigN><sigD>8</sigD></TimeSig><KeySig><concertKey>-2</concertKey></KeySig>
<Chord><durationType>eighth</durationType><Note><pitch>60</pitch><tpc>26</tpc><tpc2>28</tpc2>
<Spanner type="Tie"><Tie/><next><location><measures>1</measures></location></next></Spanner>
</Note></Chord></voice></Measure>
<Measure><endRepeat>3</endRepeat><voice>
<Chord><durationType>16th</durationType><acciaccatura/><Note><pitch>62</pitch><tpc>16</tpc><tpc2>18</tpc2></Note></Chord>
<Chord><durationType>eighth</durationType><grace8after/><Note><pitch>64</pitch><tpc>18</tpc><tpc2>20</tpc2></Note></Chord>
<Chord><durationType>eighth</durationType><Note><pitch>60</pitch><tpc>26</tpc><tpc2>28</tpc2>
<Spanner type="Tie"><prev><location><measures>-1</measures></location></prev></Spanner>
</Note></Chord>
<Tuplet><normalNotes>2</normalNotes><actualNotes>3</actualNotes><baseNote>eighth</baseNote></Tuplet>
<Chord><durationType>eighth</durationType><Note><pitch>59</pitch><tpc>7</tpc><tpc2>9</tpc2></Note></Chord>
<Rest><durationType>eighth</durationType></Rest>
<Chord><durationType>eighth</durationType><Note><pitch>62</pitch><tpc>16</tpc><tpc2>18</tpc2></Note></Chord>
<endTuplet/><Rest><durationType>quarter</durationType><dots>1</dots><duration>3/8</duration></Rest>
</voice><voice><Chord><durationType>half</durationType><dots>1</dots><duration>3/4</duration>
<Note><pitch>55</pitch><tpc>15</tpc><tpc2>17</tpc2></Note></Chord></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>
</Staff></Score></museScore>)";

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

constexpr loia::StrView drum_fixture = R"(<museScore version="4.70"><Score><Division>480</Division>
<Part id="1"><Staff><StaffType group="percussion"/></Staff><trackName>Kit</trackName>
<Instrument id="drumset"><useDrumset>1</useDrumset>
<Drum pitch="36"><name>Custom low drum</name><head>normal</head><line>4</line><stem>1</stem><voice>0</voice></Drum>
<Channel><program value="0"/></Channel></Instrument></Part>
<Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>quarter</durationType><Note><pitch>36</pitch><tpc>14</tpc></Note>
<Note><pitch>72</pitch><tpc>14</tpc></Note></Chord>
<Rest><durationType>half</durationType><dots>1</dots><duration>3/4</duration></Rest></voice></Measure></Staff>
</Score></museScore>)";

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
        CHECK((loia::get<PitchedNote>(notes[0].pitch).midi) == 60);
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
        auto *segment = measure->first(mu::engraving::SegmentType::CHORD_REST);
        REQUIRE(segment != nullptr);
        for (int row = 0; row < tempos_per_bar; ++row) {
            auto *tempo = mu::engraving::Factory::create_tempo_text(segment);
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
    REQUIRE(read_test::master_of(**document).staff(1)->time_stretch({0, 1}) == mu::engraving::Fraction(2, 1));
    const auto outline = (*document)->outline();
    REQUIRE(outline);
    CHECK(outline->measures[0].duration == (Fraction{1, 1}));
    Phrase phrase{.lanes = loia::Vec<PhraseLane>::of(
                      lane_of(outline->measures[0].id, {0, 1}, 1, 1, PitchDomain::Concert, note_ev({1, 1}, c4), BarCheck{}))};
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
                                loia::Vec<PhraseGrace>::of(PhraseGrace{GraceKind::Grace8After, {1, 8}, loia::Vec<EntryPitch>::of(e4)})}),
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
        .members = loia::Vec<PhraseEvent>::of(
            PhraseEvent{{1, 8},
                        loia::Vec<PhraseNote>::of(PhraseNote{c4, true}, PhraseNote{g4}),
                        loia::Vec<PhraseGrace>::of(PhraseGrace{GraceKind::Appoggiatura, {1, 8}, loia::Vec<EntryPitch>::of(e4)},
                                                   PhraseGrace{GraceKind::Acciaccatura, {1, 16}, loia::Vec<EntryPitch>::of(g4)}),
                        loia::Vec<PhraseGrace>::of(PhraseGrace{GraceKind::Grace8After, {1, 8}, loia::Vec<EntryPitch>::of(c4)},
                                                   PhraseGrace{GraceKind::Grace16After, {1, 16}, loia::Vec<EntryPitch>::of(e4)})},
            PhraseEvent{{1, 8},
                        loia::Vec<PhraseNote>::of(PhraseNote{c4}),
                        loia::Vec<PhraseGrace>::of(PhraseGrace{GraceKind::Appoggiatura, {1, 8}, loia::Vec<EntryPitch>::of(c4)})},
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
    auto document = test::core_env().engine->open(loia::String(ENGRAVE_TEST_SOURCE_ROOT) + "/tests/data/inputs/golden/linked_parts.mscx");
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

} // namespace
