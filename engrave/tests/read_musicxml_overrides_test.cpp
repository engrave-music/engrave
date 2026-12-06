#include "read_test_fixture.h"

using namespace read_test;

TEST(Read, MusicXmlTupletRepairAndDynamicsVelocityBounds) {
    // A leading omitted rest must stay part of the triplet so following notes keep their ticks.
    constexpr std::string_view tuplet_fixture = R"mscx(<?xml version="1.0" encoding="UTF-8"?>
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
        std::string xml(tuplet_fixture);
        xml.replace(xml.find("5.00"), 4, version);
        auto document = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(document) << document.error().message.c_str();
        const Row expected_rows[] = {note_row(320, 0, 0, 74), note_row(640, 0, 0, 72), note_row(960, 0, 0, 72), note_row(1280, 0, 0, 69),
                                     note_row(1600, 0, 0, 67)};
        const auto expected = loia::BTreeMultiSet<Row>::from_span(expected_rows);
        engrave::Query query;
        query.types = loia::Vec<loia::String>::of("Note");
        query.props = loia::Vec<loia::String>::of("pitch");
        const auto notes = (*document)->query(query);
        ASSERT_TRUE(notes);
        loia::BTreeMultiSet<Row> actual;
        query_rows(notes->elements, actual);
        EXPECT_EQ(actual, expected);
        query.types = loia::Vec<loia::String>::of("Rest");
        const auto rests = (*document)->query(query);
        ASSERT_TRUE(rests);
        ASSERT_EQ(rests->elements.size(), 1u);
        EXPECT_EQ(ticks_of(rests->elements.front().tick), 0);
        EXPECT_EQ(ticks_of(rests->elements.front().duration), 320);
        if (version == "5.00") {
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

    // MusicXML dynamics attributes must clamp/reject extreme, fractional, and non-numeric values before conversion.
    struct VelocityCase {
        const char *value;
        int direction;
        int note;
        bool roundtrip;
    };

    const std::string canceled = "0." + std::string(1000, '0') + "5e1001";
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
        SCOPED_TRACE(c.value);
        const auto direction = to_std_string(loia::format(
            R"(<direction><direction-type><dynamics><f/></dynamics></direction-type><sound dynamics="{}"/></direction>)", c.value));
        auto opened = g_engine->open(as_bytes(dynamics_musicxml(direction, "", to_std_string(loia::format("dynamics=\"{}\"", c.value)))),
                                     {.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(opened);
        const auto check = [&](engrave::Document &doc) {
            const auto dynamics = imported_dynamics(doc);
            ASSERT_EQ(dynamics.size(), 1u);
            EXPECT_EQ(dynamics.front()->get_property(mu::engraving::Pid::VELOCITY).to_int(), c.direction);
            const auto notes = doc.query({.types = loia::Vec<loia::String>::of("Note")});
            ASSERT_TRUE(notes);
            ASSERT_EQ(notes->elements.size(), 1u);
            const auto note = engrave::resolve(master_of(doc), notes->elements.front().id);
            ASSERT_TRUE(note);
            EXPECT_EQ(static_cast<mu::engraving::Note *>(note->object)->user_velocity(), c.note);
        };
        check(**opened);
        if (c.roundtrip) {
            auto reopened = dynamics_native_roundtrip(**opened, "", engrave::Format::MSCX);
            ASSERT_TRUE(reopened);
            check(**reopened);
        }
    }

    const std::string long_number(100000, '9');
    const auto huge_dir = to_std_string(loia::format(
        R"(<direction><direction-type><dynamics><f/></dynamics></direction-type><sound dynamics="{}"/></direction>)", long_number));
    auto large = g_engine->open(as_bytes(dynamics_musicxml(huge_dir, "")), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(large);
    ASSERT_EQ(imported_dynamics(**large).size(), 1u);
    EXPECT_EQ(imported_dynamics(**large).front()->velocity(), 127);
}

TEST(Read, MusicXmlDynamicsContainersAndLiteralSafety) {
    using mu::engraving::DynamicType;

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
            SCOPED_TRACE(loia::format("notation={}, {}", notation, c.children).c_str());
            const auto container = to_std_string(loia::format("<dynamics>{}</dynamics>", c.children));
            const auto direction = to_std_string(loia::format("<direction><direction-type>{}</direction-type></direction>", container));
            auto opened = g_engine->open(as_bytes(dynamics_musicxml(notation ? "" : direction, notation ? container : "")),
                                         {.format = engrave::Format::MUSIC_XML});
            ASSERT_TRUE(opened);
            const auto check = [&](engrave::Document &doc) {
                const auto dynamics = imported_dynamics(doc);
                ASSERT_EQ(dynamics.size(), 1u);
                EXPECT_EQ(dynamics.front()->xml_text(), c.xml);
                EXPECT_EQ(dynamics.front()->dynamic_type(), c.type);
                if (c.type == DynamicType::OTHER) EXPECT_EQ(dynamics.front()->velocity(), -1);
                EXPECT_TRUE(dynamics.front()->visible());
            };
            check(**opened);
            if (!notation && c.check_roundtrip) {
                auto reopened = dynamics_native_roundtrip(**opened, c.type == DynamicType::OTHER ? c.xml : "", engrave::Format::MSCX);
                ASSERT_TRUE(reopened);
                check(**reopened);
            }
        }
    }

    // Exported MusicXML with literal XML metacharacters must remain well-formed and reimport identically.
    for (const std::string literal : {"A &amp; B &lt; C", "&lt;sym&gt;f&lt;/sym&gt;"}) {
        const auto direction = to_std_string(loia::format(
            "<direction><direction-type><dynamics><other-dynamics>{}</other-dynamics></dynamics></direction-type></direction>", literal));
        auto opened = g_engine->open(as_bytes(dynamics_musicxml(direction, "")), {.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(opened);
        const auto saved = (*opened)->export_score({.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(saved);
        muse::XmlStreamReader reader(*saved);
        while (!reader.at_end()) reader.read_next();
        EXPECT_FALSE(reader.is_error());
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(reopened);
        ASSERT_EQ(imported_dynamics(**reopened).size(), 1u);
        EXPECT_EQ(to_std_string(imported_dynamics(**reopened).front()->xml_text()), literal);
    }

    // Separate containers keep independent color, enclosure, placement, and direction offset.
    using namespace mu::engraving;
    const std::string containers = R"(<dynamics color="#FF0000" placement="above" enclosure="circle" print-object="no"><p/></dynamics>
<dynamics color="#0000FF" placement="below" enclosure="rectangle"><f/></dynamics><dynamics/>)";
    const auto dir = to_std_string(
        loia::format(R"(<direction placement="below"><direction-type>{}</direction-type><offset>1</offset></direction>)", containers));
    auto sep = g_engine->open(as_bytes(dynamics_musicxml(dir, "")), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(sep);
    ASSERT_TRUE((*sep)->page_count());
    const auto sep_dyns = imported_dynamics(**sep);
    ASSERT_EQ(sep_dyns.size(), 2u);
    for (const auto *d : sep_dyns) {
        const bool piano = d->dynamic_type() == DynamicType::P;
        EXPECT_EQ(d->color(), muse::Color::from_string(piano ? "#FF0000" : "#0000FF"));
        EXPECT_EQ(d->frame_type(), piano ? FrameType::CIRCLE : FrameType::RECTANGLE);
        EXPECT_EQ(d->tick().ticks(), Constants::division);
    }
}

TEST(Read, MusicXmlDynamicsTableSmuflAndHyphenInference) {
    using mu::engraving::DynamicType;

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
        SCOPED_TRACE(c.tag);
        const auto dir =
            to_std_string(loia::format("<direction><direction-type><dynamics><{}/></dynamics></direction-type></direction>", c.tag));
        auto opened = g_engine->open(as_bytes(dynamics_musicxml(dir, "")), {.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(opened);
        const auto dyns = imported_dynamics(**opened);
        ASSERT_EQ(dyns.size(), 1u);
        EXPECT_EQ(dyns.front()->dynamic_type(), c.type);
        EXPECT_EQ(dyns.front()->velocity(), c.velocity);
        EXPECT_EQ(dyns.front()->change_in_velocity(), c.change);
    }

    // Grouped SMuFL dynamics roundtrip through MusicXML; engine-local symbols are not exported as smufl.
    {
        const auto dir = R"(<direction><direction-type><dynamics><f/><other-dynamics smufl="dynamicSforzato"/><p/></dynamics>
</direction-type><sound dynamics="50"/></direction>)";
        auto opened = g_engine->open(as_bytes(dynamics_musicxml(dir, "")), {.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(opened);
        const auto orig = imported_dynamics(**opened);
        ASSERT_EQ(orig.size(), 1u);
        EXPECT_EQ(orig.front()->velocity(), 45);
        const auto saved = (*opened)->export_score({.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(saved);
        const std::string xml(reinterpret_cast<const char *>(saved->data()), saved->size());
        EXPECT_NE(xml.find("smufl=\"dynamicSforzato\""), std::string::npos);
        EXPECT_NE(xml.find("<f/>"), std::string::npos);
        EXPECT_NE(xml.find("<p/>"), std::string::npos);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(reopened);
        ASSERT_EQ(imported_dynamics(**reopened).size(), 1u);
        EXPECT_EQ(imported_dynamics(**reopened).front()->xml_text(), orig.front()->xml_text());
        EXPECT_EQ(imported_dynamics(**reopened).front()->velocity(), 45);

        orig.front()->set_dynamic_type(DynamicType::OTHER);
        orig.front()->set_xml_text("<sym>ornamentPrallMordent</sym>");
        const auto local_saved = (*opened)->export_score({.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(local_saved);
        const std::string local_xml(reinterpret_cast<const char *>(local_saved->data()), local_saved->size());
        EXPECT_EQ(local_xml.find("smufl=\"ornamentPrallMordent\""), std::string::npos);
    }

    // Hyphenated dynamic range and word inference obey infer_text_type_override.
    {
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
        ASSERT_EQ(imported_dynamics(**opened).size(), 1u);
        EXPECT_EQ(imported_dynamics(**opened).front()->xml_text(),
                  "<sym>dynamicMezzo</sym><sym>dynamicPiano</sym><sym>dynamicCombinedSeparatorHyphen</sym><sym>dynamicForte</sym>");
    }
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
        ASSERT_TRUE(image.load_from_store(first->hash_name()));
        EXPECT_FALSE(second->is_used());
        EXPECT_EQ(image.image_size(), muse::SizeF(31, 17));
        EXPECT_FALSE(image.load_from_store("missing.svg"));
    }
    EXPECT_FALSE(first->is_used());
    EXPECT_FALSE(second->is_used());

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
    ASSERT_FALSE(run_dir.empty());

    struct Cleanup {
        loia::String dir;

        ~Cleanup() {
            if (!dir.empty()) loia::ignore = engrave::fs::remove_all(dir);
        }
    } cleanup{run_dir};

    const auto file1 = engrave::fs::join(run_dir, "file1.svg");
    const auto file2 = engrave::fs::join(run_dir, "file2.svg");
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
        ASSERT_TRUE(file_image.load_from_file(file2));
        file_second = file_image.store_item();
        EXPECT_FALSE(file_first->is_used());
        EXPECT_TRUE(file_second->is_used(&master));
        rendering::score::TLayout::layout_image(&file_image, file_image.mutldata());
        const muse::RectF bbox = file_image.ldata()->bbox();
        EXPECT_NEAR(bbox.width(), 53.0, 1e-9);
        EXPECT_FALSE(file_image.load_from_file(engrave::fs::join(run_dir, "missing.svg")));
        EXPECT_EQ(file_image.store_item(), file_second);
        EXPECT_EQ(file_image.image_size(), muse::SizeF(53, 29));
    }
    EXPECT_FALSE(file_first->is_used());
    EXPECT_FALSE(file_second->is_used());

    auto other = g_engine->open(write470_fixture());
    ASSERT_TRUE(other);
    EXPECT_FALSE(first->is_used(&master_of(**other)));
    EXPECT_FALSE(file_second->is_used(&master_of(**other)));
    const auto archive = (*other)->export_score({.format = engrave::Format::MSCZ});
    ASSERT_TRUE(archive) << archive.error().message.c_str();
    EXPECT_TRUE(g_engine->open(*archive));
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
        auto *owner = from_part ? part : &master;
        auto *first = owner->first_measure()->first(SegmentType::CHORD_REST)->element(0);
        ASSERT_TRUE((*opened)->edit(
            {loia::Vec<engrave::Op>::of(engrave::SetDuration{engrave::from_engine(first->eid()), engrave::Fraction{1, 1}})}));
        check(master, 1);
        const auto saved = (*opened)->export_score({.format = engrave::Format::MSCX});
        ASSERT_TRUE(saved);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        ASSERT_TRUE(reopened);
        check(master_of(**reopened), 1);
    }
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

TEST(Read, AuthoredChildOverridesSurviveLayoutDiscardAndReopen) {
    using namespace mu::engraving;
    auto xml = legacy_segment_fixture(R"(<HairPin><eid>F_F</eid><track>0</track><subtype>0</subtype>
<startTick>0/1</startTick><ticks>1/1</ticks><track2>0</track2>
<Segment no="0"><offset x="0.25" y="0.5"/><off2 x="-0.25" y="0"/></Segment></HairPin>)");
    xml.insert(xml.find("<Note>"), R"(<Stem><eid>D_D</eid><userLen>1.25</userLen><offset x="0.25" y="-0.5"/></Stem>)");

    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    auto *line = to_s_line(master.spanner_map().map().begin()->second);
    auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    const AuthoredChildKey seg_key{AuthoredChildRole::SPANNER_SEGMENT};

    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    ASSERT_NE(line->front_value_line_segment(), nullptr);
    EXPECT_EQ(line->front_value_line_segment()->offset / master.style().spatium(), PointF(0.25, 0.5));
    ASSERT_NE(chord->stem(), nullptr);
    EXPECT_EQ(chord->stem()->offset / master.style().spatium(), PointF(0.25, -0.5));

    engrave::DocumentAccess::impl(document).discard_layout_output(master);
    EXPECT_TRUE(line->segments_empty());
    ASSERT_TRUE(set_child_override(*line, seg_key, Pid::OFFSET2, PointF(1.5, 0.0) * master.style().spatium(), PropertyFlags::NOSTYLE));

    const auto saved = document.export_score({.format = engrave::Format::MSCX, .native_version = "5.00"});
    ASSERT_TRUE(saved) << saved.error().message.c_str();
    auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
    ASSERT_TRUE(reopened) << reopened.error().message.c_str();
    ASSERT_TRUE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
    auto &copy = master_of(**reopened);
    auto *restored_line = to_s_line(copy.spanner_map().map().begin()->second);
    ASSERT_NE(restored_line->front_value_line_segment(), nullptr);
    EXPECT_EQ(restored_line->front_value_line_segment()->offset / copy.style().spatium(), PointF(0.25, 0.5));
    EXPECT_EQ(restored_line->front_value_line_segment()->offset2 / copy.style().spatium(), PointF(1.5, 0.0));
    auto *restored_chord = to_chord(copy.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    EXPECT_DOUBLE_EQ(restored_chord->stem_user_length().val(), 1.25);
    ASSERT_NE(restored_chord->stem(), nullptr);
    EXPECT_EQ(restored_chord->stem()->offset / copy.style().spatium(), PointF(0.25, -0.5));
}
