#include <loia/flat_set.h>

#include "engraving/infrastructure/domchildren.h"
#include "read_test_fixture.h"

using namespace read_test;

// A leading omitted rest must remain part of the triplet. Otherwise measure
// repair starts its duration at tick 320 and overwrites the A4 at tick 1280.
TEST(Read, TupletNumberStyleLivesOnSourceBeforeLayoutAndAfterDisplayRemoval) {
    constexpr std::string_view fixture = R"(<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff><StaffType group="pitched"/></Staff><Instrument id="piano"><Channel><program value="0"/></Channel></Instrument></Part>
<Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Tuplet><normalNotes>2</normalNotes><actualNotes>3</actualNotes><baseNote>quarter</baseNote>
<Number><size>12</size></Number><size>15</size></Tuplet>
<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
<endTuplet/><Rest><durationType>half</durationType></Rest></voice></Measure></Staff></Score></museScore>)";
    for (const std::string version : {"4.60", "5.00"}) {
        auto xml = std::string(fixture);
        xml.replace(xml.find("5.00"), 4, version);
        auto document = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(document) << document.error().message.c_str();
        auto &master = master_of(**document);
        auto *chord = mu::engraving::to_chord(master.first_measure()->first(mu::engraving::SegmentType::CHORD_REST)->element(0));
        auto *tuplet = chord->tuplet();
        ASSERT_NE(tuplet, nullptr);
        EXPECT_DOUBLE_EQ(tuplet->get_property(mu::engraving::Pid::FONT_SIZE).to_double(), 15.0);
        const auto flags = tuplet->property_flags(mu::engraving::Pid::FONT_SIZE);
        EXPECT_EQ(tuplet->number(), nullptr);
        EXPECT_FALSE(tuplet->has_layout_data());
        EXPECT_DOUBLE_EQ(tuplet->get_property(mu::engraving::Pid::FONT_SIZE).to_double(), 15.0);
        EXPECT_EQ(tuplet->property_flags(mu::engraving::Pid::FONT_SIZE), flags);
        std::unique_ptr<mu::engraving::Tuplet> copy(tuplet->clone());
        EXPECT_DOUBLE_EQ(copy->get_property(mu::engraving::Pid::FONT_SIZE).to_double(), 15.0);
        ASSERT_TRUE((*document)->page_count());
        ASSERT_NE(tuplet->number(), nullptr);
        EXPECT_DOUBLE_EQ(tuplet->number()->font_size, 15.0);
        EXPECT_EQ(tuplet->property_flags(mu::engraving::Pid::FONT_SIZE), flags);
    }
}

TEST(Read, HiddenLeadingTupletRestPreservesFollowingNotes) {
    constexpr std::string_view fixture = R"mscx(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff><StaffType group="pitched"/></Staff><Instrument id="piano"><Channel><program value="0"/></Channel></Instrument></Part>
<Staff id="1"><Measure><voice>
<TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Tuplet><normalNotes>2</normalNotes><actualNotes>3</actualNotes><baseNote>quarter</baseNote></Tuplet>
<location><fractions>1/6</fractions></location>
<Chord><durationType>quarter</durationType><Note><pitch>74</pitch><tpc>16</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>72</pitch><tpc>14</tpc></Note></Chord>
<endTuplet/>
<Tuplet><normalNotes>2</normalNotes><actualNotes>3</actualNotes><baseNote>quarter</baseNote></Tuplet>
<Chord><durationType>quarter</durationType><Note><pitch>72</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>69</pitch><tpc>17</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>
<endTuplet/>
</voice></Measure></Staff></Score></museScore>
)mscx";
    for (const std::string version : {"5.00", "4.60"}) {
        SCOPED_TRACE(version);
        std::string xml(fixture);
        ASSERT_FALSE(xml.empty());
        xml.replace(xml.find("5.00"), 4, version);
        auto document = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(document) << document.error().message.c_str();
        engrave::Query query;
        query.types = loia::Vec<loia::String>::of("Note");
        query.props = loia::Vec<loia::String>::of("pitch");
        const auto notes = (*document)->query(query);
        ASSERT_TRUE(notes);
        loia::BTreeMultiSet<Row> actual;
        query_rows(notes->elements, actual);
        const Row expected_rows[] = {note_row(320, 0, 0, 74), note_row(640, 0, 0, 72), note_row(960, 0, 0, 72), note_row(1280, 0, 0, 69),
                                     note_row(1600, 0, 0, 67)};
        const auto expected = loia::BTreeMultiSet<Row>::from_span(expected_rows);
        EXPECT_EQ(actual, expected);
        query.types = loia::Vec<loia::String>::of("Chord");
        const auto chords = (*document)->query(query);
        ASSERT_TRUE(chords);
        ASSERT_EQ(chords->elements.size(), 5u);
        for (const auto &chord : chords->elements) EXPECT_EQ(ticks_of(chord.duration), 320);
        query.types = loia::Vec<loia::String>::of("Rest");
        const auto rests = (*document)->query(query);
        ASSERT_TRUE(rests);
        ASSERT_EQ(rests->elements.size(), 1u);
        EXPECT_EQ(ticks_of(rests->elements.front().tick), 0);
        EXPECT_EQ(ticks_of(rests->elements.front().duration), 320);
        const auto saved = (*document)->export_score({.format = engrave::Format::MSCZ});
        ASSERT_TRUE(saved);
        auto reopened = g_engine->open(*saved);
        ASSERT_TRUE(reopened);
        query.types = loia::Vec<loia::String>::of("Note");
        const auto roundtrip = (*reopened)->query(query);
        ASSERT_TRUE(roundtrip);
        actual.clear();
        query_rows(roundtrip->elements, actual);
        EXPECT_EQ(actual, expected);
    }
}

TEST(Read, MusicXmlDynamicsVelocityIsBoundedBeforeConversion) {
    struct Case {
        const char *value;
        int direction;
        int note;
    };

    const std::string canceled = "0." + std::string(1000, '0') + "5e1001";
    const Case cases[] = {
        {"0", 96, 1},
        {"-10", 96, 1},
        {"5", 5, 5},
        {"50", 45, 45},
        {"100", 90, 90},
        {"110", 99, 99},
        {"+5e1", 45, 45},
        {" 50 ", 45, 45},
        {".5", 96, 1},
        {"0.6", 1, 1},
        {"50.6", 46, 46},
        {"200", 127, 127},
        {"10000000000", 127, 127},
        {"1e308", 127, 127},
        {"-1e308", 96, 1},
        {"garbage", 96, 1},
        {"50garbage", 96, 1},
        {"", 96, 1},
        {"NaN", 96, 1},
        {"INF", 96, 1},
        {"-INF", 96, 1},
        {"1e999", 127, 127},
        {"-1e999", 96, 1},
        {"1e-999", 96, 1},
        {"1e9999999999999999999", 127, 127},
        {"1e-9999999999999999999", 96, 1},
        {"1e+", 96, 1},
        {"+-1", 96, 1},
        {"5 0", 96, 1},
        {"&#x9;50&#xA;", 45, 45},
        {canceled.c_str(), 5, 5},
    };
    for (const auto &c : cases) {
        SCOPED_TRACE(c.value);
        const auto direction = to_std_string(loia::format(
            R"(<direction><direction-type><dynamics><f/></dynamics></direction-type><sound dynamics="{}"/></direction>)", c.value));
        auto opened = g_engine->open(as_bytes(dynamics_musicxml(direction, "", to_std_string(loia::format("dynamics=\"{}\"", c.value)))),
                                     {.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(opened);
        const auto check = [&](engrave::Document &document) {
            const auto dynamics = imported_dynamics(document);
            ASSERT_EQ(dynamics.size(), 1u);
            EXPECT_EQ(dynamics.front()->get_property(mu::engraving::Pid::VELOCITY).to_int(), c.direction);
            engrave::Query query;
            query.types = loia::Vec<loia::String>::of("Note");
            const auto notes = document.query(query);
            ASSERT_TRUE(notes);
            ASSERT_EQ(notes->elements.size(), 1u);
            const auto note = engrave::resolve(master_of(document), notes->elements.front().id);
            ASSERT_TRUE(note);
            EXPECT_EQ(static_cast<mu::engraving::Note *>(note->object)->user_velocity(), c.note);
        };
        check(**opened);
        for (auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
            auto reopened = dynamics_native_roundtrip(**opened, "", format);
            ASSERT_TRUE(reopened);
            check(**reopened);
        }
    }
    auto plain = g_engine->open(as_bytes(dynamics_musicxml("", "")), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(plain);
    engrave::Query query;
    query.types = loia::Vec<loia::String>::of("Note");
    const auto notes = (*plain)->query(query);
    ASSERT_TRUE(notes);
    ASSERT_EQ(notes->elements.size(), 1u);
    const auto note = engrave::resolve(master_of(**plain), notes->elements.front().id);
    ASSERT_TRUE(note);
    EXPECT_EQ(static_cast<mu::engraving::Note *>(note->object)->user_velocity(), 0);

    const std::string long_number(100000, '9');
    const auto direction = to_std_string(loia::format(
        R"(<direction><direction-type><dynamics><f/></dynamics></direction-type><sound dynamics="{}"/></direction>)", long_number));
    auto large = g_engine->open(as_bytes(dynamics_musicxml(direction, "")), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(large);
    const auto dynamics = imported_dynamics(**large);
    ASSERT_EQ(dynamics.size(), 1u);
    EXPECT_EQ(dynamics.front()->velocity(), 127);
}

TEST(Read, MusicXmlDynamicsContainersAndLiteralSafety) {
    using mu::engraving::DynamicType;

    struct Case {
        const char *children;
        const char *xml;
        DynamicType type;
    };

    const Case cases[] = {
        {"<ff/><pp/>", "<sym>dynamicForte</sym><sym>dynamicForte</sym><sym>dynamicPiano</sym><sym>dynamicPiano</sym>", DynamicType::OTHER},
        {"<f/><p/>", "<sym>dynamicForte</sym><sym>dynamicPiano</sym>", DynamicType::FP},
        {"<other-dynamics>A &amp; <![CDATA[B < C]]><!--split--> tail</other-dynamics>", "A &amp; B &lt; C tail", DynamicType::OTHER},
        {"<other-dynamics> f </other-dynamics>", " <sym>dynamicForte</sym> ", DynamicType::F},
        {"<other-dynamics>s<![CDATA[f]]>z</other-dynamics>", "<sym>dynamicSforzando</sym><sym>dynamicForte</sym><sym>dynamicZ</sym>",
         DynamicType::SFZ},
        {"<other-dynamics>sempre f</other-dynamics>", "sempre <sym>dynamicForte</sym>", DynamicType::F},
        {"<other-dynamics>sempre f &lt;subito&gt;</other-dynamics>", "sempre <sym>dynamicForte</sym> &lt;subito&gt;", DynamicType::F},
        {"<other-dynamics>&lt;subito&gt; f</other-dynamics>", "&lt;subito&gt; <sym>dynamicForte</sym>", DynamicType::F},
        {"<other-dynamics>p&lt;sym&gt;f&lt;/sym&gt;</other-dynamics>", "<sym>dynamicPiano</sym>&lt;sym&gt;f&lt;/sym&gt;", DynamicType::P},
        {"<other-dynamics>&lt;subito&gt; f &lt;dolce&gt;</other-dynamics>", "&lt;subito&gt; <sym>dynamicForte</sym> &lt;dolce&gt;",
         DynamicType::F},
        {"<other-dynamics>dolce &lt; f</other-dynamics>", "dolce &lt; <sym>dynamicForte</sym>", DynamicType::F},
        {"<other-dynamics>&lt;b&gt;&lt;b&gt;x&lt;/b&gt; f &lt;/b&gt; p</other-dynamics>",
         "&lt;b&gt;&lt;b&gt;x&lt;/b&gt; f &lt;/b&gt; <sym>dynamicPiano</sym>", DynamicType::P},
        {"<other-dynamics>~LITERAL_0_0~ &lt;x/&gt; ~LITERAL_1_0~ &lt;y/&gt; f</other-dynamics>",
         "~LITERAL_0_0~ &lt;x/&gt; ~LITERAL_1_0~ &lt;y/&gt; <sym>dynamicForte</sym>", DynamicType::F},
        {"<sf/><mp/>", "<sym>dynamicSforzando</sym><sym>dynamicForte</sym><sym>dynamicMezzo</sym><sym>dynamicPiano</sym>",
         DynamicType::OTHER},
        {"<sfz/>", "<sym>dynamicSforzando</sym><sym>dynamicForte</sym><sym>dynamicZ</sym>", DynamicType::SFZ},
        {"<sf/><p/>", "<sym>dynamicSforzando</sym><sym>dynamicForte</sym><sym>dynamicPiano</sym>", DynamicType::SFP},
        {"<f/>", "<sym>dynamicForte</sym>", DynamicType::F},
        {"<other-dynamics smufl=\"dynamicForteSuffix\">fallback</other-dynamics>", "fallback", DynamicType::OTHER},
        {"<other-dynamics smufl=\"dynamicForte&#x100;\">fallback</other-dynamics>", "fallback", DynamicType::OTHER},
        {"<other-dynamics smufl=\"unknownSymbol\">A &amp; B</other-dynamics>", "A &amp; B", DynamicType::OTHER},
        {"<other-dynamics smufl=\"ornamentPrallMordent\">fallback</other-dynamics>", "fallback", DynamicType::OTHER},
        {"<other-dynamics smufl=\"noteheadBlack\"/>", "<sym>noteheadBlack</sym>", DynamicType::OTHER},
        {"<other-dynamics smufl=\"dynamicForte\"/>", "<sym>dynamicForte</sym>", DynamicType::F},
        {"<other-dynamics smufl=\"dynamicSforzato\"/>", "<sym>dynamicSforzato</sym>", DynamicType::OTHER},
        {"<other-dynamics>sfz</other-dynamics>", "<sym>dynamicSforzando</sym><sym>dynamicForte</sym><sym>dynamicZ</sym>", DynamicType::SFZ},
        {"<other-dynamics>A &amp; B &lt; C</other-dynamics>", "A &amp; B &lt; C", DynamicType::OTHER},
        {"<mystery/>", "mystery", DynamicType::OTHER},
        {"<other-dynamics>&lt;sym&gt;dynamicForte&lt;/sym&gt;</other-dynamics>", "&lt;sym&gt;dynamicForte&lt;/sym&gt;", DynamicType::OTHER},
        {"<other-dynamics>&lt;sym&gt;f&lt;/sym&gt;</other-dynamics>", "&lt;sym&gt;f&lt;/sym&gt;", DynamicType::OTHER},
        {"<p/><other-dynamics>&lt;sym&gt;f&lt;/sym&gt;</other-dynamics>", "<sym>dynamicPiano</sym>&lt;sym&gt;f&lt;/sym&gt;",
         DynamicType::P},
        {"<other-dynamics>&lt;b&gt;loud&lt;/b&gt; &amp; prose</other-dynamics>", "&lt;b&gt;loud&lt;/b&gt; &amp; prose", DynamicType::OTHER},
        {"<p/><other-dynamics> prose</other-dynamics>", "<sym>dynamicPiano</sym> prose", DynamicType::P},
        {"<other-dynamics smufl=\"bad&lt;/sym&gt;&lt;b&gt;\">A &amp; B</other-dynamics>", "A &amp; B", DynamicType::OTHER},
    };
    for (bool notation : {false, true}) {
        for (const auto &c : cases) {
            SCOPED_TRACE(loia::format("notation={}, {}", notation, c.children).c_str());
            const auto container = to_std_string(loia::format("<dynamics>{}</dynamics>", c.children));
            const auto direction = to_std_string(loia::format("<direction><direction-type>{}</direction-type></direction>", container));
            const auto xml = dynamics_musicxml(notation ? "" : direction, notation ? container : "");
            auto opened = g_engine->open(as_bytes(xml), {.format = engrave::Format::MUSIC_XML});
            ASSERT_TRUE(opened);
            const auto check = [&](engrave::Document &document, bool reopened) {
                const auto dynamics = imported_dynamics(document);
                ASSERT_EQ(dynamics.size(), 1u);
                // The native XML reader discards whitespace-only nodes around
                // embedded symbols; import itself preserves the source text.
                const bool native_whitespace = reopened && std::string_view(c.children) == "<other-dynamics> f </other-dynamics>";
                EXPECT_EQ(dynamics.front()->xml_text(), native_whitespace ? "<sym>dynamicForte</sym>" : c.xml);
                EXPECT_EQ(dynamics.front()->dynamic_type(), c.type);
                if (c.type == DynamicType::OTHER) EXPECT_EQ(dynamics.front()->velocity(), -1);
                EXPECT_TRUE(dynamics.front()->visible());
            };
            check(**opened, false);
            for (auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
                auto reopened = dynamics_native_roundtrip(**opened, c.type == DynamicType::OTHER ? c.xml : "", format);
                ASSERT_TRUE(reopened);
                check(**reopened, true);
            }
        }
    }
}

TEST(Read, MusicXmlManyLiteralSpansPreserveText) {
    std::string literal;
    for (int i = 0; i < 2000; ++i) {
        literal += "&lt;b/&gt; x ";
    }
    const auto direction =
        "<direction><direction-type><dynamics><other-dynamics>" + literal + "f</other-dynamics></dynamics></direction-type></direction>";
    auto opened = g_engine->open(as_bytes(dynamics_musicxml(direction, "")), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(opened);
    const auto dynamics = imported_dynamics(**opened);
    ASSERT_EQ(dynamics.size(), 1u);
    EXPECT_EQ(dynamics.front()->dynamic_type(), mu::engraving::DynamicType::F);
    EXPECT_EQ(to_std_string(dynamics.front()->xml_text()), literal + "<sym>dynamicForte</sym>");
}

TEST(Read, MusicXmlDynamicsSeparateContainersKeepStyleAndTiming) {
    using namespace mu::engraving;
    for (bool notation : {false, true}) {
        SCOPED_TRACE(notation);
        const std::string containers = R"(<dynamics color="#FF0000" placement="above" enclosure="circle" print-object="no"><p/></dynamics>
<dynamics color="#0000FF" placement="below" enclosure="rectangle"><f/></dynamics><dynamics/>)";
        const auto direction = to_std_string(
            loia::format(R"(<direction placement="below"><direction-type>{}</direction-type><offset>1</offset></direction>)", containers));
        auto opened = g_engine->open(as_bytes(dynamics_musicxml(notation ? "" : direction, notation ? containers : "")),
                                     {.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(opened);
        const auto check = [&](engrave::Document &document) {
            // Placement includes system/staff centering and is a visual result.
            ASSERT_TRUE(document.page_count());
            const auto dynamics = imported_dynamics(document);
            ASSERT_EQ(dynamics.size(), 2u);
            loia::FlatSet<DynamicType> types;
            for (const auto *dynamic : dynamics) {
                types.insert(dynamic->dynamic_type());
                const bool piano = dynamic->dynamic_type() == DynamicType::P;
                EXPECT_TRUE(dynamic->visible());
                EXPECT_EQ(dynamic->color(), muse::Color::from_string(piano ? "#FF0000" : "#0000FF"));
                EXPECT_EQ(dynamic->placement(), notation && piano ? PlacementV::ABOVE : PlacementV::BELOW);
                EXPECT_EQ(dynamic->frame_type(), piano ? FrameType::CIRCLE : FrameType::RECTANGLE);
                EXPECT_EQ(dynamic->tick().ticks(), notation ? 0 : Constants::division);
            }
            const DynamicType expected_types[] = {DynamicType::P, DynamicType::F};
            EXPECT_EQ(types, loia::FlatSet<DynamicType>::from_span(expected_types));
        };
        check(**opened);
        for (auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
            auto reopened = dynamics_native_roundtrip(**opened, "", format);
            ASSERT_TRUE(reopened);
            check(**reopened);
        }
    }
}

TEST(Read, MusicXmlDynamicsKeepPerContainerInferredPlacement) {
    const auto xml = dynamics_musicxml(R"(<direction><direction-type>
<dynamics default-y="30"><p/></dynamics><dynamics default-y="-30"><f/></dynamics>
<dynamics/></direction-type></direction>)",
                                       "");
    auto opened = g_engine->open(as_bytes(xml), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(opened);
    ASSERT_TRUE((*opened)->page_count());
    const auto dynamics = imported_dynamics(**opened);
    ASSERT_EQ(dynamics.size(), 2u);
    for (const auto *dynamic : dynamics) {
        EXPECT_EQ(dynamic->placement(), dynamic->dynamic_type() == mu::engraving::DynamicType::P ? mu::engraving::PlacementV::ABOVE :
                                                                                                   mu::engraving::PlacementV::BELOW);
    }
}

TEST(Read, MusicXmlSingleDynamicsKeepNativeBehavior) {
    using mu::engraving::DynamicType;

    struct Case {
        const char *tag;
        DynamicType type;
        int velocity;
        int change;
    };

    const Case cases[] = {
        {"pppppp", DynamicType::PPPPPP, 1, 0}, {"ppppp", DynamicType::PPPPP, 5, 0},
        {"pppp", DynamicType::PPPP, 10, 0},    {"ppp", DynamicType::PPP, 16, 0},
        {"pp", DynamicType::PP, 33, 0},        {"p", DynamicType::P, 49, 0},
        {"mp", DynamicType::MP, 64, 0},        {"mf", DynamicType::MF, 80, 0},
        {"f", DynamicType::F, 96, 0},          {"ff", DynamicType::FF, 112, 0},
        {"fff", DynamicType::FFF, 126, 0},     {"ffff", DynamicType::FFFF, 127, 0},
        {"fffff", DynamicType::FFFFF, 127, 0}, {"ffffff", DynamicType::FFFFFF, 127, 0},
        {"fp", DynamicType::FP, 96, -47},      {"pf", DynamicType::PF, 49, 47},
        {"sf", DynamicType::SF, 112, -18},     {"sfz", DynamicType::SFZ, 112, -18},
        {"sff", DynamicType::SFF, 126, -18},   {"sffz", DynamicType::SFFZ, 126, -18},
        {"sfff", DynamicType::SFFF, 127, -18}, {"sfffz", DynamicType::SFFFZ, 127, -18},
        {"sfp", DynamicType::SFP, 112, -47},   {"sfpp", DynamicType::SFPP, 112, -79},
        {"rfz", DynamicType::RFZ, 112, -18},   {"rf", DynamicType::RF, 112, -18},
        {"fz", DynamicType::FZ, 112, -18},     {"m", DynamicType::M, 96, -16},
        {"r", DynamicType::R, 112, -18},       {"s", DynamicType::S, 112, -18},
        {"z", DynamicType::Z, 80, 0},          {"n", DynamicType::N, 49, -48},
    };
    for (bool notation : {false, true}) {
        for (const auto &c : cases) {
            SCOPED_TRACE(loia::format("notation={}, tag={}", notation, c.tag).c_str());
            const auto container = to_std_string(loia::format("<dynamics><{}/></dynamics>", c.tag));
            const auto direction = to_std_string(loia::format("<direction><direction-type>{}</direction-type></direction>", container));
            auto opened = g_engine->open(as_bytes(dynamics_musicxml(notation ? "" : direction, notation ? container : "")),
                                         {.format = engrave::Format::MUSIC_XML});
            ASSERT_TRUE(opened);
            const auto dynamics = imported_dynamics(**opened);
            ASSERT_EQ(dynamics.size(), 1u);
            EXPECT_EQ(dynamics.front()->dynamic_type(), c.type);
            EXPECT_EQ(dynamics.front()->velocity(), c.velocity);
            EXPECT_EQ(dynamics.front()->change_in_velocity(), c.change);
        }
    }
}

TEST(Read, MusicXmlDynamicsHyphenRangeKeepsExistingBehavior) {
    auto seed = g_engine->open(as_bytes(dynamics_musicxml("", "")), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(seed);
    auto &config = const_cast<mu::iex::musicxml::MusicXmlConfiguration &>(engrave::DocumentAccess::context(**seed).music_xml());

    struct RestoreInference {
        mu::iex::musicxml::MusicXmlConfiguration &config;
        bool previous;

        ~RestoreInference() { config.set_infer_text_type_override(previous); }
    } restore{config, config.infer_text_type()};

    config.set_infer_text_type_override(true);
    const auto xml = dynamics_musicxml(R"(<direction><direction-type><dynamics><mp/></dynamics>
<words>-</words><dynamics><f/></dynamics></direction-type></direction>)",
                                       "");
    auto opened = g_engine->open(as_bytes(xml), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(opened);
    const auto dynamics = imported_dynamics(**opened);
    ASSERT_EQ(dynamics.size(), 1u);
    EXPECT_EQ(dynamics.front()->xml_text(),
              "<sym>dynamicMezzo</sym><sym>dynamicPiano</sym><sym>dynamicCombinedSeparatorHyphen</sym><sym>dynamicForte</sym>");
    const auto words = dynamics_musicxml("<direction><direction-type><words>mf</words></direction-type></direction>", "");
    auto inferred = g_engine->open(as_bytes(words), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(inferred);
    const auto word_dynamics = imported_dynamics(**inferred);
    ASSERT_EQ(word_dynamics.size(), 1u);
    EXPECT_EQ(word_dynamics.front()->dynamic_type(), mu::engraving::DynamicType::MF);
    EXPECT_EQ(word_dynamics.front()->velocity(), 80);
}

TEST(Read, MusicXmlGroupedDynamicsSoundOverrideAndReimport) {
    using mu::engraving::DynamicType;
    for (const std::string children : {"<ff/><pp/>", "<f/><p/>"}) {
        for (bool sound : {false, true}) {
            const auto direction =
                to_std_string(loia::format("<direction><direction-type><dynamics>{}</dynamics></direction-type>{}</direction>", children,
                                           sound ? "<sound dynamics=\"50\"/>" : ""));
            auto opened = g_engine->open(as_bytes(dynamics_musicxml(direction, "")), {.format = engrave::Format::MUSIC_XML});
            ASSERT_TRUE(opened);
            const auto check = [&](engrave::Document &doc) {
                const auto dynamics = imported_dynamics(doc);
                ASSERT_EQ(dynamics.size(), 1u);
                const bool other = children == "<ff/><pp/>";
                EXPECT_EQ(dynamics.front()->dynamic_type(), other ? DynamicType::OTHER : DynamicType::FP);
                EXPECT_EQ(dynamics.front()->velocity(), sound ? 45 : (other ? -1 : 96));
            };
            check(**opened);
            for (auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
                auto reopened = dynamics_native_roundtrip(**opened, "", format);
                ASSERT_TRUE(reopened);
                check(**reopened);
            }
            const auto saved = (*opened)->export_score({.format = engrave::Format::MUSIC_XML});
            ASSERT_TRUE(saved);
            auto reopened = g_engine->open(*saved, {.format = engrave::Format::MUSIC_XML});
            ASSERT_TRUE(reopened);
            check(**reopened);
        }
    }
}

TEST(Read, MusicXmlLiteralDynamicsExportReimport) {
    for (const std::string literal : {"A &amp; B &lt; C", "&lt;sym&gt;dynamicForte&lt;/sym&gt;", "&lt;sym&gt;f&lt;/sym&gt;"}) {
        const auto direction =
            to_std_string(loia::format("<direction><direction-type><dynamics><other-dynamics>{}</other-dynamics></dynamics>"
                                       "</direction-type></direction>",
                                       literal));
        auto opened = g_engine->open(as_bytes(dynamics_musicxml(direction, "")), {.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(opened);
        const auto saved = (*opened)->export_score({.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(saved);
        muse::XmlStreamReader reader(*saved);
        while (!reader.at_end()) reader.read_next();
        EXPECT_FALSE(reader.is_error());
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(reopened);
        const auto dynamics = imported_dynamics(**reopened);
        ASSERT_EQ(dynamics.size(), 1u);
        EXPECT_EQ(to_std_string(dynamics.front()->xml_text()), literal);
    }
}

TEST(Read, MusicXmlOrdinarySingleDynamicsSerializeAsStandardTags) {
    using mu::engraving::DynamicType;
    for (bool notation : {false, true}) {
        for (const std::string tag : {"f", "fp"}) {
            const auto container = to_std_string(loia::format("<dynamics><{}/></dynamics>", tag));
            const auto direction = to_std_string(loia::format("<direction><direction-type>{}</direction-type></direction>", container));
            auto opened = g_engine->open(as_bytes(dynamics_musicxml(notation ? "" : direction, notation ? container : "")),
                                         {.format = engrave::Format::MUSIC_XML});
            ASSERT_TRUE(opened);
            const auto check = [&](engrave::Document &doc) {
                const auto dynamics = imported_dynamics(doc);
                ASSERT_EQ(dynamics.size(), 1u);
                EXPECT_EQ(dynamics.front()->dynamic_type(), tag == "f" ? DynamicType::F : DynamicType::FP);
                EXPECT_FALSE(dynamics.front()->has_custom_text());
            };
            check(**opened);
            for (auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
                auto reopened = dynamics_native_roundtrip(**opened, "", format);
                ASSERT_TRUE(reopened);
                check(**reopened);
            }
            const auto saved = (*opened)->export_score({.format = engrave::Format::MUSIC_XML});
            ASSERT_TRUE(saved);
            const std::string xml(reinterpret_cast<const char *>(saved->data()), saved->size());
            EXPECT_NE(xml.find(to_std_string(loia::format("<{}/>", tag))), std::string::npos);
        }
    }
}

TEST(Read, MusicXmlSingleSmuflDynamicsExportReimport) {
    for (const std::string name : {"dynamicSforzato", "noteheadBlack", "dynamicForte"}) {
        const auto direction = to_std_string(loia::format("<direction><direction-type><dynamics><other-dynamics smufl=\"{}\"/>"
                                                          "</dynamics></direction-type></direction>",
                                                          name));
        auto opened = g_engine->open(as_bytes(dynamics_musicxml(direction, "")), {.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(opened);
        const auto saved = (*opened)->export_score({.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(saved);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(reopened);
        const auto dynamics = imported_dynamics(**reopened);
        ASSERT_EQ(dynamics.size(), 1u);
        EXPECT_EQ(dynamics.front()->xml_text(), loia::format("<sym>{}</sym>", name));
    }
}

TEST(Read, MusicXmlGroupedSmuflDynamicsExportReimport) {
    for (const std::string children :
         {"<f/><other-dynamics smufl=\"dynamicSforzato\"/><p/>",
          "<other-dynamics>sempre </other-dynamics><other-dynamics smufl=\"dynamicSforzato\"/><p/>",
          "<other-dynamics>sempre f</other-dynamics><other-dynamics smufl=\"dynamicSforzato\"/>",
          "<other-dynamics>sempre f</other-dynamics><p/><other-dynamics smufl=\"dynamicSforzato\"/>",
          "<other-dynamics>sempre </other-dynamics><f/><other-dynamics smufl=\"dynamicSforzato\"/>",
          "<p/><other-dynamics> subito </other-dynamics><f/><other-dynamics smufl=\"dynamicSforzato\"/>",
          "<other-dynamics>f </other-dynamics><other-dynamics smufl=\"dynamicSforzato\"/>",
          "<other-dynamics>f &#x9;</other-dynamics><other-dynamics smufl=\"dynamicSforzato\"/>",
          "<other-dynamics>f &#13;</other-dynamics><other-dynamics smufl=\"dynamicSforzato\"/>",
          "<other-dynamics>sempre &#13; f</other-dynamics><other-dynamics smufl=\"dynamicSforzato\"/>",
          "<other-dynamics>&lt;sym&gt;f&lt;/sym&gt; &amp; </other-dynamics><other-dynamics smufl=\"dynamicSforzato\"/>"}) {
        SCOPED_TRACE(children);
        const auto direction =
            to_std_string(loia::format("<direction><direction-type><dynamics>{}</dynamics></direction-type></direction>", children));
        auto opened = g_engine->open(as_bytes(dynamics_musicxml(direction, "")), {.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(opened);
        const auto original = imported_dynamics(**opened);
        ASSERT_EQ(original.size(), 1u);
        const auto text = original.front()->xml_text();
        const auto type = original.front()->dynamic_type();
        const auto velocity = original.front()->velocity();
        const auto velocity_change = original.front()->change_in_velocity();
        if (children.starts_with("<other-dynamics>sempre f</other-dynamics>")) {
            EXPECT_EQ(type, mu::engraving::DynamicType::F);
        } else if (children.starts_with("<other-dynamics>sempre </other-dynamics><f/>")) {
            EXPECT_EQ(type, mu::engraving::DynamicType::OTHER);
        } else if (children.starts_with("<p/><other-dynamics> subito ")) {
            EXPECT_EQ(type, mu::engraving::DynamicType::P);
        }
        const auto saved = (*opened)->export_score({.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(saved);
        const std::string xml(reinterpret_cast<const char *>(saved->data()), saved->size());
        EXPECT_NE(xml.find("smufl=\"dynamicSforzato\""), std::string::npos);
        if (children.starts_with("<f/>")) {
            EXPECT_NE(xml.find("<f/>"), std::string::npos);
            EXPECT_NE(xml.find("<p/>"), std::string::npos);
            EXPECT_EQ(xml.find("smufl=\"dynamicForte\""), std::string::npos);
            EXPECT_EQ(xml.find("smufl=\"dynamicPiano\""), std::string::npos);
        }
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(reopened);
        const auto dynamics = imported_dynamics(**reopened);
        ASSERT_EQ(dynamics.size(), 1u);
        EXPECT_EQ(dynamics.front()->xml_text(), text);
        EXPECT_EQ(dynamics.front()->dynamic_type(), type);
        EXPECT_EQ(dynamics.front()->velocity(), velocity);
        EXPECT_EQ(dynamics.front()->change_in_velocity(), velocity_change);
    }
}

TEST(Read, MusicXmlGroupedProseRetainsTypeWithoutNamedSymbol) {
    const auto direction =
        R"(<direction><direction-type><dynamics><other-dynamics>sempre f</other-dynamics><p/></dynamics></direction-type></direction>)";
    auto opened = g_engine->open(as_bytes(dynamics_musicxml(direction, "")), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(opened);
    const auto original = imported_dynamics(**opened);
    ASSERT_EQ(original.size(), 1u);
    EXPECT_EQ(original.front()->dynamic_type(), mu::engraving::DynamicType::F);
    const auto saved = (*opened)->export_score({.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(saved);
    auto reopened = g_engine->open(*saved, {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(reopened);
    const auto dynamics = imported_dynamics(**reopened);
    ASSERT_EQ(dynamics.size(), 1u);
    EXPECT_EQ(dynamics.front()->dynamic_type(), original.front()->dynamic_type());
    EXPECT_EQ(dynamics.front()->xml_text(), original.front()->xml_text());
    EXPECT_EQ(dynamics.front()->velocity(), original.front()->velocity());
    EXPECT_EQ(dynamics.front()->change_in_velocity(), original.front()->change_in_velocity());
}

TEST(Read, MusicXmlGroupedWhitespaceRetainsType) {
    for (const std::string children :
         {"<other-dynamics> sf</other-dynamics><p/>", "<other-dynamics> sf</other-dynamics><p/><other-dynamics smufl=\"dynamicSforzato\"/>",
          "<f/><other-dynamics>&#32;</other-dynamics><p/>"}) {
        SCOPED_TRACE(children);
        const auto direction =
            to_std_string(loia::format("<direction><direction-type><dynamics>{}</dynamics></direction-type></direction>", children));
        auto opened = g_engine->open(as_bytes(dynamics_musicxml(direction, "")), {.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(opened);
        const auto original = imported_dynamics(**opened);
        ASSERT_EQ(original.size(), 1u);
        const auto expected = children.starts_with("<f/>") ? mu::engraving::DynamicType::F : mu::engraving::DynamicType::SF;
        EXPECT_EQ(original.front()->dynamic_type(), expected);
        const auto saved = (*opened)->export_score({.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(saved);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(reopened);
        const auto dynamics = imported_dynamics(**reopened);
        ASSERT_EQ(dynamics.size(), 1u);
        EXPECT_EQ(dynamics.front()->dynamic_type(), original.front()->dynamic_type());
        EXPECT_EQ(dynamics.front()->xml_text(), original.front()->xml_text());
        EXPECT_EQ(dynamics.front()->velocity(), original.front()->velocity());
        EXPECT_EQ(dynamics.front()->change_in_velocity(), original.front()->change_in_velocity());
    }
}

TEST(Read, MusicXmlSingleOtherDynamicLettersExportText) {
    for (const std::string letter : {"m", "r", "s", "z"}) {
        const auto direction = to_std_string(loia::format(
            "<direction><direction-type><dynamics><other-dynamics>{}</other-dynamics></dynamics></direction-type></direction>", letter));
        auto opened = g_engine->open(as_bytes(dynamics_musicxml(direction, "")), {.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(opened);
        const auto original = imported_dynamics(**opened);
        ASSERT_EQ(original.size(), 1u);
        const auto type = original.front()->dynamic_type();
        const auto saved = (*opened)->export_score({.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(saved);
        const std::string xml(reinterpret_cast<const char *>(saved->data()), saved->size());
        EXPECT_NE(xml.find(to_std_string(loia::format("<other-dynamics>{}</other-dynamics>", letter))), std::string::npos);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(reopened);
        const auto dynamics = imported_dynamics(**reopened);
        ASSERT_EQ(dynamics.size(), 1u);
        EXPECT_EQ(dynamics.front()->dynamic_type(), type);
        EXPECT_EQ(dynamics.front()->xml_text(), original.front()->xml_text());
    }
}

TEST(Read, MusicXmlEngineLocalSymbolIsNotExportedAsSmufl) {
    const auto direction = R"(<direction><direction-type><dynamics><f/></dynamics></direction-type></direction>)";
    auto opened = g_engine->open(as_bytes(dynamics_musicxml(direction, "")), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(opened);
    const auto dynamics = imported_dynamics(**opened);
    ASSERT_EQ(dynamics.size(), 1u);
    dynamics.front()->set_dynamic_type(mu::engraving::DynamicType::OTHER);
    dynamics.front()->set_xml_text("<sym>ornamentPrallMordent</sym>");
    const auto saved = (*opened)->export_score({.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(saved);
    const std::string xml(reinterpret_cast<const char *>(saved->data()), saved->size());
    EXPECT_EQ(xml.find("smufl=\"ornamentPrallMordent\""), std::string::npos);
}

TEST(Read, MusicXmlNotationDynamicsKeepExistingVisibility) {
    auto xml = dynamics_musicxml("", "<dynamics><f/><p/></dynamics>");
    xml.replace(xml.find("<notations>"), std::string("<notations>").size(), "<notations print-object=\"no\">");
    auto opened = g_engine->open(as_bytes(xml), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(opened);
    const auto dynamics = imported_dynamics(**opened);
    ASSERT_EQ(dynamics.size(), 1u);
    EXPECT_TRUE(dynamics.front()->visible());
    EXPECT_EQ(dynamics.front()->dynamic_type(), mu::engraving::DynamicType::FP);
}

TEST(Read, ColdSvgDimensionsAndLockedResizeUseIntrinsicAspect) {
    using namespace mu::engraving;
    auto opened = g_engine->open(write470_fixture());
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    auto *measure = master.first_measure();
    std::unique_ptr<Image> image(Factory::create_image(measure));
    const loia::Vec<loia::u8> svg =
        as_bytes(R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="12"><rect width="24" height="12"/></svg>)");
    ASSERT_TRUE(image->load_from_data("s5b-intrinsic.svg", svg));
    image->set_size_is_spatium(false);
    EXPECT_DOUBLE_EQ(image->get_property(Pid::IMAGE_WIDTH).to_double(), 24.0 / dpmm);
    EXPECT_DOUBLE_EQ(image->get_property(Pid::IMAGE_HEIGHT).to_double(), 12.0 / dpmm);
    EXPECT_EQ(image->get_property(Pid::SIZE).value<muse::SizeF>(), muse::SizeF(24.0 / dpmm, 12.0 / dpmm));
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
    rendering::score::TLayout::layout_image(image.get(), image->mutldata());
    EXPECT_NEAR(image->ldata()->bbox().width(), 24.0, 1e-9);
    EXPECT_NEAR(image->ldata()->bbox().height(), 12.0, 1e-9);
    ASSERT_TRUE(image->set_property(Pid::IMAGE_WIDTH, 36.0));
    EXPECT_DOUBLE_EQ(image->image_height(), 18.0);
    ASSERT_TRUE(image->set_property(Pid::IMAGE_HEIGHT, 7.0));
    EXPECT_DOUBLE_EQ(image->image_width(), 14.0);
}

TEST(Read, ImageReloadReleasesOldStoreReferencesBeforeArchiveWrite) {
    using namespace mu::engraving;
    auto opened = g_engine->open(write470_fixture());
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    ImageStoreItem *first = nullptr;
    ImageStoreItem *second = nullptr;
    {
        Image image(master.first_measure());
        ASSERT_TRUE(image.load_from_data("s22-first.svg", as_bytes(R"(<svg width="31" height="17"/>)")));
        first = image.store_item();
        {
            Image copy(image);
            ASSERT_TRUE(image.load_from_data("s22-second.svg", as_bytes(R"(<svg width="37" height="19"/>)")));
            second = image.store_item();
            EXPECT_TRUE(first->is_used(&master));
        }
        EXPECT_FALSE(first->is_used());
        EXPECT_FALSE(first->is_used(&master));
        ASSERT_TRUE(image.load_from_data("s22-second.svg", second->buffer()));
        EXPECT_TRUE(second->is_used(&master));
        ASSERT_TRUE(image.load_from_store(first->hash_name()));
        EXPECT_FALSE(second->is_used());
        EXPECT_EQ(image.image_size(), muse::SizeF(31, 17));
        ASSERT_TRUE(image.load_from_store(first->hash_name()));
        EXPECT_TRUE(first->is_used(&master));
        EXPECT_FALSE(image.load_from_store("missing.svg"));
        Image copy(image);
        EXPECT_EQ(copy.image_size(), muse::SizeF(31, 17));
    }
    EXPECT_FALSE(first->is_used());
    EXPECT_FALSE(second->is_used());

    const auto temp_root = engrave::fs::temp_directory_path().value_or(".");
    loia::String run_dir;
    for (int attempt = 0; attempt < 64; ++attempt) {
        const auto tick = loia::SteadyClock::now().since_epoch().as_ns();
        const auto candidate = engrave::fs::join(temp_root, loia::format("engrave_read_s22_{}_{}", tick, attempt));
        const auto created = engrave::fs::create_directory(candidate);
        if (created.is_ok() && *created) {
            run_dir = candidate;
            break;
        }
    }
    ASSERT_FALSE(run_dir.empty());

    struct Cleanup {
        loia::String dir;

        ~Cleanup() {
            if (dir.empty()) return;
            loia::ignore = engrave::fs::remove_all(dir);
        }
    } cleanup{run_dir};

    const auto file1 = engrave::fs::join(run_dir, "file1.svg");
    const auto file2 = engrave::fs::join(run_dir, "file2.svg");
    const auto missing_file = engrave::fs::join(run_dir, "missing.svg");
    const std::string svg1 = R"(<svg width="41" height="23"/>)";
    const std::string svg2 = R"(<svg width="53" height="29"/>)";

    ASSERT_TRUE(engrave::fs::write_file_string(file1, loia::StrView(svg1.data(), svg1.size())));
    ASSERT_TRUE(engrave::fs::write_file_string(file2, loia::StrView(svg2.data(), svg2.size())));

    ImageStoreItem *file_first = nullptr;
    ImageStoreItem *file_second = nullptr;
    {
        Image file_image(master.first_measure());
        ASSERT_TRUE(file_image.load_from_file(file1));
        file_first = file_image.store_item();
        ASSERT_NE(file_first, nullptr);
        EXPECT_TRUE(file_first->is_used(&master));
        EXPECT_EQ(file_image.image_size(), muse::SizeF(41, 23));

        ASSERT_TRUE(file_image.load_from_file(file2));
        file_second = file_image.store_item();
        ASSERT_NE(file_second, nullptr);
        ASSERT_NE(file_second, file_first);
        EXPECT_FALSE(file_first->is_used());
        EXPECT_TRUE(file_second->is_used(&master));
        EXPECT_EQ(file_image.image_size(), muse::SizeF(53, 29));
        rendering::score::TLayout::layout_image(&file_image, file_image.mutldata());
        const muse::RectF laid_out_bbox = file_image.ldata()->bbox();
        EXPECT_NEAR(laid_out_bbox.width(), 53.0, 1e-9);
        EXPECT_NEAR(laid_out_bbox.height(), 29.0, 1e-9);
        const loia::String previous_store_path = file_image.store_path();

        EXPECT_FALSE(file_image.load_from_file(missing_file));
        EXPECT_EQ(file_image.store_item(), file_second);
        EXPECT_EQ(file_image.store_path(), previous_store_path);
        EXPECT_TRUE(file_second->is_used(&master));
        EXPECT_TRUE(file_image.is_valid());
        EXPECT_EQ(file_image.image_size(), muse::SizeF(53, 29));
        EXPECT_EQ(file_second->buffer(), as_bytes(svg2));
        rendering::score::TLayout::layout_image(&file_image, file_image.mutldata());
        EXPECT_EQ(file_image.ldata()->bbox(), laid_out_bbox);
    }
    EXPECT_FALSE(file_first->is_used());
    EXPECT_FALSE(file_second->is_used());

    auto other = g_engine->open(write470_fixture());
    ASSERT_TRUE(other);
    EXPECT_FALSE(first->is_used(&master_of(**other)));
    EXPECT_FALSE(second->is_used(&master_of(**other)));
    EXPECT_FALSE(file_first->is_used(&master_of(**other)));
    EXPECT_FALSE(file_second->is_used(&master_of(**other)));
    const auto archive = (*other)->export_score({.format = engrave::Format::MSCZ});
    ASSERT_TRUE(archive) << archive.error().message.c_str();
    EXPECT_TRUE(g_engine->open(*archive));
}

TEST(Read, SvgIntrinsicPhysicalUnitsAndViewBoxAreAvailableCold) {
    using namespace mu::engraving;
    auto opened = g_engine->open(write470_fixture());
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    Image image(master.first_measure());
    ASSERT_TRUE(image.load_from_data("s5b-mm.svg", as_bytes(R"(<svg width="25.4mm" height="12.7mm"/>)")));
    EXPECT_NEAR(image.image_size().width(), 96.0, 1e-9);
    EXPECT_NEAR(image.image_size().height(), 48.0, 1e-9);
    ASSERT_TRUE(image.load_from_data("s5b-viewbox.svg", as_bytes(R"(<svg viewBox="0,0,24,12"/>)")));
    EXPECT_EQ(image.image_size(), muse::SizeF(24.0, 12.0));
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
}

TEST(Read, CapoAutoDisplayRefreshesWithoutChangingAuthoredText) {
    using namespace mu::engraving;
    for (const std::string authored : {"", "My capo"}) {
        auto source = read_text(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/tab_grace_prebend.mscx"));
        source.insert(source.find("<voice>") + 7,
                      "<Capo>" + (authored.empty() ? std::string() : "<text>" + authored + "</text>") + "</Capo>");
        auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
        ASSERT_TRUE(opened);
        auto &master = master_of(**opened);
        Capo *capo = nullptr;
        for (auto *object : engrave::document_objects(master))
            if (object->is_capo()) {
                capo = to_capo(object);
                break;
            }
        ASSERT_NE(capo, nullptr);
        const auto before = legacy_override_write(capo);
        const auto expect_source = [&] {
            EXPECT_EQ(capo->xml_text(), loia::String(authored.data(), authored.size()));
            EXPECT_EQ(capo->plain_text(), loia::String(authored.data(), authored.size()));
            auto text = (*opened)->get(engrave::from_engine(capo->eid()), loia::Vec<loia::String>::of("text"));
            ASSERT_TRUE(text);
            EXPECT_EQ(loia::get<loia::String>(text->front().value), authored);
        };
        expect_source();
        master.ensure_layout();
        const auto display = [&] {
            loia::String text;
            for (const auto &block : capo->ldata()->blocks)
                for (const auto &fragment : block.fragments()) text += fragment.text;
            return text;
        };
        EXPECT_EQ(display(), "Capo 1");
        expect_source();
        EXPECT_EQ(legacy_override_write(capo), before);
        ASSERT_TRUE(capo->set_property(Pid::CAPO_FRET_POSITION, 2));
        master.ensure_layout();
        EXPECT_EQ(display(), "Capo 2");
        ASSERT_TRUE(capo->set_property(Pid::ACTIVE, false));
        master.ensure_layout();
        EXPECT_EQ(display(), "No capo");
        expect_source();
        ASSERT_TRUE(capo->set_property(Pid::CAPO_GENERATE_TEXT, false));
        master.ensure_layout();
        EXPECT_EQ(display(), authored.empty() ? loia::String("No capo") : loia::String("My capo"));
    }
}

TEST(Read, SparseChildOverridesSurviveLayoutAndMirrorChanges) {
    using namespace mu::engraving;
    for (const std::string version : {"4.60", "5.00"}) {
        auto input = legacy_segment_fixture("");
        input.replace(input.find("5.00"), 4, version);
        input.insert(
            input.find("<Note>"),
            R"(<Stem><eid>D_D</eid><userLen>1.25</userLen><lineWidth>0.2</lineWidth><offset x="0.25" y="-0.5"/><visible>0</visible></Stem>
<Hook><name>flag8thUp</name><offset x="0.5" y="0"/></Hook>
<StemSlash><offset x="-0.25" y="0.5"/></StemSlash>)");
        input.insert(input.find("</Note>"), R"(<NoteDot><eid>E_E</eid><offset x="0.75" y="-0.25"/><visible>0</visible></NoteDot>)");
        auto document = g_engine->open(as_bytes(input));
        ASSERT_TRUE(document) << document.error().message.c_str();
        Note *note = nullptr;
        master_of(**document).scan_elements([&](EngravingItem *item) {
            if (!note && item->is_note()) note = to_note(item);
        });
        ASSERT_NE(note, nullptr);
        auto *chord = note->chord();
        const auto source = chord->authored_overrides;
        const auto dots = note->authored_overrides;
        ASSERT_NE(source.find({AuthoredChildRole::STEM}, Pid::OFFSET), nullptr);
        ASSERT_NE(source.find({AuthoredChildRole::HOOK}, Pid::SYMBOL), nullptr);
        ASSERT_NE(dots.find({AuthoredChildRole::DOT}, Pid::OFFSET), nullptr);
        const auto before = legacy_override_write(chord);
        EXPECT_EQ(chord->stem(), nullptr);
        ASSERT_TRUE((*document)->page_count());
        ASSERT_NE(chord->stem(), nullptr);
        chord->mut_stem()->offset = PointF(99, 99); // Disposable output cannot change a cold save.
        chord->mut_stem()->line_width = Spatium(9);
        EXPECT_EQ(legacy_override_write(chord), before);
        ASSERT_TRUE((*document)->page_count());
        EXPECT_EQ(legacy_override_write(chord), before);
        const auto expect_source = [](const auto &expected, const auto &actual) {
            ASSERT_EQ(expected.entries.size(), actual.entries.size());
            ASSERT_EQ(expected.carriers.size(), actual.carriers.size());
            for (size_t i = 0; i < expected.entries.size(); ++i) {
                EXPECT_EQ(expected.entries[i].child, actual.entries[i].child);
                EXPECT_EQ(expected.entries[i].pid, actual.entries[i].pid);
                EXPECT_EQ(expected.entries[i].value, actual.entries[i].value);
                EXPECT_EQ(expected.entries[i].flags, actual.entries[i].flags);
                EXPECT_EQ(expected.entries[i].unit, actual.entries[i].unit);
            }
            for (size_t i = 0; i < expected.carriers.size(); ++i) {
                EXPECT_EQ(expected.carriers[i].child, actual.carriers[i].child);
                EXPECT_EQ(expected.carriers[i].legacy_eid, actual.carriers[i].legacy_eid);
                EXPECT_EQ(expected.carriers[i].track, actual.carriers[i].track);
            }
        };
        expect_source(source, chord->authored_overrides);
        expect_source(dots, note->authored_overrides);
        const auto saved = (*document)->export_score({.format = engrave::Format::MSCX, .native_version = "5.00"});
        ASSERT_TRUE(saved) << saved.error().message.c_str();
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        ASSERT_TRUE(reopened) << reopened.error().message.c_str();
    }
}

TEST(Read, TupletNumberTextSurvivesDisplayDisposalAndLayout) {
    using namespace mu::engraving;
    const std::string fixture = R"(<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff><StaffType group="pitched"/></Staff><Instrument id="piano"><Channel><program value="0"/></Channel></Instrument></Part>
<Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Tuplet><normalNotes>2</normalNotes><actualNotes>3</actualNotes><baseNote>quarter</baseNote>
<Number><eid>G_G</eid><text>three</text><offset x="0.25" y="-0.5"/></Number></Tuplet>
<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
<endTuplet/><Rest><durationType>half</durationType></Rest></voice></Measure></Staff></Score></museScore>)";
    for (const std::string version : {"4.60", "5.00"})
        for (bool millimetres : {false, true})
            for (bool unit_last : {false, true}) {
                auto input = fixture;
                if (millimetres)
                    input.insert(unit_last ? input.find("</Number>") : input.find("<Number>") + 8,
                                 "<sizeIsSpatiumDependent>0</sizeIsSpatiumDependent>");
                input.replace(input.find("5.00"), 4, version);
                auto document = g_engine->open(as_bytes(input));
                ASSERT_TRUE(document) << document.error().message.c_str();
                auto *chord = to_chord(master_of(**document).first_measure()->first(SegmentType::CHORD_REST)->element(0));
                auto *tuplet = chord->tuplet();
                ASSERT_NE(tuplet, nullptr);
                const AuthoredChildKey key{AuthoredChildRole::TUPLET_NUMBER};
                ASSERT_NE(tuplet->authored_overrides.find(key, Pid::TEXT), nullptr);
                EXPECT_EQ(tuplet->number(), nullptr);
                EXPECT_EQ(tuplet->authored_overrides.find(key, Pid::TEXT)->value, PropertyValue(loia::String("three")));
                ASSERT_TRUE((*document)->page_count());
                ASSERT_NE(tuplet->number(), nullptr);
                EXPECT_EQ(tuplet->number()->xml_text, loia::String("three"));
                for_each_owned_item_child(*tuplet, [](const EngravingItem *child) { EXPECT_EQ(child, nullptr); });
                tuplet->set_color(muse::draw::Color(10, 20, 30));
                tuplet->set_visible(false);
                {
                    rendering::score::LayoutContext ctx(tuplet->score());
                    rendering::score::TupletLayout::layout(tuplet, ctx);
                }
                EXPECT_EQ(tuplet->number()->color, muse::draw::Color(10, 20, 30));
                EXPECT_FALSE(tuplet->number()->visible);
                ASSERT_NE(tuplet->authored_overrides.find(key, Pid::OFFSET), nullptr);
                const auto unit = millimetres ? AuthoredOverrideUnit::MILLIMETRE : AuthoredOverrideUnit::SPATIUM;
                EXPECT_EQ(tuplet->authored_overrides.find(key, Pid::OFFSET)->unit, unit);
                EXPECT_EQ(tuplet->authored_overrides.find(key, Pid::OFFSET)->value, PropertyValue(PointF(0.25, -0.5)));
                ASSERT_TRUE(set_child_override(*tuplet, key, Pid::TEXT, loia::String("chosen"), PropertyFlags::NOSTYLE));
                const auto before = legacy_override_write(tuplet);
                const auto entries = tuplet->authored_overrides.entries;
                tuplet->mutldata()->number.reset();
                EXPECT_EQ(legacy_override_write(tuplet), before);
                ASSERT_TRUE((*document)->page_count());
                ASSERT_NE(tuplet->number(), nullptr);
                EXPECT_EQ(tuplet->number()->xml_text, loia::String("chosen"));
                EXPECT_EQ(legacy_override_write(tuplet), before);
                ASSERT_EQ(tuplet->authored_overrides.entries.size(), entries.size());
                for (size_t i = 0; i < entries.size(); ++i) {
                    EXPECT_EQ(tuplet->authored_overrides.entries[i].value, entries[i].value);
                    EXPECT_EQ(tuplet->authored_overrides.entries[i].flags, entries[i].flags);
                }
                auto saved = (*document)->export_score({.format = engrave::Format::MSCX, .native_version = "5.00"});
                ASSERT_TRUE(saved) << saved.error().message.c_str();
                auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
                ASSERT_TRUE(reopened) << reopened.error().message.c_str();
                auto *restored = to_chord(master_of(**reopened).first_measure()->first(SegmentType::CHORD_REST)->element(0))->tuplet();
                ASSERT_NE(restored->authored_overrides.carrier(key), nullptr);
                EXPECT_EQ(restored->authored_overrides.carrier(key)->legacy_eid.to_string(), "G_G");
                EXPECT_EQ(restored->authored_overrides.find(key, Pid::TEXT)->value, PropertyValue(loia::String("chosen")));
                ASSERT_NE(restored->authored_overrides.find(key, Pid::OFFSET), nullptr);
                EXPECT_EQ(restored->authored_overrides.find(key, Pid::OFFSET)->unit, unit);
                EXPECT_EQ(restored->authored_overrides.find(key, Pid::OFFSET)->value, PropertyValue(PointF(0.25, -0.5)));
            }
}

TEST(Read, LegacyLineSegmentOrdinalAndExplicitZeroBaselineBeforeLayout) {
    const auto xml = legacy_segment_fixture(R"(<HairPin><eid>F_F</eid><track>0</track><subtype>0</subtype>
<startTick>0/1</startTick><ticks>1/1</ticks><track2>0</track2>
<Segment><subtype>1</subtype><offset x="0.25" y="0.5"/><off2 x="-0.25" y="0"/><minDistance>0</minDistance></Segment>
<Segment><subtype>3</subtype><offset x="0" y="-0.25"/><off2 x="1" y="0"/></Segment></HairPin>)");
    auto document = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(document) << document.error().message.c_str();
    auto &master = master_of(**document);
    ASSERT_EQ(master.spanner_map().map().size(), 1u);
    auto *line = master.spanner_map().map().begin()->second;
    using namespace mu::engraving;
    EXPECT_TRUE(line->segments_empty());
    ASSERT_NE(line->authored_overrides.find({AuthoredChildRole::SPANNER_SEGMENT}, Pid::MIN_DISTANCE), nullptr);
    EXPECT_DOUBLE_EQ(line->authored_overrides.find({AuthoredChildRole::SPANNER_SEGMENT}, Pid::MIN_DISTANCE)->value.to_double(), 0.0);
    EXPECT_EQ(line->authored_overrides.find({AuthoredChildRole::SPANNER_SEGMENT, 1}, Pid::OFFSET2)->value, PropertyValue(PointF(1, 0)));
    const auto bytes = legacy_override_write(line);
    EXPECT_EQ(legacy_override_write(line), bytes);
    EXPECT_NE(bytes.find("<minDistance>0</minDistance>"), std::string::npos);
    auto reopened = g_engine->open(as_bytes(legacy_segment_fixture(bytes)));
    ASSERT_TRUE(reopened) << reopened.error().message.c_str();
    const auto &restored = master_of(**reopened).spanner_map().map();
    ASSERT_EQ(restored.size(), 1u);
    EXPECT_EQ(legacy_override_write(restored.begin()->second), bytes);
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
    const auto source = line->authored_overrides.entries;
    ASSERT_TRUE((*document)->page_count());
    EXPECT_EQ(legacy_override_write(line), bytes);
    ASSERT_EQ(line->authored_overrides.entries.size(), source.size());
    for (size_t i = 0; i < source.size(); ++i) {
        EXPECT_EQ(line->authored_overrides.entries[i].value, source[i].value);
        EXPECT_EQ(line->authored_overrides.entries[i].flags, source[i].flags);
    }
    line->erase_spanner_segments();
    EXPECT_EQ(legacy_override_write(line), bytes);
}

TEST(Read, AuthoredSpannerOffsetsRenderAndColdEditSurvivesReopen) {
    using namespace mu::engraving;
    for (const std::string version : {"4.60", "5.00"}) {
        auto xml = legacy_segment_fixture(R"(<HairPin><eid>F_F</eid><track>0</track><subtype>0</subtype>
<startTick>0/1</startTick><ticks>1/1</ticks><track2>0</track2>
<Segment no="0"><offset x="0.25" y="0.5"/><off2 x="-0.25" y="0"/></Segment></HairPin>)");
        SCOPED_TRACE(version);
        if (version == "4.60") {
            xml = legacy_segment_fixture("");
            xml.replace(xml.find("5.00"), 4, version);
            xml.insert(xml.find("<Chord>"), R"(<Spanner type="HairPin"><HairPin><eid>F_F</eid><subtype>0</subtype>
<Segment no="0"><offset x="0.25" y="0.5"/><off2 x="-0.25" y="0"/></Segment></HairPin>
<next><location><fractions>1/1</fractions></location></next></Spanner>)");
            xml.insert(xml.find("</voice>"),
                       R"(<Spanner type="HairPin"><prev><location><fractions>-1/1</fractions></location></prev></Spanner>)");
        }
        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        auto &document = **opened;
        auto &master = master_of(document);
        ASSERT_FALSE(master.spanner_map().map().empty());
        auto *line = to_s_line(master.spanner_map().map().begin()->second);
        const AuthoredChildKey key{AuthoredChildRole::SPANNER_SEGMENT};
        EXPECT_TRUE(line->segments_empty());
        EXPECT_EQ(line->front_value_line_segment(), nullptr);
        const auto *entry = line->authored_overrides.find(key, Pid::OFFSET);
        ASSERT_NE(entry, nullptr);
        EXPECT_EQ(entry->value, PropertyValue(PointF(0.25, 0.5)));
        ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        ASSERT_NE(line->front_value_line_segment(), nullptr);
        EXPECT_EQ(line->front_value_line_segment()->offset / master.style().spatium(), PointF(0.25, 0.5));
        master.layout_data_store()->clear();
        EXPECT_TRUE(line->segments_empty());
        ASSERT_TRUE(set_child_override(*line, key, Pid::OFFSET2, PointF(1.5, -0.75) * master.style().spatium(), PropertyFlags::NOSTYLE));
        EXPECT_TRUE(line->segments_empty());
        auto saved = document.export_score({.format = engrave::Format::MSCX, .native_version = "5.00"});
        ASSERT_TRUE(saved) << saved.error().message.c_str();
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        ASSERT_TRUE(reopened) << reopened.error().message.c_str();
        auto &copy = master_of(**reopened);
        auto *restored = to_s_line(copy.spanner_map().map().begin()->second);
        const auto *offset = restored->authored_overrides.find(key, Pid::OFFSET2);
        ASSERT_NE(offset, nullptr);
        EXPECT_EQ(offset->value, PropertyValue(PointF(1.5, -0.75)));
        EXPECT_TRUE(restored->segments_empty());
        ASSERT_TRUE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
        ASSERT_NE(restored->front_value_line_segment(), nullptr);
        EXPECT_EQ(restored->front_value_line_segment()->offset2 / copy.style().spatium(), PointF(1.5, 0));
        ASSERT_TRUE(reset_child_override(*restored, key, Pid::OFFSET2));
        ASSERT_TRUE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
        ASSERT_NE(restored->front_value_line_segment(), nullptr);
        EXPECT_EQ(restored->front_value_line_segment()->offset2, PointF());
        restored->set_property(Pid::SPANNER_TICKS, Fraction(1, 2));
        EXPECT_TRUE(restored->segments_empty());
        EXPECT_EQ(restored->front_value_line_segment(), nullptr);
    }
}

TEST(Read, SegmentColorCreationAndReusePreserveSourceAndDrawAuthoredColor) {
    using namespace mu::engraving;
    auto input = read_text(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/native-save-overrides.mscx"));
    input.insert(input.find("<guitarBendType>"), R"(<color r="153" g="51" b="17" a="255"/>)");
    auto opened = g_engine->open(as_bytes(input));
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto resolved = engrave::resolve(master, *engrave::element_id_from_string("H_H"));
    ASSERT_TRUE(resolved);
    auto *bend = to_guitar_bend(resolved->object);
    EXPECT_EQ(bend->color(), muse::draw::Color(0, 0, 0));
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    ASSERT_NE(bend->front_bend_segment(), nullptr);
    EXPECT_EQ(bend->front_bend_segment()->color, muse::draw::Color(153, 51, 17));
    EXPECT_EQ(bend->color(), muse::draw::Color(0, 0, 0));
    bend->set_property(Pid::COLOR, muse::draw::Color(17, 51, 153));
    const auto authored_raw_color = bend->color();
    const auto rendered = document.render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(rendered);
    ASSERT_NE(bend->front_bend_segment(), nullptr);
    EXPECT_EQ(bend->front_bend_segment()->color, muse::draw::Color(17, 51, 153));
    EXPECT_EQ(bend->color(), authored_raw_color);
    const auto &bytes = rendered->pages.front();
    const std::string svg(reinterpret_cast<const char *>(bytes.data()), bytes.size());
    EXPECT_NE(svg.find("stroke=\"rgb(6.666667%, 20%, 60%)\""), std::string::npos);
}

TEST(Read, LaterSystemsPreserveTheBeginSegmentVisibilityOverride) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(split_spanner_fixture(R"(<Segment no="0"><visible>0</visible></Segment>)")));
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    break_first_measure(master);
    master.ensure_layout();
    auto *line = to_s_line(master.spanner_list().front());
    ASSERT_EQ(line->nsegments(), 2u);
    EXPECT_FALSE(line->front_value_line_segment()->visible);
    EXPECT_TRUE(line->back_value_line_segment()->visible);
    EXPECT_TRUE(line->visible());
}

TEST(Read, ShrinkRetiresTailBorrowersWithoutClearingOtherCollisions) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(split_spanner_fixture()));
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    break_first_measure(master);
    master.ensure_layout();
    auto *line = to_s_line(master.spanner_list().front());
    ASSERT_EQ(line->nsegments(), 2u);
    auto *tail = line->back_value_line_segment()->system;
    auto *head = line->front_value_line_segment()->system;
    auto *note = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0))->notes().front();
    const RectF keep(100, 200, 3, 4);
    for (auto *system : {head, tail}) {
        for (auto *edge : {&system->staves().front()->skyline().north(), &system->staves().front()->skyline().south()}) {
            edge->elements().emplace_back(keep, note);
        }
    }
    auto *source = master.first_measure()->first(SegmentType::CHORD_REST);
    source->staff_shape(0).add(keep, note);
    master.systems().pop_back();
    master.cmd_state().lock();
    line->fixup_value_line_segments(1);
    master.cmd_state().unlock();
    master.systems().push_back(tail);
    EXPECT_FALSE(std::ranges::any_of(tail->segment_refs(), [&](const auto &r) { return r.spanner == line; }));
    EXPECT_TRUE(std::ranges::any_of(head->segment_refs(), [&](const auto &r) { return r.spanner == line; }));
    for (auto *system : {head, tail}) {
        const auto &skyline = system->staves().front()->skyline();
        EXPECT_TRUE(std::ranges::any_of(skyline.north().elements(), [&](const auto &e) { return e.item() == note && e == keep; }));
    }
    EXPECT_TRUE(std::ranges::any_of(source->staff_shape(0).elements(), [&](const auto &e) { return e.item() == note && e == keep; }));
}

TEST(Read, ShorterRangeLayoutDropsDetachedLineSegmentsAndMatchesFullLayout) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(split_spanner_fixture()));
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    break_first_measure(master);
    master.ensure_layout();
    auto *line = to_s_line(master.spanner_list().front());
    ASSERT_EQ(line->nsegments(), 2u);
    line->set_property(Pid::SPANNER_TICKS, Fraction(1, 2));
    master.do_layout_range(Fraction(0, 1), Fraction(2, 1));
    ASSERT_EQ(line->nsegments(), 1u);
    EXPECT_EQ(line->back_value_line_segment()->system, master.first_measure()->system());
    const auto range = document.render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(range);
    master.do_layout();
    const auto full = document.render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(full);
    EXPECT_EQ(range->pages, full->pages);
}

TEST(Read, BulkPositionResetRemovesColdSparseSegmentOffsetsAndGrips) {
    using namespace mu::engraving;
    auto xml = legacy_segment_fixture(R"(<HairPin><eid>F_F</eid><track>0</track><subtype>0</subtype>
<startTick>0/1</startTick><ticks>1/1</ticks><track2>0</track2>
<Segment no="0"><offset x="0.25" y="0.5"/><off2 x="-0.75" y="1"/></Segment>
<Segment no="2"><offset x="1.25" y="-0.5"/></Segment></HairPin>
<Slur><eid>G_G</eid><track>0</track><startElement>B_B</startElement><endElement>C_C</endElement>
<SlurSegment no="0"><o1 x="0.5" y="-1"/><o4 x="-1" y="0.25"/></SlurSegment></Slur>)");
    for (const bool warm : {false, true}) {
        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened);
        auto &master = master_of(**opened);
        if (warm) master.ensure_layout();
        Reset::reset_all_positions(&master);
        auto saved = (*opened)->export_score({.format = engrave::Format::MSCX});
        ASSERT_TRUE(saved);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        ASSERT_TRUE(reopened);
        for (auto *owner : master_of(**reopened).spanner_list()) {
            for (const uint32_t ordinal : {0u, 2u})
                for (const auto pid : {Pid::OFFSET, Pid::OFFSET2, Pid::SLUR_UOFF1, Pid::SLUR_UOFF4})
                    EXPECT_EQ(owner->authored_overrides.find({AuthoredChildRole::SPANNER_SEGMENT, ordinal}, pid), nullptr);
            EXPECT_TRUE(owner->segments_empty());
        }
        auto line = engrave::resolve(master_of(**reopened), *engrave::element_id_from_string("F_F"));
        ASSERT_TRUE(line);
        const auto &table = to_spanner(line->object)->authored_overrides;
        ASSERT_NE(table.carrier({AuthoredChildRole::SPANNER_SEGMENT, 2}), nullptr);
        EXPECT_EQ(table.find({AuthoredChildRole::SPANNER_SEGMENT, 2}, Pid::OFFSET), nullptr);
    }
}

TEST(Read, PartSpannerRelinkClearsLocalPiecesWithoutCopyingMasterOverrides) {
    using namespace mu::engraving;
    const auto fixture = [](bool overrides, bool bend) {
        const auto score = [](bool part, bool local) {
            return std::string(R"(<Score><Division>480</Division><Style><spatium>1.75</spatium>
<hairpinPosAbove x="0" y="0"/><hairpinPosBelow x="0" y="0"/><bendOffset x="0" y="0"/></Style><Part><Staff>)") +
                   (part ? "<linkedTo>S_S</linkedTo>" : "<eid>S_S</eid>") + R"(<StaffType group="pitched"/></Staff>
<Instrument id="piano"><Channel><program value="0"/></Channel></Instrument></Part><Staff id="1"><Measure><voice>
<TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig><Rest><durationType>whole</durationType></Rest></voice></Measure></Staff>
<SpannerMap><HairPin><eid>)" +
                   (part ? "G_G</eid>" : "F_F</eid>") + R"(<track>0</track><subtype>0</subtype>
<color r="0" g="0" b="0" a="255"/><startTick>0/1</startTick><ticks>1/1</ticks><track2>0</track2><Segment no="0"><eid>)" +
                   (part ? "K_K</eid>" : "J_J</eid>") +
                   (local ? (part ? R"(<offset x="0.75" y="-1"/><color r="10" g="80" b="160" a="255"/>)" :
                                    R"(<offset x="1.25" y="-0.5"/><color r="120" g="40" b="10" a="255"/>)") :
                            "") +
                   "</Segment>" +
                   (part ? "<positionLinkedToMaster>1</positionLinkedToMaster><appearanceLinkedToMaster>1</"
                           "appearanceLinkedToMaster><linkedTo>F_F</linkedTo>" :
                           "") +
                   "</HairPin></SpannerMap>";
        };
        auto xml = "<museScore version=\"5.00\">" + score(false, overrides) + score(true, overrides) + "</Score></Score></museScore>";
        if (bend) {
            for (size_t at; (at = xml.find("<StaffType group=\"pitched\"/>")) != std::string::npos;)
                xml.replace(at, 28, "<StaffType group=\"tablature\"><lines>6</lines></StaffType>");
            const std::string strings = "<StringData><frets>24</frets><string>40</string><string>45</string><string>50</string><string>55</"
                                        "string><string>59</string><string>64</string></StringData>";
            for (size_t from = 0, at; (at = xml.find("</Instrument>", from)) != std::string::npos; from = at + strings.size() + 13)
                xml.insert(at, strings);
            for (const bool part : {false, true}) {
                const auto notes = std::string("<Chord><durationType>half</durationType><Note><eid>") + (part ? "N_N" : "B_B") +
                                   "</eid><pitch>60</pitch><tpc>14</tpc><string>1</string><fret>1</fret></Note></Chord>" +
                                   "<Chord><durationType>half</durationType><Note><eid>" + (part ? "O_O" : "C_C") +
                                   "</eid><pitch>62</pitch><tpc>16</tpc><string>1</string><fret>3</fret></Note></Chord>";
                const auto rest = xml.find("<Rest>");
                xml.replace(rest, xml.find("</Rest>", rest) + 7 - rest, notes);
            }
            size_t from = 0;
            for (const bool part : {false, true}) {
                const auto at = xml.find("<ticks>1/1</ticks>", from);
                const auto anchors = std::string("<startElement>") + (part ? "N_N" : "B_B") + "</startElement><endElement>" +
                                     (part ? "O_O" : "C_C") + "</endElement><ticks>1/2</ticks>";
                xml.replace(at, 18, anchors);
                from = at + anchors.size();
            }
            for (size_t at; (at = xml.find("HairPin")) != std::string::npos;) xml.replace(at, 7, "GuitarBend");
            if (overrides) {
                const std::string text = R"(<GuitarBendText><sizeIsSpatiumDependent>0</sizeIsSpatiumDependent>
<offset x="0.5" y="-0.25"/><text>full</text></GuitarBendText>)";
                for (size_t from = 0, at; (at = xml.find("</Segment>", from)) != std::string::npos; from = at + text.size() + 10)
                    xml.insert(at, text);
            }
        }
        if (bend) {
            size_t from = 0;
            for (const auto end_id : {"C_C", "O_O"}) {
                const auto begin = xml.find("<GuitarBend>", xml.find("<SpannerMap>", from));
                const auto end = xml.find("</GuitarBend>", begin) + 13;
                const auto spanner = xml.substr(begin, end - begin);
                xml.erase(begin, end - begin);
                xml.insert(xml.find("</Note>", xml.find(std::string("<eid>") + end_id)), spanner);
                from = end;
            }
        }
        if (!bend) {
            const std::string marker = "</voice></Measure></Staff>";
            const std::string measure = "<Measure><voice><Rest><durationType>whole</durationType></Rest></voice></Measure>";
            for (size_t from = 0, at; (at = xml.find(marker, from)) != std::string::npos; from = at + measure.size() + marker.size())
                xml.insert(at + 18, measure);
            for (size_t from = 0, at; (at = xml.find("<ticks>1/1</ticks>", from)) != std::string::npos; from = at + 18)
                xml.replace(at, 18, "<ticks>2/1</ticks>");
            xml.insert(xml.find("</voice></Measure>") + 8, "<LayoutBreak><subtype>line</subtype></LayoutBreak>");
        }
        return xml;
    };
    const auto find_spanner = [](MasterScore &master, std::string_view eid) {
        auto *object = master.eid_register()->item_from_eid(EID::from_std_string(eid));
        return object && object->is_spanner() ? static_cast<Spanner *>(object) : nullptr;
    };
    const AuthoredChildKey key{AuthoredChildRole::SPANNER_SEGMENT};
    for (const bool unlink_first : {false, true}) {
        for (const bool bend : {false, true}) {
            for (const auto property : {"positionLinkedToMaster", "appearanceLinkedToMaster"}) {
                const bool position = std::string_view(property) == "positionLinkedToMaster";
                for (const bool overrides : {false, true}) {
                    SCOPED_TRACE(bend);
                    SCOPED_TRACE(property);
                    SCOPED_TRACE(overrides);
                    auto opened = g_engine->open(as_bytes(fixture(overrides, bend)));
                    ASSERT_TRUE(opened) << opened.error().message.c_str();
                    auto &document = **opened;
                    auto &master = master_of(document);
                    ASSERT_FALSE(master.excerpts().empty());
                    auto *part = master.excerpts().front()->excerpt_score();
                    auto *piece_owner = find_spanner(master, "G_G");
                    ASSERT_NE(piece_owner, nullptr);
                    if (overrides) {
                        if (unlink_first)
                            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                                engrave::SetProperty{engrave::from_engine(piece_owner->eid()), property, false})}));
                        EXPECT_EQ(piece_owner->authored_overrides.find(key, Pid::OFFSET)->value, PropertyValue(PointF(0.75, -1)));
                        EXPECT_EQ(piece_owner->authored_overrides.find(key, Pid::COLOR)->value.value<muse::draw::Color>(),
                                  muse::draw::Color(10, 80, 160));
                        ASSERT_TRUE(document.edit(
                            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(piece_owner->eid()), property, true})}));
                        EXPECT_EQ(piece_owner->authored_overrides.find(key, position ? Pid::OFFSET : Pid::SUBTYPE), nullptr);
                        SCOPED_TRACE(legacy_override_write(piece_owner));
                        auto bytes = document.export_score({.format = engrave::Format::MSCZ});
                        ASSERT_TRUE(bytes);
                        opened = g_engine->open(*bytes, {.format = engrave::Format::MSCZ});
                        ASSERT_TRUE(opened) << opened.error().message.c_str();
                        auto &restored = master_of(**opened);
                        part = restored.excerpts().front()->excerpt_score();
                        piece_owner = find_spanner(restored, "G_G");
                        ASSERT_NE(piece_owner, nullptr);
                        SCOPED_TRACE(legacy_override_write(piece_owner));
                        const auto &source = find_spanner(restored, "F_F")->authored_overrides;
                        EXPECT_EQ(source.find(key, Pid::OFFSET)->value, PropertyValue(PointF(1.25, -0.5)));
                        EXPECT_EQ(source.find(key, Pid::COLOR)->value.value<muse::draw::Color>(), muse::draw::Color(120, 40, 10));
                        EXPECT_EQ(piece_owner->authored_overrides.find(key, position ? Pid::OFFSET : Pid::COLOR), nullptr);
                        EXPECT_EQ(piece_owner->authored_overrides.find(key, position ? Pid::OFFSET2 : Pid::SUBTYPE), nullptr);
                        if (bend) {
                            const AuthoredChildKey text{AuthoredChildRole::SEGMENT_TEXT};
                            EXPECT_EQ(piece_owner->authored_overrides.find(text, position ? Pid::OFFSET : Pid::SIZE_SPATIUM_DEPENDENT),
                                      nullptr);
                            if (!position) {
                                const auto *offset = piece_owner->authored_overrides.find(text, Pid::OFFSET);
                                ASSERT_NE(offset, nullptr);
                                EXPECT_NEAR(offset->value.value<PointF>().x(), 2.0 / 7.0, 1e-6);
                                EXPECT_NEAR(offset->value.value<PointF>().y(), -1.0 / 7.0, 1e-6);
                            }
                        }
                        EXPECT_EQ(piece_owner->authored_overrides.carrier(key)->legacy_eid.to_string(), "K_K");
                        EXPECT_TRUE(part->pages().empty());
                        EXPECT_TRUE(restored.pages().empty());
                    }
                    if (!bend) {
                        master_of(**opened).ensure_layout();
                        EXPECT_EQ(find_spanner(master_of(**opened), "F_F")->nsegments(), 2u);
                    }
                    part->ensure_layout();
                    if (!bend) EXPECT_EQ(piece_owner->nsegments(), 1u);
                    if (bend) {
                        const auto *bseg = to_guitar_bend(piece_owner)->front_bend_segment();
                        ASSERT_NE(bseg, nullptr);
                        ASSERT_TRUE(bseg->bend_text.has_value());
                        const auto offset = bseg->bend_text->offset;
                        EXPECT_NEAR(offset.x() / ::mu::engraving::dpmm, overrides && !position ? 0.5 : 0.0, 1e-6);
                        EXPECT_NEAR(offset.y() / ::mu::engraving::dpmm, overrides && !position ? -0.25 : 0.0, 1e-6);
                    } else {
                        const auto *front = to_s_line(piece_owner)->front_value_line_segment();
                        ASSERT_NE(front, nullptr);
                        if (position)
                            EXPECT_EQ(front->offset, PointF());
                        else
                            EXPECT_EQ(front->color, muse::draw::Color(0, 0, 0));
                    }
                }
            }
        }
    }
}

TEST(Read, BendTextOffsetRetainsPhysicalPositionAcrossColdStyleChangeAndSave) {
    using namespace mu::engraving;
    const AuthoredChildKey key{AuthoredChildRole::SEGMENT_TEXT};
    for (const bool dependent : {false, true}) {
        auto xml = legacy_segment_fixture("");
        xml.insert(xml.find("</Style>"), dependent ? "<bendFontSpatiumDependent>1</bendFontSpatiumDependent>" :
                                                     "<bendFontSpatiumDependent>0</bendFontSpatiumDependent>");
        xml.insert(xml.find("<Note>") + 6, "<eid>N_N</eid>");
        xml.insert(xml.rfind("<Note>") + 6, "<eid>O_O</eid>");
        xml.insert(xml.rfind("</Note>"), R"(<GuitarBend><eid>F_F</eid><track>0</track>
<startElement>N_N</startElement><endElement>O_O</endElement><Segment><GuitarBendText>
<offset x="0.5" y="-0.25"/><text>full</text></GuitarBendText></Segment></GuitarBend>)");
        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened);
        ASSERT_TRUE((*opened)->edit({loia::Vec<engrave::Op>::of(engrave::SetStyle{{}, "bendFontSpatiumDependent", !dependent})}));
        auto bytes = (*opened)->export_score({.format = engrave::Format::MSCZ});
        ASSERT_TRUE(bytes);
        auto reopened = g_engine->open(*bytes, {.format = engrave::Format::MSCZ});
        ASSERT_TRUE(reopened);
        auto &master = master_of(**reopened);
        auto *bend = static_cast<GuitarBend *>(master.eid_register()->item_from_eid(EID::from_std_string(std::string_view("F_F"))));
        ASSERT_NE(bend, nullptr);
        const auto *offset = bend->authored_overrides.find(key, Pid::OFFSET);
        ASSERT_NE(offset, nullptr);
        EXPECT_NEAR(offset->value.value<PointF>().x(), dependent ? 0.875 : 2.0 / 7.0, 1e-6);
        EXPECT_NEAR(offset->value.value<PointF>().y(), dependent ? -0.4375 : -1.0 / 7.0, 1e-6);
        EXPECT_EQ(bend->authored_overrides.find(key, Pid::SIZE_SPATIUM_DEPENDENT), nullptr);
        EXPECT_TRUE(master.pages().empty());
    }
}

TEST(Read, LegacySlurGripOrdinalGapsBaselineBeforeLayout) {
    const auto xml = legacy_segment_fixture(R"(<Slur><eid>F_F</eid><track>0</track>
<startElement>B_B</startElement><endElement>C_C</endElement>
<SlurSegment no="0"><o1 x="0.25" y="-0.5"/><o2 x="0" y="0.25"/></SlurSegment>
<SlurSegment no="2"><o3 x="-0.75" y="0"/><o4 x="0" y="0.5"/></SlurSegment></Slur>)");
    auto document = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(document) << document.error().message.c_str();
    auto &master = master_of(**document);
    ASSERT_EQ(master.spanner_map().map().size(), 1u);
    auto *slur = master.spanner_map().map().begin()->second;
    using namespace mu::engraving;
    EXPECT_TRUE(slur->segments_empty());
    ASSERT_NE(slur->authored_overrides.find({AuthoredChildRole::SPANNER_SEGMENT, 2}, Pid::SLUR_UOFF3), nullptr);
    EXPECT_EQ(slur->authored_overrides.find({AuthoredChildRole::SPANNER_SEGMENT, 2}, Pid::SLUR_UOFF3)->value,
              PropertyValue(PointF(-0.75, 0)));
    const auto bytes = legacy_override_write(slur);
    EXPECT_NE(bytes.find("no=\"0\""), std::string::npos);
    EXPECT_EQ(bytes.find("no=\"1\""), std::string::npos);
    EXPECT_NE(bytes.find("no=\"2\""), std::string::npos);
    auto reopened = g_engine->open(as_bytes(legacy_segment_fixture(bytes)));
    ASSERT_TRUE(reopened) << reopened.error().message.c_str();
    const auto &restored = master_of(**reopened).spanner_map().map();
    ASSERT_EQ(restored.size(), 1u);
    EXPECT_TRUE(restored.begin()->second->segments_empty());
    EXPECT_EQ(legacy_override_write(restored.begin()->second), bytes);
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
    const auto source = slur->authored_overrides.entries;
    ASSERT_TRUE((*document)->page_count());
    EXPECT_EQ(legacy_override_write(slur), bytes);
    ASSERT_EQ(slur->authored_overrides.entries.size(), source.size());
    for (size_t i = 0; i < source.size(); ++i) {
        EXPECT_EQ(slur->authored_overrides.entries[i].value, source[i].value);
        EXPECT_EQ(slur->authored_overrides.entries[i].flags, source[i].flags);
    }
    slur->erase_spanner_segments();
    EXPECT_EQ(legacy_override_write(slur), bytes);
}

TEST(Read, SpannerSegmentRemovalDetachesEveryGuitarTechnique) {
    using namespace mu::engraving;
    auto opened = g_engine->open(write470_fixture());
    ASSERT_TRUE(opened);
    ASSERT_TRUE((*opened)->page_count());
    auto &master = master_of(**opened);
    for (const auto type : {ElementType::LET_RING, ElementType::PALM_MUTE, ElementType::WHAMMY_BAR, ElementType::RASGUEADO,
                            ElementType::HARMONIC_MARK, ElementType::PICK_SCRAPE, ElementType::HAMMER_ON_PULL_OFF}) {
        SCOPED_TRACE(static_cast<int>(type));
        std::unique_ptr<Spanner> spanner(to_spanner(Factory::create_item(type, master.first_measure())));

        struct CmdLock {
            MasterScore &score;

            explicit CmdLock(MasterScore &score) : score(score) { score.cmd_state().lock(); }

            ~CmdLock() { score.cmd_state().unlock(); }
        };

        const CmdLock layout_lock(master);
        std::unique_ptr<System> first(Factory::create_system(&master));
        std::unique_ptr<System> second(Factory::create_system(&master));
        first->mutldata();
        second->mutldata();
        ASSERT_TRUE(first->is_layout_data_current());
        ASSERT_TRUE(second->is_layout_data_current());

        if (spanner->is_slur_tie()) {
            SlurTie *st = to_slur_tie(spanner.get());
            const uint32_t seg_idx = st->get_next_layout_system_segment(first.get());
            ASSERT_TRUE(first->is_layout_data_current());
            ASSERT_EQ(first->segment_refs().size(), 1u);
            EXPECT_EQ(first->segment_refs().front().spanner, st);
            EXPECT_EQ(first->segment_refs().front().seg_idx, seg_idx);

            st->move_segment_to_system(seg_idx, second.get());
            ASSERT_TRUE(first->is_layout_data_current());
            ASSERT_TRUE(second->is_layout_data_current());
            EXPECT_TRUE(first->segment_refs().empty());
            ASSERT_EQ(second->segment_refs().size(), 1u);
            EXPECT_EQ(second->segment_refs().front().spanner, st);

            st->move_segment_to_system(seg_idx, nullptr);
            EXPECT_TRUE(second->segment_refs().empty());
            EXPECT_EQ(st->slur_segment_at(seg_idx)->system, nullptr);

            st->move_segment_to_system(seg_idx, first.get());
            ASSERT_EQ(first->segment_refs().size(), 1u);
            spanner->erase_spanner_segments();
            EXPECT_TRUE(first->segment_refs().empty());

            const uint32_t seg_idx2 = st->get_next_layout_system_segment(first.get());
            {
                std::unique_ptr<System> temporary(Factory::create_system(&master));
                temporary->mutldata();
                st->move_segment_to_system(seg_idx2, temporary.get());
                ASSERT_EQ(temporary->segment_refs().size(), 1u);
            }
            EXPECT_EQ(st->slur_segment_at(seg_idx2)->system, nullptr);
            spanner->erase_spanner_segments();
            continue;
        }

        auto *line = to_s_line(spanner.get());
        const uint32_t seg_idx = line->get_next_value_line_segment(first.get());
        ASSERT_TRUE(first->is_layout_data_current());
        ASSERT_EQ(first->segment_refs().size(), 1u);
        EXPECT_EQ(first->segment_refs().front().spanner, line);
        EXPECT_EQ(first->segment_refs().front().seg_idx, seg_idx);

        line->move_value_line_segment_to_system(seg_idx, second.get());
        ASSERT_TRUE(first->is_layout_data_current());
        ASSERT_TRUE(second->is_layout_data_current());
        EXPECT_TRUE(first->segment_refs().empty());
        ASSERT_EQ(second->segment_refs().size(), 1u);
        EXPECT_EQ(second->segment_refs().front().spanner, line);

        line->move_value_line_segment_to_system(seg_idx, nullptr);
        ASSERT_TRUE(second->is_layout_data_current());
        EXPECT_TRUE(second->segment_refs().empty());
        EXPECT_EQ(line->value_line_segment_at(seg_idx)->system, nullptr);

        line->move_value_line_segment_to_system(seg_idx, first.get());
        ASSERT_TRUE(first->is_layout_data_current());
        ASSERT_EQ(first->segment_refs().size(), 1u);
        spanner->erase_spanner_segments();
        ASSERT_TRUE(first->is_layout_data_current());
        EXPECT_TRUE(first->segment_refs().empty());

        const uint32_t seg_idx2 = line->get_next_value_line_segment(first.get());
        {
            std::unique_ptr<System> temporary(Factory::create_system(&master));
            temporary->mutldata();
            line->move_value_line_segment_to_system(seg_idx2, temporary.get());
            ASSERT_TRUE(temporary->is_layout_data_current());
            ASSERT_EQ(temporary->segment_refs().size(), 1u);
        }
        EXPECT_EQ(line->value_line_segment_at(seg_idx2)->system, nullptr);
        spanner->erase_spanner_segments();
    }
}

TEST(Read, LegacySegmentTextAppearanceAndExplicitZeroFontSurviveDiscard) {
    using namespace mu::engraving;
    const auto input = legacy_segment_fixture(R"(<HammerOnPullOff><eid>F_F</eid><track>0</track>
<startElement>B_B</startElement><endElement>C_C</endElement>
<HammerOnPullOffSegment no="0"><o1 x="0.25" y="-0.5"/>
<HammerOnPullOffText idx="0"><family>Edwin</family><bold>0</bold><italic>0</italic>
<offset x="0.5" y="-0.25"/><text>custom</text></HammerOnPullOffText>
</HammerOnPullOffSegment></HammerOnPullOff>)");
    auto document = g_engine->open(as_bytes(input));
    ASSERT_TRUE(document) << document.error().message.c_str();
    auto &master = master_of(**document);
    ASSERT_EQ(master.spanner_map().map().size(), 1u);
    auto *spanner = master.spanner_map().map().begin()->second;
    const AuthoredChildKey key{AuthoredChildRole::SEGMENT_TEXT, 0};
    const auto *font = spanner->authored_overrides.find(key, Pid::FONT_STYLE);
    ASSERT_NE(font, nullptr);
    EXPECT_EQ(font->value.to_int(), 0);
    EXPECT_EQ(font->flags, PropertyFlags::UNSTYLED);
    ASSERT_NE(spanner->authored_overrides.find(key, Pid::TEXT), nullptr);
    const auto bytes = legacy_override_write(spanner);
    ASSERT_TRUE((*document)->page_count());
    EXPECT_EQ(legacy_override_write(spanner), bytes);
    spanner->erase_spanner_segments();
    EXPECT_EQ(legacy_override_write(spanner), bytes);
    auto reopened = g_engine->open(as_bytes(legacy_segment_fixture(bytes)));
    ASSERT_TRUE(reopened) << reopened.error().message.c_str();
    auto *restored = master_of(**reopened).spanner_map().map().begin()->second;
    EXPECT_EQ(legacy_override_write(restored), bytes);
    ASSERT_NE(restored->authored_overrides.find(key, Pid::FONT_STYLE), nullptr);
    EXPECT_EQ(restored->authored_overrides.find(key, Pid::FONT_STYLE)->flags, PropertyFlags::UNSTYLED);
}

TEST(Read, ImportedDotColorAndColdVisibilitySurviveCloneAndLayout) {
    using namespace mu::engraving;
    for (const std::string version : {"4.60", "5.00"}) {
        auto input = legacy_segment_fixture("");
        input.replace(input.find("5.00"), 4, version);
        input.replace(input.find("<durationType>half</durationType>"), 33, "<dots>1</dots><durationType>quarter</durationType>");
        input.insert(input.find("</Note>"), "<NoteDot><color r=\"10\" g=\"20\" b=\"30\" a=\"255\"/></NoteDot>");
        auto opened = g_engine->open(as_bytes(input));
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        auto &master = master_of(**opened);
        auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
        auto *original = chord->notes().front();
        EXPECT_TRUE(original->dots().empty());
        EXPECT_FALSE(original->has_layout_data());
        auto *copy = original->clone();
        chord->remove(original);
        delete original;
        chord->add(copy);
        engrave::assign_missing_ids(master);
        ASSERT_TRUE(
            (*opened)->edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(copy->eid()), "visible", false})}));
        EXPECT_TRUE(copy->dots().empty());
        ASSERT_TRUE((*opened)->page_count());
        ASSERT_EQ(copy->dots().size(), 1u);
        EXPECT_EQ(copy->dots().front().color, muse::draw::Color(10, 20, 30));
        EXPECT_FALSE(copy->dots().front().visible);
    }
}

TEST(Read, DeleteLinkedRestsRemovesEmptySegments) {
    using namespace mu::engraving;
    const auto fixture = engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "src/engraving/tests/parts_data/delete-linked-rests.mscx");
    for (bool from_part : {false, true}) {
        SCOPED_TRACE(from_part);
        auto opened = g_engine->open(fixture);
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        auto &master = master_of(**opened);
        const auto outline = (*opened)->outline();
        ASSERT_TRUE(outline);
        ASSERT_TRUE((*opened)->edit(
            {loia::Vec<engrave::Op>::of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(outline->parts.front().id)})}));
        const auto check = [](MasterScore &score, size_t expected) {
            ASSERT_EQ(score.excerpts().size(), 1u);
            for (auto *part : {static_cast<Score *>(&score), score.excerpts().front()->excerpt_score()}) {
                size_t count = 0;
                for (auto *segment = part->first_measure()->first(SegmentType::CHORD_REST); segment;
                     segment = segment->next(SegmentType::CHORD_REST)) {
                    EXPECT_FALSE(segment->empty());
                    auto *item = segment->element(0);
                    ASSERT_NE(item, nullptr);
                    ASSERT_TRUE(item->is_rest());
                    EXPECT_EQ(to_rest(item)->ticks(), expected == 1 ? Fraction(1, 1) : Fraction(1, 4));
                    ++count;
                }
                EXPECT_EQ(count, expected);
            }
        };
        check(master, 4);
        auto *part = master.excerpts().front()->excerpt_score();
        const auto layouts = master.layout_state.whole_count + master.layout_state.range_count;
        const auto part_layouts = part->layout_state.whole_count + part->layout_state.range_count;
        EXPECT_EQ(part_layouts, 0u);
        auto *owner = from_part ? part : &master;
        auto *first = owner->first_measure()->first(SegmentType::CHORD_REST)->element(0);
        ASSERT_TRUE((*opened)->edit(
            {loia::Vec<engrave::Op>::of(engrave::SetDuration{engrave::from_engine(first->eid()), engrave::Fraction{1, 1}})}));
        check(master, 1);
        EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, layouts);
        EXPECT_EQ(part->layout_state.whole_count + part->layout_state.range_count, part_layouts);
        const auto saved = (*opened)->export_score({.format = engrave::Format::MSCX});
        ASSERT_TRUE(saved);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        ASSERT_TRUE(reopened);
        check(master_of(**reopened), 1);
    }
}

TEST(Read, RestDotsStayColdUntilLayoutAndRespectSourceVisibility) {
    using namespace mu::engraving;
    for (const std::string version : {"4.60", "5.00"}) {
        for (bool authored_hidden_dot : {false, true}) {
            SCOPED_TRACE(version);
            SCOPED_TRACE(authored_hidden_dot);
            auto input = legacy_segment_fixture("");
            input.replace(input.find("5.00"), 4, version);
            const auto start = input.find("<Chord>");
            const std::string dot = authored_hidden_dot ? "<visible>0</visible>" : "";
            input.replace(start, input.find("</Chord>", start) + 8 - start,
                          "<Rest><dots>1</dots><durationType>quarter</durationType>"
                          "<NoteDot>" +
                              dot + "<color r=\"30\" g=\"20\" b=\"10\" a=\"255\"/></NoteDot></Rest>");
            auto opened = g_engine->open(as_bytes(input));
            ASSERT_TRUE(opened) << opened.error().message.c_str();
            auto &master = master_of(**opened);
            auto *rest = to_rest(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
            if (!authored_hidden_dot)
                ASSERT_TRUE((*opened)->edit(
                    {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(rest->eid()), "visible", false})}));
            const auto saved = (*opened)->export_score({.format = engrave::Format::MSCX, .native_version = "5.00"});
            ASSERT_TRUE(saved) << saved.error().message.c_str();
            auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
            ASSERT_TRUE(reopened) << reopened.error().message.c_str();
            for (auto *document : {opened->get(), reopened->get()}) {
                auto &score = master_of(*document);
                auto *item = to_rest(score.first_measure()->first(SegmentType::CHORD_REST)->element(0));
                EXPECT_EQ(item->visible(), authored_hidden_dot);
                EXPECT_EQ(item->dot(0), nullptr);
                EXPECT_FALSE(item->has_layout_data());
                EXPECT_TRUE(item->dot_list().empty());
                ASSERT_TRUE(document->page_count());
                ASSERT_NE(item->dot(0), nullptr);
                EXPECT_EQ(item->dot(0)->color, muse::draw::Color(30, 20, 10));
                EXPECT_FALSE(item->dot(0)->visible);
            }
        }
    }
}

TEST(Read, RetainedDotsFollowStaffRemoval) {
    using namespace mu::engraving;
    auto input = legacy_segment_fixture("");
    input.replace(input.find("<durationType>half</durationType>"), 33, "<dots>1</dots><durationType>quarter</durationType>");
    const auto second = input.find("<Chord>", input.find("</Chord>"));
    input.replace(second, input.find("</Chord>", second) + 8 - second, "<Rest><dots>1</dots><durationType>quarter</durationType></Rest>");
    input.insert(input.find("<Instrument"), "<Staff><StaffType group=\"pitched\"/></Staff>");
    const auto start = input.find("<Staff id=\"1\">");
    auto staff = input.substr(start, input.find("</Staff>", start) + 8 - start);
    staff.replace(staff.find("id=\"1\""), 6, "id=\"2\"");
    input.insert(input.find("<SpannerMap>"), staff);
    auto opened = g_engine->open(as_bytes(input));
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    auto *segment = master.first_measure()->first(SegmentType::CHORD_REST);
    auto *note = to_chord(segment->element(4))->notes().front();
    auto *rest = to_rest(segment->next(SegmentType::CHORD_REST)->element(4));
    ASSERT_TRUE((*opened)->page_count());
    for_each_owned_item_child(*note, [](const EngravingItem *item) {
        if (item) EXPECT_NE(item->type(), ElementType::NOTEDOT);
    });
    for_each_owned_item_child(*rest, [](const EngravingItem *item) {
        if (item) EXPECT_NE(item->type(), ElementType::NOTEDOT);
    });
    const auto outline = (*opened)->outline();
    ASSERT_TRUE(outline);
    ASSERT_TRUE((*opened)->edit({loia::Vec<engrave::Op>::of(engrave::RemoveStaff{outline->parts.front().staves.front().id})}));
    ASSERT_TRUE((*opened)->render({.format = engrave::RenderFormat::SVG}));
    ASSERT_NE(note->dot(0), nullptr);
    ASSERT_NE(rest->dot(0), nullptr);
    EXPECT_EQ(note->dot(0)->track, 0u);
    EXPECT_EQ(rest->dot(0)->track, 0u);
    EXPECT_NE(note->staff(), nullptr);
    EXPECT_NE(rest->staff(), nullptr);
}

TEST(Read, SlashToggleRestoresDotsHiddenBeforeFirstLayout) {
    using namespace mu::engraving;
    auto input = legacy_segment_fixture("");
    input.replace(input.find("<durationType>half</durationType>"), 33, "<dots>1</dots><durationType>quarter</durationType>");
    input.insert(input.find("</Chord>"), "<Note><pitch>64</pitch><tpc>18</tpc></Note>");
    auto opened = g_engine->open(as_bytes(input));
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    chord->set_slash(true, true);
    ASSERT_TRUE((*opened)->page_count());
    EXPECT_FALSE(chord->notes().back()->dot(0)->visible);
    chord->set_slash(false, false);
    ASSERT_TRUE((*opened)->page_count());
    for (auto *note : chord->notes()) EXPECT_TRUE(note->dot(0)->visible);
}

TEST(Read, CrossMeasureDisplayDotsDoNotChangeMusicXmlDurations) {
    using namespace mu::engraving;
    auto input = legacy_segment_fixture("");
    input.replace(input.find("<durationType>half</durationType>"), 33, "<durationType>quarter</durationType>");
    input.replace(input.find("<durationType>half</durationType>"), 33, "<dots>1</dots><durationType>eighth</durationType>");
    auto opened = g_engine->open(as_bytes(input));
    ASSERT_TRUE(opened);
    ASSERT_TRUE((*opened)->page_count());
    auto *segment = master_of(**opened).first_measure()->first(SegmentType::CHORD_REST);
    auto *first = to_chord(segment->element(0));
    auto *second = to_chord(segment->next(SegmentType::CHORD_REST)->element(0));
    first->set_cross_measure(CrossMeasure::FIRST);
    first->set_cross_measure_duration_type(TDuration(Fraction(7, 16)));
    second->set_cross_measure(CrossMeasure::SECOND);
    const auto saved = (*opened)->export_score({.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(saved);
    auto restored = g_engine->open(*saved, {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(restored);
    auto *actual = master_of(**restored).first_measure()->first(SegmentType::CHORD_REST);
    EXPECT_EQ(to_chord(actual->element(0))->actual_dots(), 0);
    EXPECT_EQ(to_chord(actual->next(SegmentType::CHORD_REST)->element(0))->actual_dots(), 1);
}

TEST(Read, ThirdDotEditKeepsPrecedingLegacyOrdinalCarriers) {
    using namespace mu::engraving;
    auto input = legacy_segment_fixture("");
    const auto duration = input.find("<durationType>half</durationType>");
    input.replace(duration, std::string("<durationType>half</durationType>").size(), "<durationType>eighth</durationType><dots>3</dots>");
    auto document = g_engine->open(as_bytes(input));
    ASSERT_TRUE(document) << document.error().message.c_str();
    ASSERT_TRUE((*document)->page_count());
    auto *chord = to_chord(master_of(**document).first_measure()->first(SegmentType::CHORD_REST)->element(0));
    auto *note = chord->notes().front();
    ASSERT_EQ(note->dots().size(), 3u);
    ASSERT_TRUE(set_child_override(*note, {AuthoredChildRole::DOT, 2}, Pid::COLOR, muse::draw::Color(10, 20, 30), PropertyFlags::NOSTYLE));
    EXPECT_EQ(note->authored_overrides.find({AuthoredChildRole::DOT, 0}, Pid::COLOR), nullptr);
    ASSERT_NE(note->authored_overrides.find({AuthoredChildRole::DOT, 2}, Pid::COLOR), nullptr);
    auto saved = (*document)->export_score({.format = engrave::Format::MSCX, .native_version = "5.00"});
    ASSERT_TRUE(saved) << saved.error().message.c_str();
    auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
    ASSERT_TRUE(reopened) << reopened.error().message.c_str();
    auto *restored = to_chord(master_of(**reopened).first_measure()->first(SegmentType::CHORD_REST)->element(0))->notes().front();
    EXPECT_EQ(restored->authored_overrides.find({AuthoredChildRole::DOT, 0}, Pid::COLOR), nullptr);
    ASSERT_NE(restored->authored_overrides.find({AuthoredChildRole::DOT, 2}, Pid::COLOR), nullptr);
}

TEST(Read, PublicStemSlashEditReachesTheRenderedGraceBeam) {
    using namespace mu::engraving;
    auto xml = legacy_segment_fixture("");
    xml.insert(xml.find("<Chord>"), R"(<Chord><eid>D_D</eid><acciaccatura/><durationType>eighth</durationType>
<Note><pitch>65</pitch><tpc>13</tpc></Note></Chord>
<Chord><eid>E_E</eid><acciaccatura/><durationType>eighth</durationType>
<Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>)");
    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *main = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    ASSERT_FALSE(main->grace_notes().empty());
    ASSERT_TRUE(document.page_count());
    auto *first = main->grace_notes().front();
    ASSERT_NE(first->beam(), nullptr);
    EXPECT_EQ(first->authored_beam(), nullptr);
    const auto edited = document.edit({loia::Vec<engrave::Op>::of(
        engrave::SetProperty{engrave::from_engine(main->eid()), "color", engrave::Color{20, 40, 60}},
        engrave::SetProperty{engrave::from_engine(main->grace_notes().back()->eid()), "showStemSlash", false})});
    ASSERT_TRUE(edited) << edited.error().message.c_str();
    for (auto *grace : main->grace_notes()) EXPECT_FALSE(grace->show_stem_slash());
    const auto saved = document.export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(saved);
    auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
    ASSERT_TRUE(reopened);
    auto *restored = to_chord(master_of(**reopened).first_measure()->first(SegmentType::CHORD_REST)->element(0));
    for (auto *grace : restored->grace_notes()) EXPECT_FALSE(grace->show_stem_slash());
}
