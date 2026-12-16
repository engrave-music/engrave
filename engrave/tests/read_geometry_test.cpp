#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.score.dom;
import engrave.api.internal;
import engrave.test_core;

using namespace read_test;

TEST("Read/PublicLinkedTremoloResetPropagatesFromMasterAndUnlinksFromPart") {
    using namespace engrave::score;
    const auto fixture =
        engrave::fs::join(engrave::test::source_root(),
                          "engrave/tests/score/playback/playbackeventsrenderer_data/two_chords_tremolo/two_chords_tremolo.mscx");
    const auto find_tremolo = [](const Score &score) {
        const TremoloTwoChord *result = nullptr;
        score.scan_elements([&](const EngravingItem *item) {
            if (item->type() == ElementType::TREMOLO_TWOCHORD) result = static_cast<const TremoloTwoChord *>(item);
        });
        return result;
    };
    for (const bool from_part : {false, true}) {
        auto opened = g_engine->open(fixture);
        REQUIRE(opened);
        auto &master = master_of(**opened);
        const auto outline = (*opened)->outline();
        REQUIRE(outline);
        REQUIRE((*opened)->edit(
            {loia::Vec<engrave::Op>::of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(outline->parts.front().id)})}));
        auto *source = find_tremolo(master);
        auto *part = find_tremolo(*master.excerpts().front()->excerpt_score());
        REQUIRE(source != nullptr);
        REQUIRE(part != nullptr);
        REQUIRE((*opened)->edit({loia::Vec<engrave::Op>::of(
            engrave::SetProperty{engrave::from_engine(source->eid()), "BEAM_POS", engrave::Point{5.25, 6.75}})}));
        CHECK(part->beam_pos() == engrave::base::PairF(5.25, 6.75));
        REQUIRE(part->is_position_linked_to_master());
        auto *target = from_part ? part : source;
        REQUIRE((*opened)->edit({loia::Vec<engrave::Op>::of(engrave::ResetProperty{engrave::from_engine(target->eid()), "BEAM_POS"})}));
        CHECK(source->beam_pos() == (from_part ? engrave::base::PairF(5.25, 6.75) : engrave::base::PairF(0.0, 0.0)));
        CHECK(part->beam_pos() == engrave::base::PairF(0.0, 0.0));
        CHECK(part->is_position_linked_to_master() == !from_part);
        CHECK(target->authored_overrides.find({AuthoredChildRole::BEAM_FRAGMENT, 0, loia::u8(target->direction_idx())}, Pid::BEAM_POS) ==
              nullptr);
        REQUIRE((*opened)->edit({loia::Vec<engrave::Op>::of(
            engrave::SetProperty{engrave::from_engine(source->eid()), "BEAM_POS", engrave::Point{-1.25, -2.5}})}));
        auto saved = (*opened)->export_score({.format = engrave::Format::MSCX});
        REQUIRE(saved);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        REQUIRE(reopened);
        auto &copy = master_of(**reopened);
        auto *restored_source = find_tremolo(copy);
        auto *restored_part = find_tremolo(*copy.excerpts().front()->excerpt_score());
        REQUIRE(restored_source != nullptr);
        REQUIRE(restored_part != nullptr);
        CHECK(restored_source->beam_pos() == engrave::base::PairF(-1.25, -2.5));
        CHECK(restored_part->beam_pos() == (from_part ? engrave::base::PairF(0.0, 0.0) : engrave::base::PairF(-1.25, -2.5)));
        CHECK(restored_part->is_position_linked_to_master() == !from_part);
    }
}

TEST("Read/ChordLineOffsetsPathsAndMalformedInputs") {
    using namespace engrave::score;
    const auto fixture = chordline_offset_fixture();
    const loia::Array<engrave::base::PointF, 4> expected_offsets = {engrave::base::PointF(0.25, -0.5), engrave::base::PointF(0.5, 0.25),
                                                                    engrave::base::PointF(-0.25, 0.75), engrave::base::PointF(1.0, 0.5)};
    const loia::Array<engrave::base::PointF, 4> defaults = {engrave::base::PointF(), engrave::base::PointF(0.6, 0.0),
                                                            engrave::base::PointF(1.2, 0.5), engrave::base::PointF(1.2, 1.0)};

    for (const bool mm_units : {false, true}) {
        auto xml = fixture;
        if (mm_units) insert_before(xml, "</ChordLine>", "<sizeIsSpatiumDependent>0</sizeIsSpatiumDependent>");
        auto doc = g_engine->open(as_bytes(xml));
        REQUIRE(doc, "{}", doc.error().message.c_str());
        REQUIRE((*doc)->page_count());
        auto &master = master_of(**doc);
        auto lines = offset_test_lines(master);
        REQUIRE(lines.size() == 1u);
        auto *line = lines[0];
        CHECK(line->has_source_offsets());
        CHECK(line->offset_is_spatium_dependent() == !mm_units);
        const double unit = mm_units ? dpmm : master.style().spatium();
        const double sp = line->spatium();
        REQUIRE(line->ldata()->path.element_count() == 4u);
        for (loia::usize i = 0; i < 4; ++i) {
            CHECK_NEAR(line->source_offsets()[i].x(), expected_offsets[i].x() * unit, 1e-6);
            CHECK_NEAR(line->source_offsets()[i].y(), expected_offsets[i].y() * unit, 1e-6);
            CHECK_NEAR(line->ldata()->path.element_at(i).x, defaults[i].x() * sp + expected_offsets[i].x() * unit, 1e-6);
            CHECK_NEAR(line->ldata()->path.element_at(i).y, defaults[i].y() * sp + expected_offsets[i].y() * unit, 1e-6);
        }
        auto saved = (*doc)->export_score({.format = engrave::Format::MSCX, .native_version = "5.00"});
        REQUIRE(saved);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        REQUIRE(reopened);
        auto again = offset_test_lines(master_of(**reopened));
        REQUIRE(again.size() == 1u);
        CHECK(again[0]->offset_is_spatium_dependent() == !mm_units);
        for (loia::usize i = 0; i < 4; ++i) CHECK_NEAR(again[0]->source_offsets()[i].x(), line->source_offsets()[i].x(), 1e-6);
    }

    const auto it =
        loia::find_if(g_corpus.begin(), g_corpus.end(), [](const auto &p) { return engrave::fs::filename(p) == "chordline_path.mscx"; });
    REQUIRE(it != g_corpus.end(), "actual golden fixture must be supplied with --corpus");
    auto golden = open_path(*it);
    REQUIRE(golden);
    auto golden_lines = offset_test_lines(master_of(**golden));
    auto edited = loia::find_if(golden_lines.begin(), golden_lines.end(), [](const auto *l) { return l->modified(); });
    REQUIRE(edited != golden_lines.end());
    CHECK(!(*edited)->has_source_offsets());
    const auto path = (*edited)->ldata()->path;
    REQUIRE(path.element_count() == 3u);
    auto saved = (*golden)->export_score({.format = engrave::Format::MSCX, .native_version = "5.00"});
    REQUIRE(saved);
    auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
    REQUIRE(reopened);
    auto again = offset_test_lines(master_of(**reopened));
    auto found = loia::find_if(again.begin(), again.end(), [](const auto *l) { return l->modified(); });
    REQUIRE(found != again.end());
    REQUIRE((*found)->ldata()->path.element_count() == path.element_count());
    CHECK_NEAR((*found)->ldata()->path.element_at(2).x, path.element_at(2).x, 1e-6);

    const auto begin = position_of(fixture, "<o1");
    const auto end = position_of(fixture, "<subtype>", begin);
    for (const loia::StrView bad :
         {loia::StrView("<o1 x=\"nan\"/>"), loia::StrView("<o1/><o1/>"), loia::StrView("<Path/><o1/>"), loia::StrView("<o1/><Path/>")}) {
        INFO("{}", bad);
        auto xml = fixture;
        replace_range(xml, begin, end - begin, bad);
        auto rejected = g_engine->open(as_bytes(xml));
        CHECK(!rejected);
    }
}

TEST("Read/ParenthesisAndStemOverridesSurviveLayoutAndReopen") {
    using namespace engrave::score;
    auto xml = chordline_offset_fixture();
    const auto cl_begin = position_of(xml, "<ChordLine>");
    erase_range(xml, cl_begin, position_of(xml, "</ChordLine>", cl_begin) + 12 - cl_begin);
    replace_first(xml, "<durationType>whole</durationType>", "<durationType>quarter</durationType>");
    insert_before(xml, "<durationType>", "<Stem><userLen>2.5</userLen></Stem>");
    insert_at(xml, position_of(xml, "<Note>") + 6, "<eid>C_C</eid><parentheses>both</parentheses>");
    insert_at(xml, position_of(xml, "</Note>") + 7,
              "<NoteParenGroup><Parenthesis><eid>D_D</eid><offset x=\"0.25\" y=\"-0.5\"/></Parenthesis>"
              "<Parenthesis><horizontalDirection>right</horizontalDirection><eid>E_E</eid></Parenthesis>"
              "<Notes><NoteEID>C_C</NoteEID></Notes></NoteParenGroup>");

    auto opened = g_engine->open(as_bytes(xml));
    REQUIRE(opened, "{}", opened.error().message.c_str());
    auto &master = master_of(**opened);
    auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    REQUIRE(chord->note_parentheses().size() == 1u);
    CHECK_NEAR(chord->stem_user_length().val(), 2.5, 1e-9);
    REQUIRE((*opened)->page_count());
    REQUIRE(!chord->layout_parentheses().empty());
    CHECK(chord->layout_parentheses().front().left.offset == engrave::base::PointF(0.25, -0.5) * master.style().spatium());
    REQUIRE(chord->stem() != nullptr);
    engrave::DocAccess::impl(**opened).discard_layout_output(master);
    CHECK(chord->layout_parentheses().empty());

    auto saved = (*opened)->export_score({.format = engrave::Format::MSCX, .native_version = "5.00"});
    REQUIRE(saved);
    auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
    REQUIRE(reopened);
    REQUIRE((*reopened)->page_count());
    auto &restored_master = master_of(**reopened);
    auto *restored = to_chord(restored_master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    CHECK_NEAR(restored->stem_user_length().val(), 2.5, 1e-9);
    REQUIRE(!restored->layout_parentheses().empty());
    CHECK(restored->layout_parentheses().front().left.offset == engrave::base::PointF(0.25, -0.5) * restored_master.style().spatium());

    constexpr loia::StrView rest_xml = R"(<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff><StaffType group="pitched"/></Staff><Instrument id="piano"><Channel><program value="0"/></Channel></Instrument></Part>
<Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Rest><eid>R_R</eid><durationType>whole</durationType><Parenthesis><horizontalDirection>left</horizontalDirection>
<color r="24" g="80" b="120" a="255"/><offset x="0.5" y="-0.25"/></Parenthesis></Rest>
</voice></Measure></Staff></Score></museScore>)";
    auto rest_doc = g_engine->open(as_bytes(rest_xml));
    REQUIRE(rest_doc);
    auto *rest = to_rest(master_of(**rest_doc).first_measure()->first(SegmentType::CHORD_REST)->element(0));
    REQUIRE((*rest_doc)->edit(
        {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(rest->eid()), "parentheses", engrave::Enum{"both"}})}));
    auto rest_saved = (*rest_doc)->export_score({.format = engrave::Format::MSCX});
    REQUIRE(rest_saved);
    auto rest_reopened = g_engine->open(*rest_saved, {.format = engrave::Format::MSCX});
    REQUIRE(rest_reopened);
    REQUIRE((*rest_reopened)->render({.format = engrave::RenderFormat::SVG}));
    auto &copy = master_of(**rest_reopened);
    auto *restored_rest = to_rest(copy.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    CHECK(restored_rest->parentheses_mode() == ParenthesesMode::BOTH);
    REQUIRE(restored_rest->left_paren() != nullptr);
    REQUIRE(restored_rest->right_paren() != nullptr);
    CHECK(restored_rest->left_paren()->color() == engrave::base::draw::Color(24, 80, 120));
    CHECK(restored_rest->left_paren()->offset() / copy.style().spatium() == PointF(0.5, -0.25));
}

TEST("Read/FretDiagramUnnamedHarmonyUsesDeterministicSimplerName") {
    using namespace engrave::score;
    FretDiagram::clear_harmony_caches();
    auto opened = g_engine->open(as_bytes(read_text(write470_fixture())), {.format = engrave::Format::MSCX});
    REQUIRE(opened);
    auto &master = master_of(**opened);
    auto *segment = master.first_measure()->first(SegmentType::CHORD_REST);
    REQUIRE(segment != nullptr);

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
    REQUIRE(diagram->pattern_from_diagram() == loia::String("XX[5-O][6-O][7-O][7-O]"));

    const auto harmonies = diagram->harmonies_from_pattern(diagram->pattern_from_diagram());
    REQUIRE(harmonies.size() >= 2u);
    CHECK(harmonies.front() == loia::String("a13/g"));

    auto *harmony = Factory::create_harmony(diagram);
    diagram->add(harmony);
    CHECK(harmony->harmony_name() == loia::String("a13/g"));
    delete diagram;
}

TEST("Read/MusicXmlInvalidHarpPedalsKeepDefaultStateWithoutTrapping") {
    using namespace engrave::score;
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
    REQUIRE(opened);
    auto &master = master_of(**opened);
    HarpPedalDiagram *diagram = nullptr;
    for (auto *object : engrave::document_objects(master)) {
        if (object->is_harp_pedal_diagram()) {
            diagram = to_harp_pedal_diagram(object);
            break;
        }
    }
    REQUIRE(diagram != nullptr);
    const auto state = diagram->get_pedal_state();
    CHECK(state[HarpStringType::D] == PedalPosition::NATURAL);
    CHECK(state[HarpStringType::C] == PedalPosition::FLAT);
    CHECK(state[HarpStringType::B] == PedalPosition::NATURAL);
    CHECK(state[HarpStringType::E] == PedalPosition::NATURAL);
    CHECK(state[HarpStringType::F] == PedalPosition::NATURAL);
    CHECK(state[HarpStringType::G] == PedalPosition::NATURAL);
    CHECK(state[HarpStringType::A] == PedalPosition::NATURAL);
    CHECK(diagram->playable_tpcs().size() == 7u);
    REQUIRE((*opened)->render({.format = engrave::RenderFormat::SVG}));
}

TEST("Read/MscxInvalidHarpPedalStateValuesAreIgnoredWithoutTrapping") {
    using namespace engrave::score;
    auto xml = read_text(write470_fixture());
    const auto at = xml.find("<Chord>");
    REQUIRE(at.has_value());
    insert_at(xml, *at,
              "<HarpPedalDiagram><pedalState>"
              "<string name=\"0\">99</string>"
              "<string name=\"99\">1</string>"
              "<string name=\"1\">2</string>"
              "</pedalState></HarpPedalDiagram>");
    auto opened = g_engine->open(as_bytes(xml), {.format = engrave::Format::MSCX});
    REQUIRE(opened);
    auto &master = master_of(**opened);
    HarpPedalDiagram *diagram = nullptr;
    for (auto *object : engrave::document_objects(master)) {
        if (object->is_harp_pedal_diagram()) {
            diagram = to_harp_pedal_diagram(object);
            break;
        }
    }
    REQUIRE(diagram != nullptr);
    const auto state = diagram->get_pedal_state();
    CHECK(state[HarpStringType::D] == PedalPosition::NATURAL);
    CHECK(state[HarpStringType::C] == PedalPosition::SHARP);
    CHECK(state[HarpStringType::B] == PedalPosition::NATURAL);
    CHECK(diagram->playable_tpcs().size() == 7u);

    diagram->set_pedal(static_cast<HarpStringType>(99), PedalPosition::FLAT);
    diagram->set_pedal(HarpStringType::C, PedalPosition::UNSET);
    CHECK(diagram->get_pedal_state()[HarpStringType::C] == PedalPosition::SHARP);

    auto unset_state = diagram->get_pedal_state();
    unset_state[HarpStringType::D] = PedalPosition::UNSET;
    diagram->set_pedal_state(unset_state);
    CHECK(diagram->playable_tpcs().size() == 6u);
    REQUIRE((*opened)->render({.format = engrave::RenderFormat::SVG}));
}

TEST("Read/MscxNonPositiveSmallNoteMagDoesNotPanicChordLine") {
    using namespace engrave::score;
    auto xml = read_text(write470_fixture());
    const auto style_pos = xml.find("<Style>");
    REQUIRE(style_pos.has_value());
    insert_at(xml, *style_pos + 7, "<smallNoteMag>0</smallNoteMag>");

    const auto chord_pos = xml.find("<Chord>");
    REQUIRE(chord_pos.has_value());
    insert_at(xml, *chord_pos + 7, "<small>1</small><ChordLine><subtype>1</subtype></ChordLine>");

    auto opened = g_engine->open(as_bytes(xml), {.format = engrave::Format::MSCX});
    REQUIRE(opened, "{}", opened.error().message.c_str());
    auto &master = master_of(**opened);
    CHECK(master.style().style_d(Sid::SMALL_NOTE_MAG) > 0.0);

    ChordLine *chord_line = nullptr;
    for (auto *object : engrave::document_objects(master)) {
        if (object->is_chord_line()) {
            chord_line = to_chord_line(object);
            break;
        }
    }
    REQUIRE(chord_line != nullptr);
    const auto path = chord_line->source_offset_path(0.0, -1.0);
    CHECK(!path.is_empty());
    const auto bbox = path.bounding_rect();
    CHECK(loia::is_finite(bbox.x()));
    CHECK(loia::is_finite(bbox.y()));
    CHECK(loia::is_finite(bbox.width()));
    CHECK(loia::is_finite(bbox.height()));
    REQUIRE((*opened)->render({.format = engrave::RenderFormat::SVG}));
}
