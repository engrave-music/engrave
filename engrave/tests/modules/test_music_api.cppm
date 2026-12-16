// SPDX-License-Identifier: GPL-3.0-only
module;

#include <loia/macros/test.h>

export module engrave.test_music_api;

import loia;
import loia.test;
import engrave;
import engrave.score.dom;
import engrave.test_core;

export namespace music_api_test {

using Prop = loia::Pair<loia::String, engrave::Value>;

template <class Range, class ValueT, class Member>
auto find_member(Range &range, const ValueT &value, Member member) {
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
engrave::Batch make_batch(Args &&...ops) {
    return engrave::Batch{.ops = loia::Vec<engrave::Op>::of(engrave::Op(loia::forward<Args>(ops))...)};
}

template <typename... Args>
loia::Vec<Prop> make_props(Args &&...props) {
    return loia::Vec<Prop>::of(loia::forward<Args>(props)...);
}

inline engrave::Result<loia::Box<engrave::Document>> open_fixture(loia::StrView xml) {
    return engrave::test::core_env().engine->open(loia::as_bytes(loia::Span<const char>(xml.data(), xml.size())));
}

inline engrave::Result<loia::Box<engrave::Document>> lock_conflict_fixture() {
    return open_fixture(R"(<museScore version="5.00"><Score><Division>480</Division>
<Style><createMultiMeasureRests>1</createMultiMeasureRests></Style>
<Part id="1"><Staff/><trackName>Piano</trackName><Instrument id="piano"/></Part>
<Staff id="1">
<Measure><LayoutBreak><eid>S_1</eid><subtype>section</subtype><pause>4.5</pause>
<startWithLongNames>1</startWithLongNames><startWithMeasureOne>1</startWithMeasureOne>
<firstSystemIndentation>1</firstSystemIndentation></LayoutBreak>
<voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>whole</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord></voice></Measure>
<Measure><LayoutBreak><subtype>page</subtype></LayoutBreak>
<voice><Chord><durationType>whole</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord></voice></Measure>
<Measure><LayoutBreak><subtype>line</subtype></LayoutBreak>
<voice><Chord><durationType>whole</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord></voice></Measure>
<Measure><LayoutBreak><subtype>nobreak</subtype></LayoutBreak>
<voice><Chord><durationType>whole</durationType><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType><duration>1/1</duration></Rest></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType><duration>1/1</duration></Rest></voice></Measure>
</Staff></Score></museScore>)");
}

inline loia::String piano_score_xml(loia::StrView measures) {
    loia::String xml = R"(<museScore version="5.00"><Score><Division>480</Division>)"
                       R"(<Part id="1"><Staff/><trackName>Piano</trackName><Instrument id="piano"/></Part><Staff id="1">)";
    xml.append(measures);
    xml += "</Staff></Score></museScore>";
    return xml;
}

inline void add_linked_score(engrave::base::ZipWriter &writer, loia::StrView folder, loia::StrView name, loia::StrView instrument) {
    const auto xml = [&](loia::StrView staff) {
        return loia::format(R"(<museScore version="5.00"><Score><Division>480</Division><metaTag name="partName">{}</metaTag>
<Part id="1"><Staff>{}</Staff><trackName>{}</trackName><Instrument id="{}"/></Part>
<Staff id="1"><Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure></Staff></Score></museScore>)",
                            name, staff, name, instrument);
    };
    const auto add = [&](loia::StrView path, loia::StrView data) { writer.add_file(path, data.as_bytes()); };
    add("score.mscx", xml("<eid>S_A</eid>"));
    add("META-INF/container.xml", R"(<container><rootfiles><rootfile full-path="score.mscx"/></rootfiles></container>)");
    const auto base = loia::format("Excerpts/{}/{}", folder, folder);
    add(base + ".mscx", xml("<eid>S_B</eid><linkedTo>S_A</linkedTo>"));
    add(base + ".mss", R"(<museScore version="5.00"><Style/></museScore>)");
}

inline engrave::Result<loia::Box<engrave::Document>> reload(engrave::Document &document) {
    auto bytes = document.export_score({.format = engrave::Format::MSCZ});
    if (!bytes) return loia::Unexpected(loia::move(bytes.error()));
    return engrave::test::core_env().engine->open(*bytes);
}

inline void expect_fraction(engrave::Fraction fraction, loia::i64 num, loia::i64 den) {
    CHECK(fraction.num == num);
    CHECK(fraction.den == den);
}

inline void expect_pitch(const engrave::SpelledPitch &pitch, engrave::StepName step, int alter, int octave) {
    CHECK(pitch.step == step);
    CHECK(pitch.alter == alter);
    CHECK(pitch.octave == octave);
}

inline engrave::PhraseEvent note_ev(engrave::Fraction dur, engrave::SpelledPitch p, bool tie = false) {
    return engrave::PhraseEvent{dur, loia::Vec<engrave::PhraseNote>::of(engrave::PhraseNote{p, tie})};
}

template <typename... Items>
engrave::PhraseLane lane_of(engrave::ElementId bar, engrave::Fraction offset, int staff, int voice, engrave::PitchDomain domain,
                            Items &&...items) {
    return engrave::PhraseLane{{bar, offset, staff, voice}, domain, loia::Vec<engrave::PhraseItem>::of(loia::forward<Items>(items)...)};
}

template <typename... Items>
engrave::PhraseLane lane_of(engrave::ElementId bar, engrave::Fraction offset, Items &&...items) {
    return lane_of(bar, offset, 0, 0, engrave::PitchDomain::Concert, loia::forward<Items>(items)...);
}

inline const engrave::score::Chord *chord_at(const engrave::score::Score &score, engrave::score::Fraction tick,
                                             engrave::score::track_idx_t track) {
    auto *rhythm = score.find_cr(tick, track);
    return rhythm && rhythm->is_chord() ? engrave::score::to_chord(rhythm) : nullptr;
}

inline constexpr engrave::SpelledPitch c4{engrave::StepName::C, 0, 4};
inline constexpr engrave::SpelledPitch e4{engrave::StepName::E, 0, 4};
inline constexpr engrave::SpelledPitch g4{engrave::StepName::G, 0, 4};

inline constexpr loia::StrView expressive_fixture = R"(<museScore version="5.00"><Score><Division>480</Division>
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

inline constexpr loia::StrView clarinet_fixture = R"(<museScore version="4.70">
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

inline constexpr loia::StrView drum_fixture = R"(<museScore version="4.70"><Score><Division>480</Division>
<Part id="1"><Staff><StaffType group="percussion"/></Staff><trackName>Kit</trackName>
<Instrument id="drumset"><useDrumset>1</useDrumset>
<Drum pitch="36"><name>Custom low drum</name><head>normal</head><line>4</line><stem>1</stem><voice>0</voice></Drum>
<Channel><program value="0"/></Channel></Instrument></Part>
<Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>quarter</durationType><Note><pitch>36</pitch><tpc>14</tpc></Note>
<Note><pitch>72</pitch><tpc>14</tpc></Note></Chord>
<Rest><durationType>half</durationType><dots>1</dots><duration>3/4</duration></Rest></voice></Measure></Staff>
</Score></museScore>)";

inline const engrave::Mark *find_mark(const engrave::MeasureMusic &measure, loia::StrView id) {
    const auto element = engrave::element_id_from_string(id);
    const auto found = find_member(measure.markings, element, &engrave::Mark::id);
    return found == measure.markings.end() ? nullptr : &*found;
}

// The element type of a line, e.g. "Slur" or "HairPin".
inline loia::String line_type(const engrave::Mark &line) {
    if (const auto *other = loia::get_if<engrave::OtherLineMark>(&line.body)) return other->type;
    return loia::String(engrave::mark_kind(line.body).element);
}

inline loia::String line_subtype(const engrave::Mark &line) {
    return loia::visit(
        [](const auto &body) -> loia::String {
            if constexpr (requires { loia::String(body.subtype); }) {
                return body.subtype;
            } else if constexpr (requires { body.subtype.has_value(); }) {
                return body.subtype.value_or(loia::String{});
            } else {
                return {};
            }
        },
        line.body);
}

inline auto find_line(const loia::Vec<engrave::Mark> &lines, loia::StrView type) {
    return find_if_in(lines, [&](const engrave::Mark &line) { return line_type(line) == type; });
}

// A mark with the body, anchored by the batch operands start and end.
template <class Body>
engrave::AddMark add_mark(Body body, engrave::Ref start, loia::Optional<engrave::Ref> end = {}, loia::Vec<Prop> props = {}) {
    return engrave::AddMark{
        .mark = {.body = loia::move(body)}, .start = loia::move(start), .end = loia::move(end), .props = loia::move(props)};
}

// A phrase marking at an onset of the measure the id names.
template <class Body>
engrave::Mark mark_at(Body body, engrave::ElementId bar, engrave::Fraction offset = {}, int staff = 0, int voice = 0) {
    return engrave::Mark{.start = {.at = {bar, offset, staff, voice}}, .body = loia::move(body)};
}

inline engrave::AddMark rich(engrave::AddMark op) {
    op.rich = true;
    return op;
}

inline engrave::AddMark scoped(engrave::AddMark op, engrave::MarkScope scope) {
    op.mark.scope = scope;
    return op;
}

inline bool refused(const engrave::Result<engrave::EditResult> &edit) { return !edit || edit->rejection.has_value(); }

inline engrave::Result<loia::Box<engrave::Document>> blank_pair() {
    return open_fixture(piano_score_xml(R"(<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Rest><durationType>measure</durationType><duration>1/1</duration></Rest></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType><duration>1/1</duration></Rest></voice></Measure>)"));
}

inline engrave::ElementAt onset(int quarter, int bar = 0) { return {.at = {{bar}, 0, 0, {quarter, 4}}, .offset_explicit = true}; }

inline engrave::EnterNotes single(int quarter, int midi, int bar = 0) {
    return engrave::EnterNotes{onset(quarter, bar).at, {1, 4}, loia::Vec<engrave::Pitch>::of(engrave::Pitch{midi})};
}

template <class T, class Predicate>
bool has_mark(const engrave::MeasureMusic &bar, Predicate predicate) {
    return any_of_in(bar.markings, [&](const engrave::Mark &row) {
        const auto *body = loia::get_if<T>(&row.body);
        return body && predicate(*body);
    });
}

inline engrave::ElementAt marking_at(loia::StrView type, int quarter = 0, int bar = 0) {
    auto ref = onset(quarter, bar);
    ref.type = loia::String(type);
    return ref;
}

inline void expect_refusal(engrave::Document &doc, engrave::Batch batch, engrave::ErrorCode code = engrave::ErrorCode::INVALID_ARGUMENT,
                           loia::StrView message = {}) {
    const auto revision = doc.revision();
    const auto result = doc.edit(batch, engrave::EditOptions{});
    REQUIRE(refused(result), "expected rejection containing '{}'", message);
    const auto &error = result ? result->rejection->error : result.error();
    CHECK(error.code == code, "{}", error.message);
    CHECK(error.message.contains(message), "expected '{}', got '{}'", message, error.message);
    CHECK(doc.revision() == revision);
}

} // namespace music_api_test
