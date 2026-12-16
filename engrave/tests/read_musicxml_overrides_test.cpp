#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.api.internal;
import engrave.test_core;

using namespace read_test;

TEST("Read/MusicXmlTupletRepairAndDynamicsVelocityBounds") {
    // A leading omitted rest must stay part of the triplet so following notes keep their ticks.
    constexpr loia::StrView tuplet_fixture = R"mscx(<?xml version="1.0" encoding="UTF-8"?>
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
    for (const loia::StrView version : {loia::StrView("5.00"), loia::StrView("4.60")}) {
        INFO("{}", version);
        loia::String xml(tuplet_fixture);
        replace_range(xml, position_of(xml, "5.00"), 4, version);
        auto document = g_engine->open(as_bytes(xml));
        REQUIRE(document, "{}", document.error().message.c_str());
        const Row expected_rows[] = {note_row(320, 0, 0, 74), note_row(640, 0, 0, 72), note_row(960, 0, 0, 72), note_row(1280, 0, 0, 69),
                                     note_row(1600, 0, 0, 67)};
        const auto expected = loia::BTreeMultiSet<Row>::from_span(expected_rows);
        engrave::Query query;
        query.types = loia::Vec<loia::String>::of("Note");
        query.props = loia::Vec<loia::String>::of("pitch");
        const auto notes = (*document)->query(query);
        REQUIRE(notes);
        loia::BTreeMultiSet<Row> actual;
        query_rows(notes->elements, actual);
        CHECK(actual == expected);
        query.types = loia::Vec<loia::String>::of("Rest");
        const auto rests = (*document)->query(query);
        REQUIRE(rests);
        REQUIRE(rests->elements.size() == 1u);
        CHECK(ticks_of(rests->elements.front().tick) == 0);
        CHECK(ticks_of(rests->elements.front().duration) == 320);
        if (version == "5.00") {
            const auto saved = (*document)->export_score({.format = engrave::Format::MSCZ});
            REQUIRE(saved);
            auto reopened = g_engine->open(*saved);
            REQUIRE(reopened);
            query.types = loia::Vec<loia::String>::of("Note");
            const auto roundtrip = (*reopened)->query(query);
            REQUIRE(roundtrip);
            actual.clear();
            query_rows(roundtrip->elements, actual);
            CHECK(actual == expected);
        }
    }

    // MusicXML dynamics attributes must clamp/reject extreme, fractional, and non-numeric values before conversion.
    struct VelocityCase {
        const char *value;
        int direction;
        int note;
        bool roundtrip;
    };

    const loia::String canceled = "0." + loia::String::repeated('0', 1000) + "5e1001";
    const VelocityCase cases[] = {
        {"0", 96, 1, false},
        {"-10", 96, 1, true},
        {"50.6", 46, 46, true},
        {"&#x9;50&#xA;", 45, 45, false},
        {"200", 127, 127, true},
        {"1e308", 127, 127, false},
        {"-1e999", 96, 1, false},
        {"1e9999999999999999999", 127, 127, false},
        {"NaN", 96, 1, false},
        {"INF", 96, 1, false},
        {"50garbage", 96, 1, false},
        {"", 96, 1, false},
        {canceled.c_str(), 5, 5, false},
    };
    for (const auto &c : cases) {
        INFO("{}", c.value);
        const auto direction = loia::format(
            R"(<direction><direction-type><dynamics><f/></dynamics></direction-type><sound dynamics="{}"/></direction>)", c.value);
        auto opened = g_engine->open(as_bytes(dynamics_musicxml(direction, "", loia::format("dynamics=\"{}\"", c.value))),
                                     {.format = engrave::Format::MUSIC_XML});
        REQUIRE(opened);
        const auto check = [&](engrave::Document &doc) {
            const auto dynamics = imported_dynamics(doc);
            REQUIRE(dynamics.size() == 1u);
            CHECK(dynamics.front()->get_property(engrave::score::Pid::VELOCITY).to_int() == c.direction);
            const auto notes = doc.query({.types = loia::Vec<loia::String>::of("Note")});
            REQUIRE(notes);
            REQUIRE(notes->elements.size() == 1u);
            const auto note = engrave::resolve(master_of(doc), notes->elements.front().id);
            REQUIRE(note);
            CHECK((static_cast<engrave::score::Note *>(note->object)->user_velocity()) == c.note);
        };
        check(**opened);
        if (c.roundtrip) {
            auto reopened = dynamics_native_roundtrip(**opened, "", engrave::Format::MSCX);
            REQUIRE(reopened);
            check(**reopened);
        }
    }

    const loia::String long_number = loia::String::repeated('9', 100000);
    const auto huge_dir = loia::format(
        R"(<direction><direction-type><dynamics><f/></dynamics></direction-type><sound dynamics="{}"/></direction>)", long_number);
    auto large = g_engine->open(as_bytes(dynamics_musicxml(huge_dir, "")), {.format = engrave::Format::MUSIC_XML});
    REQUIRE(large);
    REQUIRE(imported_dynamics(**large).size() == 1u);
    CHECK(imported_dynamics(**large).front()->velocity() == 127);
}

TEST("Read/MusicXmlDynamicsContainersAndLiteralSafety") {
    using engrave::score::DynamicType;

    struct LiteralCase {
        const char *children;
        const char *xml;
        DynamicType type;
        bool check_notation;
        bool check_roundtrip;
    };

    const LiteralCase cases[] = {
        {"<ff/><pp/>", "<sym>dynamicForte</sym><sym>dynamicForte</sym><sym>dynamicPiano</sym><sym>dynamicPiano</sym>", DynamicType::OTHER,
         false, true},
        {"<f/><p/>", "<sym>dynamicForte</sym><sym>dynamicPiano</sym>", DynamicType::FP, true, false},
        {"<other-dynamics>A &amp; <![CDATA[B < C]]><!--split--> tail</other-dynamics>", "A &amp; B &lt; C tail", DynamicType::OTHER, false,
         true},
        {"<other-dynamics>sempre f &lt;subito&gt;</other-dynamics>", "sempre <sym>dynamicForte</sym> &lt;subito&gt;", DynamicType::F, false,
         false},
        {"<other-dynamics>p&lt;sym&gt;f&lt;/sym&gt;</other-dynamics>", "<sym>dynamicPiano</sym>&lt;sym&gt;f&lt;/sym&gt;", DynamicType::P,
         true, true},
        {"<other-dynamics>~LITERAL_0_0~ &lt;x/&gt; f</other-dynamics>", "~LITERAL_0_0~ &lt;x/&gt; <sym>dynamicForte</sym>", DynamicType::F,
         false, false},
        {"<other-dynamics smufl=\"dynamicForteSuffix\">fallback</other-dynamics>", "fallback", DynamicType::OTHER, false, false},
        {"<other-dynamics smufl=\"bad&lt;/sym&gt;&lt;b&gt;\">A &amp; B</other-dynamics>", "A &amp; B", DynamicType::OTHER, false, true},
        {"<other-dynamics smufl=\"dynamicSforzato\"/>", "<sym>dynamicSforzato</sym>", DynamicType::OTHER, false, false},
        {"<other-dynamics>&lt;sym&gt;dynamicForte&lt;/sym&gt;</other-dynamics>", "&lt;sym&gt;dynamicForte&lt;/sym&gt;", DynamicType::OTHER,
         false, true},
        {"<mystery/>", "mystery", DynamicType::OTHER, false, false},
    };
    for (const auto &c : cases) {
        for (bool notation : {false, true}) {
            if (notation && !c.check_notation) continue;
            INFO("{}", loia::format("notation={}, {}", notation, c.children).c_str());
            const auto container = loia::format("<dynamics>{}</dynamics>", c.children);
            const auto direction = loia::format("<direction><direction-type>{}</direction-type></direction>", container);
            auto opened = g_engine->open(as_bytes(dynamics_musicxml(notation ? "" : direction, notation ? container : "")),
                                         {.format = engrave::Format::MUSIC_XML});
            REQUIRE(opened);
            const auto check = [&](engrave::Document &doc) {
                const auto dynamics = imported_dynamics(doc);
                REQUIRE(dynamics.size() == 1u);
                CHECK(dynamics.front()->xml_text() == c.xml);
                CHECK(dynamics.front()->dynamic_type() == c.type);
                if (c.type == DynamicType::OTHER) CHECK(dynamics.front()->velocity() == -1);
                CHECK(dynamics.front()->visible());
            };
            check(**opened);
            if (!notation && c.check_roundtrip) {
                auto reopened = dynamics_native_roundtrip(**opened, c.type == DynamicType::OTHER ? c.xml : "", engrave::Format::MSCX);
                REQUIRE(reopened);
                check(**reopened);
            }
        }
    }

    // Exported MusicXML with literal XML metacharacters must remain well-formed and reimport identically.
    for (const loia::StrView literal : {loia::StrView("A &amp; B &lt; C"), loia::StrView("&lt;sym&gt;f&lt;/sym&gt;")}) {
        const auto direction = loia::format(
            "<direction><direction-type><dynamics><other-dynamics>{}</other-dynamics></dynamics></direction-type></direction>", literal);
        auto opened = g_engine->open(as_bytes(dynamics_musicxml(direction, "")), {.format = engrave::Format::MUSIC_XML});
        REQUIRE(opened);
        const auto saved = (*opened)->export_score({.format = engrave::Format::MUSIC_XML});
        REQUIRE(saved);
        engrave::base::XmlStreamReader reader(*saved);
        while (!reader.at_end()) reader.read_next();
        CHECK(!reader.is_error());
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MUSIC_XML});
        REQUIRE(reopened);
        REQUIRE(imported_dynamics(**reopened).size() == 1u);
        CHECK(imported_dynamics(**reopened).front()->xml_text() == literal);
    }

    // Separate containers keep independent color, enclosure, placement, and direction offset.
    using namespace engrave::score;
    const loia::StrView containers = R"(<dynamics color="#FF0000" placement="above" enclosure="circle" print-object="no"><p/></dynamics>
<dynamics color="#0000FF" placement="below" enclosure="rectangle"><f/></dynamics><dynamics/>)";
    const auto dir =
        loia::format(R"(<direction placement="below"><direction-type>{}</direction-type><offset>1</offset></direction>)", containers);
    auto sep = g_engine->open(as_bytes(dynamics_musicxml(dir, "")), {.format = engrave::Format::MUSIC_XML});
    REQUIRE(sep);
    REQUIRE((*sep)->page_count());
    const auto sep_dyns = imported_dynamics(**sep);
    REQUIRE(sep_dyns.size() == 2u);
    for (const auto *d : sep_dyns) {
        const bool piano = d->dynamic_type() == DynamicType::P;
        CHECK(d->color() == engrave::base::Color::from_string(piano ? "#FF0000" : "#0000FF"));
        CHECK(d->frame_type() == (piano ? FrameType::CIRCLE : FrameType::RECTANGLE));
        CHECK(d->tick().ticks() == Constants::division);
    }
}

TEST("Read/MusicXmlDynamicsTableSmuflAndHyphenInference") {
    using engrave::score::DynamicType;

    struct SingleCase {
        const char *tag;
        DynamicType type;
        int velocity;
        int change;
    };

    const SingleCase singles[] = {
        {"pppppp", DynamicType::PPPPPP, 1, 0},   {"p", DynamicType::P, 49, 0},
        {"mf", DynamicType::MF, 80, 0},          {"f", DynamicType::F, 96, 0},
        {"ffffff", DynamicType::FFFFFF, 127, 0}, {"fp", DynamicType::FP, 96, -47},
        {"sfz", DynamicType::SFZ, 112, -18},     {"sfpp", DynamicType::SFPP, 112, -79},
        {"n", DynamicType::N, 49, -48},
    };
    for (const auto &c : singles) {
        INFO("{}", c.tag);
        const auto dir = loia::format("<direction><direction-type><dynamics><{}/></dynamics></direction-type></direction>", c.tag);
        auto opened = g_engine->open(as_bytes(dynamics_musicxml(dir, "")), {.format = engrave::Format::MUSIC_XML});
        REQUIRE(opened);
        const auto dyns = imported_dynamics(**opened);
        REQUIRE(dyns.size() == 1u);
        CHECK(dyns.front()->dynamic_type() == c.type);
        CHECK(dyns.front()->velocity() == c.velocity);
        CHECK(dyns.front()->change_in_velocity() == c.change);
    }

    // Grouped SMuFL dynamics roundtrip through MusicXML; engine-local symbols are not exported as smufl.
    {
        const auto dir = R"(<direction><direction-type><dynamics><f/><other-dynamics smufl="dynamicSforzato"/><p/></dynamics>
</direction-type><sound dynamics="50"/></direction>)";
        auto opened = g_engine->open(as_bytes(dynamics_musicxml(dir, "")), {.format = engrave::Format::MUSIC_XML});
        REQUIRE(opened);
        const auto orig = imported_dynamics(**opened);
        REQUIRE(orig.size() == 1u);
        CHECK(orig.front()->velocity() == 45);
        const auto saved = (*opened)->export_score({.format = engrave::Format::MUSIC_XML});
        REQUIRE(saved);
        const loia::StrView xml = as_text(*saved);
        CHECK(xml.contains("smufl=\"dynamicSforzato\""));
        CHECK(xml.contains("<f/>"));
        CHECK(xml.contains("<p/>"));
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MUSIC_XML});
        REQUIRE(reopened);
        REQUIRE(imported_dynamics(**reopened).size() == 1u);
        CHECK(imported_dynamics(**reopened).front()->xml_text() == orig.front()->xml_text());
        CHECK(imported_dynamics(**reopened).front()->velocity() == 45);

        orig.front()->set_dynamic_type(DynamicType::OTHER);
        orig.front()->set_xml_text("<sym>ornamentPrallMordent</sym>");
        const auto local_saved = (*opened)->export_score({.format = engrave::Format::MUSIC_XML});
        REQUIRE(local_saved);
        const loia::StrView local_xml = as_text(*local_saved);
        CHECK(!local_xml.contains("smufl=\"ornamentPrallMordent\""));
    }

    // Hyphenated dynamic range and word inference obey infer_text_type_override.
    {
        auto seed = g_engine->open(as_bytes(dynamics_musicxml("", "")), {.format = engrave::Format::MUSIC_XML});
        REQUIRE(seed);
        auto &config = engrave::DocAccess::context(**seed).music_xml();

        struct RestoreInference {
            engrave::io::musicxml::MusicXmlConfiguration &config;
            bool previous;

            ~RestoreInference() { config.set_infer_text_type_override(previous); }
        } restore{config, config.infer_text_type()};

        config.set_infer_text_type_override(true);
        const auto xml = dynamics_musicxml(R"(<direction><direction-type><dynamics><mp/></dynamics>
<words>-</words><dynamics><f/></dynamics></direction-type></direction>)",
                                           "");
        auto opened = g_engine->open(as_bytes(xml), {.format = engrave::Format::MUSIC_XML});
        REQUIRE(opened);
        REQUIRE(imported_dynamics(**opened).size() == 1u);
        CHECK(imported_dynamics(**opened).front()->xml_text() ==
              "<sym>dynamicMezzo</sym><sym>dynamicPiano</sym><sym>dynamicCombinedSeparatorHyphen</sym><sym>dynamicForte</sym>");
    }
}

TEST("Read/TypedDynamicMusicXmlRoundTrip") {
    using namespace engrave::score;

    struct Case {
        const char *children;
        DynamicType type;
        SymId first;
    };

    const Case cases[]{
        {"<mf/>", DynamicType::MF, SymId::DYNAMIC_MEZZO},
        {"<f/><p/>", DynamicType::FP, SymId::DYNAMIC_FORTE},
        {"<ff/><pp/>", DynamicType::OTHER, SymId::DYNAMIC_FORTE},
        {"<other-dynamics smufl=\"dynamicSforzato\"/>", DynamicType::OTHER, SymId::DYNAMIC_SFORZATO},
        {"<mp/><other-dynamics smufl=\"dynamicCombinedSeparatorHyphen\"/><f/>", DynamicType::MP, SymId::DYNAMIC_MEZZO},
        {"<other-dynamics>sempre f</other-dynamics><other-dynamics smufl=\"dynamicSforzato\"/>", DynamicType::F, SymId::DYNAMIC_FORTE},
        {"<other-dynamics>sempre f &amp; dolce</other-dynamics>", DynamicType::F, SymId::DYNAMIC_FORTE},
        {"<other-dynamics>dolce &amp; calmo</other-dynamics>", DynamicType::OTHER, SymId::NO_SYM},
    };
    for (const auto &c : cases) {
        INFO("{}", c.children);
        const auto dir = loia::format("<direction><direction-type><dynamics>{}</dynamics></direction-type></direction>", c.children);
        auto opened = g_engine->open(as_bytes(dynamics_musicxml(dir, "")), {.format = engrave::Format::MUSIC_XML});
        REQUIRE(opened);
        auto items = imported_dynamics(**opened);
        REQUIRE(items.size() == 1u);
        const auto &content = items.front()->styled_text();
        CHECK(items.front()->dynamic_type() == c.type);
        SymId first = SymId::NO_SYM;
        for (const auto &run : content.runs()) {
            if (run.symbol != SymId::NO_SYM) {
                first = run.symbol;
                break;
            }
        }
        CHECK(first == c.first);
        auto saved = (*opened)->export_score({.format = engrave::Format::MUSIC_XML});
        REQUIRE(saved);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MUSIC_XML});
        REQUIRE(reopened);
        auto again = imported_dynamics(**reopened);
        REQUIRE(again.size() == 1u);
        CHECK(again.front()->dynamic_type() == c.type);
        CHECK(again.front()->styled_text() == content);
    }
}

TEST("Read/ImageReloadReleasesOldStoreReferencesBeforeArchiveWrite") {
    using namespace engrave::score;
    auto opened = g_engine->open(write470_fixture());
    REQUIRE(opened);
    auto &master = master_of(**opened);
    ImageStoreItem *first = nullptr;
    ImageStoreItem *second = nullptr;
    {
        Image image(master.first_measure());
        REQUIRE(image.load_from_data("s22-first.svg", as_bytes(R"(<svg width="31" height="17"/>)")));
        first = image.store_item();
        {
            Image copy(image);
            REQUIRE(image.load_from_data("s22-second.svg", as_bytes(R"(<svg width="37" height="19"/>)")));
            second = image.store_item();
            CHECK(first->is_used(&master));
        }
        CHECK(!first->is_used());
        REQUIRE(image.load_from_store(first->hash_name()));
        CHECK(!second->is_used());
        CHECK(image.image_size() == engrave::base::SizeF(31, 17));
        CHECK(!(image.load_from_store("missing.svg")));
    }
    CHECK(!first->is_used());
    CHECK(!second->is_used());

    const auto temp_root = engrave::fs::temp_directory_path().value_or(".");
    loia::String run_dir;
    for (int attempt = 0; attempt < 64; ++attempt) {
        const auto tick = loia::SteadyClock::now().since_epoch().as_ns();
        const auto candidate = engrave::fs::join(temp_root, loia::format("engrave_read_s22_{}_{}", tick, attempt));
        if (const auto created = engrave::fs::create_directory(candidate); created.is_ok() && *created) {
            run_dir = candidate;
            break;
        }
    }
    REQUIRE(!run_dir.empty());

    struct Cleanup {
        loia::String dir;

        ~Cleanup() {
            if (!dir.empty()) loia::ignore = engrave::fs::remove_all(dir);
        }
    } cleanup{run_dir};

    const auto file1 = engrave::fs::join(run_dir, "file1.svg");
    const auto file2 = engrave::fs::join(run_dir, "file2.svg");
    constexpr loia::StrView svg1 = R"(<svg width="41" height="23"/>)";
    constexpr loia::StrView svg2 = R"(<svg width="53" height="29"/>)";
    REQUIRE(engrave::fs::write_file_string(file1, svg1));
    REQUIRE(engrave::fs::write_file_string(file2, svg2));

    ImageStoreItem *file_first = nullptr;
    ImageStoreItem *file_second = nullptr;
    {
        Image file_image(master.first_measure());
        REQUIRE(file_image.load_from_file(file1));
        file_first = file_image.store_item();
        REQUIRE(file_image.load_from_file(file2));
        file_second = file_image.store_item();
        CHECK(!file_first->is_used());
        CHECK(file_second->is_used(&master));
        rendering::score::TLayout::layout_image(&file_image, file_image.mutldata());
        const engrave::base::RectF bbox = file_image.ldata()->bbox();
        CHECK_NEAR(bbox.width(), 53.0, 1e-9);
        CHECK(!(file_image.load_from_file(engrave::fs::join(run_dir, "missing.svg"))));
        CHECK(file_image.store_item() == file_second);
        CHECK(file_image.image_size() == engrave::base::SizeF(53, 29));
    }
    CHECK(!file_first->is_used());
    CHECK(!file_second->is_used());

    auto other = g_engine->open(write470_fixture());
    REQUIRE(other);
    CHECK(!first->is_used(&master_of(**other)));
    CHECK(!file_second->is_used(&master_of(**other)));
    const auto archive = (*other)->export_score({.format = engrave::Format::MSCZ});
    REQUIRE(archive, "{}", archive.error().message.c_str());
    CHECK(g_engine->open(*archive));
}

TEST("Read/DeleteLinkedRestsRemovesEmptySegments") {
    using namespace engrave::score;
    const auto fixture = engrave::fs::join(engrave::test::source_root(), "engrave/tests/score/parts_data/delete-linked-rests.mscx");
    for (bool from_part : {false, true}) {
        INFO("{}", from_part);
        auto opened = g_engine->open(fixture);
        REQUIRE(opened, "{}", opened.error().message.c_str());
        auto &master = master_of(**opened);
        const auto outline = (*opened)->outline();
        REQUIRE(outline);
        REQUIRE((*opened)->edit(
            {loia::Vec<engrave::Op>::of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(outline->parts.front().id)})}));
        const auto check = [](MasterScore &score, loia::usize expected) {
            REQUIRE(score.excerpts().size() == 1u);
            for (auto *part : {static_cast<Score *>(&score), score.excerpts().front()->excerpt_score()}) {
                loia::usize count = 0;
                for (auto *segment = part->first_measure()->first(SegmentType::CHORD_REST); segment;
                     segment = segment->next(SegmentType::CHORD_REST)) {
                    CHECK(!segment->empty());
                    auto *item = segment->element(0);
                    REQUIRE(item != nullptr);
                    REQUIRE(item->is_rest());
                    CHECK(to_rest(item)->ticks() == (expected == 1 ? Fraction(1, 1) : Fraction(1, 4)));
                    ++count;
                }
                CHECK(count == expected);
            }
        };
        check(master, 4);
        auto *part = master.excerpts().front()->excerpt_score();
        auto *owner = from_part ? part : &master;
        auto *first = owner->first_measure()->first(SegmentType::CHORD_REST)->element(0);
        REQUIRE((*opened)->edit(
            {loia::Vec<engrave::Op>::of(engrave::SetDuration{engrave::from_engine(first->eid()), engrave::Fraction{1, 1}})}));
        check(master, 1);
        const auto saved = (*opened)->export_score({.format = engrave::Format::MSCX});
        REQUIRE(saved);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        REQUIRE(reopened);
        check(master_of(**reopened), 1);
    }
}

TEST("Read/PublicStemSlashEditReachesTheRenderedGraceBeam") {
    using namespace engrave::score;
    auto xml = legacy_segment_fixture("");
    insert_before(xml, "<Chord>", R"(<Chord><eid>D_D</eid><acciaccatura/><durationType>eighth</durationType>
<Note><pitch>65</pitch><tpc>13</tpc></Note></Chord>
<Chord><eid>E_E</eid><acciaccatura/><durationType>eighth</durationType>
<Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>)");
    auto opened = g_engine->open(as_bytes(xml));
    REQUIRE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *main = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    REQUIRE(!main->grace_notes().empty());
    REQUIRE(document.page_count());
    auto *first = main->grace_notes().front();
    REQUIRE(first->beam() != nullptr);
    CHECK(first->authored_beam() == nullptr);
    const auto edited = document.edit({loia::Vec<engrave::Op>::of(
        engrave::SetProperty{engrave::from_engine(main->eid()), "color", engrave::Color{20, 40, 60}},
        engrave::SetProperty{engrave::from_engine(main->grace_notes().back()->eid()), "showStemSlash", false})});
    REQUIRE(edited, "{}", edited.error().message.c_str());
    for (auto *grace : main->grace_notes()) CHECK(!grace->show_stem_slash());
    const auto saved = document.export_score({.format = engrave::Format::MSCX});
    REQUIRE(saved);
    auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
    REQUIRE(reopened);
    auto *restored = to_chord(master_of(**reopened).first_measure()->first(SegmentType::CHORD_REST)->element(0));
    for (auto *grace : restored->grace_notes()) CHECK(!grace->show_stem_slash());
}

TEST("Read/AuthoredChildOverridesSurviveLayoutDiscardAndReopen") {
    using namespace engrave::score;
    auto xml = legacy_segment_fixture(R"(<HairPin><eid>F_F</eid><track>0</track><subtype>0</subtype>
<startTick>0/1</startTick><ticks>1/1</ticks><track2>0</track2>
<Segment no="0"><offset x="0.25" y="0.5"/><off2 x="-0.25" y="0"/></Segment></HairPin>)");
    insert_before(xml, "<Note>", R"(<Stem><eid>D_D</eid><userLen>1.25</userLen><offset x="0.25" y="-0.5"/></Stem>)");

    auto opened = g_engine->open(as_bytes(xml));
    REQUIRE(opened, "{}", opened.error().message.c_str());
    auto &document = **opened;
    auto &master = master_of(document);
    auto *line = to_s_line(master.spanner_map().map().begin()->second);
    auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    const AuthoredChildKey seg_key{AuthoredChildRole::SPANNER_SEGMENT};

    REQUIRE(document.render({.format = engrave::RenderFormat::SVG}));
    REQUIRE(line->front_value_line_segment() != nullptr);
    CHECK(line->front_value_line_segment()->offset / master.style().spatium() == PointF(0.25, 0.5));
    REQUIRE(chord->stem() != nullptr);
    CHECK(chord->stem()->offset / master.style().spatium() == PointF(0.25, -0.5));

    engrave::DocAccess::impl(document).discard_layout_output(master);
    CHECK(line->segments_empty());
    REQUIRE(set_child_override(*line, seg_key, Pid::OFFSET2, PointF(1.5, 0.0) * master.style().spatium(), PropertyFlags::NOSTYLE));

    const auto saved = document.export_score({.format = engrave::Format::MSCX, .native_version = "5.00"});
    REQUIRE(saved, "{}", saved.error().message.c_str());
    auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
    REQUIRE(reopened, "{}", reopened.error().message.c_str());
    REQUIRE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
    auto &copy = master_of(**reopened);
    auto *restored_line = to_s_line(copy.spanner_map().map().begin()->second);
    REQUIRE(restored_line->front_value_line_segment() != nullptr);
    CHECK(restored_line->front_value_line_segment()->offset / copy.style().spatium() == PointF(0.25, 0.5));
    CHECK(restored_line->front_value_line_segment()->offset2 / copy.style().spatium() == PointF(1.5, 0.0));
    auto *restored_chord = to_chord(copy.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    CHECK_NEAR(restored_chord->stem_user_length().val(), 1.25, 1e-9);
    REQUIRE(restored_chord->stem() != nullptr);
    CHECK(restored_chord->stem()->offset / copy.style().spatium() == PointF(0.25, -0.5));
}

TEST("Read/MusicXmlPassesHaveIndependentCursorsOnOneDocument") {
    engrave::base::XmlStreamReader parsed("<score-partwise><part-list/><part/></score-partwise>");
    REQUIRE(parsed.read_next_start_element());
    const auto root_name = parsed.name();
    REQUIRE(parsed.read_next_start_element());
    engrave::base::XmlStreamReader first, second;
    first.share_document(parsed);
    second.share_document(first);
    REQUIRE(first.read_next_start_element());
    REQUIRE(second.read_next_start_element());
    CHECK(first.name().data() == root_name.data());
    CHECK(second.name().data() == root_name.data());
    parsed.set_data("<replacement/>");
    first.raise_error("first pass");
    CHECK(!second.is_error());
    REQUIRE(second.read_next_start_element());
    CHECK(second.name() == "part-list");
    second.skip_current_element();
    REQUIRE(second.read_next_start_element());
    CHECK(second.name() == "part");
}

TEST("Read/MusicXmlSlurStopsPrecedeStartsAtSharedChord") {
    constexpr loia::StrView xml = R"(<score-partwise version="4.0">
<part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list>
<part id="P1"><measure number="1"><attributes><divisions>1</divisions></attributes>
<note><pitch><step>C</step><octave>4</octave></pitch><duration>1</duration><type>quarter</type><notations><slur type="start" number="1"/></notations></note>
<note><pitch><step>D</step><octave>4</octave></pitch><duration>1</duration><type>quarter</type><notations><slur type="stop" number="1"/><slur type="start" number="2"/></notations></note>
<note><pitch><step>E</step><octave>4</octave></pitch><duration>1</duration><type>quarter</type><notations><slur type="stop" number="2"/></notations></note>
</measure></part></score-partwise>)";
    auto opened = g_engine->open(as_bytes(xml), {.format = engrave::Format::MUSIC_XML});
    REQUIRE(opened);
    const auto bytes = (*opened)->export_score({.format = engrave::Format::MUSIC_XML});
    REQUIRE(bytes);
    engrave::base::XmlStreamReader reader(*bytes);
    loia::Vec<loia::String> marks;
    int note = 0;
    while (reader.read_next() != engrave::base::XmlStreamReader::INVALID) {
        if (!reader.is_start_element()) continue;
        if (reader.name() == "note") ++note;
        if (reader.name() == "slur") marks.push_back(loia::format("{} {} {}", note, reader.attribute("type"), reader.attribute("number")));
    }
    CHECK(marks == loia::Vec<loia::String>::of("1 start 1", "2 stop 1", "2 start 1", "3 stop 1"));
}

TEST("Read/MusicXmlRedundantHiddenVoltaPublishesSpannerMap") {
    constexpr loia::StrView xml_vis_then_hidden = R"(<score-partwise version="4.0">
<part-list>
  <score-part id="P1"><part-name>Flute</part-name></score-part>
  <score-part id="P2"><part-name>Oboe</part-name></score-part>
</part-list>
<part id="P1"><measure number="1">
  <barline location="left"><ending number="1" type="start"/></barline>
  <attributes><divisions>1</divisions><time><beats>4</beats><beat-type>4</beat-type></time></attributes>
  <note><rest measure="yes"/><duration>4</duration></note>
  <barline location="right"><ending number="1" type="stop"/></barline>
</measure></part>
<part id="P2"><measure number="1">
  <barline location="left"><ending number="1" type="start" print-object="no"/></barline>
  <attributes><divisions>1</divisions><time><beats>4</beats><beat-type>4</beat-type></time></attributes>
  <note><rest measure="yes"/><duration>4</duration></note>
  <barline location="right"><ending number="1" type="stop" print-object="no"/></barline>
</measure></part>
</score-partwise>)";

    constexpr loia::StrView xml_hidden_then_vis = R"(<score-partwise version="4.0">
<part-list>
  <score-part id="P1"><part-name>Flute</part-name></score-part>
  <score-part id="P2"><part-name>Oboe</part-name></score-part>
</part-list>
<part id="P1"><measure number="1">
  <barline location="left"><ending number="1" type="start" print-object="no"/></barline>
  <attributes><divisions>1</divisions><time><beats>4</beats><beat-type>4</beat-type></time></attributes>
  <note><rest measure="yes"/><duration>4</duration></note>
  <barline location="right"><ending number="1" type="stop" print-object="no"/></barline>
</measure></part>
<part id="P2"><measure number="1">
  <barline location="left"><ending number="1" type="start"/></barline>
  <attributes><divisions>1</divisions><time><beats>4</beats><beat-type>4</beat-type></time></attributes>
  <note><rest measure="yes"/><duration>4</duration></note>
  <barline location="right"><ending number="1" type="stop"/></barline>
</measure></part>
</score-partwise>)";

    for (const auto xml : {xml_vis_then_hidden, xml_hidden_then_vis}) {
        auto opened = g_engine->open(as_bytes(xml), {.format = engrave::Format::MUSIC_XML});
        REQUIRE(opened);
        auto &master = master_of(**opened);
        loia::usize volta_count = 0;
        for (const auto &[_, spanner] : master.spanner()) {
            if (spanner && spanner->is_volta()) {
                ++volta_count;
                CHECK(spanner->visible());
            }
        }
        CHECK(volta_count == 1u);
    }
}

TEST("Read/Wave4ADynamicClassificationAndFragmentNewlines") {
    using namespace engrave::score;

    // 1. Paired angle-bracket tags spanning newlines remain protected literal text.
    {
        const auto dir =
            R"(<direction><direction-type><dynamics><other-dynamics>&lt;sym&gt;&#10;f&#10;&lt;/sym&gt;</other-dynamics></dynamics></direction-type></direction>)";
        auto opened = g_engine->open(as_bytes(dynamics_musicxml(dir, "")), {.format = engrave::Format::MUSIC_XML});
        REQUIRE(opened);
        const auto dyns = imported_dynamics(**opened);
        REQUIRE(dyns.size() == 1u);
        CHECK(dyns.front()->dynamic_type() == DynamicType::OTHER);
        CHECK(dyns.front()->plain_text() == "<sym>\nf\n</sym>");
    }

    // 3. Compound dynamic with repeated <f/> before a named SMuFL glyph preserves the second <f/> glyph on round-trip.
    {
        const auto dir =
            R"(<direction><direction-type><dynamics><f/><other-dynamics> molto </other-dynamics><f/><other-dynamics smufl="dynamicSforzato"/></dynamics></direction-type></direction>)";
        auto opened = g_engine->open(as_bytes(dynamics_musicxml(dir, "")), {.format = engrave::Format::MUSIC_XML});
        REQUIRE(opened);
        const auto orig = imported_dynamics(**opened);
        REQUIRE(orig.size() == 1u);
        const auto exported = (*opened)->export_score({.format = engrave::Format::MUSIC_XML});
        REQUIRE(exported);
        auto reopened = g_engine->open(*exported, {.format = engrave::Format::MUSIC_XML});
        REQUIRE(reopened);
        const auto round = imported_dynamics(**reopened);
        REQUIRE(round.size() == 1u);
        CHECK(round.front()->dynamic_type() == orig.front()->dynamic_type());
        CHECK(round.front()->xml_text() == orig.front()->xml_text());
    }

    // 4. Multi-fragment colored line appends a single newline at end of block, not after each fragment.
    {
        auto opened = g_engine->open(write470_fixture());
        REQUIRE(opened);
        auto &master = master_of(**opened);
        DeletePtr<StaffText> text(Factory::create_staff_text(master.dummy()));
        text->set_xml_text(R"(A<font color="#FF0000"/>B
C)");
        const auto frags = text->fragment_list();
        loia::String joined;
        for (const auto &f : frags) joined += f.text;
        CHECK(joined == "AB\nC");
    }
}
