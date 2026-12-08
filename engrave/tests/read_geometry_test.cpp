#include <cmath>

#include "engraving/dom/chordline.h"
#include "engraving/dom/fret.h"
#include "engraving/dom/harppedaldiagram.h"
#include "read_test_fixture.h"

using namespace read_test;

TEST(Read, PublicLinkedTremoloResetPropagatesFromMasterAndUnlinksFromPart) {
    using namespace mu::engraving;
    const auto fixture = engrave::fs::join(
        ENGRAVE_TEST_SOURCE_ROOT, "src/engraving/tests/playback/playbackeventsrenderer_data/two_chords_tremolo/two_chords_tremolo.mscx");
    const auto find_tremolo = [](Score &score) {
        TremoloTwoChord *result = nullptr;
        score.scan_elements([&](EngravingItem *item) {
            if (item->type() == ElementType::TREMOLO_TWOCHORD) result = static_cast<TremoloTwoChord *>(item);
        });
        return result;
    };
    for (const bool from_part : {false, true}) {
        auto opened = g_engine->open(fixture);
        ASSERT_TRUE(opened);
        auto &master = master_of(**opened);
        const auto outline = (*opened)->outline();
        ASSERT_TRUE(outline);
        ASSERT_TRUE((*opened)->edit(
            {loia::Vec<engrave::Op>::of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(outline->parts.front().id)})}));
        auto *source = find_tremolo(master);
        auto *part = find_tremolo(*master.excerpts().front()->excerpt_score());
        ASSERT_NE(source, nullptr);
        ASSERT_NE(part, nullptr);
        ASSERT_TRUE((*opened)->edit({loia::Vec<engrave::Op>::of(
            engrave::SetProperty{engrave::from_engine(source->eid()), "BEAM_POS", engrave::Point{5.25, 6.75}})}));
        EXPECT_EQ(part->beam_pos(), muse::PairF(5.25, 6.75));
        ASSERT_TRUE(part->is_position_linked_to_master());
        auto *target = from_part ? part : source;
        ASSERT_TRUE((*opened)->edit({loia::Vec<engrave::Op>::of(engrave::ResetProperty{engrave::from_engine(target->eid()), "BEAM_POS"})}));
        EXPECT_EQ(source->beam_pos(), from_part ? muse::PairF(5.25, 6.75) : muse::PairF(0.0, 0.0));
        EXPECT_EQ(part->beam_pos(), muse::PairF(0.0, 0.0));
        EXPECT_EQ(part->is_position_linked_to_master(), !from_part);
        EXPECT_EQ(target->authored_overrides.find({AuthoredChildRole::BEAM_FRAGMENT, 0, uint8_t(target->direction_idx())}, Pid::BEAM_POS),
                  nullptr);
        ASSERT_TRUE((*opened)->edit({loia::Vec<engrave::Op>::of(
            engrave::SetProperty{engrave::from_engine(source->eid()), "BEAM_POS", engrave::Point{-1.25, -2.5}})}));
        auto saved = (*opened)->export_score({.format = engrave::Format::MSCX});
        ASSERT_TRUE(saved);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        ASSERT_TRUE(reopened);
        auto &copy = master_of(**reopened);
        auto *restored_source = find_tremolo(copy);
        auto *restored_part = find_tremolo(*copy.excerpts().front()->excerpt_score());
        ASSERT_NE(restored_source, nullptr);
        ASSERT_NE(restored_part, nullptr);
        EXPECT_EQ(restored_source->beam_pos(), muse::PairF(-1.25, -2.5));
        EXPECT_EQ(restored_part->beam_pos(), from_part ? muse::PairF(0.0, 0.0) : muse::PairF(-1.25, -2.5));
        EXPECT_EQ(restored_part->is_position_linked_to_master(), !from_part);
    }
}

TEST(Read, ChordLineOffsetsPathsAndMalformedInputs) {
    using namespace mu::engraving;
    const auto fixture = chordline_offset_fixture();
    const std::array<muse::PointF, 4> expected_offsets = {muse::PointF(0.25, -0.5), muse::PointF(0.5, 0.25), muse::PointF(-0.25, 0.75),
                                                          muse::PointF(1.0, 0.5)};
    const std::array<muse::PointF, 4> defaults = {muse::PointF(), muse::PointF(0.6, 0.0), muse::PointF(1.2, 0.5), muse::PointF(1.2, 1.0)};

    for (const bool mm_units : {false, true}) {
        auto xml = fixture;
        if (mm_units) xml.insert(xml.find("</ChordLine>"), "<sizeIsSpatiumDependent>0</sizeIsSpatiumDependent>");
        auto doc = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(doc) << doc.error().message.c_str();
        ASSERT_TRUE((*doc)->page_count());
        auto &master = master_of(**doc);
        auto lines = offset_test_lines(master);
        ASSERT_EQ(lines.size(), 1u);
        auto *line = lines[0];
        EXPECT_TRUE(line->has_source_offsets());
        EXPECT_EQ(line->offset_is_spatium_dependent(), !mm_units);
        const double unit = mm_units ? dpmm : master.style().spatium();
        const double sp = line->spatium();
        ASSERT_EQ(line->ldata()->path.element_count(), 4u);
        for (size_t i = 0; i < 4; ++i) {
            EXPECT_NEAR(line->source_offsets()[i].x(), expected_offsets[i].x() * unit, 1e-6);
            EXPECT_NEAR(line->source_offsets()[i].y(), expected_offsets[i].y() * unit, 1e-6);
            EXPECT_NEAR(line->ldata()->path.element_at(i).x, defaults[i].x() * sp + expected_offsets[i].x() * unit, 1e-6);
            EXPECT_NEAR(line->ldata()->path.element_at(i).y, defaults[i].y() * sp + expected_offsets[i].y() * unit, 1e-6);
        }
        auto saved = (*doc)->export_score({.format = engrave::Format::MSCX, .native_version = "5.00"});
        ASSERT_TRUE(saved);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        ASSERT_TRUE(reopened);
        auto again = offset_test_lines(master_of(**reopened));
        ASSERT_EQ(again.size(), 1u);
        EXPECT_EQ(again[0]->offset_is_spatium_dependent(), !mm_units);
        for (size_t i = 0; i < 4; ++i) EXPECT_NEAR(again[0]->source_offsets()[i].x(), line->source_offsets()[i].x(), 1e-6);
    }

    const auto it = std::ranges::find_if(g_corpus, [](const auto &p) { return engrave::fs::filename(p) == "chordline_path.mscx"; });
    ASSERT_NE(it, g_corpus.end()) << "actual golden fixture must be supplied with --corpus";
    auto golden = open_path(*it);
    ASSERT_TRUE(golden);
    auto golden_lines = offset_test_lines(master_of(**golden));
    auto edited = std::ranges::find_if(golden_lines, [](const auto *l) { return l->modified(); });
    ASSERT_NE(edited, golden_lines.end());
    EXPECT_FALSE((*edited)->has_source_offsets());
    const auto path = (*edited)->ldata()->path;
    ASSERT_EQ(path.element_count(), 3u);
    auto saved = (*golden)->export_score({.format = engrave::Format::MSCX, .native_version = "5.00"});
    ASSERT_TRUE(saved);
    auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
    ASSERT_TRUE(reopened);
    auto again = offset_test_lines(master_of(**reopened));
    auto found = std::ranges::find_if(again, [](const auto *l) { return l->modified(); });
    ASSERT_NE(found, again.end());
    ASSERT_EQ((*found)->ldata()->path.element_count(), path.element_count());
    EXPECT_NEAR((*found)->ldata()->path.element_at(2).x, path.element_at(2).x, 1e-6);

    const auto begin = fixture.find("<o1");
    const auto end = fixture.find("<subtype>", begin);
    for (const std::string bad : {"<o1 x=\"nan\"/>", "<o1/><o1/>", "<Path/><o1/>", "<o1/><Path/>"}) {
        SCOPED_TRACE(bad);
        auto xml = fixture;
        xml.replace(begin, end - begin, bad);
        auto rejected = g_engine->open(as_bytes(xml));
        EXPECT_FALSE(rejected);
    }
}

TEST(Read, ParenthesisAndStemOverridesSurviveLayoutAndReopen) {
    using namespace mu::engraving;
    auto xml = chordline_offset_fixture();
    const auto cl_begin = xml.find("<ChordLine>");
    xml.erase(cl_begin, xml.find("</ChordLine>", cl_begin) + 12 - cl_begin);
    xml.replace(xml.find("<durationType>whole</durationType>"), 34, "<durationType>quarter</durationType>");
    xml.insert(xml.find("<durationType>"), "<Stem><userLen>2.5</userLen></Stem>");
    xml.insert(xml.find("<Note>") + 6, "<eid>C_C</eid><parentheses>both</parentheses>");
    xml.insert(xml.find("</Note>") + 7, "<NoteParenGroup><Parenthesis><eid>D_D</eid><offset x=\"0.25\" y=\"-0.5\"/></Parenthesis>"
                                        "<Parenthesis><horizontalDirection>right</horizontalDirection><eid>E_E</eid></Parenthesis>"
                                        "<Notes><NoteEID>C_C</NoteEID></Notes></NoteParenGroup>");

    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &master = master_of(**opened);
    auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    ASSERT_EQ(chord->note_parentheses().size(), 1u);
    EXPECT_DOUBLE_EQ(chord->stem_user_length().val(), 2.5);
    ASSERT_TRUE((*opened)->page_count());
    ASSERT_FALSE(chord->layout_parentheses().empty());
    EXPECT_EQ(chord->layout_parentheses().front().left.offset, muse::PointF(0.25, -0.5) * master.style().spatium());
    ASSERT_NE(chord->stem(), nullptr);
    engrave::DocumentAccess::impl(**opened).discard_layout_output(master);
    EXPECT_TRUE(chord->layout_parentheses().empty());

    auto saved = (*opened)->export_score({.format = engrave::Format::MSCX, .native_version = "5.00"});
    ASSERT_TRUE(saved);
    auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
    ASSERT_TRUE(reopened);
    ASSERT_TRUE((*reopened)->page_count());
    auto &restored_master = master_of(**reopened);
    auto *restored = to_chord(restored_master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    EXPECT_DOUBLE_EQ(restored->stem_user_length().val(), 2.5);
    ASSERT_FALSE(restored->layout_parentheses().empty());
    EXPECT_EQ(restored->layout_parentheses().front().left.offset, muse::PointF(0.25, -0.5) * restored_master.style().spatium());

    constexpr std::string_view rest_xml = R"(<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff><StaffType group="pitched"/></Staff><Instrument id="piano"><Channel><program value="0"/></Channel></Instrument></Part>
<Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Rest><eid>R_R</eid><durationType>whole</durationType><Parenthesis><horizontalDirection>left</horizontalDirection>
<color r="24" g="80" b="120" a="255"/><offset x="0.5" y="-0.25"/></Parenthesis></Rest>
</voice></Measure></Staff></Score></museScore>)";
    auto rest_doc = g_engine->open(as_bytes(rest_xml));
    ASSERT_TRUE(rest_doc);
    auto *rest = to_rest(master_of(**rest_doc).first_measure()->first(SegmentType::CHORD_REST)->element(0));
    ASSERT_TRUE((*rest_doc)->edit(
        {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(rest->eid()), "parentheses", engrave::Enum{"both"}})}));
    auto rest_saved = (*rest_doc)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(rest_saved);
    auto rest_reopened = g_engine->open(*rest_saved, {.format = engrave::Format::MSCX});
    ASSERT_TRUE(rest_reopened);
    ASSERT_TRUE((*rest_reopened)->render({.format = engrave::RenderFormat::SVG}));
    auto &copy = master_of(**rest_reopened);
    auto *restored_rest = to_rest(copy.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    EXPECT_EQ(restored_rest->parentheses_mode(), ParenthesesMode::BOTH);
    ASSERT_NE(restored_rest->left_paren(), nullptr);
    ASSERT_NE(restored_rest->right_paren(), nullptr);
    EXPECT_EQ(restored_rest->left_paren()->color(), muse::draw::Color(24, 80, 120));
    EXPECT_EQ(restored_rest->left_paren()->offset() / copy.style().spatium(), PointF(0.5, -0.25));
}

TEST(Read, FretDiagramUnnamedHarmonyUsesDeterministicSimplerName) {
    using namespace mu::engraving;
    FretDiagram::clear_harmony_caches();
    auto opened = g_engine->open(as_bytes(read_text(write470_fixture())), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    auto *segment = master.first_measure()->first(SegmentType::CHORD_REST);
    ASSERT_NE(segment, nullptr);

    auto *diagram = Factory::create_fret_diagram(segment);
    diagram->set_track(0);
    diagram->set_strings(6);
    diagram->set_fret_offset(4);
    diagram->set_marker(0, FretMarkerType::CROSS);
    diagram->set_marker(1, FretMarkerType::CROSS);
    diagram->set_dot(2, 1);
    diagram->set_dot(3, 2);
    diagram->set_dot(4, 3);
    diagram->set_dot(5, 3);
    ASSERT_EQ(diagram->pattern_from_diagram(), loia::String("XX[5-O][6-O][7-O][7-O]"));

    const auto harmonies = diagram->harmonies_from_pattern(diagram->pattern_from_diagram());
    ASSERT_GE(harmonies.size(), 2u);
    EXPECT_EQ(harmonies.front(), loia::String("a13/g"));

    auto *harmony = Factory::create_harmony(diagram);
    diagram->add(harmony);
    EXPECT_EQ(harmony->harmony_name(), loia::String("a13/g"));
    delete diagram;
}

TEST(Read, MusicXmlInvalidHarpPedalsKeepDefaultStateWithoutTrapping) {
    using namespace mu::engraving;
    constexpr const char *xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<score-partwise version="4.0">
  <part-list><score-part id="P1"><part-name>Harp</part-name></score-part></part-list>
  <part id="P1">
    <measure number="1">
      <attributes>
        <divisions>1</divisions>
        <time><beats>4</beats><beat-type>4</beat-type></time>
        <clef><sign>G</sign><line>2</line></clef>
      </attributes>
      <direction placement="below">
        <direction-type>
          <harp-pedals>
            <pedal-tuning><pedal-step>D</pedal-step></pedal-tuning>
            <pedal-tuning><pedal-step>X</pedal-step><pedal-alter>1</pedal-alter></pedal-tuning>
            <pedal-tuning><pedal-step>C</pedal-step><pedal-alter>-1</pedal-alter></pedal-tuning>
          </harp-pedals>
        </direction-type>
      </direction>
      <note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note>
    </measure>
  </part>
</score-partwise>)";
    auto opened = g_engine->open(as_bytes(xml), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    HarpPedalDiagram *diagram = nullptr;
    for (auto *object : engrave::document_objects(master)) {
        if (object->is_harp_pedal_diagram()) {
            diagram = to_harp_pedal_diagram(object);
            break;
        }
    }
    ASSERT_NE(diagram, nullptr);
    const auto state = diagram->get_pedal_state();
    EXPECT_EQ(state[HarpStringType::D], PedalPosition::NATURAL);
    EXPECT_EQ(state[HarpStringType::C], PedalPosition::FLAT);
    EXPECT_EQ(state[HarpStringType::B], PedalPosition::NATURAL);
    EXPECT_EQ(state[HarpStringType::E], PedalPosition::NATURAL);
    EXPECT_EQ(state[HarpStringType::F], PedalPosition::NATURAL);
    EXPECT_EQ(state[HarpStringType::G], PedalPosition::NATURAL);
    EXPECT_EQ(state[HarpStringType::A], PedalPosition::NATURAL);
    EXPECT_EQ(diagram->playable_tpcs().size(), 7u);
    ASSERT_TRUE((*opened)->render({.format = engrave::RenderFormat::SVG}));
}

TEST(Read, MscxInvalidHarpPedalStateValuesAreIgnoredWithoutTrapping) {
    using namespace mu::engraving;
    auto xml = read_text(write470_fixture());
    const auto at = xml.find("<Chord>");
    ASSERT_NE(at, std::string::npos);
    xml.insert(at, "<HarpPedalDiagram><pedalState>"
                   "<string name=\"0\">99</string>"
                   "<string name=\"99\">1</string>"
                   "<string name=\"1\">2</string>"
                   "</pedalState></HarpPedalDiagram>");
    auto opened = g_engine->open(as_bytes(xml), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    HarpPedalDiagram *diagram = nullptr;
    for (auto *object : engrave::document_objects(master)) {
        if (object->is_harp_pedal_diagram()) {
            diagram = to_harp_pedal_diagram(object);
            break;
        }
    }
    ASSERT_NE(diagram, nullptr);
    const auto state = diagram->get_pedal_state();
    EXPECT_EQ(state[HarpStringType::D], PedalPosition::NATURAL);
    EXPECT_EQ(state[HarpStringType::C], PedalPosition::SHARP);
    EXPECT_EQ(state[HarpStringType::B], PedalPosition::NATURAL);
    EXPECT_EQ(diagram->playable_tpcs().size(), 7u);

    diagram->set_pedal(static_cast<HarpStringType>(99), PedalPosition::FLAT);
    diagram->set_pedal(HarpStringType::C, PedalPosition::UNSET);
    EXPECT_EQ(diagram->get_pedal_state()[HarpStringType::C], PedalPosition::SHARP);

    auto unset_state = diagram->get_pedal_state();
    unset_state[HarpStringType::D] = PedalPosition::UNSET;
    diagram->set_pedal_state(unset_state);
    EXPECT_EQ(diagram->playable_tpcs().size(), 6u);
    ASSERT_TRUE((*opened)->render({.format = engrave::RenderFormat::SVG}));
}

TEST(Read, MscxNonPositiveSmallNoteMagDoesNotPanicChordLine) {
    using namespace mu::engraving;
    auto xml = read_text(write470_fixture());
    const auto style_pos = xml.find("<Style>");
    ASSERT_NE(style_pos, std::string::npos);
    xml.insert(style_pos + 7, "<smallNoteMag>0</smallNoteMag>");

    const auto chord_pos = xml.find("<Chord>");
    ASSERT_NE(chord_pos, std::string::npos);
    xml.insert(chord_pos + 7, "<small>1</small><ChordLine><subtype>1</subtype></ChordLine>");

    auto opened = g_engine->open(as_bytes(xml), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &master = master_of(**opened);
    EXPECT_GT(master.style().style_d(Sid::SMALL_NOTE_MAG), 0.0);

    ChordLine *chord_line = nullptr;
    for (auto *object : engrave::document_objects(master)) {
        if (object->is_chord_line()) {
            chord_line = to_chord_line(object);
            break;
        }
    }
    ASSERT_NE(chord_line, nullptr);
    const auto path = chord_line->source_offset_path(0.0, -1.0);
    EXPECT_FALSE(path.is_empty());
    const auto bbox = path.bounding_rect();
    EXPECT_TRUE(std::isfinite(bbox.x()));
    EXPECT_TRUE(std::isfinite(bbox.y()));
    EXPECT_TRUE(std::isfinite(bbox.width()));
    EXPECT_TRUE(std::isfinite(bbox.height()));
    ASSERT_TRUE((*opened)->render({.format = engrave::RenderFormat::SVG}));
}
