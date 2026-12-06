#include "engraving/dom/figuredbass.h"
#include "engraving/dom/fret.h"
#include "engraving/dom/harppedaldiagram.h"
#include "read_test_fixture.h"

using namespace read_test;

TEST(Read, TremoloManualFragmentImportsBeforeLayoutAndSurvivesNativeReopen) {
    const auto path = engrave::fs::join(
        ENGRAVE_TEST_SOURCE_ROOT, "src/engraving/tests/playback/playbackeventsrenderer_data/two_chords_tremolo/two_chords_tremolo.mscx");
    for (const std::string version : {"4.60", "5.00"}) {
        auto xml = read_text(path);
        xml.replace(xml.find("5.00"), 4, version);
        xml.insert(xml.find("</TremoloTwoChord>"), "<Fragment><y1>1.25</y1><y2>2.5</y2></Fragment>");
        auto document = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(document) << document.error().message.c_str();
        mu::engraving::TremoloTwoChord *tremolo = nullptr;
        master_of(**document).scan_elements([&](mu::engraving::EngravingItem *item) {
            if (item->type() == mu::engraving::ElementType::TREMOLO_TWOCHORD) tremolo = static_cast<mu::engraving::TremoloTwoChord *>(item);
        });
        ASSERT_NE(tremolo, nullptr);
        EXPECT_DOUBLE_EQ(tremolo->beam_pos().first, 1.25);
        EXPECT_DOUBLE_EQ(tremolo->beam_pos().second, 2.5);
        const auto bytes = legacy_override_write(tremolo);
        ASSERT_TRUE((*document)->page_count());
        EXPECT_EQ(legacy_override_write(tremolo), bytes);
        const auto saved = (*document)->export_score({.format = engrave::Format::MSCX, .native_version = "5.00"});
        ASSERT_TRUE(saved) << saved.error().message.c_str();
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        ASSERT_TRUE(reopened) << reopened.error().message.c_str();
        mu::engraving::TremoloTwoChord *restored = nullptr;
        master_of(**reopened).scan_elements([&](mu::engraving::EngravingItem *item) {
            if (item->type() == mu::engraving::ElementType::TREMOLO_TWOCHORD)
                restored = static_cast<mu::engraving::TremoloTwoChord *>(item);
        });
        ASSERT_NE(restored, nullptr);
        EXPECT_DOUBLE_EQ(restored->beam_pos().first, 1.25);
        EXPECT_DOUBLE_EQ(restored->beam_pos().second, 2.5);
    }
}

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

TEST(Read, TremoloManualFragmentOwnsBothDirectionsAndIgnoresDisplayWrites) {
    auto document = g_engine->open(engrave::fs::join(
        ENGRAVE_TEST_SOURCE_ROOT, "src/engraving/tests/playback/playbackeventsrenderer_data/two_chords_tremolo/two_chords_tremolo.mscx"));
    ASSERT_TRUE(document) << document.error().message.c_str();
    mu::engraving::TremoloTwoChord *tremolo = nullptr;
    master_of(**document).scan_elements([&](mu::engraving::EngravingItem *item) {
        if (item->type() == mu::engraving::ElementType::TREMOLO_TWOCHORD) tremolo = static_cast<mu::engraving::TremoloTwoChord *>(item);
    });
    ASSERT_NE(tremolo, nullptr);
    for (auto direction : {mu::engraving::DirectionV::DOWN, mu::engraving::DirectionV::UP}) {
        tremolo->do_set_direction(direction);
        tremolo->set_user_modified(true);
        const auto endpoints = direction == mu::engraving::DirectionV::UP ? muse::PairF(-1.25, -2.5) : muse::PairF(1.25, 2.5);
        ASSERT_TRUE(tremolo->set_property(mu::engraving::Pid::BEAM_POS, mu::engraving::PropertyValue::from_value(endpoints)));
        const auto bytes = legacy_override_write(tremolo);
        tremolo->beam_fragment().py1[tremolo->direction_idx()] = 999.0;
        tremolo->beam_fragment().py2[tremolo->direction_idx()] = -999.0;
        EXPECT_EQ(legacy_override_write(tremolo), bytes);
        EXPECT_DOUBLE_EQ(tremolo->beam_pos().first, endpoints.first);
        EXPECT_DOUBLE_EQ(tremolo->beam_pos().second, endpoints.second);
    }
    std::unique_ptr<mu::engraving::TremoloTwoChord> copy(tremolo->clone());
    for (auto direction : {mu::engraving::DirectionV::DOWN, mu::engraving::DirectionV::UP}) {
        tremolo->do_set_direction(direction);
        copy->do_set_direction(direction);
        EXPECT_EQ(copy->get_property(mu::engraving::Pid::BEAM_POS), tremolo->get_property(mu::engraving::Pid::BEAM_POS));
    }
    const auto saved = (*document)->export_score({.format = engrave::Format::MSCX, .native_version = "5.00"});
    ASSERT_TRUE(saved) << saved.error().message.c_str();
    auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
    ASSERT_TRUE(reopened) << reopened.error().message.c_str();
    mu::engraving::TremoloTwoChord *restored = nullptr;
    master_of(**reopened).scan_elements([&](mu::engraving::EngravingItem *item) {
        if (item->type() == mu::engraving::ElementType::TREMOLO_TWOCHORD) restored = static_cast<mu::engraving::TremoloTwoChord *>(item);
    });
    ASSERT_NE(restored, nullptr);
    for (const auto direction : {uint8_t(0), uint8_t(1)}) {
        const mu::engraving::AuthoredChildKey key{mu::engraving::AuthoredChildRole::BEAM_FRAGMENT, 0, direction};
        ASSERT_NE(restored->authored_overrides.find(key, mu::engraving::Pid::BEAM_POS), nullptr);
        EXPECT_EQ(restored->authored_overrides.find(key, mu::engraving::Pid::BEAM_POS)->value,
                  tremolo->authored_overrides.find(key, mu::engraving::Pid::BEAM_POS)->value);
    }
}

TEST(Read, AuthoredParenthesisGroupLegacyBaseline) {
    for (const std::string version : {"4.60", "5.00"}) {
        auto xml = chordline_offset_fixture();
        xml.replace(xml.find("5.00"), 4, version);
        const auto begin = xml.find("<ChordLine>");
        xml.erase(begin, xml.find("</ChordLine>", begin) + 12 - begin);
        xml.insert(xml.find("<Note>") + 6, "<eid>C_C</eid><parentheses>both</parentheses>");
        xml.insert(xml.find("</Note>") + 7,
                   "<NoteParenGroup><Parenthesis><eid>D_D</eid><linkedTo>Z_Z</linkedTo><offset x=\"0.25\" y=\"-0.5\"/></Parenthesis>"
                   "<Parenthesis><horizontalDirection>right</horizontalDirection><eid>E_E</eid></Parenthesis>"
                   "<Notes><NoteEID>C_C</NoteEID></Notes></NoteParenGroup>");
        if (version == "4.60") {
            const auto note_ref = xml.find("<NoteEID>C_C</NoteEID>");
            xml.replace(note_ref, std::string_view("<NoteEID>C_C</NoteEID>").size(), "<NoteIdx>0</NoteIdx>");
        }
        auto document = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(document) << document.error().message.c_str();
        auto &master = master_of(**document);
        auto *chord = mu::engraving::to_chord(master.first_measure()->first(mu::engraving::SegmentType::CHORD_REST)->element(0));
        ASSERT_EQ(chord->note_parentheses().size(), 1u);
        const auto &group = chord->note_parentheses().front();
        ASSERT_EQ(group.notes().size(), 1u);
        EXPECT_EQ(group.notes().front(), chord->notes().front());
        EXPECT_TRUE(chord->layout_parentheses().empty());
        const auto bytes = legacy_override_write(chord);
        const auto source = chord->authored_overrides.entries;
        std::unique_ptr<mu::engraving::Chord> copy(chord->clone());
        EXPECT_FALSE(copy->has_layout_data());
        EXPECT_TRUE(copy->layout_parentheses().empty());
        EXPECT_EQ(copy->note_parentheses().front().notes().front(), copy->notes().front());
        mu::engraving::rendering::score::LayoutContext ctx(&master);
        mu::engraving::rendering::score::ChordLayout::layout(copy.get(), ctx);
        ASSERT_FALSE(copy->layout_parentheses().empty());
        EXPECT_EQ(copy->layout_parentheses().front().left.offset, muse::PointF(0.25, -0.5) * master.style().spatium());
        master.renderer()->layout_data_store(master).erase(*copy);
        EXPECT_TRUE(copy->layout_parentheses().empty());
        ASSERT_TRUE((*document)->page_count());
        EXPECT_EQ(legacy_override_write(chord), bytes);
        ASSERT_EQ(chord->authored_overrides.entries.size(), source.size());
        for (size_t i = 0; i < source.size(); ++i) {
            EXPECT_EQ(chord->authored_overrides.entries[i].child, source[i].child);
            EXPECT_EQ(chord->authored_overrides.entries[i].value, source[i].value);
            EXPECT_EQ(chord->authored_overrides.entries[i].flags, source[i].flags);
            EXPECT_EQ(chord->authored_overrides.entries[i].unit, source[i].unit);
        }
        const auto saved = (*document)->export_score({.format = engrave::Format::MSCX, .native_version = "5.00"});
        ASSERT_TRUE(saved) << saved.error().message.c_str();
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        ASSERT_TRUE(reopened) << reopened.error().message.c_str();
        auto &restored = master_of(**reopened);
        auto *restored_chord = mu::engraving::to_chord(restored.first_measure()->first(mu::engraving::SegmentType::CHORD_REST)->element(0));
        EXPECT_EQ(legacy_override_write(restored_chord), bytes);
    }
}

TEST(Read, GhostParenthesesRemainLayoutOutput) {
    using namespace mu::engraving;
    auto xml = chordline_offset_fixture();
    const auto begin = xml.find("<ChordLine>");
    xml.erase(begin, xml.find("</ChordLine>", begin) + 12 - begin);
    xml.insert(xml.find("<Note>") + 6, "<ghost>1</ghost>");
    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    EXPECT_TRUE(chord->layout_parentheses().empty());
    ASSERT_TRUE((*opened)->page_count());
    ASSERT_FALSE(chord->layout_parentheses().empty());
    EXPECT_TRUE(chord->layout_parentheses().front().left.generated);
    EXPECT_TRUE(chord->note_parentheses().empty());
    EXPECT_EQ(chord->notes().front()->parentheses_mode(), ParenthesesMode::NONE);
    master.renderer()->layout_data_store(master).erase(*chord);
    EXPECT_TRUE(chord->layout_parentheses().empty());
}

TEST(Read, ChordVisibilityIncludesLayoutChildren) {
    using namespace mu::engraving;
    auto xml = chordline_offset_fixture();
    xml.replace(xml.find("<durationType>whole</durationType>"), 34, "<durationType>eighth</durationType><showStemSlash>1</showStemSlash>");
    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    auto *chord = offset_test_lines(master).front()->chord();
    ASSERT_TRUE((*opened)->page_count());
    ASSERT_NE(chord->hook(), nullptr);
    ASSERT_NE(chord->stem_slash(), nullptr);
    {
        Command command(master);
        chord->change_property(Pid::VISIBLE, false);
        command.commit();
    }
    ASSERT_TRUE((*opened)->page_count());
    EXPECT_FALSE(chord->notes().front()->visible());
    EXPECT_FALSE(chord->stem()->visible);
    EXPECT_FALSE(chord->hook()->visible);
    EXPECT_FALSE(chord->stem_slash()->visible);
}

TEST(Read, MusicXmlChordKeepsTheFirstNotesStemColor) {
    using namespace mu::engraving;
    auto xml = dynamics_musicxml("", "");
    xml.replace(xml.find("<duration>4</duration>"), 22, "<duration>1</duration>");
    xml.replace(xml.find("<type>whole</type>"), 18, "<type>quarter</type><stem color=\"#ff0000\">up</stem>");
    xml.insert(
        xml.find("</measure>"),
        R"(<note color="#0000ff"><chord/><pitch><step>E</step><octave>4</octave></pitch><duration>1</duration><type>quarter</type></note>)");
    auto opened = g_engine->open(as_bytes(xml), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    ASSERT_EQ(chord->notes().size(), 2u);
    ASSERT_EQ(chord->stem(), nullptr);
    const auto *color = chord->authored_overrides.find({AuthoredChildRole::STEM}, Pid::COLOR);
    ASSERT_NE(color, nullptr);
    EXPECT_EQ(color->value.value<muse::draw::Color>(), muse::draw::Color::from_string("#ff0000"));
    ASSERT_TRUE((*opened)->page_count());
    EXPECT_EQ(chord->stem()->color, muse::draw::Color::from_string("#ff0000"));
}

TEST(Read, StemUserLengthSurvivesDisplayRecreation) {
    for (const std::string version : {"4.60", "5.00"}) {
        auto xml = chordline_offset_fixture();
        xml.replace(xml.find("<durationType>whole</durationType>"), 34, "<durationType>quarter</durationType>");
        xml.replace(xml.find("5.00"), 4, version);
        xml.insert(xml.find("<durationType>"), "<Stem><userLen>2.5</userLen></Stem>");
        auto document = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(document) << document.error().message.c_str();
        auto *chord = offset_test_lines(master_of(**document)).front()->chord();
        EXPECT_FALSE(chord->has_layout_data());
        EXPECT_EQ(chord->stem(), nullptr);
        EXPECT_EQ(chord->hook(), nullptr);
        EXPECT_EQ(chord->stem_slash(), nullptr);
        std::unique_ptr<mu::engraving::Chord> copy(chord->clone());
        EXPECT_EQ(copy->stem(), nullptr);
        EXPECT_DOUBLE_EQ(copy->stem_user_length().val(), 2.5);
        ASSERT_TRUE((*document)->page_count());
        ASSERT_NE(chord->stem(), nullptr);
        EXPECT_DOUBLE_EQ(chord->stem_user_length().val(), 2.5);
        ASSERT_TRUE(mu::engraving::set_child_override(*chord, {mu::engraving::AuthoredChildRole::STEM}, mu::engraving::Pid::USER_LEN,
                                                      mu::engraving::Spatium(1.25), mu::engraving::PropertyFlags::NOSTYLE));
        EXPECT_DOUBLE_EQ(copy->stem_user_length().val(), 2.5);
        const auto saved = (*document)->export_score({.format = engrave::Format::MSCX, .native_version = "5.00"});
        ASSERT_TRUE(saved) << saved.error().message.c_str();
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        ASSERT_TRUE(reopened) << reopened.error().message.c_str();
        EXPECT_DOUBLE_EQ(offset_test_lines(master_of(**reopened)).front()->chord()->stem_user_length().val(), 1.25);
    }
}

TEST(Read, S14AuthoredGeometryPropertiesGetAndQueryWithoutLayout) {
    for (bool beam : {false, true}) {
        auto xml = beam ? legacy_segment_fixture("") : chordline_offset_fixture();
        if (beam) xml.insert(xml.find("<Chord>"), "<Beam><eid>F_F</eid><Fragment><y1>1.25</y1><y2>2.5</y2></Fragment></Beam>");
        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        const char *property = beam ? "BEAM_POS" : "path";
        const engrave::Value expected = beam ? engrave::Value{engrave::Point{1.25, 2.5}} : engrave::Value{engrave::Opaque{"draw_path"}};
        const char *type = beam ? "Beam" : "ChordLine";
        auto found = document.query({.types = loia::Vec<loia::String>::of(type)});
        ASSERT_TRUE(found);
        ASSERT_EQ(found->elements.size(), 1u);
        const auto id = found->elements.front().id;
        for (int pass = 0; pass != 2; ++pass) {
            const auto layouts = layout_count(master);
            const auto value = document.get(id, loia::Vec<loia::String>::of(property));
            ASSERT_TRUE(value) << value.error().message.c_str();
            ASSERT_EQ(value->size(), 1u);
            EXPECT_EQ(value->front().value, expected);
            ASSERT_TRUE(document.get(id));
            const auto query = document.query({.types = loia::Vec<loia::String>::of(type), .props = loia::Vec<loia::String>::of(property)});
            ASSERT_TRUE(query);
            ASSERT_EQ(query->elements.size(), 1u);
            EXPECT_EQ(query->elements.front().props.front().value, expected);
            EXPECT_EQ(layout_count(master), layouts);
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{id, "color", engrave::Color{20, 40, 60}})}));
        }
        EXPECT_EQ(layout_count(master), 0u);
    }
}

TEST(Read, ChordLineDefaultPathReadDoesNotAllocateLayout) {
    auto xml = chordline_offset_fixture();
    const auto begin = xml.find("<o1");
    const auto end = xml.find("<subtype>", begin);
    xml.erase(begin, end - begin);
    auto document = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(document) << document.error().message.c_str();
    const auto lines = offset_test_lines(master_of(**document));
    ASSERT_EQ(lines.size(), 1u);
    auto *line = lines.front();
    ASSERT_FALSE(line->has_layout_data());
    EXPECT_EQ(line->get_property(mu::engraving::Pid::PATH), mu::engraving::PropertyValue::from_value(muse::draw::PainterPath()));
    EXPECT_FALSE(line->has_layout_data());
    std::unique_ptr<mu::engraving::ChordLine> copy(line->clone());
    EXPECT_FALSE(copy->has_layout_data());
}

TEST(Read, ChordLineLegacySourceSurvivesLayoutAndCacheReplacement) {
    for (const std::string version : {"4.60", "5.00"}) {
        SCOPED_TRACE(version);
        auto xml = chordline_offset_fixture();
        xml.replace(xml.find("5.00"), 4, version);
        const auto begin = xml.find("<o1");
        const auto end = xml.find("<subtype>", begin);
        xml.replace(begin, end - begin,
                    "<Path><Element type=\"0\" x=\"0\" y=\"0\"/>"
                    "<Element type=\"1\" x=\"1.25\" y=\"-0.5\"/></Path>");
        auto document = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(document) << document.error().message.c_str();
        auto &master = master_of(**document);
        const auto lines = offset_test_lines(master);
        ASSERT_EQ(lines.size(), 1u);
        auto *line = lines.front();
        ASSERT_TRUE(line->modified());
        ASSERT_FALSE(line->has_source_offsets());
        EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
        const auto source = line->get_property(mu::engraving::Pid::PATH);
        const auto bytes = offset_test_write(line);
        line->mutldata()->path = muse::draw::PainterPath();
        EXPECT_EQ(offset_test_write(line), bytes);
        EXPECT_EQ(line->get_property(mu::engraving::Pid::PATH), source);
        ASSERT_TRUE((*document)->page_count());
        EXPECT_EQ(offset_test_write(line), bytes);
        EXPECT_EQ(line->get_property(mu::engraving::Pid::PATH), source);
        EXPECT_EQ(line->ldata()->path, line->legacy_absolute_path());
        for (const char *native : {"5.00", "4.70"}) {
            const auto saved = (*document)->export_score({.format = engrave::Format::MSCX, .native_version = native});
            ASSERT_TRUE(saved) << saved.error().message.c_str();
            auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
            ASSERT_TRUE(reopened) << reopened.error().message.c_str();
            const auto restored = offset_test_lines(master_of(**reopened));
            ASSERT_EQ(restored.size(), 1u);
            EXPECT_EQ(offset_test_write(restored.front()), bytes);
        }
    }
}

TEST(Read, ChordLineOffsetsEachAndCombined500) {
    const auto fixture = chordline_offset_fixture();
    ASSERT_FALSE(fixture.empty());
    const auto begin = fixture.find("<o1");
    const auto end = fixture.find("<subtype>", begin);
    ASSERT_NE(begin, std::string::npos);
    ASSERT_NE(end, std::string::npos);
    const std::array<muse::PointF, 4> input = {muse::PointF(0.25, -0.5), muse::PointF(0.5, 0.25), muse::PointF(-0.25, 0.75),
                                               muse::PointF(1.0, 0.5)};
    // Zero, each independently, and all together. Exercise every orientation,
    // subtype ordering, and normal/small chord scaling.
    for (int mask : {0, 1, 2, 4, 8, 15}) {
        for (const std::string type : {"1", "2", "3", "4"}) {
            for (bool small : {false, true}) {
                for (bool before : {false, true}) {
                    SCOPED_TRACE(loia::format("mask={} type={} small={} before={}", mask, type, small, before).c_str());
                    std::string tags;
                    for (size_t i = 0; i < 4; ++i) {
                        if (mask & (1 << i)) tags += loia::format("<o{} x=\"{}\" y=\"{}\"/>", i + 1, input[i].x(), input[i].y()).c_str();
                    }
                    auto xml = fixture;
                    xml.replace(begin, end - begin, "");
                    xml.replace(xml.find("<subtype>1</subtype>"), 20, "<subtype>" + type + "</subtype>");
                    const auto insertion = before ? xml.find("<subtype>") : xml.find("</ChordLine>");
                    xml.insert(insertion, tags);
                    if (small) xml.insert(xml.find("<durationType>"), "<small>1</small>");
                    auto document = g_engine->open(as_bytes(xml));
                    ASSERT_TRUE(document) << document.error().message.c_str();
                    ASSERT_TRUE((*document)->page_count());
                    auto &master = master_of(**document);
                    auto lines = offset_test_lines(master);
                    ASSERT_EQ(lines.size(), 1u);
                    auto *line = lines[0];
                    EXPECT_EQ(line->has_source_offsets(), mask != 0);
                    const double unit = line->offset_is_spatium_dependent() ? master.style().spatium() : mu::engraving::dpmm;
                    const double sp = line->spatium(), mag = line->chord()->intrinsic_mag();
                    if (small) EXPECT_LT(mag, 1.0);
                    const double x = (type == "3" || type == "4") ? -1.2 : 1.2;
                    const double y = (type == "1" || type == "4") ? 1.0 : -1.0;
                    const std::array<muse::PointF, 4> defaults =
                        x < 0 ?
                            std::array<muse::PointF, 4>{muse::PointF(), muse::PointF(0, y / 2), muse::PointF(x / 2, y),
                                                        muse::PointF(x, y)} :
                            std::array<muse::PointF, 4>{muse::PointF(), muse::PointF(x / 2, 0), muse::PointF(x, y / 2), muse::PointF(x, y)};
                    ASSERT_EQ(line->ldata()->path.element_count(), 4u);
                    for (size_t i = 0; i < 4; ++i) {
                        const auto offset = (mask & (1 << i)) ? input[i] : muse::PointF();
                        EXPECT_NEAR(line->source_offsets()[i].x(), offset.x() * unit, 1e-6);
                        EXPECT_NEAR(line->source_offsets()[i].y(), offset.y() * unit, 1e-6);
                        const auto &p = line->ldata()->path.element_at(i);
                        EXPECT_NEAR(p.x, (defaults[i].x() * sp + offset.x() * unit) * mag, 1e-6);
                        EXPECT_NEAR(p.y, (defaults[i].y() * sp + offset.y() * unit) * mag, 1e-6);
                    }
                    std::unique_ptr<mu::engraving::ChordLine> copy(line->clone());
                    EXPECT_EQ(copy->has_source_offsets(), mask != 0);
                    EXPECT_EQ(copy->source_offsets(), line->source_offsets());
                    for (auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
                        auto saved = (*document)->export_score({.format = format, .native_version = "5.00"});
                        ASSERT_TRUE(saved) << saved.error().message.c_str();
                        auto reopened = g_engine->open(*saved, {.format = format});
                        ASSERT_TRUE(reopened) << reopened.error().message.c_str();
                        auto roundtrip = offset_test_lines(master_of(**reopened));
                        ASSERT_EQ(roundtrip.size(), 1u);
                        EXPECT_EQ(roundtrip[0]->has_source_offsets(), mask != 0);
                        for (size_t i = 0; i < 4; ++i) {
                            EXPECT_NEAR(roundtrip[0]->source_offsets()[i].x(), line->source_offsets()[i].x(), 1e-6);
                            EXPECT_NEAR(roundtrip[0]->source_offsets()[i].y(), line->source_offsets()[i].y(), 1e-6);
                        }
                    }
                }
            }
        }
    }
}

TEST(Read, ChordLineOffsetsDormantControlsWriteWithoutLayout) {
    for (const std::string mode : {"", "<straight>1</straight>", "<wavy>1</wavy>"}) {
        auto xml = chordline_offset_fixture();
        xml.insert(xml.find("</ChordLine>"), mode);
        auto document = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(document);
        ASSERT_TRUE((*document)->page_count());
        auto lines = offset_test_lines(master_of(**document));
        ASSERT_EQ(lines.size(), 1u);
        auto *line = lines[0];
        const auto source = line->source_offsets();
        if (line->is_straight()) {
            ASSERT_EQ(line->ldata()->path.element_count(), 2u);
            const double mag = line->chord()->intrinsic_mag();
            EXPECT_NEAR(line->ldata()->path.element_at(0).x, source[0].x() * mag, 1e-6);
            EXPECT_NEAR(line->ldata()->path.element_at(1).x, (1.2 * line->spatium() + source[3].x()) * mag, 1e-6);
        } else if (line->is_wavy()) {
            EXPECT_EQ(line->ldata()->path.element_count(), 0u);
        }
        // Serialize a clone with no layout path. Call the writer directly, so
        // an export helper cannot silently repair layout before this assertion.
        std::unique_ptr<mu::engraving::ChordLine> copy(line->clone());
        // This detached probe bypasses the edit finalizer.
        copy->assign_new_eid();
        copy->mutldata()->path = muse::draw::PainterPath();
        const auto written = offset_test_write(copy.get());
        EXPECT_EQ(written.find("<Path"), std::string::npos);
        for (const char *tag : {"<o1", "<o2", "<o3", "<o4"}) EXPECT_NE(written.find(tag), std::string::npos);
        auto reload_xml = chordline_offset_fixture();
        const auto start = reload_xml.find("<ChordLine>");
        reload_xml.replace(start, reload_xml.find("</ChordLine>", start) + 12 - start, written);
        auto reopened = g_engine->open(as_bytes(reload_xml));
        ASSERT_TRUE(reopened) << reopened.error().message.c_str();
        auto reloaded = offset_test_lines(master_of(**reopened));
        ASSERT_EQ(reloaded.size(), 1u);
        for (size_t i = 0; i < 4; ++i) {
            EXPECT_NEAR(reloaded[0]->source_offsets()[i].x(), source[i].x(), 1e-6);
            EXPECT_NEAR(reloaded[0]->source_offsets()[i].y(), source[i].y(), 1e-6);
        }
        EXPECT_EQ(reloaded[0]->is_straight(), line->is_straight());
        EXPECT_EQ(reloaded[0]->is_wavy(), line->is_wavy());
    }
}

TEST(Read, ChordLineOffsetMillimetreUnitsSurvivePropertyOrderingAndReopen) {
    for (bool before : {false, true}) {
        auto xml = chordline_offset_fixture();
        xml.insert(before ? xml.find("<o1") : xml.find("</ChordLine>"), "<sizeIsSpatiumDependent>0</sizeIsSpatiumDependent>");
        auto document = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(document);
        auto lines = offset_test_lines(master_of(**document));
        ASSERT_EQ(lines.size(), 1u);
        ASSERT_FALSE(lines[0]->offset_is_spatium_dependent());
        EXPECT_NEAR(lines[0]->source_offsets()[3].x(), mu::engraving::dpmm, 1e-6);
        const auto source = lines[0]->source_offsets();
        for (auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
            auto saved = (*document)->export_score({.format = format, .native_version = "5.00"});
            ASSERT_TRUE(saved);
            auto reopened = g_engine->open(*saved, {.format = format});
            ASSERT_TRUE(reopened);
            auto again = offset_test_lines(master_of(**reopened));
            ASSERT_EQ(again.size(), 1u);
            EXPECT_FALSE(again[0]->offset_is_spatium_dependent());
            for (size_t i = 0; i < 4; ++i) {
                EXPECT_NEAR(again[0]->source_offsets()[i].x(), source[i].x(), 1e-6);
                EXPECT_NEAR(again[0]->source_offsets()[i].y(), source[i].y(), 1e-6);
            }
        }
    }
}

TEST(Read, ChordLineMixedSourcesRejectInBothOrders) {
    const std::string path = "<Path><Element type=\"0\" x=\"0\" y=\"0\"/><Element type=\"1\" x=\"1.5\" y=\"2.5\"/><Element type=\"1\" "
                             "x=\"3\" y=\"2.5\"/></Path>";
    for (bool first : {false, true}) {
        auto xml = chordline_offset_fixture();
        xml.insert(first ? xml.find("<o1") : xml.find("</ChordLine>"), path);
        auto document = g_engine->open(as_bytes(xml));
        ASSERT_FALSE(document);
        EXPECT_EQ(document.error().code, ErrorCode::INVALID_INPUT);
        EXPECT_NE(document.error().message.find("ChordLine"), std::string::npos);
    }
}

TEST(Read, ChordLinePhysicalOffsetsFollowBothSpatiumCallbacks) {
    for (bool independent : {false, true}) {
        auto xml = chordline_offset_fixture();
        if (independent) xml.insert(xml.find("</ChordLine>"), "<sizeIsSpatiumDependent>0</sizeIsSpatiumDependent>");
        auto document = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(document);
        auto lines = offset_test_lines(master_of(**document));
        ASSERT_EQ(lines.size(), 1u);
        auto *line = lines[0];
        const auto original = line->source_offsets();
        master_of(**document).spatium_changed(1.0, 1.25);
        line->staff()->set_local_spatium(1.0, 0.8, mu::engraving::Fraction(0, 1));
        for (size_t i = 0; i < 4; ++i) {
            EXPECT_NEAR(line->source_offsets()[i].x(), original[i].x(), 1e-9);
            EXPECT_NEAR(line->source_offsets()[i].y(), original[i].y(), 1e-9);
        }
        line->staff()->set_local_spatium(1.0, 0.75, mu::engraving::Fraction(0, 1));
        for (size_t i = 0; i < 4; ++i) {
            EXPECT_NEAR(line->source_offsets()[i].x(), original[i].x() * 0.75, 1e-9);
            EXPECT_NEAR(line->source_offsets()[i].y(), original[i].y() * 0.75, 1e-9);
        }
        auto saved = (*document)->export_score({.format = engrave::Format::MSCX, .native_version = "5.00"});
        ASSERT_TRUE(saved);
        auto reopened = g_engine->open(*saved);
        ASSERT_TRUE(reopened);
        auto again = offset_test_lines(master_of(**reopened));
        ASSERT_EQ(again.size(), 1u);
        for (size_t i = 0; i < 4; ++i) {
            EXPECT_NEAR(again[0]->source_offsets()[i].x(), original[i].x() * 0.75, 1e-6);
            EXPECT_NEAR(again[0]->source_offsets()[i].y(), original[i].y() * 0.75, 1e-6);
        }
    }
}

TEST(Read, ChordLineZeroMissingAndMalformedOffsets) {
    for (const std::string tags : {"", "<o1/>", "<o4 x=\"0\" y=\"0\"/>"}) {
        auto xml = chordline_offset_fixture();
        const auto begin = xml.find("<o1");
        xml.replace(begin, xml.find("<subtype>", begin) - begin, tags);
        auto document = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(document);
        auto lines = offset_test_lines(master_of(**document));
        ASSERT_EQ(lines.size(), 1u);
        EXPECT_EQ(lines[0]->has_source_offsets(), !tags.empty());
        EXPECT_EQ(lines[0]->source_offsets(), (loia::Array<muse::PointF, 4>{}));
        auto saved = (*document)->export_score({.format = engrave::Format::MSCX, .native_version = "5.00"});
        ASSERT_TRUE(saved);
        auto reopened = g_engine->open(*saved);
        ASSERT_TRUE(reopened);
        auto again = offset_test_lines(master_of(**reopened));
        ASSERT_EQ(again.size(), 1u);
        EXPECT_EQ(again[0]->has_source_offsets(), !tags.empty());
    }
    for (const std::string tags : {"<o1 x=\"nan\"/>", "<o1 x=\"1junk\"/>", "<o1 x=\"1e999\"/>", "<o1/><o1/>", "<o1><unexpected/></o1>",
                                   "<Path><Element type=\"2\" x=\"1\" y=\"1\"/></Path>", "<Path/><o1/>", "<o1/><Path/>"}) {
        SCOPED_TRACE(tags);
        auto xml = chordline_offset_fixture();
        const auto begin = xml.find("<o1");
        xml.replace(begin, xml.find("<subtype>", begin) - begin, tags);
        auto document = g_engine->open(as_bytes(xml));
        EXPECT_FALSE(document);
    }
}

TEST(Read, ChordLineActualGoldenTypedGeometry) {
    // Run with --corpus=<host>/fixtures/golden/chordline_path.mscx.
    const auto it = std::ranges::find_if(g_corpus, [](const auto &p) { return engrave::fs::filename(p) == "chordline_path.mscx"; });
    ASSERT_NE(it, g_corpus.end()) << "actual golden fixture must be supplied with --corpus";
    auto doc = open_path(*it);
    ASSERT_TRUE(doc);
    auto lines = offset_test_lines(master_of(**doc));
    ASSERT_FALSE(lines.empty());
    auto edited = std::ranges::find_if(lines, [](const auto *l) { return l->modified(); });
    ASSERT_NE(edited, lines.end());
    auto *line = *edited;
    EXPECT_FALSE(line->has_source_offsets());
    const auto path = line->ldata()->path;
    ASSERT_EQ(path.element_count(), 3u);
    EXPECT_EQ(path.element_at(0).type, muse::draw::PainterPath::ElementType::MOVE_TO_ELEMENT);
    for (size_t i = 1; i < 3; ++i) {
        EXPECT_EQ(path.element_at(i).type, muse::draw::PainterPath::ElementType::LINE_TO_ELEMENT);
        EXPECT_NEAR(path.element_at(i).x, 1.5 * i * line->spatium(), 1e-6);
        EXPECT_NEAR(path.element_at(i).y, 2.5 * line->spatium(), 1e-6);
    }
    for (auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
        auto saved = (*doc)->export_score({.format = format, .native_version = "5.00"});
        ASSERT_TRUE(saved);
        auto reopened = g_engine->open(*saved, {.format = format});
        ASSERT_TRUE(reopened);
        auto again = offset_test_lines(master_of(**reopened));
        auto found = std::ranges::find_if(again, [](const auto *l) { return l->modified(); });
        ASSERT_NE(found, again.end());
        ASSERT_EQ((*found)->ldata()->path.element_count(), path.element_count());
        for (size_t i = 0; i < path.element_count(); ++i) {
            const auto &p = (*found)->ldata()->path.element_at(i);
            EXPECT_EQ(p.type, path.element_at(i).type);
            EXPECT_NEAR(p.x, path.element_at(i).x, 1e-6);
            EXPECT_NEAR(p.y, path.element_at(i).y, 1e-6);
        }
    }
}

TEST(Read, SpannerRootStylesDoNotBecomeSegmentOverrides) {
    using namespace mu::engraving;
    auto opened = g_engine->open(write470_fixture());
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    std::unique_ptr<TextLine> line(Factory::create_text_line(master.dummy()));
    const Align alignment{AlignH::RIGHT, AlignV::BASELINE};
    ASSERT_TRUE(set_child_override(*line, {AuthoredChildRole::SPANNER_SEGMENT}, Pid::BEGIN_TEXT_ALIGN, PropertyValue::from_value(alignment),
                                   PropertyFlags::NOSTYLE));
    EXPECT_EQ(line->get_property(Pid::BEGIN_TEXT_ALIGN).value<Align>(), alignment);
    EXPECT_TRUE(line->authored_overrides.entries.empty());
    EXPECT_TRUE(line->authored_overrides.carriers.empty());
    std::unique_ptr<GuitarBend> bend(Factory::create_guitar_bend(master.dummy()));
    EXPECT_FALSE(set_child_override(*bend, {AuthoredChildRole::SPANNER_SEGMENT}, Pid::BEGIN_TEXT_ALIGN,
                                    PropertyValue::from_value(alignment), PropertyFlags::NOSTYLE));
    EXPECT_TRUE(bend->authored_overrides.entries.empty());
    EXPECT_TRUE(bend->authored_overrides.carriers.empty());
}

TEST(Read, SuppressedStemOverridesKeepPartLinksAcrossNativeSave) {
    using namespace mu::engraving;
    for (bool suppressed : {false, true}) {
        SCOPED_TRACE(suppressed);
        auto xml = legacy_segment_fixture("");
        xml.insert(xml.find("<Note>"), "<Stem><eid>F_F</eid><userLen>1.25</userLen><color r=\"20\" g=\"40\" b=\"60\" a=\"255\"/></Stem>");
        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        const auto chords = document.query({.types = loia::Vec<loia::String>::of("Chord"), .limit = 1});
        ASSERT_TRUE(chords);
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{chords->elements.front().id, "noStem", suppressed})}));
        const auto outline = document.outline();
        ASSERT_TRUE(outline);
        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(outline->parts.front().id)})}));
        const auto saved = document.export_score({.format = engrave::Format::MSCX});
        ASSERT_TRUE(saved);
        const std::string saved_xml(reinterpret_cast<const char *>(saved->data()), saved->size());
        EXPECT_NE(saved_xml.find("<linkedTo>F_F</linkedTo>"), std::string::npos);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        ASSERT_TRUE(reopened);
        ASSERT_TRUE((*reopened)->edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{chords->elements.front().id, "StemDirection", engrave::Enum{"down"}})}));
        auto &master = master_of(**reopened);
        ASSERT_FALSE(master.excerpts().empty());
        auto *part = master.excerpts().front()->excerpt_score();
        auto *clone = to_chord(part->first_measure()->first(SegmentType::CHORD_REST)->element(0));
        EXPECT_EQ(clone->stem_direction(), DirectionV::DOWN);
        EXPECT_EQ(clone->no_stem(), suppressed);
        EXPECT_DOUBLE_EQ(clone->stem_user_length().val(), 1.25);
        ASSERT_TRUE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
        const auto warm = (*reopened)->export_score({.format = engrave::Format::MSCX});
        ASSERT_TRUE(warm);
        const std::string warm_xml(reinterpret_cast<const char *>(warm->data()), warm->size());
        EXPECT_NE(warm_xml.find("<linkedTo>F_F</linkedTo>"), std::string::npos);
    }
}

TEST(Read, ParenthesisAndStemLinksFollowTheirChord) {
    using namespace mu::engraving;
    auto xml = parenthesis_link_fixture();
    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    auto *source = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    const auto outline = (*opened)->outline();
    ASSERT_TRUE(outline);
    ASSERT_TRUE(
        (*opened)->edit({loia::Vec<engrave::Op>::of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(outline->parts.front().id)})}));
    auto *part = master.excerpts().front()->excerpt_score();
    auto *clone = to_chord(part->first_measure()->first(SegmentType::CHORD_REST)->element(0));
    const auto linked = legacy_override_write(clone);
    EXPECT_NE(linked.find("<linkedTo>D_D</linkedTo>"), std::string::npos);
    EXPECT_NE(linked.find("<linkedTo>E_E</linkedTo>"), std::string::npos);
    EXPECT_NE(linked.find("<linkedTo>F_F</linkedTo>"), std::string::npos);
    EXPECT_EQ(legacy_override_write(clone, true).find("<linkedTo>"), std::string::npos);
    clone->unlink();
    const auto unlinked = legacy_override_write(clone);
    const auto group_start = unlinked.find("<NoteParenGroup>");
    ASSERT_NE(group_start, std::string::npos);
    EXPECT_EQ(unlinked.substr(group_start).find("<linkedTo>"), std::string::npos);
    const auto stem_start = unlinked.find("<Stem>");
    ASSERT_NE(stem_start, std::string::npos);
    EXPECT_EQ(unlinked.substr(stem_start, unlinked.find("</Stem>", stem_start) - stem_start).find("<linkedTo>"), std::string::npos);
    clone->link_to(source);
    EXPECT_EQ(legacy_override_write(clone), linked);
    clone->remove_note_parenthesis_info(&clone->note_parentheses().front());
    const auto shifted = legacy_override_write(clone);
    EXPECT_NE(shifted.find("<linkedTo>G_G</linkedTo>"), std::string::npos);
    EXPECT_NE(shifted.find("<linkedTo>H_H</linkedTo>"), std::string::npos);
    EXPECT_EQ(shifted.find("<linkedTo>D_D</linkedTo>"), std::string::npos);
    source->remove_note_parenthesis_info(&source->note_parentheses().back());
    const auto unmatched = legacy_override_write(clone);
    EXPECT_EQ(unmatched.substr(unmatched.find("<NoteParenGroup>")).find("<linkedTo>"), std::string::npos);
}

TEST(Read, RemovingParenthesisGroupRebuildsShapeAndClearsItsOffset) {
    using namespace mu::engraving;
    auto xml = parenthesis_link_fixture();
    xml.insert(xml.find("<eid>D_D</eid>") + 14, "<visible>0</visible>");
    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    ASSERT_TRUE((*opened)->edit(
        {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(chord->find_note(60)->eid()), "visible", false},
                                    engrave::SetProperty{engrave::from_engine(chord->find_note(60)->eid()), "visible", true})}));
    ASSERT_TRUE((*opened)->page_count());
    EXPECT_TRUE(chord->layout_parentheses().front().left.visible);
    chord->find_note(60)->set_parentheses_mode(ParenthesesMode::NONE, false);
    ASSERT_TRUE((*opened)->page_count());
    ASSERT_EQ(chord->layout_parentheses().size(), 1u);
    EXPECT_EQ(chord->layout_parentheses().front().left.offset, muse::PointF());
    EXPECT_EQ(chord->layout_parentheses().front().info.notes().front()->pitch(), 64);
}

TEST(Read, ParenthesisMembershipKeepsColdPartGroupsIndependent) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(parenthesis_link_fixture()));
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    const auto outline = (*opened)->outline();
    ASSERT_TRUE(outline);
    ASSERT_TRUE(
        (*opened)->edit({loia::Vec<engrave::Op>::of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(outline->parts.front().id)})}));
    auto *source = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    auto *part = master.excerpts().front()->excerpt_score();
    auto *clone = to_chord(part->first_measure()->first(SegmentType::CHORD_REST)->element(0));
    ASSERT_TRUE((*opened)->page_count());
    const AuthoredChildKey key{AuthoredChildRole::PAREN_LEFT, 0, 0, 1};
    source->set_stem_user_length(Spatium(0));
    muse::remove_if(source->authored_overrides.entries, [](const auto &entry) { return entry.child.role == AuthoredChildRole::STEM; });
    EXPECT_EQ(legacy_override_write(clone).find("<linkedTo>F_F</linkedTo>"), std::string::npos);
    const_cast<NoteParenthesisInfo &>(clone->note_parentheses().front()).insert_note(clone->find_note(64));
    source->find_note(60)->set_parentheses_mode(ParenthesesMode::NONE);
    ASSERT_EQ(clone->note_parentheses().front().notes().size(), 2u);
    EXPECT_EQ(clone->note_parentheses().front().notes().front()->pitch(), 60);
    EXPECT_EQ(clone->note_parentheses().front().notes().back()->pitch(), 64);
}

TEST(Read, CheckpointAfterRemovingRenderedGhostDoesNotReadCachedMembership) {
    using namespace mu::engraving;
    auto xml = legacy_segment_fixture("");
    xml.insert(xml.find("<Note>") + 6, "<ghost>1</ghost>");
    xml.insert(xml.find("</Note>") + 7, "<Note><pitch>64</pitch><tpc>18</tpc></Note>");
    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    ASSERT_TRUE((*opened)->page_count());
    auto *ghost = chord->find_note(60);
    ASSERT_NE(ghost, nullptr);
    const auto id = engrave::from_engine(ghost->eid());
    ASSERT_TRUE((*opened)->edit({loia::Vec<engrave::Op>::of(engrave::Remove{engrave::Ref{id}})}));
    ASSERT_TRUE((*opened)->checkpoint("removed ghost"));
    ASSERT_TRUE((*opened)->restore_checkpoint("removed ghost"));
    auto *restored = to_chord(master_of(**opened).first_measure()->first(SegmentType::CHORD_REST)->element(0));
    ASSERT_EQ(restored->notes().size(), 1u);
    EXPECT_EQ(restored->notes().front()->pitch(), 64);
    EXPECT_TRUE(restored->note_parentheses().empty());
}

TEST(Read, PublicTupletNumberStyleSavesAndReopensCold) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(s11_triplet_fixture()));
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    auto *tuplet = chord->tuplet();
    ASSERT_NE(tuplet, nullptr);
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(tuplet->eid()), "FONT_SIZE", 17.0})}));
    EXPECT_EQ(tuplet->number(), nullptr);
    auto saved = document.export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(saved);
    EXPECT_EQ(tuplet->number(), nullptr);
    auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
    ASSERT_TRUE(reopened);
    auto &copy = master_of(**reopened);
    auto *number_owner = to_chord(copy.first_measure()->first(SegmentType::CHORD_REST)->element(0))->tuplet();
    ASSERT_NE(number_owner, nullptr);
    EXPECT_EQ(number_owner->number(), nullptr);
    EXPECT_DOUBLE_EQ(number_owner->get_property(Pid::FONT_SIZE).to_double(), 17.0);
    EXPECT_EQ(number_owner->authored_overrides.find({AuthoredChildRole::TUPLET_NUMBER}, Pid::FONT_SIZE), nullptr);
    ASSERT_TRUE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
    ASSERT_NE(number_owner->number(), nullptr);
    EXPECT_DOUBLE_EQ(number_owner->number()->font_size, 17.0);
}

TEST(Read, StyleChangesDoNotAuthorOutputOverrides) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(s11_triplet_fixture()));
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetStyle{{}, "stemWidth", 0.1875})}));
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    master.scan_elements([](EngravingItem *item) {
        if (const auto *table = authored_override_table(item)) EXPECT_TRUE(table->entries.empty());
    });
    auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    ASSERT_NE(chord->stem(), nullptr);
    EXPECT_DOUBLE_EQ(chord->stem()->line_width.val(), 0.1875);
    ASSERT_NE(chord->tuplet(), nullptr);
    EXPECT_TRUE(chord->tuplet()->authored_overrides.entries.empty());
}

TEST(Read, ColdChildPositionResetAndRecreationRestorePinnedDefaults) {
    using namespace mu::engraving;
    for (const bool warm : {false, true}) {
        auto opened = g_engine->open(as_bytes(s11_triplet_fixture(true)));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
        const AuthoredChildKey key{AuthoredChildRole::STEM};
        ASSERT_NE(chord->authored_overrides.find(key, Pid::OFFSET), nullptr);
        EXPECT_EQ(chord->authored_overrides.find(key, Pid::OFFSET)->value, PropertyValue(PointF(0.75, -0.5)));
        if (warm) {
            ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
            EXPECT_EQ(chord->stem()->offset / master.style().spatium(), PointF(0.75, -0.5));
        }
        Reset::reset_all_positions(&master);
        auto saved = document.export_score({.format = engrave::Format::MSCX});
        ASSERT_TRUE(saved);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        ASSERT_TRUE(reopened);
        auto &copy = master_of(**reopened);
        auto *restored = to_chord(copy.first_measure()->first(SegmentType::CHORD_REST)->element(0));
        EXPECT_EQ(restored->stem(), nullptr);
        EXPECT_EQ(restored->authored_overrides.find(key, Pid::OFFSET), nullptr);
        for (int pass = 0; pass != 2; ++pass) {
            ASSERT_TRUE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
            ASSERT_NE(restored->stem(), nullptr);
            EXPECT_EQ(restored->stem()->offset, PointF());
            EXPECT_DOUBLE_EQ(restored->stem()->line_width.val(), 0.125);
            engrave::DocumentAccess::impl(**reopened).discard_layout_output(copy);
        }
    }
}

TEST(Read, GenericRestParenthesesKeepAuthoredColorWithoutTableCarriers) {
    using namespace mu::engraving;
    const std::string fixture = R"(<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff><StaffType group="pitched"/></Staff><Instrument id="piano"><Channel><program value="0"/></Channel></Instrument></Part>
<Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Rest><eid>R_R</eid><durationType>whole</durationType><Parenthesis><horizontalDirection>left</horizontalDirection>
<color r="24" g="80" b="120" a="255"/><offset x="0.5" y="-0.25"/></Parenthesis></Rest>
</voice></Measure></Staff></Score></museScore>)";
    for (const std::string version : {"4.60", "5.00"}) {
        auto xml = fixture;
        xml.replace(xml.find("5.00"), 4, version);
        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *rest = to_rest(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
        ASSERT_TRUE(document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(rest->eid()), "parentheses", engrave::Enum{"both"}})}));
        EXPECT_EQ(rest->parentheses_mode(), ParenthesesMode::BOTH);
        auto saved = document.export_score({.format = engrave::Format::MSCX});
        ASSERT_TRUE(saved);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        ASSERT_TRUE(reopened);
        auto &copy = master_of(**reopened);
        auto *restored = to_rest(copy.first_measure()->first(SegmentType::CHORD_REST)->element(0));
        for (const bool render : {false, true}) {
            if (render) ASSERT_TRUE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
            EXPECT_EQ(restored->parentheses_mode(), ParenthesesMode::BOTH);
            ASSERT_NE(restored->left_paren(), nullptr);
            ASSERT_NE(restored->right_paren(), nullptr);
            EXPECT_EQ(restored->left_paren()->color(), muse::draw::Color(24, 80, 120));
            EXPECT_EQ(restored->left_paren()->offset() / copy.style().spatium(), PointF(0.5, -0.25));
            for (auto role : {AuthoredChildRole::PAREN_LEFT, AuthoredChildRole::PAREN_RIGHT}) {
                EXPECT_EQ(restored->authored_overrides.carrier({role}), nullptr);
                EXPECT_FALSE(restored->authored_overrides.has_entries({role}));
            }
        }
    }
}

TEST(Read, GenericParenthesisPositionsResetColdAndWarmWithoutClearingAppearance) {
    using namespace mu::engraving;
    const std::string fixture = R"(<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff><StaffType group="pitched"/></Staff><Instrument id="piano"><Channel><program value="0"/></Channel></Instrument></Part>
<Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Rest><durationType>whole</durationType>
<Parenthesis><color r="24" g="80" b="120" a="255"/><offset x="0.5" y="-0.25"/><autoplace>0</autoplace></Parenthesis>
<Parenthesis><horizontalDirection>right</horizontalDirection><offset x="-1.25" y="0.75"/></Parenthesis>
</Rest></voice></Measure></Staff></Score></museScore>)";
    for (const std::string version : {"4.60", "5.00"}) {
        for (const bool warm : {false, true}) {
            auto xml = fixture;
            xml.replace(xml.find("5.00"), 4, version);
            auto opened = g_engine->open(as_bytes(xml));
            ASSERT_TRUE(opened);
            auto &master = master_of(**opened);
            auto *rest = to_rest(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
            ASSERT_NE(rest->left_paren(), nullptr);
            ASSERT_NE(rest->right_paren(), nullptr);
            EXPECT_EQ(rest->left_paren()->offset() / master.style().spatium(), PointF(0.5, -0.25));
            EXPECT_EQ(rest->right_paren()->offset() / master.style().spatium(), PointF(-1.25, 0.75));
            EXPECT_FALSE(rest->left_paren()->autoplace());
            if (warm) ASSERT_TRUE((*opened)->render({.format = engrave::RenderFormat::SVG}));
            Reset::reset_all_positions(&master);
            auto saved = (*opened)->export_score({.format = engrave::Format::MSCX});
            ASSERT_TRUE(saved);
            auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
            ASSERT_TRUE(reopened);
            auto &copy = master_of(**reopened);
            auto *restored = to_rest(copy.first_measure()->first(SegmentType::CHORD_REST)->element(0));
            for (int pass = 0; pass != 2; ++pass) {
                EXPECT_EQ(restored->parentheses_mode(), ParenthesesMode::BOTH);
                ASSERT_NE(restored->left_paren(), nullptr);
                ASSERT_NE(restored->right_paren(), nullptr);
                EXPECT_EQ(restored->left_paren()->offset(), PointF());
                EXPECT_EQ(restored->right_paren()->offset(), PointF());
                EXPECT_TRUE(restored->left_paren()->autoplace());
                EXPECT_EQ(restored->left_paren()->color(), muse::draw::Color(24, 80, 120));
                EXPECT_FALSE(restored->authored_overrides.has_entries({AuthoredChildRole::PAREN_LEFT}));
                EXPECT_FALSE(restored->authored_overrides.has_entries({AuthoredChildRole::PAREN_RIGHT}));
                ASSERT_TRUE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
                engrave::DocumentAccess::impl(**reopened).discard_layout_output(copy);
            }
        }
    }
}

TEST(Read, GenericParenthesisVisibilityIsIndependentOfOwnerTagOrder) {
    using namespace mu::engraving;
    for (const std::string version : {"4.60", "5.00"}) {
        for (const bool child_visible : {false, true}) {
            for (const bool owner_first : {false, true}) {
                const auto owner = std::string("<visible>") + (child_visible ? "0" : "1") + "</visible>";
                const auto child = std::string("<Parenthesis><visible>") + (child_visible ? "1" : "0") + "</visible></Parenthesis>";
                const auto xml = std::string("<museScore version=\"") + version + R"("><Score><Division>480</Division>
<Part><Staff><StaffType group="pitched"/></Staff><Instrument id="piano"><Channel><program value="0"/></Channel></Instrument></Part>
<Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Rest><durationType>whole</durationType>)" +
                                 (owner_first ? owner + child : child + owner) + "</Rest></voice></Measure></Staff></Score></museScore>";
                auto opened = g_engine->open(as_bytes(xml));
                ASSERT_TRUE(opened);
                const auto check = [&](MasterScore &score) {
                    const auto *rest = to_rest(score.first_measure()->first(SegmentType::CHORD_REST)->element(0));
                    EXPECT_EQ(rest->visible(), !child_visible);
                    EXPECT_EQ(rest->parentheses_mode(), ParenthesesMode::LEFT);
                    ASSERT_NE(rest->left_paren(), nullptr);
                    EXPECT_EQ(rest->left_paren()->visible(), child_visible);
                    EXPECT_FALSE(rest->authored_overrides.has_entries({AuthoredChildRole::PAREN_LEFT}));
                };
                check(master_of(**opened));
                auto saved = (*opened)->export_score({.format = engrave::Format::MSCX});
                ASSERT_TRUE(saved);
                auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
                ASSERT_TRUE(reopened);
                check(master_of(**reopened));
                ASSERT_TRUE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
                check(master_of(**reopened));
            }
        }
    }
}

TEST(Read, LinkedRestParenthesesSaveAfterPublicMasterAndPartEdits) {
    using namespace mu::engraving;
    const std::string fixture = R"(<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff><StaffType group="pitched"/></Staff><Instrument id="piano"><Channel><program value="0"/></Channel></Instrument></Part>
<Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Rest><durationType>whole</durationType></Rest></voice></Measure></Staff></Score></museScore>)";
    for (const bool from_part : {false, true}) {
        auto opened = g_engine->open(as_bytes(fixture));
        ASSERT_TRUE(opened);
        auto &master = master_of(**opened);
        const auto outline = (*opened)->outline();
        ASSERT_TRUE(outline);
        ASSERT_TRUE((*opened)->edit(
            {loia::Vec<engrave::Op>::of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(outline->parts.front().id)})}));
        auto *part = master.excerpts().front()->excerpt_score();
        auto *score = from_part ? part : &master;
        auto *rest = to_rest(score->first_measure()->first(SegmentType::CHORD_REST)->element(0));
        ASSERT_TRUE((*opened)->edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(rest->eid()), "parentheses", engrave::Enum{"both"}})}));
        auto saved = (*opened)->export_score({.format = engrave::Format::MSCX});
        ASSERT_TRUE(saved) << saved.error().message.c_str();
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        ASSERT_TRUE(reopened) << reopened.error().message.c_str();
        auto &copy = master_of(**reopened);
        ASSERT_EQ(copy.excerpts().size(), 1u);
        for (auto *linked_score : {static_cast<Score *>(&copy), copy.excerpts().front()->excerpt_score()}) {
            const auto *restored = to_rest(linked_score->first_measure()->first(SegmentType::CHORD_REST)->element(0));
            EXPECT_EQ(restored->parentheses_mode(), ParenthesesMode::BOTH);
            ASSERT_NE(restored->left_paren(), nullptr);
            ASSERT_NE(restored->right_paren(), nullptr);
            EXPECT_TRUE(restored->left_paren()->eid().is_valid());
            EXPECT_TRUE(restored->right_paren()->eid().is_valid());
            EXPECT_FALSE(restored->authored_overrides.has_entries({AuthoredChildRole::PAREN_LEFT}));
            EXPECT_FALSE(restored->authored_overrides.has_entries({AuthoredChildRole::PAREN_RIGHT}));
        }
        ASSERT_TRUE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
    }
}

TEST(Read, OwnerColorKeepsGeneratedStemAndDotDefaultsAfterColdSave) {
    using namespace mu::engraving;
    auto xml = legacy_segment_fixture("");
    const auto at = xml.find("<durationType>half</durationType>");
    xml.replace(at, 33, "<durationType>quarter</durationType><dots>1</dots>");
    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    ASSERT_TRUE((*opened)->edit(
        {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(chord->eid()), "color", engrave::Color{24, 80, 120}})}));
    auto saved = (*opened)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(saved);
    auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
    ASSERT_TRUE(reopened);
    auto &copy = master_of(**reopened);
    auto *restored = to_chord(copy.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    EXPECT_EQ(restored->notes().front()->color(), muse::draw::Color(24, 80, 120));
    for (int cycle = 0; cycle != 2; ++cycle) {
        ASSERT_TRUE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
        ASSERT_NE(restored->stem(), nullptr);
        EXPECT_EQ(restored->stem()->color, muse::draw::Color(0, 0, 0));
        auto *note = restored->notes().front();
        ASSERT_NE(note->dot(0), nullptr);
        EXPECT_EQ(note->dot(0)->color, muse::draw::Color(0, 0, 0));
        EXPECT_EQ(note->authored_overrides.find({AuthoredChildRole::DOT}, Pid::COLOR), nullptr);
        EXPECT_EQ(restored->authored_overrides.find({AuthoredChildRole::STEM}, Pid::COLOR), nullptr);
        engrave::DocumentAccess::impl(**reopened).discard_layout_output(copy);
    }
}

TEST(Read, SegmentTextUsesTheAuthoredTextStyleDefaultsAfterRecreation) {
    using namespace mu::engraving;
    auto xml = legacy_segment_fixture("");
    xml.insert(xml.find("<Note>") + 6, "<eid>N_N</eid>");
    xml.insert(xml.rfind("<Note>") + 6, "<eid>O_O</eid>");
    xml.insert(xml.rfind("</Note>"), R"(<GuitarBend><eid>F_F</eid><track>0</track>
<startElement>N_N</startElement><endElement>O_O</endElement><Segment/></GuitarBend>)");
    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    auto *bend = static_cast<GuitarBend *>(master.eid_register()->item_from_eid(EID::from_std_string(std::string_view("F_F"))));
    ASSERT_NE(bend, nullptr);
    ASSERT_TRUE((*opened)->edit(
        {loia::Vec<engrave::Op>::of(engrave::SetStyle{{}, "titleFontSize", 23.0}, engrave::SetStyle{{}, "bendFontSize", 11.0})}));
    const AuthoredChildKey text{AuthoredChildRole::SEGMENT_TEXT};
    ASSERT_TRUE(set_child_override(*bend, text, Pid::TEXT_STYLE, PropertyValue::from_value(TextStyleType::TITLE), PropertyFlags::NOSTYLE));
    auto saved = (*opened)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(saved);
    auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
    ASSERT_TRUE(reopened);
    auto &copy = master_of(**reopened);
    auto *restored = static_cast<GuitarBend *>(copy.eid_register()->item_from_eid(EID::from_std_string(std::string_view("F_F"))));
    ASSERT_NE(restored, nullptr);
    EXPECT_EQ(restored->authored_overrides.find(text, Pid::FONT_SIZE), nullptr);
    for (int pass = 0; pass != 2; ++pass) {
        ASSERT_TRUE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
        const auto *bseg = restored->front_bend_segment();
        ASSERT_NE(bseg, nullptr);
        ASSERT_TRUE(bseg->bend_text.has_value());
        EXPECT_EQ(bseg->bend_text->text_style_type, TextStyleType::TITLE);
        EXPECT_DOUBLE_EQ(bseg->bend_text->font_size, 23.0);
        engrave::DocumentAccess::impl(**reopened).discard_layout_output(copy);
    }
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
