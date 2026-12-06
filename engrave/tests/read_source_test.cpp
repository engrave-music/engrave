#include <loia/flat_set.h>
#include <loia/hash_map.h>

#include "engraving/infrastructure/domchildren.h"
#include "read_test_fixture.h"

using namespace read_test;

TEST(Read, BendGhostStateIsNormalizedBeforeFirstRender) {
    ItemLayoutSpy spy;
    auto opened = g_engine->open(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/bend.gp"));
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    const auto before = music::dump_json(music::semantic_dump(&master), 1);
    int found = 0;
    for (auto *object : engrave::document_objects(master)) {
        if (!object->is_note()) continue;
        auto *note = mu::engraving::to_note(object);
        if (note->chord()->is_grace() && note->bend_for() && note->bend_for()->bend_type() == mu::engraving::GuitarBendType::PRE_BEND &&
            ((note->tick().ticks() == 3840 && note->pitch() == 57) || (note->tick().ticks() == 4800 && note->pitch() == 53))) {
            EXPECT_TRUE(note->ghost());
            ++found;
        }
    }
    EXPECT_EQ(found, 2);
    EXPECT_EQ(ItemLayoutSpy::count, 0u);
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    EXPECT_EQ(music::dump_json(music::semantic_dump(&master), 1), before);
}

TEST(Read, ParenthesizedPrebendsKeepPerStaffGhostState) {
    auto opened = g_engine->open(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/tab_grace_prebend.mscx"));
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    std::vector<std::pair<mu::engraving::Note *, bool>> ghosts;
    for (auto *object : engrave::document_objects(master)) {
        if (object->is_note()) ghosts.emplace_back(mu::engraving::to_note(object), mu::engraving::to_note(object)->ghost());
    }
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    for (const auto &[note, ghost] : ghosts) EXPECT_EQ(note->ghost(), ghost);
}

TEST(Read, LiveVersionAndRevisionMacrosKeepSourceProvenanceAfterEdit) {
    using namespace mu::engraving;
    auto source = read_text(write470_fixture());
    source.insert(source.find("<Score>"), "<programRevision>abcdef1</programRevision>");
    auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    master.style().set(Sid::ODD_HEADER_C, loia::String("$v / $r"));
    master.set_layout_all();
    const auto version = master.mscore_version();
    const auto revision = master.mscore_revision();
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    auto *header = master.pages().front()->header_text(1);
    ASSERT_NE(header, nullptr);
    const auto before = header->plain_text();
    EXPECT_TRUE(before.contains(version));
    EXPECT_TRUE(before.contains("abcdef1"));
    auto *note = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0))->notes().front();
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetPitch{engrave::from_engine(note->eid()), 64})}));
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    EXPECT_EQ(master.pages().front()->header_text(1)->plain_text(), before);
    EXPECT_EQ(master.mscore_version(), version);
    EXPECT_EQ(master.mscore_revision(), revision);
}

TEST(Read, SourceTextResetPreservesCharactersWithoutLayout) {
    using namespace mu::engraving;
    for (const char *property : {"fontStyle", "FONT_SIZE", "family"}) {
        for (bool together : {false, true}) {
            SCOPED_TRACE(loia::format("{} batch={}", property, together).c_str());
            ItemLayoutSpy spy;
            auto opened = g_engine->open(as_bytes(formatted_text_fixture()), {.format = engrave::Format::MSCX});
            ASSERT_TRUE(opened);
            auto &document = **opened;
            auto &master = master_of(document);
            auto *text = staff_text_of(master);
            ASSERT_NE(text, nullptr);
            const auto id = engrave::from_engine(text->eid());
            const engrave::Op set = engrave::SetProperty{id, "text", loia::String("<b>hello</b>\nworld <sym>accidentalSharp</sym>")};
            const engrave::Op reset = engrave::ResetProperty{id, property};
            if (together)
                ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(set, reset)}));
            else {
                ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(set)}));
                ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(reset)}));
            }
            EXPECT_TRUE(text->xml_text().contains("hello"));
            EXPECT_TRUE(text->xml_text().contains("world"));
            EXPECT_TRUE(text->xml_text().contains("<sym>accidentalSharp</sym>"));
            EXPECT_EQ(text->plain_text(), "hello\nworld \uE262");
            EXPECT_EQ(text->property_flags(engrave::api::pid_of(property)), PropertyFlags::STYLED);
            EXPECT_EQ(ItemLayoutSpy::count, 0u);
            EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
        }
    }
}

TEST(Read, LongSourceTextPreservesFormattedBlocks) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(formatted_text_fixture()), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto *text = staff_text_of(master_of(**opened));
    ASSERT_NE(text, nullptr);

    const loia::String long_run = loia::String::repeated('x', 65'536);
    const loia::String markup = "<b>" + long_run + "&lt;\U0001D11E</b>\n\n<i>tail</i><sym>accidentalSharp</sym>";
    text->set_xml_text(markup);
    TextBase::LayoutData data;
    const auto start = loia::SteadyClock::now();
    text->create_blocks(&data, true);
    const auto plain = text->plain_text();
    const auto elapsed = loia::SteadyClock::now() - start;
    RecordProperty("parse_and_read_ms", elapsed.as_s_f64() * 1000.0);
    EXPECT_LT(elapsed, loia::Duration::s(1));

    EXPECT_EQ(text->xml_text(), markup);
    EXPECT_EQ(plain, long_run + "<\U0001D11E\n\ntail\uE262");
    ASSERT_EQ(data.rows(), 3u);
    EXPECT_TRUE(data.blocks[0].eol());
    ASSERT_EQ(data.blocks[0].fragments().size(), 1u);
    const auto &first = data.blocks[0].fragments().front();
    EXPECT_EQ(first.text, long_run + "<\U0001D11E");
    EXPECT_EQ(data.blocks[0].columns(), 65'538u);
    EXPECT_TRUE(first.format.bold());
    EXPECT_TRUE(data.blocks[1].eol());
    ASSERT_EQ(data.blocks[1].fragments().size(), 1u);
    EXPECT_TRUE(data.blocks[1].fragments().front().text.empty());
    EXPECT_FALSE(data.blocks[1].fragments().front().format.bold());
    EXPECT_FALSE(data.blocks[2].eol());
    ASSERT_EQ(data.blocks[2].fragments().size(), 2u);
    EXPECT_EQ(data.blocks[2].fragments().front().text, "tail");
    EXPECT_TRUE(data.blocks[2].fragments().front().format.italic());
    EXPECT_EQ(data.blocks[2].fragments().back().format.font_family(), "ScoreText");
}

TEST(Read, SourceTextFormattingReadsAgreeBeforeAndAfterRender) {
    using namespace mu::engraving;
    auto source = formatted_text_fixture();
    const auto begin = source.find("<text><b>");
    const auto end = source.find("</text>", begin);
    source.replace(begin, end - begin, "<text><b><font size=\"20\"/><font face=\"Leland Text\"/><sup>hello</sup></b>");
    ItemLayoutSpy spy;
    auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *text = staff_text_of(master);
    ASSERT_NE(text, nullptr);
    const auto markup = text->xml_text();
    const auto flags = text->property_flags(Pid::FONT_FACE);
    const auto id = engrave::from_engine(text->eid());
    const auto properties = loia::Vec<loia::String>::of("fontStyle", "FONT_SIZE", "family", "TEXT_SCRIPT_ALIGN");
    const auto before = document.get(id, properties);
    ASSERT_TRUE(before) << before.error().message.c_str();
    EXPECT_EQ(text->get_property(Pid::FONT_STYLE).to_int(), static_cast<int>(FontStyle::BOLD));
    EXPECT_EQ(text->get_property(Pid::FONT_SIZE).to_double(), 20.0);
    EXPECT_EQ(text->get_property(Pid::FONT_FACE).value<loia::String>(), "Leland Text");
    EXPECT_EQ(text->get_property(Pid::TEXT_SCRIPT_ALIGN).value<VerticalAlignment>(), VerticalAlignment::ALIGN_SUPER_SCRIPT);
    EXPECT_EQ(ItemLayoutSpy::count, 0u);
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    const auto after = document.get(id, properties);
    ASSERT_TRUE(after);
    ASSERT_EQ(before->size(), after->size());
    for (std::size_t i = 0; i < before->size(); ++i) {
        EXPECT_EQ((*before)[i].value, (*after)[i].value);
        EXPECT_EQ((*before)[i].styled, (*after)[i].styled);
    }
    EXPECT_EQ(text->xml_text(), markup);
    EXPECT_EQ(text->property_flags(Pid::FONT_FACE), flags);
}

TEST(Read, UnchangedSourceFormattingPreservesMarkupAndUnlaidConstruction) {
    using namespace mu::engraving;
    auto source = formatted_text_fixture();
    const auto begin = source.find("<text><b>");
    const auto end = source.find("</text>", begin);
    source.replace(begin, end - begin, "<text><sym>metNoteQuarterUp</sym> = 120");
    ItemLayoutSpy spy;
    auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *text = staff_text_of(master);
    ASSERT_NE(text, nullptr);
    const auto markup = text->xml_text();
    const auto id = engrave::from_engine(text->eid());
    ASSERT_TRUE(document.edit(
        {loia::Vec<engrave::Op>::of(engrave::SetProperty{id, "FONT_SIZE", text->size()}, engrave::SetProperty{id, "family", text->family()},
                                    engrave::SetProperty{id, "fontStyle", std::int64_t(text->font_style())})}));
    EXPECT_EQ(text->xml_text(), markup);
    std::unique_ptr<Dynamic> unlaid(Factory::create_dynamic(master.dummy()));
    EXPECT_FALSE(unlaid->has_layout_data());
    EXPECT_EQ(ItemLayoutSpy::count, 0u);
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
}

TEST(Read, WholeTextFormattingMatchesEagerSourceAndRenderWithoutItemLayout) {
    using namespace mu::engraving;
    loia::Vec<loia::Vec<loia::u8>> pages;
    loia::String markup;
    for (bool eager : {true, false}) {
        auto source = formatted_text_fixture();
        source.insert(source.find("world") + 5, " <sym>noteheadDoubleWholeAlt</sym><sym>accidentalSharp</sym>");
        auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *text = staff_text_of(master);
        ASSERT_NE(text, nullptr);
        const auto id = engrave::from_engine(text->eid());
        if (eager) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        const auto count = master.layout_state.whole_count + master.layout_state.range_count;
        {
            ItemLayoutSpy spy;
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{id, "FONT_SIZE", 14.0},
                                                                  engrave::SetProperty{id, "family", loia::String("Leland Text")},
                                                                  engrave::SetProperty{id, "fontStyle", std::int64_t(0)})}));
            EXPECT_EQ(text->get_property(Pid::FONT_SIZE).to_double(), 14.0);
            EXPECT_EQ(text->get_property(Pid::FONT_FACE).value<loia::String>(), "Leland Text");
            EXPECT_EQ(text->get_property(Pid::FONT_STYLE).to_int(), 0);
            EXPECT_FALSE(text->xml_text().contains("<b>"));
            EXPECT_TRUE(text->plain_text().starts_with("hello\nworld "));
            EXPECT_TRUE(text->xml_text().contains("<sym>noteheadDoubleWholeAlt</sym><sym>accidentalSharp</sym>"));
            EXPECT_EQ(ItemLayoutSpy::count, 0u);
            EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
        }
        auto rendered = document.render({.format = engrave::RenderFormat::SVG});
        ASSERT_TRUE(rendered);
        if (eager) {
            pages = rendered->pages;
            markup = text->xml_text();
        } else {
            EXPECT_EQ(text->xml_text(), markup);
            EXPECT_EQ(rendered->pages, pages);
        }
    }
}

TEST(Read, PlaybackNoteheadUsesSourceSchemeWithoutDisplayData) {
    using namespace mu::engraving;
    using namespace muse::mpe;
    auto opened = g_engine->open(write470_fixture());
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    auto *note = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0))->notes().front();
    note->set_head_scheme(NoteHeadScheme::HEAD_SHAPE_NOTE_7_AIKIN);
    auto profile = loia::make_arc<ArticulationsProfile>();
    ArticulationPattern pattern;
    pattern.emplace(0, ArticulationPatternSegment(ArrangementPattern(hundred_percent, 0),
                                                  PitchPattern(ArticulationMap::expected_size, ten_percent, 0),
                                                  ExpressionPattern(ArticulationMap::expected_size, ten_percent, 0)));
    profile->set_pattern(ArticulationType::TRIANGLE_UP_NOTE, pattern);
    RenderingContext context{.profile = profile};
    ArticulationMap fresh;
    NoteArticulationsParser::parse_note_head(note, context, fresh);
    EXPECT_TRUE(fresh.contains(ArticulationType::TRIANGLE_UP_NOTE));
    EXPECT_FALSE(note->has_layout_data());
    note->mutldata()->cached_notehead_sym.set_value(SymId::NOTEHEAD_X_BLACK);
    ArticulationMap stale;
    NoteArticulationsParser::parse_note_head(note, context, stale);
    EXPECT_TRUE(stale.contains(ArticulationType::TRIANGLE_UP_NOTE));
    EXPECT_FALSE(stale.contains(ArticulationType::CROSS_NOTE));
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
}

TEST(Read, HairpinEndpointUsesSourceVoiceAndPlacementBeforeLayout) {
    using namespace mu::engraving;
    auto opened = g_engine->open(write470_fixture());
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    auto *segment = master.first_measure()->first(SegmentType::CHORD_REST);
    std::unique_ptr<Hairpin> hairpin(Factory::create_hairpin(master.dummy()));
    hairpin->set_track(0);
    hairpin->set_tick(Fraction(0, 1));
    hairpin->set_ticks(Fraction(0, 1));
    hairpin->set_placement(PlacementV::BELOW);
    auto *dynamic = Factory::create_dynamic(segment);
    dynamic->set_track(0);
    dynamic->set_placement(PlacementV::BELOW);
    dynamic->set_dynamic_type(DynamicType::F);
    segment->add(dynamic);
    EXPECT_EQ(hairpin->find_end_dynamic_or_expression(PlacementV::BELOW, false, true), dynamic);
    EXPECT_EQ(hairpin->find_end_dynamic_or_expression(PlacementV::ABOVE, false, true), nullptr);
    EXPECT_FALSE(dynamic->has_layout_data());
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
}

TEST(Read, OutlineCountsAreAbsentUntilCurrentAndMetadataIgnoresDisplayPositions) {
    using namespace mu::engraving;
    auto source = read_text(write470_fixture());
    for (const char *key : {"composer", "workTitle"}) {
        const auto begin = source.find(std::string("<metaTag name=\"") + key + "\">");
        source.erase(begin, source.find("</metaTag>", begin) + std::string("</metaTag>").size() - begin);
    }
    source.insert(source.rfind("<Staff id=\"1\">") + std::string("<Staff id=\"1\">").size(),
                  "<VBox>"
                  "<Text><style>Frame</style><fontSize>20</fontSize><text>First title</text></Text>"
                  "<Text><style>Frame</style><fontSize>20</fontSize><text>Second title</text></Text>"
                  "<Text><style>Frame</style><align>right,top</align><text>Source composer</text></Text>"
                  "</VBox>");
    auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    ItemLayoutSpy spy;
    auto initial = document.outline();
    ASSERT_TRUE(initial);
    EXPECT_EQ(initial->title, "First title");
    EXPECT_EQ(initial->composer, "Source composer");
    EXPECT_FALSE(initial->pages.has_value());
    int index = 0;
    for (auto *item : master.first()->el()) {
        item->set_pos(PointF(10000 - index * 1000, -1000 * index));
        ++index;
    }
    auto moved = document.outline();
    ASSERT_TRUE(moved);
    EXPECT_EQ(moved->title, initial->title);
    EXPECT_EQ(moved->composer, initial->composer);
    EXPECT_EQ(ItemLayoutSpy::count, 0u);
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
    auto count = document.page_count();
    ASSERT_TRUE(count);
    auto current = document.outline();
    ASSERT_TRUE(current);
    EXPECT_EQ(current->pages, *count);
    EXPECT_EQ(current->title, initial->title);
    const auto notes = document.query({.types = loia::Vec<loia::String>::of("Note"), .limit = 1});
    ASSERT_TRUE(notes);
    ASSERT_FALSE(notes->elements.empty());
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetPitch{notes->elements.front().id, 67})}));
    auto dirty = document.outline();
    ASSERT_TRUE(dirty);
    EXPECT_FALSE(dirty->pages.has_value());
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 1u);
}

TEST(Read, FingeringSourceReadsDeferLayoutUntilGeometryAddresses) {
    using namespace mu::engraving;
    auto source = read_text(write470_fixture());
    source.insert(source.find("</Measure>"), "<voice><Chord><durationType>whole</durationType><Note><pitch>48</pitch><tpc>14</tpc>"
                                             "<Fingering><text>1</text></Fingering></Note></Chord></voice>");
    auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto fingers = document.query({.types = loia::Vec<loia::String>::of("Fingering"), .props = loia::Vec<loia::String>::of("placement")});
    ASSERT_TRUE(fingers);
    ASSERT_EQ(fingers->elements.size(), 1u);
    const auto id = fingers->elements.front().id;
    for (bool warm : {false, true}) {
        SCOPED_TRACE(warm);
        const auto layouts = master.layout_state.whole_count + master.layout_state.range_count;
        const auto placement = document.get(id, loia::Vec<loia::String>::of("placement"));
        ASSERT_TRUE(placement);
        EXPECT_EQ(loia::get<engrave::Enum>(placement->front().value).token, "above");
        EXPECT_TRUE(placement->front().is_default);
        const auto query =
            document.query({.types = loia::Vec<loia::String>::of("Fingering"), .props = loia::Vec<loia::String>::of("placement")});
        ASSERT_TRUE(query);
        EXPECT_EQ(loia::get<engrave::Enum>(query->elements.front().props.front().value).token, "above");
        EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, layouts);
        if (!warm) {
            EXPECT_FALSE(document.outline()->pages.has_value());
            ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        }
    }
    const auto resolved = engrave::resolve(master, id);
    ASSERT_TRUE(resolved);
    EXPECT_EQ(to_fingering(resolved->object)->placement(), PlacementV::BELOW);
    const auto saved = document.export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(saved);
    const std::string saved_xml(reinterpret_cast<const char *>(saved->data()), saved->size());
    const auto begin = saved_xml.find("<Fingering>");
    ASSERT_NE(begin, std::string::npos);
    EXPECT_EQ(saved_xml.substr(begin, saved_xml.find("</Fingering>", begin) - begin).find("<placement>"), std::string::npos);
    master.invalidate_layout(Fraction(0, 1), Fraction(-1, 1));
    ASSERT_TRUE(document.get(engrave::Address{engrave::PageAddress{}}, loia::Vec<loia::String>::of("visible")));
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 2u);
    master.invalidate_layout(Fraction(0, 1), Fraction(-1, 1));
    ASSERT_TRUE(document.get(engrave::Address{engrave::SystemAddress{}}, loia::Vec<loia::String>::of("visible")));
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 3u);
}

TEST(Read, SourceSemanticDumpIsUnchangedByRendering) {
    const std::string_view root = ENGRAVE_TEST_SOURCE_ROOT;
    for (const auto &path : {engrave::fs::join(root, "src/importexport/mnx/tests/data/project_examples/bowDirection.mnx"),
                             engrave::fs::join(root, "tests/data/inputs/golden/hairpins_and_repeats.mscx"),
                             engrave::fs::join(root, "tests/data/inputs/golden/tab_grace_prebend.mscx")}) {
        SCOPED_TRACE(path.c_str());
        auto opened = g_engine->open(path);
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        auto &document = **opened;
        const auto cold = music::semantic_dump(&master_of(document));
        ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        EXPECT_TRUE(music::json_equal(cold, music::semantic_dump(&master_of(document))));
    }
}

TEST(Read, ExplicitFingeringPlacementSurvivesColdAndWarmSave) {
    using namespace mu::engraving;
    auto source = read_text(write470_fixture());
    source.insert(source.find("</Measure>"), "<voice><Chord><durationType>whole</durationType><Note><pitch>48</pitch><tpc>14</tpc>"
                                             "<Fingering><placement>above</placement><text>1</text></Fingering></Note></Chord></voice>");
    auto opened = g_engine->open(as_bytes(source));
    ASSERT_TRUE(opened);
    auto &document = **opened;
    const auto cold = document.export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(cold);
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    const auto warm = document.export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(warm);
    EXPECT_EQ(*cold, *warm);
    const std::string xml(reinterpret_cast<const char *>(cold->data()), cold->size());
    EXPECT_NE(xml.find("<placement>above</placement>"), std::string::npos);
    auto reopened = g_engine->open(*cold, {.format = engrave::Format::MSCX});
    ASSERT_TRUE(reopened);
    ASSERT_TRUE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
    const auto query =
        (*reopened)->query({.types = loia::Vec<loia::String>::of("Fingering"), .props = loia::Vec<loia::String>::of("placement")});
    ASSERT_TRUE(query);
    ASSERT_EQ(query->elements.size(), 1u);
    EXPECT_EQ(loia::get<engrave::Enum>(query->elements.front().props.front().value).token, "above");
    const auto resolved = engrave::resolve(master_of(**reopened), query->elements.front().id);
    ASSERT_TRUE(resolved);
    EXPECT_EQ(to_fingering(resolved->object)->property_flags(Pid::PLACEMENT), PropertyFlags::UNSTYLED);
    EXPECT_EQ(to_fingering(resolved->object)->placement(), PlacementV::ABOVE);
}

TEST(Read, SpannerSegmentAddressPreparesFreshDisplaySegments) {
    auto opened = g_engine->open(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/hairpins_and_repeats.mscx"));
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto spanners = master.spanner_list();
    ASSERT_FALSE(spanners.empty());
    const auto id = engrave::from_engine(spanners.front()->eid());
    ASSERT_TRUE(document.get(engrave::Address{engrave::SpannerSegmentAddress{id, 0}}, loia::Vec<loia::String>::of("visible")));
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 1u);
    master.invalidate_layout(mu::engraving::Fraction(0, 1), mu::engraving::Fraction(-1, 1));
    ASSERT_TRUE(document.get(engrave::Address{engrave::SpannerSegmentAddress{id, 0}}, loia::Vec<loia::String>::of("visible")));
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 2u);
}

TEST(Read, SpannerSegmentAddressReadsAndRejectsEdits) {
    const auto find_prop = [](const loia::Vec<engrave::PropertyRead> &props, loia::StrView name) -> const engrave::PropertyRead * {
        for (const auto &prop : props) {
            if (prop.name == name) return &prop;
        }
        return nullptr;
    };

    {
        auto opened = g_engine->open(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/hairpins_and_repeats.mscx"));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        const auto hairpins = document.query({.types = loia::Vec<loia::String>::of("HairPin")});
        ASSERT_TRUE(hairpins);
        ASSERT_FALSE(hairpins->elements.empty());
        const auto id = hairpins->elements.front().id;

        // Cold/dirty score must still reject a valid SpannerSegmentAddress edit as INVALID_ARGUMENT.
        ASSERT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
        const auto edit_cold = document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::Address{engrave::SpannerSegmentAddress{id, 0}}, "visible", false})});
        ASSERT_FALSE(edit_cold);
        EXPECT_EQ(edit_cold.error().code, engrave::ErrorCode::INVALID_ARGUMENT);
        EXPECT_TRUE(edit_cold.error().message.contains("layout builds this element"));

        engrave::DocumentAccess::impl(document).discard_layout_output(master);
        const auto edit_after_discard = document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::Address{engrave::SpannerSegmentAddress{id, 0}}, "visible", false})});
        ASSERT_FALSE(edit_after_discard);
        EXPECT_EQ(edit_after_discard.error().code, engrave::ErrorCode::INVALID_ARGUMENT);
        EXPECT_TRUE(edit_after_discard.error().message.contains("layout builds this element"));

        engrave::DocumentAccess::impl(document).discard_layout_output(master);
        const auto edit_oob_cold = document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::Address{engrave::SpannerSegmentAddress{id, 99}}, "visible", false})});
        ASSERT_FALSE(edit_oob_cold);
        EXPECT_EQ(edit_oob_cold.error().code, engrave::ErrorCode::STALE_HANDLE);
    }

    {
        auto opened = g_engine->open(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/hairpins_and_repeats.mscx"));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        const auto hairpins = document.query({.types = loia::Vec<loia::String>::of("HairPin")});
        ASSERT_TRUE(hairpins);
        ASSERT_FALSE(hairpins->elements.empty());
        const auto id = hairpins->elements.front().id;

        const auto all = document.get(engrave::Address{engrave::SpannerSegmentAddress{id, 0}});
        ASSERT_TRUE(all) << all.error().message.c_str();
        EXPECT_EQ(all->size(), 19u);
        const auto *min_dist = find_prop(*all, "minDistance");
        ASSERT_NE(min_dist, nullptr);
        EXPECT_TRUE(min_dist->styled);
        EXPECT_TRUE(min_dist->is_default);
        const auto *visible = find_prop(*all, "visible");
        ASSERT_NE(visible, nullptr);
        EXPECT_TRUE(loia::get<bool>(visible->value));
        EXPECT_TRUE(visible->is_default);
        EXPECT_FALSE(visible->styled);

        const auto oob = document.get(engrave::Address{engrave::SpannerSegmentAddress{id, 99}});
        ASSERT_FALSE(oob);
        EXPECT_EQ(oob.error().code, engrave::ErrorCode::STALE_HANDLE);

        const auto edit_valid = document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::Address{engrave::SpannerSegmentAddress{id, 0}}, "visible", false})});
        ASSERT_FALSE(edit_valid);
        EXPECT_EQ(edit_valid.error().code, engrave::ErrorCode::INVALID_ARGUMENT);
        EXPECT_TRUE(edit_valid.error().message.contains("layout builds this element"));

        const auto edit_oob = document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::Address{engrave::SpannerSegmentAddress{id, 99}}, "visible", false})});
        ASSERT_FALSE(edit_oob);
        EXPECT_EQ(edit_oob.error().code, engrave::ErrorCode::STALE_HANDLE);
    }

    {
        auto opened = g_engine->open(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/slurs.mscz"));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        const auto slurs = document.query({.types = loia::Vec<loia::String>::of("Slur")});
        ASSERT_TRUE(slurs);
        ASSERT_FALSE(slurs->elements.empty());
        const auto all = document.get(engrave::Address{engrave::SpannerSegmentAddress{slurs->elements.front().id, 0}});
        ASSERT_TRUE(all) << all.error().message.c_str();
        EXPECT_EQ(all->size(), 23u);
        EXPECT_NE(find_prop(*all, "o1"), nullptr);
        EXPECT_NE(find_prop(*all, "o4"), nullptr);
        const auto *min_dist = find_prop(*all, "minDistance");
        ASSERT_NE(min_dist, nullptr);
        EXPECT_FALSE(min_dist->styled);
    }

    {
        auto opened = g_engine->open(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/tab_grace_prebend.mscx"));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        const auto bends = document.query({.types = loia::Vec<loia::String>::of("GuitarBend")});
        ASSERT_TRUE(bends);
        ASSERT_FALSE(bends->elements.empty());
        const auto all = document.get(engrave::Address{engrave::SpannerSegmentAddress{bends->elements.front().id, 0}});
        ASSERT_TRUE(all) << all.error().message.c_str();
        EXPECT_EQ(all->size(), 20u);
        EXPECT_NE(find_prop(*all, "bendVertexOffset"), nullptr);
    }
}

TEST(Read, SemanticDocumentBoundariesDeferAllLayoutUntilFirstRender) {
    using namespace mu::engraving;
    ItemLayoutSpy spy;
    auto native = g_engine->open(write470_fixture());
    ASSERT_TRUE(native);
    auto created = g_engine->create_document({.template_id = "Treble_Clef", .title = "deferred"});
    ASSERT_TRUE(created);
    auto mnx = g_engine->open(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "src/importexport/mnx/tests/data/engine/two-notes.mnx"));
    ASSERT_TRUE(mnx);
    for (auto *document : {native->get(), created->get(), mnx->get()}) {
        auto &master = master_of(*document);
        EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
        EXPECT_TRUE(master.layout_state.dirty);
        EXPECT_TRUE(master.normalize_state.includes_hidden_staves);
        EXPECT_FALSE(master.normalize_state.dirty);
        ASSERT_TRUE(document->outline());
        ASSERT_TRUE(document->query({.types = loia::Vec<loia::String>::of("Note")}));
    }
    auto &document = **native;
    auto &master = master_of(document);
    auto *note = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0))->notes().front();
    const auto id = engrave::from_engine(note->eid());
    EXPECT_FALSE(note->has_layout_data());
    for (int pitch : {62, 64, 65}) {
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetPitch{id, pitch})}));
        ASSERT_TRUE(document.query({.types = loia::Vec<loia::String>::of("Note")}));
        ASSERT_TRUE(document.get(id, loia::Vec<loia::String>::of("pitch")));
        EXPECT_FALSE(note->has_layout_data());
        EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
    }
    const auto outline = document.outline();
    ASSERT_TRUE(outline);
    ASSERT_TRUE(
        document.edit({loia::Vec<engrave::Op>::of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(outline->parts.front().id)})}));
    for (auto *score : master.score_list()) EXPECT_EQ(score->layout_state.whole_count + score->layout_state.range_count, 0u);
    EXPECT_EQ(ItemLayoutSpy::count, 0u);
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 1u);
    ASSERT_TRUE(document.page_count());
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 1u);
}

TEST(Read, TabTieAndBendFrettingIsFinalBeforeFirstLayout) {
    auto opened = g_engine->open(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/tab_grace_prebend.mscx"));
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);

    struct Fretting {
        mu::engraving::Note *note;
        int fret;
        int string;
    };

    std::vector<Fretting> fretting;
    for (auto *object : engrave::document_objects(master)) {
        if (object->is_note()) {
            auto *note = mu::engraving::to_note(object);
            fretting.emplace_back(note, note->fret(), note->string());
        }
    }
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
    ASSERT_TRUE((*opened)->page_count());
    for (auto [note, fret, string] : fretting) {
        EXPECT_EQ(note->fret(), fret);
        EXPECT_EQ(note->string(), string);
    }
}

TEST(Read, HiddenStaffEditPublishesNormalizedLinesWithoutLayout) {
    using namespace mu::engraving;
    auto opened = g_engine->open(write470_fixture());
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *note = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0))->notes().front();
    const int line = note->line();
    const auto id = engrave::from_engine(note->eid());
    master.parts().front()->set_show(false);
    note->set_line(invalid_line);
    master.set_layout_all();
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetPitch{id, note->pitch() + 12})}));
    EXPECT_EQ(note->line(), line - 7);
    EXPECT_TRUE(master.normalize_state.includes_hidden_staves);
    EXPECT_FALSE(master.normalize_state.dirty);
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
    EXPECT_FALSE(note->has_layout_data());
}

TEST(Read, DeferredEditSequenceMatchesEagerAndBatchedOutput) {
    loia::Vec<loia::Vec<loia::u8>> expected_pages;
    loia::String expected_semantics;
    for (int lane = 0; lane < 3; ++lane) {
        auto opened = g_engine->open(write470_fixture());
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *note =
            mu::engraving::to_chord(master.first_measure()->first(mu::engraving::SegmentType::CHORD_REST)->element(0))->notes().front();
        const auto id = engrave::from_engine(note->eid());
        const auto ops =
            loia::Vec<engrave::Op>::of(engrave::SetPitch{id, 73, 21}, engrave::SetPitch{id, 64, 18}, engrave::SetPitch{id, 65, 13});
        if (lane == 0) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        if (lane == 2) {
            ASSERT_TRUE(document.edit({ops}));
        } else {
            for (const auto &op : ops) {
                ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(op)}));
                if (lane == 0) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
            }
        }
        const auto semantics = music::dump_json(music::semantic_dump(&master), 1);
        auto rendered = document.render({.format = engrave::RenderFormat::SVG});
        ASSERT_TRUE(rendered);
        if (lane == 0) {
            expected_pages = rendered->pages;
            expected_semantics = semantics;
        } else {
            EXPECT_EQ(semantics, expected_semantics);
            EXPECT_EQ(rendered->pages, expected_pages);
            EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 1u);
        }
    }
}

TEST(Read, BeamDetachmentDoesNotRenderItemsDuringEdit) {
    using namespace mu::engraving;
    auto source = read_text(write470_fixture());
    const auto begin = source.find("<Chord>");
    const auto end = source.find("</Chord>", begin) + std::string("</Chord>").size();
    source.replace(begin, end - begin,
                   "<Chord><durationType>eighth</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>"
                   "<Chord><durationType>eighth</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>"
                   "<Rest><durationType>half</durationType><dots>1</dots></Rest>");
    auto document = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(document);
    ASSERT_TRUE((*document)->page_count());
    auto &master = master_of(**document);
    ChordRest *beamed = nullptr;
    for (Measure *m = master.first_measure(); m && !beamed; m = m->next_measure()) {
        for (const Segment &segment : m->segments()) {
            for (auto *item : segment.elist()) {
                if (item && item->is_chord_rest() && to_chord_rest(item)->beam()) {
                    beamed = to_chord_rest(item);
                    break;
                }
            }
            if (beamed) break;
        }
    }
    ASSERT_NE(beamed, nullptr);
    const auto count = master.layout_state.whole_count + master.layout_state.range_count;
    ItemLayoutSpy spy;
    master.mutation_session()->begin();
    beamed->remove_delete_beam(false);
    master.mutation_session()->end(false);
    EXPECT_EQ(ItemLayoutSpy::count, 0u);
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
    EXPECT_TRUE(master.layout_state.dirty);
}

TEST(Read, DeadNoteHeadReadKeepsTheAuthoredGroup) {
    using namespace mu::engraving;
    auto source = read_text(write470_fixture());
    source.insert(source.find("</Note>"), "<dead>1</dead>");
    auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *note = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0))->notes().front();
    const auto id = engrave::from_engine(note->eid());
    for (bool warm : {false, true}) {
        if (warm) master.ensure_layout();
        auto value = document.get(id, loia::Vec<loia::String>::of("head"));
        ASSERT_TRUE(value);
        ASSERT_EQ(value->size(), 1u);
        EXPECT_EQ(loia::get<engrave::Enum>(value->front().value).token, "normal");
        EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, warm ? 1u : 0u);
    }
}

TEST(Read, BendRemovalPreservesAuthoredNoteAppearance) {
    using namespace mu::engraving;
    auto source = read_text(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/tab_grace_prebend.mscx"));
    size_t at = 0;
    while ((at = source.find("<Note>", at)) != std::string::npos) {
        const auto end = source.find("</Note>", at);
        auto note = source.substr(at, end - at);
        const auto visible = note.find("<visible>1</visible>");
        if (visible != std::string::npos)
            note.replace(visible, 20, "<visible>0</visible>");
        else
            note.insert(6, "<visible>0</visible>");
        note.insert(6, "<ghost>1</ghost>");
        source.replace(at, end - at, note);
        at += note.size();
    }
    auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    GuitarBend *bend = nullptr;
    for (auto *object : engrave::document_objects(master))
        if (object->is_guitar_bend()) {
            bend = to_guitar_bend(object);
            break;
        }
    ASSERT_NE(bend, nullptr);
    auto *end_note = bend->end_note();
    ASSERT_NE(end_note, nullptr);
    ASSERT_TRUE((*opened)->edit({loia::Vec<engrave::Op>::of(engrave::Remove{engrave::from_engine(bend->eid())})}));
    EXPECT_TRUE(end_note->ghost());
    EXPECT_FALSE(end_note->visible());
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
}

TEST(Read, PlacedArticulationUsesTheBelowGlyphBounds) {
    using namespace mu::engraving;
    auto opened = g_engine->open(write470_fixture());
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    std::unique_ptr<Articulation> artic(Factory::create_articulation(chord));
    artic->set_sym_id(SymId::ARTIC_MARCATO_ABOVE);
    artic->set_up(false);
    rendering::score::TLayout::fill_articulation_shape(artic.get(), artic->mutldata());
    EXPECT_EQ(artic->sym_id(), SymId::ARTIC_MARCATO_ABOVE);
    EXPECT_EQ(artic->ldata()->bbox(), artic->sym_bbox(SymId::ARTIC_MARCATO_BELOW));
}

TEST(Read, DirtyBeamDirectionReadFallsBackToAutoDefault) {
    using namespace mu::engraving;
    auto source = read_text(write470_fixture());
    const auto begin = source.find("<Chord>");
    const auto end = source.find("</Chord>", begin) + 8;
    source.replace(begin, end - begin,
                   "<Chord><durationType>eighth</durationType><Note><pitch>84</pitch><tpc>14</tpc></Note></Chord>"
                   "<Chord><durationType>eighth</durationType><Note><pitch>86</pitch><tpc>16</tpc></Note></Chord>"
                   "<Rest><durationType>half</durationType><dots>1</dots></Rest>");
    auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    master.ensure_layout();
    auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    auto *beam = chord->beam();
    ASSERT_NE(beam, nullptr);
    ASSERT_FALSE(beam->up());
    master.invalidate_layout(Fraction(0, 1), Fraction(-1, 1));
    EXPECT_TRUE(beam->up());
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 1u);
}

TEST(Read, DerivedClefAndTimeSigFlagsRejectPropertyEdits) {
    using namespace mu::engraving;
    auto opened = g_engine->open(write470_fixture());
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    for (const auto [type, pid] : {std::pair{"Clef", Pid::SMALL}, std::pair{"TimeSig", Pid::SYSTEM_FLAG}}) {
        const auto found = (*opened)->query({.types = loia::Vec<loia::String>::of(type), .limit = 1});
        ASSERT_TRUE(found);
        ASSERT_FALSE(found->elements.empty());
        const auto id = found->elements.front().id;
        const auto resolved = engrave::resolve(master, id);
        ASSERT_TRUE(resolved);
        auto *item = to_engraving_item(resolved->object);
        EXPECT_EQ(engrave::api::settable(type, pid), false);
        EXPECT_FALSE(item->set_property(pid, true));
        auto edit = (*opened)->edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{id, loia::String(engrave::api::name_of(pid)), true})});
        ASSERT_FALSE(edit);
        EXPECT_EQ(edit.error().code, engrave::ErrorCode::INVALID_ARGUMENT);
    }
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
}

TEST(Read, DeletingSnappedItemDisconnectsTheSurvivingItem) {
    auto opened = g_engine->open(write470_fixture());
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    auto *segment = master.first_measure()->first(mu::engraving::SegmentType::CHORD_REST);
    std::unique_ptr<mu::engraving::Dynamic> first(mu::engraving::Factory::create_dynamic(segment));
    auto *second = mu::engraving::Factory::create_dynamic(segment);
    first->mutldata()->connect_snapped_after(mu::engraving::SnapNode{second});
    delete second;
    EXPECT_FALSE(first->ldata()->snapped_after());
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
}

TEST(Read, ReplacingSnappingPartnersDisconnectsBothOldEnds) {
    auto opened = g_engine->open(write470_fixture());
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    auto *segment = master.first_measure()->first(mu::engraving::SegmentType::CHORD_REST);
    for (bool before : {false, true}) {
        std::unique_ptr<mu::engraving::Dynamic> first(mu::engraving::Factory::create_dynamic(segment));
        std::unique_ptr<mu::engraving::Dynamic> second(mu::engraving::Factory::create_dynamic(segment));
        auto *shared = mu::engraving::Factory::create_dynamic(segment);
        if (before) {
            first->mutldata()->connect_snapped_before(mu::engraving::SnapNode{shared});
            second->mutldata()->connect_snapped_before(mu::engraving::SnapNode{shared});
            EXPECT_FALSE(first->ldata()->snapped_before());
            EXPECT_EQ(shared->ldata()->snapped_after(), mu::engraving::SnapNode{second.get()});
        } else {
            first->mutldata()->connect_snapped_after(mu::engraving::SnapNode{shared});
            second->mutldata()->connect_snapped_after(mu::engraving::SnapNode{shared});
            EXPECT_FALSE(first->ldata()->snapped_after());
            EXPECT_EQ(shared->ldata()->snapped_before(), mu::engraving::SnapNode{second.get()});
        }
        delete shared;
        EXPECT_FALSE(second->ldata()->snapped_before());
        EXPECT_FALSE(second->ldata()->snapped_after());
    }
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
}

TEST(Read, FirstLayoutOfGraceArpeggiosMatchesReflow) {
    auto opened =
        g_engine->open(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "src/importexport/mnx/tests/data/project_examples/graceArps.mnx"));
    ASSERT_TRUE(opened);
    auto first = (*opened)->render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(first);
    master_of(**opened).invalidate_layout(mu::engraving::Fraction(0, 1), mu::engraving::Fraction(-1, 1));
    auto second = (*opened)->render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(second);
    EXPECT_EQ(first->pages, second->pages);
}

TEST(Read, UnlaidSnapChainStartsAtOwner) {
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    std::unique_ptr<mu::engraving::Chord> chord(mu::engraving::Factory::create_chord(master.dummy()));
    std::vector<mu::engraving::EngravingItem *> visited;
    chord->scan_connected_items_in_snapping_chain(nullptr, [&](mu::engraving::SnapNode node) { visited.push_back(node.item); });
    EXPECT_EQ(visited, (std::vector<mu::engraving::EngravingItem *>{chord.get()}));
    EXPECT_FALSE(chord->has_layout_data());
}

TEST(Read, CenteringAcceptsUnlaidDynamic) {
    auto document = open_path(engrave::fs::join(engrave::fs::parent_path(write470_fixture()), "four_flutes.mscx"));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    auto *system = master.first_measure()->system();
    ASSERT_NE(system, nullptr);
    auto *segment = master.first_measure()->first(mu::engraving::SegmentType::CHORD_REST);
    std::unique_ptr<mu::engraving::Dynamic> original(mu::engraving::Factory::create_dynamic(segment));
    original->set_track(mu::engraving::voices);
    auto *dynamic = original->clone();
    segment->add(dynamic);
    ASSERT_FALSE(dynamic->has_layout_data());
    system->staff(1)->set_show(false);
    mu::engraving::rendering::score::SystemLayout::center_elements_between_staves(system);
}

TEST(Read, LayoutResetDoesNotAllocateHiddenItems) {
    auto document = open_path(engrave::fs::join(engrave::fs::parent_path(write470_fixture()), "four_flutes.mscx"));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    auto *segment = master.first_measure()->first(mu::engraving::SegmentType::CHORD_REST);
    std::unique_ptr<mu::engraving::Dynamic> original(mu::engraving::Factory::create_dynamic(segment));
    original->set_track(mu::engraving::voices);
    auto *dynamic = original->clone();
    segment->add(dynamic);
    ASSERT_FALSE(dynamic->has_layout_data());
    master.parts()[1]->set_show(false);
    master.do_layout();
    ASSERT_FALSE(master.first_measure()->system()->staff(1)->show());
    EXPECT_FALSE(dynamic->has_layout_data());
}

TEST(Read, NormalizeOnlyRepairsLinesWithoutLayoutAndPreservesGeometryDirtiness) {
    using namespace mu::engraving;
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    auto *segment = master.first_measure()->first(SegmentType::CHORD_REST);
    auto *original = to_chord(segment->element(0));
    auto *replacement = Factory::copy_chord(*original);
    segment->remove(original);
    std::unique_ptr<Chord> removed(original);
    segment->add(replacement);
    auto *note = replacement->notes().front();
    const int expected = note->line();
    note->set_line(invalid_line);
    ASSERT_FALSE(replacement->has_layout_data());
    ASSERT_FALSE(note->has_layout_data());
    master.set_layout_all();
    const auto pending = master.layout_state;
    std::vector<EngravingItem *> unlaid;
    for (auto *object : engrave::document_objects(master)) {
        if (object->is_engraving_item() && !to_engraving_item(object)->has_layout_data()) unlaid.push_back(to_engraving_item(object));
    }
    normalize_score(master);
    for (auto *item : unlaid) EXPECT_FALSE(item->has_layout_data()) << item->type_name();
    EXPECT_EQ(note->line(), expected);
    EXPECT_FALSE(replacement->has_layout_data());
    EXPECT_FALSE(note->has_layout_data());
    EXPECT_FALSE(master.normalize_state.dirty);
    EXPECT_TRUE(master.layout_state.dirty);
    EXPECT_EQ(master.layout_state.start, pending.start);
    EXPECT_EQ(master.layout_state.end, pending.end);
    EXPECT_EQ(master.layout_state.whole_count, pending.whole_count);
    EXPECT_EQ(master.layout_state.range_count, pending.range_count);
    normalize_score(master);
    EXPECT_FALSE(master.normalize_state.dirty);
    EXPECT_FALSE(note->has_layout_data());
}

TEST(Read, NormalizePersistsMidiRequestsAcrossCommandStateReset) {
    using namespace mu::engraving;
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    ASSERT_FALSE(master.midi_mapping().empty());
    master.set_playback_score(nullptr);
    master.midi_mapping().clear();
    master.add_layout_flags(LayoutFlag::REBUILD_MIDI_MAPPING);
    master.cmd_state().reset();
    ASSERT_TRUE(master.normalize_state.rebuild_midi_mapping);
    const auto count = master.layout_state.whole_count + master.layout_state.range_count;
    normalize_document(master);
    EXPECT_FALSE(master.midi_mapping().empty());
    EXPECT_FALSE(master.normalize_state.rebuild_midi_mapping);
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
}

TEST(Read, NormalizeResolvesInstrumentDependentGlissandoStyleWithoutLayout) {
    using namespace mu::engraving;
    for (const bool styled : {false, true}) {
        auto opened = g_engine->open(engrave::fs::join(engrave::fs::parent_path(write470_fixture()), "ties_mismatched.mscx"));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *first = master.first_measure()->first(SegmentType::CHORD_REST);
        auto *start = to_chord(first->element(0))->notes().front();
        auto *end = to_chord(first->next(SegmentType::CHORD_REST)->element(0))->notes().front();
        std::unique_ptr<Glissando> line(Factory::create_glissando(start));
        line->set_note_span(start, end);
        line->set_glissando_style(GlissandoStyle::PORTAMENTO);
        line->set_property_flags(Pid::GLISS_STYLE, styled ? PropertyFlags::STYLED : PropertyFlags::UNSTYLED);
        start->add(line.get());
        auto *instrument = master.parts().front()->instrument(Fraction(0, 1));
        instrument->set_id("piano");
        master.set_layout_all();
        normalize_score(master, {.mode = NormalizeMode::REPLAY});
        EXPECT_EQ(line->is_harp_gliss(), false);
        instrument->set_id("harp");
        master.set_layout_all();
        normalize_score(master, {.mode = NormalizeMode::REPLAY});
        EXPECT_EQ(line->is_harp_gliss(), true);
        EXPECT_EQ(line->glissando_style(),
                  styled ? line->property_default(Pid::GLISS_STYLE).value<GlissandoStyle>() : GlissandoStyle::DIATONIC);
        EXPECT_EQ(line->is_styled(Pid::GLISS_STYLE), styled);
        EXPECT_FALSE(line->has_layout_data());
        EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
        const auto style = line->glissando_style();
        EXPECT_TRUE(document.page_count());
        EXPECT_EQ(line->glissando_style(), style);
        start->remove(line.get());
    }
}

TEST(Read, GetAllFreshSourcePropertiesSkipsInvalidEnumDefaultTokens) {
    auto opened = g_engine->open(write470_fixture());
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    const auto rows = document.query({});
    ASSERT_TRUE(rows);
    for (const auto &row : rows->elements) {
        SCOPED_TRACE(row.type.c_str());
        const auto props = document.get(row.id);
        ASSERT_TRUE(props);
        if (row.type == "Clef") {
            for (const auto &prop : *props) {
                if (prop.name == "concertClefType" || prop.name == "transposingClefType") EXPECT_FALSE(prop.is_default);
            }
        }
    }
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
}

TEST(Read, LedgerLinesBelongToLayoutAndPreserveNormalizedSource) {
    using namespace mu::engraving;
    auto opened = g_engine->open(write470_fixture());
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    auto *note = chord->up_note();
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetPitch{engrave::from_engine(note->eid()), 96})}));
    EXPECT_FALSE(chord->has_layout_data());
    EXPECT_TRUE(chord->ledger_lines().empty());
    EXPECT_FALSE(chord->has_layout_data());
    auto source_properties = [&] {
        std::vector<loia::Tuple<EID, Pid, PropertyValue, PropertyFlags>> values;
        for (const auto *object : engrave::document_objects(master)) {
            if (!engrave::takes_id(*object)) continue;
            values.emplace_back(object->eid(), Pid::END, PropertyValue{}, PropertyFlags::NOSTYLE);
            for (const auto pid : engrave::api::pids_of(object->type_name())) {
                values.emplace_back(object->eid(), pid, object->get_property(pid), object->property_flags(pid));
            }
        }
        return values;
    };
    auto source_structure = [&] {
        std::vector<loia::Tuple<const EngravingObject *, const EngravingObject *, EID>> structure;
        for (const auto *object : engrave::document_objects(master)) {
            if (!engrave::takes_id(*object)) continue;
            for (const auto *ancestor = object; ancestor; ancestor = ancestor->ownership_parent()) {
                structure.emplace_back(ancestor, ancestor->ownership_parent(), ancestor->eid());
                if (ancestor == &master) break;
            }
        }
        return structure;
    };
    const auto before = source_properties();
    const auto structure_before = source_structure();
    const auto revision = document.revision();
    ASSERT_TRUE(document.page_count());
    EXPECT_EQ(source_properties(), before);
    EXPECT_EQ(source_structure(), structure_before);
    EXPECT_EQ(document.revision(), revision);
    ASSERT_FALSE(chord->ledger_lines().empty());
    for (const auto &line : chord->ledger_lines()) EXPECT_GT(line.len, 0.0);
    EXPECT_EQ(chord->ledger_lines().data(), chord->ldata()->ledger_lines.data());
    chord->resize_ledger_lines_to(0);
    EXPECT_TRUE(chord->ledger_lines().empty());
    master.set_layout_all();
    ASSERT_TRUE(document.page_count());
    EXPECT_FALSE(chord->ledger_lines().empty());
}
