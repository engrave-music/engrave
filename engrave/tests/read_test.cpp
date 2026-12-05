#include <cairo/cairo.h>
#include <loia/btree.h>
#include <loia/flat_set.h>
#include <loia/hash_map.h>
#include <loia/utf8.h>

#include "draw/fontmetrics.h"
#include "draw/painter.h"
#include "engrave/src/runtime/runtime_assets.h"
#include "engraving/dom/dummyparent.h"
#include "engraving/dom/figuredbass.h"
#include "engraving/dom/fret.h"
#include "engraving/dom/glissando.h"
#include "engraving/dom/guitarbend.h"
#include "engraving/dom/harmony.h"
#include "engraving/dom/harppedaldiagram.h"
#include "engraving/dom/linkedobjects.h"
#include "engraving/dom/noteline.h"
#include "engraving/dom/range.h"
#include "engraving/dom/tie.h"
#include "engraving/editing/edittimesig.h"
#include "engraving/editing/mutationsession.h"
#include "engraving/infrastructure/domchildren.h"
#include "global/io/buffer.h"
#include "global/types/text_ops.h"
#include "importexport/midi/internal/midishared/midifile.h"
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

TEST(Read, NormalizeRepairsNoteOwnedLinesAfterMeasureInsertion) {
    using namespace mu::engraving;
    for (const auto type : {ElementType::GLISSANDO, ElementType::GUITAR_BEND, ElementType::NOTELINE}) {
        auto document = open_path(engrave::fs::join(engrave::fs::parent_path(write470_fixture()), "ties_mismatched.mscx"));
        ASSERT_TRUE(document);
        auto &master = master_of(**document);
        auto *measure = master.first_measure();
        auto *first = measure->first(SegmentType::CHORD_REST);
        auto *start = to_chord(first->element(0))->notes().front();
        auto *end = to_chord(first->next(SegmentType::CHORD_REST)->element(0))->notes().front();
        std::unique_ptr<Spanner> line;
        switch (type) {
            case ElementType::GLISSANDO: line.reset(Factory::create_glissando(start)); break;
            case ElementType::GUITAR_BEND: line.reset(Factory::create_guitar_bend(start)); break;
            case ElementType::NOTELINE: line.reset(Factory::create_note_line(start)); break;
            default: FAIL();
        }
        line->set_note_span(start, end);
        EXPECT_FALSE(end->chord()->ends_note_anchored_line());
        start->add(line.get());
        EXPECT_TRUE(end->chord()->ends_note_anchored_line());
        EXPECT_TRUE(master.spanner_map().empty());
        const Fraction old_tick = start->tick();
        master.mutation_session()->begin();
        master.insert_measure(measure);
        const auto count = master.layout_state.whole_count + master.layout_state.range_count;
        normalize_score(master);
        EXPECT_GT(start->tick(), old_tick);
        EXPECT_EQ(line->tick(), start->tick());
        EXPECT_EQ(line->tick2(), end->tick());
        EXPECT_FALSE(line->has_layout_data());
        EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
        start->remove(line.get());
        EXPECT_FALSE(end->chord()->ends_note_anchored_line());
        master.mutation_session()->end(false);
    }
}

// The 4.60 reader used to set the end-chord flag itself; the 5.00 reader never did.
TEST(Read, NoteAnchoredLineEndsMatchAcrossLegacyReadAndNativeReadback) {
    using namespace mu::engraving;
    const auto chord = [](int pitch, int tpc, std::string_view spanners) {
        return to_std_string(loia::format("<Chord><durationType>16th</durationType><Note>{}<pitch>{}</pitch><tpc>{}</tpc></Note></Chord>",
                                          spanners, pitch, tpc));
    };
    const auto start = [](std::string_view type) {
        return to_std_string(
            loia::format("<Spanner type=\"{}\"><{}/><next><location><fractions>1/16</fractions></location></next></Spanner>", type, type));
    };
    const auto end = [](std::string_view type) {
        return to_std_string(
            loia::format("<Spanner type=\"{}\"><prev><location><fractions>-1/16</fractions></location></prev></Spanner>", type));
    };
    const auto score = [&](bool lines) {
        const auto line = [&](std::string_view part) { return lines ? std::string(part) : std::string(); };
        return to_std_string(
            loia::format("<museScore version=\"4.60\"><Score><Division>480</Division><Part><Staff id=\"1\"/>"
                         "<Instrument id=\"piano\"><trackName>Piano</trackName><instrumentId>keyboard.piano</instrumentId>"
                         "</Instrument></Part><Staff id=\"1\"><Measure><voice><TimeSig><sigN>1</sigN><sigD>4</sigD></TimeSig>"
                         "{}{}{}{}</voice></Measure></Staff></Score></museScore>",
                         chord(60, 14, line(start("Glissando"))), chord(64, 18, line(end("Glissando") + start("GuitarBend"))),
                         chord(66, 20, line(end("GuitarBend") + start("NoteLine"))), chord(67, 15, line(end("NoteLine")))));
    };
    const auto flags = [](engrave::Document &document) {
        std::vector<bool> result;
        for (auto *segment = master_of(document).first_measure()->first(SegmentType::CHORD_REST); segment;
             segment = segment->next(SegmentType::CHORD_REST))
            result.push_back(to_chord(segment->element(0))->ends_note_anchored_line());
        return result;
    };
    const auto segment_x = [](engrave::Document &document) {
        auto positions = document.positions(engrave::PositionKind::SEGMENT);
        EXPECT_TRUE(positions) << positions.error().message.c_str();
        std::vector<double> result;
        if (positions)
            for (const auto &element : positions->elements) result.push_back(element.x);
        return result;
    };
    auto plain = g_engine->open(as_bytes(score(false)));
    ASSERT_TRUE(plain);
    auto legacy = g_engine->open(as_bytes(score(true)));
    ASSERT_TRUE(legacy);
    EXPECT_EQ(flags(**legacy), (std::vector<bool>{false, true, true, true}));
    const auto legacy_x = segment_x(**legacy);
    EXPECT_NE(legacy_x, segment_x(**plain));
    auto saved = (*legacy)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(saved) << saved.error().message.c_str();
    auto readback = g_engine->open(*saved);
    ASSERT_TRUE(readback);
    EXPECT_EQ(flags(**readback), (std::vector<bool>{false, true, true, true}));
    EXPECT_EQ(segment_x(**readback), legacy_x);
}

TEST(Read, TimeSigRewriteReanchorsCrossBoundaryNoteOwnedLines) {
    using namespace mu::engraving;
    constexpr std::string_view xml = R"(<museScore version="4.60"><Score><Division>480</Division>
<Part><Staff id="1"/><Instrument id="guitar"><trackName>Guitar</trackName><instrumentId>pluck.guitar</instrumentId></Instrument></Part>
<Staff id="1">
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
</voice></Measure>
<Measure><voice>
<Chord><durationType>quarter</durationType><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>69</pitch><tpc>17</tpc></Note></Chord>
</voice></Measure>
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>half</durationType><Note><pitch>71</pitch><tpc>19</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>72</pitch><tpc>14</tpc></Note></Chord>
</voice></Measure>
</Staff></Score></museScore>)";

    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    auto &registry = *master.eid_register();

    const auto measure_notes = [](Measure *measure) {
        std::vector<Note *> notes;
        for (auto *seg = measure->first(SegmentType::CHORD_REST); seg; seg = seg->next(SegmentType::CHORD_REST)) {
            if (auto *el = seg->element(0); el && el->is_chord()) {
                notes.push_back(to_chord(el)->up_note());
            }
        }
        return notes;
    };

    Measure *m1 = master.first_measure();
    Measure *m2 = m1 ? m1->next_measure() : nullptr;
    Measure *m3 = m2 ? m2->next_measure() : nullptr;
    ASSERT_TRUE(m1 && m2 && m3);

    const auto m1_notes = measure_notes(m1);
    const auto m2_notes = measure_notes(m2);
    const auto m3_notes = measure_notes(m3);
    ASSERT_EQ(m1_notes.size(), 3u);
    ASSERT_EQ(m2_notes.size(), 3u);
    ASSERT_EQ(m3_notes.size(), 2u);

    auto add_line = [&](Spanner *line, Note *start, Note *end) {
        line->set_note_span(start, end);
        master.add_element(line);
    };
    add_line(Factory::create_glissando(m1_notes[0]), m1_notes[0], m2_notes[0]);
    auto *incoming_bend = Factory::create_guitar_bend(m1_notes[1]);
    incoming_bend->set_bend_type(GuitarBendType::BEND);
    add_line(incoming_bend, m1_notes[1], m2_notes[1]);
    add_line(Factory::create_note_line(m1_notes[2]), m1_notes[2], m2_notes[2]);
    add_line(Factory::create_glissando(m2_notes[0]), m2_notes[0], m3_notes[0]);
    auto *outgoing_bend = Factory::create_guitar_bend(m2_notes[1]);
    outgoing_bend->set_bend_type(GuitarBendType::BEND);
    add_line(outgoing_bend, m2_notes[1], m3_notes[1]);
    engrave::assign_missing_ids(master);

    std::vector<SourceHandle> disposed_handles{registry.enroll(*m2)};
    for (Note *n : m2_notes) {
        disposed_handles.push_back(registry.enroll(*n));
    }

    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(m2->eid()), {3, 4}})}));

    for (const SourceHandle &handle : disposed_handles) {
        EXPECT_EQ(registry.item_from_handle(handle), nullptr);
    }

    std::vector<Spanner *> live_lines;
    for (auto *obj : engrave::document_objects(master)) {
        if (obj->is_glissando() || obj->is_guitar_bend() || obj->is_note_line()) {
            live_lines.push_back(to_spanner(obj));
        }
    }
    ASSERT_EQ(live_lines.size(), 5u);

    size_t gliss_count = 0;
    size_t bend_count = 0;
    size_t noteline_count = 0;
    for (Spanner *sp : live_lines) {
        gliss_count += sp->is_glissando() ? 1u : 0u;
        bend_count += sp->is_guitar_bend() ? 1u : 0u;
        noteline_count += sp->is_note_line() ? 1u : 0u;
        ASSERT_TRUE(sp->start_element() && sp->start_element()->is_note());
        ASSERT_TRUE(sp->end_element() && sp->end_element()->is_note());
        Note *start = to_note(sp->start_element());
        Note *end = to_note(sp->end_element());
        EXPECT_TRUE(source_attached(*start));
        EXPECT_TRUE(source_attached(*end));
        EXPECT_TRUE(registry.handle_of(start).is_valid());
        EXPECT_TRUE(registry.handle_of(end).is_valid());
        EXPECT_EQ(sp->ownership_parent(), start);
        EXPECT_EQ(std::ranges::count(start->spanner_for(), sp), 1);
        EXPECT_EQ(std::ranges::count(end->spanner_back(), sp), 1);
        EXPECT_TRUE(end->chord()->ends_note_anchored_line());
        EXPECT_EQ(sp->tick(), start->tick());
        EXPECT_EQ(sp->tick2(), end->tick());
    }
    EXPECT_EQ(gliss_count, 2u);
    EXPECT_EQ(bend_count, 2u);
    EXPECT_EQ(noteline_count, 1u);

    for (Note *n : m1_notes) {
        ASSERT_EQ(n->spanner_for().size(), 1u);
    }
    EXPECT_EQ(to_note(m1_notes[0]->spanner_for().front()->end_element())->pitch(), 65);
    EXPECT_EQ(to_note(m1_notes[1]->spanner_for().front()->end_element())->pitch(), 67);
    EXPECT_EQ(to_note(m1_notes[2]->spanner_for().front()->end_element())->pitch(), 69);
    EXPECT_EQ(to_note(m1_notes[2]->spanner_for().front()->end_element())->tick(), Fraction(6, 4));
    for (Note *n : m3_notes) {
        ASSERT_EQ(n->spanner_back().size(), 1u);
    }
    EXPECT_EQ(to_note(m3_notes[0]->spanner_back().front()->start_element())->pitch(), 65);
    EXPECT_EQ(to_note(m3_notes[1]->spanner_back().front()->start_element())->pitch(), 67);

    auto rendered = document.render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(rendered) << rendered.error().message.c_str();
    auto saved = document.export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(saved) << saved.error().message.c_str();
    auto reopened = g_engine->open(*saved);
    ASSERT_TRUE(reopened) << reopened.error().message.c_str();
    ASSERT_TRUE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
}

TEST(Read, ScoreRangeWriteDiscardsCrossBoundaryNoteLinesWithDisposedStart) {
    using namespace mu::engraving;
    constexpr std::string_view xml = R"(<museScore version="4.60"><Score><Division>480</Division>
<Part><Staff id="1"/><Instrument id="guitar"><trackName>Guitar</trackName><instrumentId>pluck.guitar</instrumentId></Instrument></Part>
<Staff id="1">
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>half</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
</voice></Measure>
<Measure><voice>
<Chord><durationType>half</durationType><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>
</voice></Measure>
</Staff></Score></museScore>)";

    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    auto &registry = *master.eid_register();

    Measure *m1 = master.first_measure();
    Measure *m2 = m1 ? m1->next_measure() : nullptr;
    ASSERT_TRUE(m1 && m2);

    Note *start_gliss = to_chord(m1->first(SegmentType::CHORD_REST)->element(0))->up_note();
    Note *start_bend = to_chord(m1->first(SegmentType::CHORD_REST)->next(SegmentType::CHORD_REST)->element(0))->up_note();
    Note *end_gliss = to_chord(m2->first(SegmentType::CHORD_REST)->element(0))->up_note();
    Note *end_bend = to_chord(m2->first(SegmentType::CHORD_REST)->next(SegmentType::CHORD_REST)->element(0))->up_note();

    auto *gliss = Factory::create_glissando(start_gliss);
    gliss->set_note_span(start_gliss, end_gliss);
    master.add_element(gliss);

    auto *bend = Factory::create_guitar_bend(start_bend);
    bend->set_bend_type(GuitarBendType::BEND);
    bend->set_note_span(start_bend, end_bend);
    master.add_element(bend);

    const SourceHandle m1_handle = registry.enroll(*m1);
    const SourceHandle m2_handle = registry.enroll(*m2);

    {
        Command cmd(master);
        ScoreRange range;
        range.read(m2->first(), nullptr);

        master.remove_measures(m1, m2, true);
        Measure *replacement = Factory::create_measure(&master);
        replacement->set_timesig(Fraction(4, 4));
        replacement->set_ticks(Fraction(4, 4));
        replacement->set_tick(Fraction(0, 1));
        mutate_measures(replacement, replacement, true);
        ASSERT_TRUE(range.write(&master, Fraction(0, 1)));
        cmd.commit();
    }

    EXPECT_EQ(registry.item_from_handle(m1_handle), nullptr);
    EXPECT_EQ(registry.item_from_handle(m2_handle), nullptr);

    for (auto *obj : engrave::document_objects(master)) {
        EXPECT_FALSE(obj->is_glissando());
        EXPECT_FALSE(obj->is_guitar_bend());
        if (obj->is_note()) {
            Note *note = to_note(obj);
            EXPECT_TRUE(note->spanner_for().empty());
            EXPECT_TRUE(note->spanner_back().empty());
            EXPECT_FALSE(note->chord()->ends_note_anchored_line());
        }
    }
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    ASSERT_TRUE(document.export_score({.format = engrave::Format::MSCX}));
}

namespace {
// C4 D4 E4(half) | F4 G4 A4(half) | 4/4 B4(half) C5(half), one staff.
constexpr std::string_view note_line_rewrite_xml = R"(<museScore version="4.60"><Score><Division>480</Division>
<Part><Staff id="1"/><Instrument id="guitar"><trackName>Guitar</trackName><instrumentId>pluck.guitar</instrumentId></Instrument></Part>
<Staff id="1">
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
</voice></Measure>
<Measure><voice>
<Chord><durationType>quarter</durationType><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>69</pitch><tpc>17</tpc></Note></Chord>
</voice></Measure>
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>half</durationType><Note><pitch>71</pitch><tpc>19</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>72</pitch><tpc>14</tpc></Note></Chord>
</voice></Measure>
</Staff></Score></museScore>)";

bool is_note_owned_line(const mu::engraving::EngravingObject *object) {
    return object->is_glissando() || object->is_guitar_bend() || object->is_note_line();
}

/// Every note-owned line that starts on a note or grace note of the score's chords.
std::vector<mu::engraving::Spanner *> live_note_lines(mu::engraving::Score &score) {
    using namespace mu::engraving;
    std::vector<Spanner *> lines;
    auto collect = [&](const Chord *chord) {
        for (const Note *note : chord->notes()) {
            for (Spanner *sp : note->spanner_for()) {
                if (is_note_owned_line(sp)) lines.push_back(sp);
            }
        }
    };
    for (Segment *s = score.first_segment(SegmentType::CHORD_REST); s; s = s->next1(SegmentType::CHORD_REST)) {
        for (EngravingItem *e : s->elist()) {
            if (!e || !e->is_chord()) continue;
            for (const Chord *grace : to_chord(e)->grace_notes()) collect(grace);
            collect(to_chord(e));
        }
    }
    return lines;
}

/// A line whose old notes were deleted under it ends up parked on the score's dummy.
size_t parked_note_lines(mu::engraving::Score &score) {
    return static_cast<size_t>(std::ranges::count_if(score.dummy()->owned(), is_note_owned_line));
}

mu::engraving::Chord *chord_at(mu::engraving::Score &score, mu::engraving::Fraction tick, mu::engraving::track_idx_t track = 0) {
    mu::engraving::ChordRest *cr = score.find_cr(tick, track);
    return cr && cr->is_chord() && cr->tick() == tick ? mu::engraving::to_chord(cr) : nullptr;
}

void expect_line_on(const mu::engraving::Spanner *line, int start_pitch, mu::engraving::Fraction start_tick, int end_pitch,
                    mu::engraving::Fraction end_tick) {
    using namespace mu::engraving;
    ASSERT_TRUE(line->start_element() && line->start_element()->is_note());
    ASSERT_TRUE(line->end_element() && line->end_element()->is_note());
    const Note *start = to_note(line->start_element());
    const Note *end = to_note(line->end_element());
    EXPECT_EQ(start->pitch(), start_pitch);
    EXPECT_EQ(start->tick(), start_tick);
    EXPECT_EQ(end->pitch(), end_pitch);
    EXPECT_EQ(end->tick(), end_tick);
    EXPECT_EQ(line->ownership_parent(), start);
    EXPECT_EQ(std::ranges::count(start->spanner_for(), line), 1);
    EXPECT_EQ(std::ranges::count(end->spanner_back(), line), 1);
}
} // namespace

TEST(Read, TimeSigRewriteKeepsNoteLinesOnGeneratedTieContinuations) {
    using namespace mu::engraving;
    enum class Anchor { ENDS_ON_CONTINUATION, START_TO_CONTINUATION, GRACE_ON_CONTINUATION };
    for (const Anchor anchor : {Anchor::ENDS_ON_CONTINUATION, Anchor::START_TO_CONTINUATION, Anchor::GRACE_ON_CONTINUATION}) {
        // 4/4 joins the two halves of the split E4 back into one measure; in 5/8 the first half is split again at 5/8.
        for (const engrave::Fraction meter : {engrave::Fraction{4, 4}, engrave::Fraction{5, 8}}) {
            SCOPED_TRACE(loia::format("anchor {} meter {}/{}", static_cast<int>(anchor), meter.num, meter.den).c_str());
            auto opened = g_engine->open(as_bytes(note_line_rewrite_xml));
            ASSERT_TRUE(opened) << opened.error().message.c_str();
            auto &document = **opened;
            auto &master = master_of(document);

            // 3/4 splits E4 (2/4, a half) at the barline 3/4 into a quarter and a continuation tied by a generated tie.
            ASSERT_TRUE(document.edit(
                {loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {3, 4}})}));
            Chord *c4 = chord_at(master, Fraction(0, 1));
            Chord *e4 = chord_at(master, Fraction(2, 4));
            Chord *continuation = chord_at(master, Fraction(3, 4));
            Chord *f4 = chord_at(master, Fraction(4, 4));
            ASSERT_TRUE(c4 && e4 && continuation && f4);
            ASSERT_EQ(continuation->up_note()->pitch(), 64);
            ASSERT_TRUE(continuation->up_note()->tie_back() && continuation->up_note()->tie_back()->generated());

            Note *grace_note = nullptr;
            if (anchor == Anchor::GRACE_ON_CONTINUATION) {
                Command cmd(master);
                master.set_grace_note(e4, 59, NoteType::ACCIACCATURA, Constants::division / 2);
                grace_note = master.set_grace_note(continuation, 62, NoteType::ACCIACCATURA, Constants::division / 2);
                cmd.commit();
                ASSERT_EQ(continuation->grace_notes().size(), 1u);
            }
            Spanner *line = nullptr;
            switch (anchor) {
                case Anchor::ENDS_ON_CONTINUATION:
                    line = Factory::create_glissando(c4->up_note());
                    line->set_note_span(c4->up_note(), continuation->up_note());
                    break;
                case Anchor::START_TO_CONTINUATION:
                    line = Factory::create_note_line(e4->up_note());
                    line->set_note_span(e4->up_note(), continuation->up_note());
                    break;
                case Anchor::GRACE_ON_CONTINUATION:
                    line = Factory::create_glissando(grace_note);
                    line->set_note_span(grace_note, f4->up_note());
                    break;
            }
            master.add_element(line);
            engrave::assign_missing_ids(master);

            ASSERT_TRUE(document.edit(
                {loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), meter})}));

            const auto lines = live_note_lines(master);
            ASSERT_EQ(lines.size(), 1u);
            const Fraction e4_last_part = meter == engrave::Fraction{5, 8} ? Fraction(5, 8) : Fraction(2, 4);
            switch (anchor) {
                case Anchor::ENDS_ON_CONTINUATION: expect_line_on(lines.front(), 60, Fraction(0, 1), 64, Fraction(3, 4)); break;
                case Anchor::START_TO_CONTINUATION: expect_line_on(lines.front(), 64, e4_last_part, 64, Fraction(3, 4)); break;
                case Anchor::GRACE_ON_CONTINUATION: {
                    expect_line_on(lines.front(), 62, Fraction(3, 4), 65, Fraction(4, 4));
                    const Note *start = to_note(lines.front()->start_element());
                    ASSERT_TRUE(start->chord()->is_grace());
                    const Chord *main = to_chord(start->chord()->ownership_parent());
                    EXPECT_EQ(main->tick(), Fraction(3, 4));
                    EXPECT_EQ(main->up_note()->pitch(), 64);
                    ASSERT_EQ(main->grace_notes().size(), 1u);
                    const Chord *e4_first = chord_at(master, Fraction(2, 4));
                    ASSERT_NE(e4_first, nullptr);
                    ASSERT_EQ(e4_first->grace_notes().size(), 1u);
                    EXPECT_EQ(e4_first->grace_notes().front()->up_note()->pitch(), 59);
                    break;
                }
            }
            const Chord *new_continuation = chord_at(master, Fraction(3, 4));
            ASSERT_NE(new_continuation, nullptr);
            ASSERT_NE(new_continuation->up_note()->tie_back(), nullptr);
            EXPECT_EQ(new_continuation->up_note()->tie_back()->start_note()->tick(), e4_last_part);
            EXPECT_EQ(parked_note_lines(master), 0u);
            ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        }
    }
}

TEST(Read, TimeSigRewriteStillJoinsUnanchoredGeneratedTieContinuations) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(note_line_rewrite_xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    ASSERT_TRUE(
        document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {3, 4}})}));
    ASSERT_NE(chord_at(master, Fraction(3, 4)), nullptr);
    ASSERT_TRUE(
        document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {4, 4}})}));
    const Chord *e4 = chord_at(master, Fraction(2, 4));
    ASSERT_NE(e4, nullptr);
    EXPECT_EQ(e4->ticks(), Fraction(1, 2));
    EXPECT_EQ(e4->up_note()->tie_for(), nullptr);
    EXPECT_EQ(chord_at(master, Fraction(3, 4)), nullptr);
}

TEST(Read, TimeSigRewritesRetireInternalNoteOwnedLines) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(note_line_rewrite_xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    auto &registry = *master.eid_register();

    Note *c4 = chord_at(master, Fraction(0, 1))->up_note();
    Note *d4 = chord_at(master, Fraction(1, 4))->up_note();
    Note *g4 = chord_at(master, Fraction(5, 4))->up_note();
    Note *a4 = chord_at(master, Fraction(6, 4))->up_note();
    auto *note_line = Factory::create_note_line(c4);
    note_line->set_note_span(c4, d4);
    master.add_element(note_line);
    auto *gliss = Factory::create_glissando(g4);
    gliss->set_note_span(g4, a4);
    master.add_element(gliss);
    engrave::assign_missing_ids(master);

    for (const engrave::Fraction meter : {engrave::Fraction{3, 4}, engrave::Fraction{4, 4}, engrave::Fraction{2, 4}}) {
        SCOPED_TRACE(loia::format("meter {}/{}", meter.num, meter.den).c_str());
        std::vector<SourceHandle> old_lines;
        for (Spanner *line : live_note_lines(master)) old_lines.push_back(registry.enroll(*line));
        ASSERT_EQ(old_lines.size(), 2u);

        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), meter})}));

        for (const SourceHandle &handle : old_lines) EXPECT_EQ(registry.item_from_handle(handle), nullptr);
        EXPECT_EQ(parked_note_lines(master), 0u);
        const auto lines = live_note_lines(master);
        ASSERT_EQ(lines.size(), 2u);
        for (const Spanner *line : lines) {
            EXPECT_TRUE(registry.handle_of(line).is_valid());
            if (line->is_note_line()) {
                expect_line_on(line, 60, Fraction(0, 1), 62, Fraction(1, 4));
            } else {
                expect_line_on(line, 67, Fraction(5, 4), 69, Fraction(6, 4));
            }
        }
    }
    auto saved = document.export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(saved) << saved.error().message.c_str();
    ASSERT_TRUE(g_engine->open(*saved));
}

TEST(Read, RemoveMeasuresRetiresInternalAndCrossingNoteOwnedLines) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(note_line_rewrite_xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    auto &registry = *master.eid_register();

    Note *d4 = chord_at(master, Fraction(1, 4))->up_note();
    Note *f4 = chord_at(master, Fraction(4, 4))->up_note();
    Note *g4 = chord_at(master, Fraction(5, 4))->up_note();
    auto *crossing = Factory::create_glissando(d4);
    crossing->set_note_span(d4, f4);
    master.add_element(crossing);
    auto *internal = Factory::create_guitar_bend(f4);
    internal->set_bend_type(GuitarBendType::BEND);
    internal->set_note_span(f4, g4);
    master.add_element(internal);
    engrave::assign_missing_ids(master);
    const SourceHandle crossing_handle = registry.enroll(*crossing);
    const SourceHandle internal_handle = registry.enroll(*internal);

    const auto second = engrave::from_engine(master.first_measure()->next_measure()->eid());
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::RemoveMeasures{second, second})}));

    EXPECT_EQ(registry.item_from_handle(crossing_handle), nullptr);
    EXPECT_EQ(registry.item_from_handle(internal_handle), nullptr);
    EXPECT_TRUE(live_note_lines(master).empty());
    EXPECT_TRUE(d4->spanner_for().empty());
    EXPECT_EQ(parked_note_lines(master), 0u);
    ASSERT_TRUE(document.export_score({.format = engrave::Format::MSCX}));
}

TEST(Read, TimeSigRewritesKeepOneNoteLinePerLinkedStaff) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(note_line_rewrite_xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    auto &registry = *master.eid_register();
    {
        Command cmd(master);
        Staff *source = master.staff(0);
        Staff *linked = Factory::create_staff(source->part());
        linked->set_part(source->part());
        master.insert_staff_tracked(linked, 1, false);
        Excerpt::clone_staff(source, linked);
        cmd.commit();
    }
    ASSERT_EQ(master.nstaves(), 2u);
    {
        Command cmd(master);
        Note *f4 = chord_at(master, Fraction(4, 4))->up_note();
        Note *g4 = chord_at(master, Fraction(5, 4))->up_note();
        auto *gliss = Factory::create_glissando(f4);
        gliss->set_note_span(f4, g4);
        master.add_element_linked(gliss);
        cmd.commit();
    }
    ASSERT_EQ(live_note_lines(master).size(), 2u);

    for (const engrave::Fraction meter : {engrave::Fraction{3, 4}, engrave::Fraction{4, 4}}) {
        SCOPED_TRACE(loia::format("meter {}/{}", meter.num, meter.den).c_str());
        std::vector<SourceHandle> old_lines;
        for (Spanner *line : live_note_lines(master)) old_lines.push_back(registry.enroll(*line));

        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), meter})}));

        for (const SourceHandle &handle : old_lines) EXPECT_EQ(registry.item_from_handle(handle), nullptr);
        EXPECT_EQ(parked_note_lines(master), 0u);
        const auto lines = live_note_lines(master);
        ASSERT_EQ(lines.size(), 2u);
        loia::FlatSet<staff_idx_t> staves;
        for (const Spanner *line : lines) {
            expect_line_on(line, 65, Fraction(4, 4), 67, Fraction(5, 4));
            staves.insert(to_note(line->start_element())->staff_idx());
            EXPECT_EQ(to_note(line->end_element())->staff_idx(), to_note(line->start_element())->staff_idx());
            ASSERT_NE(line->links(), nullptr);
            EXPECT_EQ(line->links()->size(), 2u);
        }
        const staff_idx_t expected_staves[] = {0, 1};
        EXPECT_EQ(staves, loia::FlatSet<staff_idx_t>::from_span(expected_staves));
    }
}

TEST(Read, TimeSigRewritesKeepOneNoteLinePerExcerpt) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(note_line_rewrite_xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    auto &registry = *master.eid_register();
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
        engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
    ASSERT_EQ(master.excerpts().size(), 1u);
    Score *part = master.excerpts().front()->excerpt_score();
    ASSERT_NE(part, nullptr);
    {
        Command cmd(master);
        Note *g4 = chord_at(master, Fraction(5, 4))->up_note();
        Note *a4 = chord_at(master, Fraction(6, 4))->up_note();
        auto *gliss = Factory::create_glissando(g4);
        gliss->set_note_span(g4, a4);
        master.add_element_linked(gliss);
        cmd.commit();
    }
    ASSERT_EQ(live_note_lines(master).size(), 1u);
    ASSERT_EQ(live_note_lines(*part).size(), 1u);

    for (const engrave::Fraction meter : {engrave::Fraction{3, 4}, engrave::Fraction{4, 4}}) {
        SCOPED_TRACE(loia::format("meter {}/{}", meter.num, meter.den).c_str());
        std::vector<SourceHandle> old_lines;
        for (Score *score : {static_cast<Score *>(&master), part}) {
            for (Spanner *line : live_note_lines(*score)) old_lines.push_back(registry.enroll(*line));
        }
        ASSERT_EQ(old_lines.size(), 2u);

        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), meter})}));

        for (const SourceHandle &handle : old_lines) EXPECT_EQ(registry.item_from_handle(handle), nullptr);
        const auto master_lines = live_note_lines(master);
        const auto part_lines = live_note_lines(*part);
        ASSERT_EQ(master_lines.size(), 1u);
        ASSERT_EQ(part_lines.size(), 1u);
        for (Score *score : {static_cast<Score *>(&master), part}) {
            EXPECT_EQ(parked_note_lines(*score), 0u);
            const Spanner *line = live_note_lines(*score).front();
            expect_line_on(line, 67, Fraction(5, 4), 69, Fraction(6, 4));
            EXPECT_EQ(line->score(), score);
            EXPECT_EQ(to_note(line->start_element())->score(), score);
        }
        ASSERT_NE(master_lines.front()->links(), nullptr);
        EXPECT_TRUE(master_lines.front()->links()->contains(part_lines.front()));
    }
    ASSERT_TRUE(document.export_score({.format = engrave::Format::MSCZ}));
}

TEST(Read, TimeSigRewritePreservesExcerptOnlyNoteOwnedLines) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(note_line_rewrite_xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    auto &registry = *master.eid_register();
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
        engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
    ASSERT_EQ(master.excerpts().size(), 1u);
    Score *part = master.excerpts().front()->excerpt_score();
    ASSERT_NE(part, nullptr);

    // Split E4 at 3/4 first so we also cover an excerpt-only line anchored on a generated-tie continuation.
    // Rewriting 8/4 into 3/4 produces three 3/4 measures (9/4), shifting the untouched 4/4 B4 measure to 9/4.
    ASSERT_TRUE(
        document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {3, 4}})}));
    {
        Command cmd(master);
        Chord *part_c4_chord = chord_at(*part, Fraction(0, 1));
        Chord *part_e4_cont_chord = chord_at(*part, Fraction(3, 4));
        Chord *part_a4_chord = chord_at(*part, Fraction(6, 4));
        Chord *part_b4_chord = chord_at(*part, Fraction(9, 4));
        ASSERT_TRUE(part_c4_chord && part_e4_cont_chord && part_a4_chord && part_b4_chord);
        Note *part_c4 = part_c4_chord->up_note();
        Note *part_e4_cont = part_e4_cont_chord->up_note();
        Note *part_a4 = part_a4_chord->up_note();
        Note *part_b4 = part_b4_chord->up_note();
        ASSERT_TRUE(part_e4_cont->tie_back() && part_e4_cont->tie_back()->generated());

        auto *internal = Factory::create_note_line(part_c4);
        internal->set_note_span(part_c4, part_e4_cont);
        part->add_element_linked(internal, false);

        auto *crossing = Factory::create_glissando(part_a4);
        crossing->set_note_span(part_a4, part_b4);
        part->add_element_linked(crossing, false);
        cmd.commit();
    }
    engrave::assign_missing_ids(master);
    ASSERT_TRUE(live_note_lines(master).empty());
    ASSERT_EQ(live_note_lines(*part).size(), 2u);

    for (const engrave::Fraction meter : {engrave::Fraction{4, 4}, engrave::Fraction{2, 4}, engrave::Fraction{4, 4}}) {
        SCOPED_TRACE(loia::format("meter {}/{}", meter.num, meter.den).c_str());
        std::vector<SourceHandle> old_part_lines;
        for (Spanner *line : live_note_lines(*part)) old_part_lines.push_back(registry.enroll(*line));
        ASSERT_EQ(old_part_lines.size(), 2u);

        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), meter})}));

        for (const SourceHandle &handle : old_part_lines) EXPECT_EQ(registry.item_from_handle(handle), nullptr);
        EXPECT_TRUE(live_note_lines(master).empty());
        EXPECT_EQ(parked_note_lines(master), 0u);
        EXPECT_EQ(parked_note_lines(*part), 0u);

        const auto part_lines = live_note_lines(*part);
        ASSERT_EQ(part_lines.size(), 2u);
        for (const Spanner *line : part_lines) {
            EXPECT_EQ(line->score(), part);
            EXPECT_EQ(line->links(), nullptr);
            EXPECT_EQ(to_note(line->start_element())->score(), part);
            EXPECT_EQ(to_note(line->end_element())->score(), part);
            if (line->is_note_line()) {
                expect_line_on(line, 60, Fraction(0, 1), 64, Fraction(3, 4));
            } else {
                // Rewriting 9/4 into 4/4 pads to 12/4 (3/1), which is also an exact multiple of 2/4.
                expect_line_on(line, 69, Fraction(6, 4), 71, Fraction(3, 1));
            }
        }
    }

    auto saved = document.export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(saved) << saved.error().message.c_str();
    auto reopened = g_engine->open(*saved);
    ASSERT_TRUE(reopened) << reopened.error().message.c_str();
    EXPECT_TRUE(live_note_lines(master_of(**reopened)).empty());
    ASSERT_EQ(master_of(**reopened).excerpts().size(), 1u);
    EXPECT_EQ(live_note_lines(*master_of(**reopened).excerpts().front()->excerpt_score()).size(), 2u);
}

TEST(Read, TimeSigRewritePreservesNonPrimaryLinkedStaffNoteLines) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(note_line_rewrite_xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    auto &registry = *master.eid_register();
    {
        Command cmd(master);
        Staff *source = master.staff(0);
        Staff *linked = Factory::create_staff(source->part());
        linked->set_part(source->part());
        master.insert_staff_tracked(linked, 1, false);
        Excerpt::clone_staff(source, linked);
        cmd.commit();
    }
    ASSERT_EQ(master.nstaves(), 2u);

    const track_idx_t secondary_track = staff2track(1);
    {
        Command cmd(master);
        Note *c4_secondary = chord_at(master, Fraction(0, 1), secondary_track)->up_note();
        Note *d4_secondary = chord_at(master, Fraction(1, 4), secondary_track)->up_note();
        Note *f4_secondary = chord_at(master, Fraction(4, 4), secondary_track)->up_note();
        Note *g4_secondary = chord_at(master, Fraction(5, 4), secondary_track)->up_note();
        ASSERT_TRUE(c4_secondary && d4_secondary && f4_secondary && g4_secondary);

        auto *secondary_only = Factory::create_note_line(c4_secondary);
        secondary_only->set_note_span(c4_secondary, d4_secondary);
        master.add_element_linked(secondary_only, false);

        auto *linked_from_secondary = Factory::create_glissando(f4_secondary);
        linked_from_secondary->set_note_span(f4_secondary, g4_secondary);
        master.add_element_linked(linked_from_secondary, true);
        cmd.commit();
    }
    engrave::assign_missing_ids(master);
    ASSERT_EQ(live_note_lines(master).size(), 3u);

    for (const engrave::Fraction meter : {engrave::Fraction{3, 4}, engrave::Fraction{4, 4}, engrave::Fraction{2, 4}}) {
        SCOPED_TRACE(loia::format("meter {}/{}", meter.num, meter.den).c_str());
        std::vector<SourceHandle> old_lines;
        for (Spanner *line : live_note_lines(master)) old_lines.push_back(registry.enroll(*line));
        ASSERT_EQ(old_lines.size(), 3u);

        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), meter})}));

        for (const SourceHandle &handle : old_lines) EXPECT_EQ(registry.item_from_handle(handle), nullptr);
        EXPECT_EQ(parked_note_lines(master), 0u);
        const auto lines = live_note_lines(master);
        ASSERT_EQ(lines.size(), 3u);

        size_t note_line_count = 0;
        loia::HashSet<staff_idx_t> gliss_staves;
        for (const Spanner *line : lines) {
            const staff_idx_t st_idx = to_note(line->start_element())->staff_idx();
            EXPECT_EQ(to_note(line->end_element())->staff_idx(), st_idx);
            if (line->is_note_line()) {
                ++note_line_count;
                EXPECT_EQ(st_idx, 1u);
                EXPECT_EQ(line->links(), nullptr);
                expect_line_on(line, 60, Fraction(0, 1), 62, Fraction(1, 4));
            } else {
                gliss_staves.insert(st_idx);
                ASSERT_NE(line->links(), nullptr);
                EXPECT_EQ(line->links()->size(), 2u);
                expect_line_on(line, 65, Fraction(4, 4), 67, Fraction(5, 4));
            }
        }
        EXPECT_EQ(note_line_count, 1u);
        EXPECT_EQ(gliss_staves.size(), 2u);
        EXPECT_TRUE(gliss_staves.contains(0));
        EXPECT_TRUE(gliss_staves.contains(1));
    }
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    ASSERT_TRUE(document.export_score({.format = engrave::Format::MSCX}));
}

TEST(Read, TimeSigRewriteKeepsPrimaryNoteLineUnlinked) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(note_line_rewrite_xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    {
        Command cmd(master);
        Staff *staff = master.staff(0);
        Staff *linked = Factory::create_staff(staff->part());
        master.insert_staff_tracked(linked, 1, false);
        Excerpt::clone_staff(staff, linked);
        cmd.commit();
    }
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
        engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
    ASSERT_EQ(master.excerpts().size(), 1u);
    auto *excerpt = master.excerpts().front()->excerpt_score();
    {
        Command cmd(master);
        auto *start = chord_at(master, Fraction(0, 1))->up_note();
        auto *end = chord_at(master, Fraction(1, 4))->up_note();
        auto *line = Factory::create_note_line(start);
        line->set_note_span(start, end);
        master.add_element_linked(line, false);
        cmd.commit();
    }
    engrave::assign_missing_ids(master);

    ASSERT_TRUE(
        document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {3, 4}})}));
    const auto lines = live_note_lines(master);
    ASSERT_EQ(lines.size(), 1u);
    expect_line_on(lines.front(), 60, Fraction(0, 1), 62, Fraction(1, 4));
    EXPECT_EQ(lines.front()->staff_idx(), 0u);
    EXPECT_EQ(lines.front()->links(), nullptr);
    EXPECT_TRUE(live_note_lines(*excerpt).empty());
}

TEST(Read, TimeSigRewriteUsesLinkedNoteIdentityAcrossTabOrder) {
    using namespace mu::engraving;
    std::string xml(note_line_rewrite_xml);
    for (const auto &[pitch, tpc, added_pitch, added_tpc] : {std::array{60, 14, 64, 18}, std::array{62, 16, 65, 13}}) {
        const auto needle = to_std_string(loia::format("<Note><pitch>{}</pitch><tpc>{}</tpc></Note>", pitch, tpc));
        xml.replace(xml.find(needle), needle.size(),
                    loia::format("<Note><pitch>{}</pitch><tpc>{}</tpc><string>1</string><fret>1</fret></Note>"
                                 "<Note><pitch>{}</pitch><tpc>{}</tpc><string>2</string><fret>9</fret></Note>",
                                 pitch, tpc, added_pitch, added_tpc)
                        .c_str());
    }
    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    {
        Command cmd(master);
        auto *standard = master.staff(0);
        auto *tab = Factory::create_staff(standard->part());
        tab->set_staff_type(Fraction(0, 1), *StaffType::get_default_preset(StaffGroup::TAB));
        master.insert_staff_tracked(tab, 1, false);
        Excerpt::clone_staff(standard, tab);
        auto *start = chord_at(master, Fraction(0, 1))->notes().front();
        auto *end = chord_at(master, Fraction(1, 4))->notes().front();
        ASSERT_EQ(start->pitch(), 60);
        ASSERT_EQ(end->pitch(), 62);
        auto *tab_start = to_note(start->find_linked_in_staff(tab));
        auto *tab_end = to_note(end->find_linked_in_staff(tab));
        ASSERT_TRUE(tab_start && tab_end);
        std::ranges::sort(tab_start->chord()->notes(), std::greater{}, &Note::string);
        std::ranges::sort(tab_end->chord()->notes(), std::greater{}, &Note::string);
        ASSERT_EQ(tab_start->chord()->notes().back(), tab_start);
        ASSERT_EQ(tab_end->chord()->notes().back(), tab_end);
        auto *line = Factory::create_note_line(start);
        line->set_note_span(start, end);
        master.add_element_linked(line);
        cmd.commit();
    }
    engrave::assign_missing_ids(master);
    ASSERT_EQ(live_note_lines(master).size(), 2u);

    for (const engrave::Fraction meter : {engrave::Fraction{3, 4}, engrave::Fraction{4, 4}}) {
        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), meter})}));
        auto lines = live_note_lines(master);
        ASSERT_EQ(lines.size(), 2u);
        if (lines.front()->staff_idx() != 0) std::swap(lines.front(), lines.back());
        for (auto *line : lines) expect_line_on(line, 60, Fraction(0, 1), 62, Fraction(1, 4));
        ASSERT_NE(lines.front()->links(), nullptr);
        EXPECT_TRUE(lines.front()->links()->contains(lines.back()));
        EXPECT_EQ(lines.front()->start_element()->find_linked_in_staff(master.staff(1)), lines.back()->start_element());
        EXPECT_EQ(lines.front()->end_element()->find_linked_in_staff(master.staff(1)), lines.back()->end_element());
    }
}

static void expect_time_sig_rewrite_preserves_excerpt_grace_ties(bool with_line) {
    using namespace mu::engraving;
    std::string xml(note_line_rewrite_xml);
    for (const auto original : {std::string_view("<pitch>60</pitch><tpc>14</tpc>"), std::string_view("<pitch>71</pitch><tpc>19</tpc>")}) {
        xml.replace(xml.find(original), original.size(), "<pitch>61</pitch><tpc>21</tpc>");
    }
    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
        engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
    ASSERT_EQ(master.excerpts().size(), 1u);
    auto *excerpt = master.excerpts().front()->excerpt_score();
    auto *outside = chord_at(*excerpt, Fraction(2, 1))->up_note();
    const auto outside_handle = master.eid_register()->enroll(*outside);
    {
        Command cmd(master);
        auto *main = chord_at(*excerpt, Fraction(1, 4));
        auto *grace = Factory::create_chord(excerpt->dummy());
        grace->set_ownership_parent(main);
        grace->set_track(main->track());
        grace->set_note_type(NoteType::ACCIACCATURA);
        grace->set_duration_type(TDuration(DurationType::V_EIGHTH));
        auto *note = Factory::create_note(grace);
        note->set_pitch(61);
        note->set_tpc1(21);
        note->set_tpc2(21);
        grace->add(note);
        excerpt->add_element_linked(grace, false);
        if (with_line) {
            auto *line = Factory::create_note_line(note);
            line->set_note_span(note, chord_at(*excerpt, Fraction(1, 2))->up_note());
            excerpt->add_element_linked(line, false);
        }
        auto add_tie = [&](Note *start, Note *end) {
            auto *tie = Factory::create_tie(start);
            tie->set_start_note(start);
            tie->set_end_note(end);
            tie->set_track(start->track());
            tie->set_track2(end->track());
            excerpt->add_element_tracked(tie);
        };
        add_tie(chord_at(*excerpt, Fraction(0, 1))->up_note(), note);
        add_tie(note, outside);
        cmd.commit();
    }
    engrave::assign_missing_ids(master);

    for (const engrave::Fraction meter : {engrave::Fraction{3, 4}, engrave::Fraction{4, 4}, engrave::Fraction{2, 4}}) {
        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), meter})}));
        EXPECT_TRUE(live_note_lines(master).empty());
        EXPECT_TRUE(chord_at(master, Fraction(1, 4))->grace_notes().empty());
        const auto &graces = chord_at(*excerpt, Fraction(1, 4))->grace_notes();
        ASSERT_EQ(graces.size(), 1u);
        EXPECT_EQ(graces.front()->links(), nullptr);
        EXPECT_EQ(graces.front()->note_type(), NoteType::ACCIACCATURA);
        const auto lines = live_note_lines(*excerpt);
        ASSERT_EQ(lines.size(), with_line ? 1u : 0u);
        if (with_line) {
            EXPECT_EQ(lines.front()->start_element(), graces.front()->up_note());
            EXPECT_EQ(lines.front()->end_element(), chord_at(*excerpt, Fraction(1, 2))->up_note());
            EXPECT_EQ(lines.front()->links(), nullptr);
        }
        EXPECT_EQ(graces.front()->up_note()->pitch(), 61);
        auto *grace_note = graces.front()->up_note();
        auto *before = chord_at(*excerpt, Fraction(0, 1))->up_note();
        auto *after = chord_at(*excerpt, excerpt->last_measure()->tick())->up_note();
        EXPECT_EQ(master.eid_register()->item_from_handle(outside_handle), after);
        ASSERT_NE(grace_note->tie_back(), nullptr);
        ASSERT_NE(grace_note->tie_for(), nullptr);
        EXPECT_EQ(before->tie_for(), grace_note->tie_back());
        EXPECT_EQ(after->tie_back(), grace_note->tie_for());
        EXPECT_EQ(grace_note->tie_back()->start_note(), before);
        EXPECT_EQ(grace_note->tie_back()->end_note(), grace_note);
        EXPECT_EQ(grace_note->tie_for()->start_note(), grace_note);
        EXPECT_EQ(grace_note->tie_for()->end_note(), after);
    }
}

TEST(Read, TimeSigRewriteRestoresExcerptOnlyGraceBeforeItsLine) { expect_time_sig_rewrite_preserves_excerpt_grace_ties(true); }

TEST(Read, TimeSigRewriteRestoresExcerptOnlyGraceWithTiesAndNoLine) { expect_time_sig_rewrite_preserves_excerpt_grace_ties(false); }

TEST(Read, TimeSigRewriteKeepsTieIntoAfterGraceOnLastFragment) {
    using namespace mu::engraving;
    for (bool linked : {false, true}) {
        SCOPED_TRACE(linked);
        auto opened = g_engine->open(as_bytes(note_line_rewrite_xml));
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        auto &document = **opened;
        auto &master = master_of(document);
        const Fraction start_tick(1, 2);
        if (linked) {
            auto *main = chord_at(master, start_tick);
            add_test_grace(main, NoteType::ACCIACCATURA);
            auto *after = add_test_grace(main, NoteType::GRACE8_AFTER)->up_note();
            Command cmd(master);
            auto *tie = Factory::create_tie(main->up_note());
            tie->set_start_note(main->up_note());
            tie->set_end_note(after);
            tie->set_track(main->track());
            tie->set_track2(after->track());
            master.add_element_tracked(tie);
            auto *line = Factory::create_note_line(after);
            line->set_note_span(after, chord_at(master, Fraction(1, 1))->up_note());
            master.add_element_linked(line, false);
            cmd.commit();
        }
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
            engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
        ASSERT_EQ(master.excerpts().size(), 1u);
        auto *excerpt = master.excerpts().front()->excerpt_score();
        if (!linked) {
            auto *main = chord_at(*excerpt, start_tick);
            add_test_grace(main, NoteType::ACCIACCATURA);
            auto *after = add_test_grace(main, NoteType::GRACE8_AFTER)->up_note();
            Command cmd(master);
            auto *tie = Factory::create_tie(main->up_note());
            tie->set_start_note(main->up_note());
            tie->set_end_note(after);
            tie->set_track(main->track());
            tie->set_track2(after->track());
            excerpt->add_element_tracked(tie);
            cmd.commit();
        }
        engrave::assign_missing_ids(master);

        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {3, 4}})}));
        const Fraction split_tick(3, 4);
        for (Score *score : {static_cast<Score *>(&master), excerpt}) {
            auto *first = chord_at(*score, start_tick);
            auto *last = chord_at(*score, split_tick);
            ASSERT_NE(first, nullptr);
            ASSERT_NE(last, nullptr);
            ASSERT_TRUE(first->grace_notes_after().empty());
            ASSERT_TRUE(last->grace_notes_before().empty());

            auto *first_note = first->up_note();
            auto *last_note = last->up_note();
            ASSERT_NE(first_note->tie_for(), nullptr);
            EXPECT_EQ(first_note->tie_for()->end_note(), last_note);
            EXPECT_EQ(last_note->tie_back(), first_note->tie_for());
            if (!linked && score == &master) {
                EXPECT_TRUE(first->grace_notes_before().empty());
                EXPECT_TRUE(last->grace_notes_after().empty());
                EXPECT_EQ(last_note->tie_for(), nullptr);
                continue;
            }

            ASSERT_EQ(first->grace_notes_before().size(), 1u);
            ASSERT_EQ(last->grace_notes_after().size(), 1u);
            auto *after = last->grace_notes_after().front()->up_note();
            ASSERT_NE(last_note->tie_for(), nullptr);
            EXPECT_EQ(last_note->tie_for()->start_note(), last_note);
            EXPECT_EQ(last_note->tie_for()->end_note(), after);
            EXPECT_EQ(after->tie_back(), last_note->tie_for());
        }
        if (linked) {
            const auto lines = live_note_lines(master);
            ASSERT_EQ(lines.size(), 1u);
            EXPECT_EQ(lines.front()->start_element(), chord_at(master, split_tick)->grace_notes_after().front()->up_note());
            EXPECT_EQ(lines.front()->end_element(), chord_at(master, Fraction(1, 1))->up_note());
        }
    }
}

TEST(Read, TimeSigRewritePreservesExcerptUnlinkedLineOverrides) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(note_line_rewrite_xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
        engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
    ASSERT_EQ(master.excerpts().size(), 1u);
    Score *part = master.excerpts().front()->excerpt_score();
    ASSERT_NE(part, nullptr);

    const PointF part_gliss_offset = PointF(1.25, -2.5) * part->style().spatium();
    const PointF part_seg_off2 = PointF(0.75, 1.5) * part->style().spatium();
    const PointF part_bend_vertex = PointF(0.5, -1.0) * part->style().spatium();
    const Color part_bend_color(35, 110, 180);
    const Color part_noteline_color(200, 40, 60);
    const Spatium part_noteline_width(0.35);
    const AuthoredChildKey seg_key{AuthoredChildRole::SPANNER_SEGMENT, 0};

    {
        Command cmd(master);
        Note *c4 = chord_at(master, Fraction(0, 1))->up_note();
        Note *d4 = chord_at(master, Fraction(1, 4))->up_note();
        Note *g4 = chord_at(master, Fraction(5, 4))->up_note();
        Note *a4 = chord_at(master, Fraction(6, 4))->up_note();

        auto *gliss = Factory::create_glissando(c4);
        gliss->set_note_span(c4, d4);
        master.add_element_linked(gliss);

        auto *note_line = Factory::create_note_line(g4);
        note_line->set_note_span(g4, a4);
        master.add_element_linked(note_line);

        auto *bend = Factory::create_guitar_bend(d4);
        bend->set_bend_type(GuitarBendType::BEND);
        bend->set_note_span(d4, chord_at(master, Fraction(1, 2))->up_note());
        master.add_element_linked(bend);

        Spanner *part_bend = to_spanner(bend->find_linked_in_score(part));
        ASSERT_NE(part_bend, nullptr);
        part_bend->change_property(Pid::COLOR, PropertyValue::from_value(part_bend_color), PropertyFlags::NOSTYLE);
        part_bend->change_property(Pid::VISIBLE, false, PropertyFlags::NOSTYLE);
        ASSERT_TRUE(set_child_override(*part_bend, seg_key, Pid::BEND_VERTEX_OFF, part_bend_vertex, PropertyFlags::UNSTYLED));

        Spanner *part_gliss = to_spanner(gliss->find_linked_in_score(part));
        Spanner *part_note_line = to_spanner(note_line->find_linked_in_score(part));
        ASSERT_TRUE(part_gliss && part_note_line);

        // Unlink position on part_gliss (leaving appearance linked to master), plus a segment-level override.
        part_gliss->change_property(Pid::OFFSET, part_gliss_offset, PropertyFlags::UNSTYLED);
        ASSERT_TRUE(set_child_override(*part_gliss, seg_key, Pid::OFFSET2, part_seg_off2, PropertyFlags::NOSTYLE));

        // Unlink appearance + PropertyFlags::UNSTYLED on part_note_line (leaving position linked to master).
        part_note_line->change_property(Pid::COLOR, PropertyValue::from_value(part_noteline_color), PropertyFlags::UNSTYLED);
        part_note_line->change_property(Pid::LINE_WIDTH, part_noteline_width, PropertyFlags::UNSTYLED);
        part_note_line->change_property(Pid::VISIBLE, false, PropertyFlags::NOSTYLE);
        cmd.commit();
    }
    engrave::assign_missing_ids(master);

    for (const engrave::Fraction meter : {engrave::Fraction{3, 4}, engrave::Fraction{4, 4}}) {
        SCOPED_TRACE(loia::format("meter {}/{}", meter.num, meter.den).c_str());
        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), meter})}));

        const auto master_lines = live_note_lines(master);
        const auto part_lines = live_note_lines(*part);
        ASSERT_EQ(master_lines.size(), 3u);
        ASSERT_EQ(part_lines.size(), 3u);

        auto find_by_type = [](const std::vector<Spanner *> &lines, ElementType type) -> Spanner * {
            auto it = std::ranges::find_if(lines, [type](const Spanner *sp) { return sp->type() == type; });
            return it != lines.end() ? *it : nullptr;
        };

        Glissando *m_gliss = to_glissando(find_by_type(master_lines, ElementType::GLISSANDO));
        Glissando *p_gliss = to_glissando(find_by_type(part_lines, ElementType::GLISSANDO));
        NoteLine *m_nl = to_note_line(find_by_type(master_lines, ElementType::NOTELINE));
        NoteLine *p_nl = to_note_line(find_by_type(part_lines, ElementType::NOTELINE));
        auto *m_bend = find_by_type(master_lines, ElementType::GUITAR_BEND);
        auto *p_bend = find_by_type(part_lines, ElementType::GUITAR_BEND);
        ASSERT_TRUE(m_gliss && p_gliss && m_nl && p_nl && m_bend && p_bend);
        ASSERT_NE(m_bend->links(), nullptr);
        EXPECT_TRUE(m_bend->links()->contains(p_bend));
        EXPECT_TRUE(m_bend->visible());
        EXPECT_NE(m_bend->get_property(Pid::COLOR).value<Color>(), part_bend_color);
        EXPECT_FALSE(p_bend->visible());
        EXPECT_EQ(p_bend->get_property(Pid::COLOR).value<Color>(), part_bend_color);
        const auto *bend_override = authored_override_table(p_bend)->find(seg_key, Pid::BEND_VERTEX_OFF);
        ASSERT_NE(bend_override, nullptr);
        EXPECT_EQ(bend_override->flags, PropertyFlags::UNSTYLED);
        EXPECT_EQ(child_override(*p_bend, seg_key, Pid::BEND_VERTEX_OFF)->value<PointF>(), part_bend_vertex);
        EXPECT_FALSE(child_override(*m_bend, seg_key, Pid::BEND_VERTEX_OFF).has_value());
        EXPECT_FALSE(p_bend->is_appearance_linked_to_master());

        ASSERT_NE(m_gliss->links(), nullptr);
        EXPECT_TRUE(m_gliss->links()->contains(p_gliss));
        EXPECT_EQ(m_gliss->offset(), PointF());
        EXPECT_EQ(p_gliss->offset(), part_gliss_offset);
        EXPECT_FALSE(p_gliss->is_position_linked_to_master());
        EXPECT_TRUE(p_gliss->is_appearance_linked_to_master());
        ASSERT_TRUE(child_override(*p_gliss, seg_key, Pid::OFFSET2).has_value());
        EXPECT_EQ(child_override(*p_gliss, seg_key, Pid::OFFSET2)->value<PointF>(), part_seg_off2);
        EXPECT_FALSE(child_override(*m_gliss, seg_key, Pid::OFFSET2).has_value());

        ASSERT_NE(m_nl->links(), nullptr);
        EXPECT_TRUE(m_nl->links()->contains(p_nl));
        EXPECT_TRUE(m_nl->visible());
        EXPECT_EQ(m_nl->property_flags(Pid::LINE_WIDTH), PropertyFlags::STYLED);
        EXPECT_NE(m_nl->get_property(Pid::COLOR).value<Color>(), part_noteline_color);
        EXPECT_FALSE(p_nl->visible());
        EXPECT_EQ(p_nl->get_property(Pid::COLOR).value<Color>(), part_noteline_color);
        EXPECT_EQ(p_nl->line_width(), part_noteline_width);
        EXPECT_EQ(p_nl->property_flags(Pid::LINE_WIDTH), PropertyFlags::UNSTYLED);
        EXPECT_FALSE(p_nl->is_appearance_linked_to_master());
        EXPECT_TRUE(p_nl->is_position_linked_to_master());
    }

    // Verify still-linked property groups propagate from master without clobbering unlinked overrides.
    const auto master_lines = live_note_lines(master);
    const auto part_lines = live_note_lines(*part);
    Spanner *m_gliss = *std::ranges::find_if(master_lines, [](const Spanner *sp) { return sp->is_glissando(); });
    Spanner *p_gliss = *std::ranges::find_if(part_lines, [](const Spanner *sp) { return sp->is_glissando(); });
    Spanner *m_nl = *std::ranges::find_if(master_lines, [](const Spanner *sp) { return sp->is_note_line(); });
    Spanner *p_nl = *std::ranges::find_if(part_lines, [](const Spanner *sp) { return sp->is_note_line(); });

    const Color master_gliss_color(20, 120, 220);
    const PointF master_nl_offset = PointF(-0.5, 1.0) * master.style().spatium();
    {
        Command cmd(master);
        m_gliss->change_property(Pid::COLOR, PropertyValue::from_value(master_gliss_color), PropertyFlags::UNSTYLED);
        m_nl->change_property(Pid::OFFSET, master_nl_offset, PropertyFlags::UNSTYLED);
        cmd.commit();
    }
    EXPECT_EQ(p_gliss->get_property(Pid::COLOR).value<Color>(), master_gliss_color);
    EXPECT_EQ(p_gliss->offset(), part_gliss_offset);
    EXPECT_EQ(p_nl->offset(), master_nl_offset);
    EXPECT_EQ(p_nl->get_property(Pid::COLOR).value<Color>(), part_noteline_color);
    EXPECT_FALSE(p_nl->visible());
    EXPECT_EQ(p_nl->property_flags(Pid::LINE_WIDTH), PropertyFlags::UNSTYLED);

    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    auto saved = document.export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(saved) << saved.error().message.c_str();
    ASSERT_TRUE(g_engine->open(*saved));
}

namespace {
// 4/4 measure 1 holds a 3:2 half-note triplet [C4 (0), E4 (1/3), G4 (2/3)]; measure 2 has an explicit 4/4 TimeSig.
constexpr std::string_view split_tuplet_xml = R"(<museScore version="4.60"><Score><Division>480</Division>
<Part><Staff id="1"/><Instrument id="guitar"><trackName>Guitar</trackName><instrumentId>pluck.guitar</instrumentId></Instrument></Part>
<Staff id="1">
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Tuplet><normalNotes>2</normalNotes><actualNotes>3</actualNotes><baseNote>half</baseNote></Tuplet>
<Chord><durationType>half</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>
<endTuplet/>
</voice></Measure>
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>half</durationType><Note><pitch>71</pitch><tpc>19</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>72</pitch><tpc>14</tpc></Note></Chord>
</voice></Measure>
</Staff></Score></museScore>)";

bool split_tuplet_into_two_four(mu::engraving::MasterScore &master) {
    using namespace mu::engraving;
    Command cmd(master);
    Measure *m1 = master.first_measure();
    Segment *old_ts = m1->find_segment(SegmentType::TIME_SIG, Fraction(0, 1));
    if (old_ts) master.remove_element_linked(old_ts);
    if (!EditTimeSig::rewrite_measures(&master, m1, m1, Fraction(2, 4), muse::nidx)) return false;
    Measure *new_m1 = master.first_measure();
    Segment *ts_seg = new_m1->ensure_segment(SegmentType::TIME_SIG, Fraction(0, 1));
    TimeSig *ts = Factory::create_time_sig(ts_seg);
    ts->set_sig(Fraction(2, 4));
    ts->set_track(0);
    master.add_element_linked(ts);
    cmd.commit();
    engrave::assign_missing_ids(master);
    return true;
}
} // namespace

TEST(Read, TimeSigRewriteKeepsAfterGraceBeforeGeneratedTieContinuation) {
    using namespace mu::engraving;
    auto add_after_grace = [](Chord *main) {
        auto *grace = Factory::create_chord(main->score()->dummy());
        grace->set_track(main->track());
        grace->set_note_type(NoteType::GRACE8_AFTER);
        grace->set_duration_type(DurationType::V_EIGHTH);
        grace->set_ticks(Fraction(1, 8));
        auto *note = Factory::create_note(grace);
        note->set_pitch(65);
        note->set_tpc1(13);
        note->set_tpc2(13);
        grace->add(note);
        main->add(grace);
    };
    for (const bool in_tuplet : {false, true}) {
        for (const bool linked : {false, true}) {
            SCOPED_TRACE(loia::format("tuplet {} linked {}", in_tuplet, linked).c_str());
            auto opened = g_engine->open(as_bytes(in_tuplet ? split_tuplet_xml : note_line_rewrite_xml));
            ASSERT_TRUE(opened) << opened.error().message.c_str();
            auto &document = **opened;
            auto &master = master_of(document);
            if (in_tuplet) {
                ASSERT_TRUE(split_tuplet_into_two_four(master));
            } else {
                ASSERT_TRUE(document.edit(
                    {loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {3, 4}})}));
            }

            const Fraction start_tick = in_tuplet ? Fraction(1, 3) : Fraction(1, 2);
            const Fraction continuation_tick = in_tuplet ? Fraction(1, 2) : Fraction(3, 4);
            auto *first = chord_at(master, start_tick);
            auto *continuation = chord_at(master, continuation_tick);
            ASSERT_TRUE(first && continuation);
            const auto *tie = continuation->up_note()->tie_back();
            ASSERT_TRUE(tie && tie->generated());
            ASSERT_EQ(tie->start_note(), first->up_note());
            if (in_tuplet) {
                ASSERT_TRUE(continuation->tuplet() && continuation->tuplet()->generated());
            }
            if (linked) add_after_grace(first);

            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
            ASSERT_EQ(master.excerpts().size(), 1u);
            auto *excerpt = master.excerpts().front()->excerpt_score();
            auto *excerpt_first = chord_at(*excerpt, start_tick);
            ASSERT_NE(excerpt_first, nullptr);
            if (linked) {
                ASSERT_EQ(excerpt_first->grace_notes_after().size(), 1u);
                const auto *links = first->grace_notes_after().front()->links();
                ASSERT_TRUE(links && links->contains(excerpt_first->grace_notes_after().front()));
            } else {
                ASSERT_TRUE(first->grace_notes_after().empty());
                add_after_grace(excerpt_first);
            }
            engrave::assign_missing_ids(master);

            ASSERT_TRUE(document.edit(
                {loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {4, 4}})}));

            for (Score *score : {static_cast<Score *>(&master), excerpt}) {
                SCOPED_TRACE(score == &master ? "master" : "excerpt");
                const auto *rewritten_first = chord_at(*score, start_tick);
                const auto *rewritten_continuation = chord_at(*score, continuation_tick);
                ASSERT_NE(rewritten_first, nullptr);
                const bool expect_grace = linked || score == excerpt;
                ASSERT_EQ(rewritten_first->grace_notes_after().size(), expect_grace ? 1u : 0u);
                if (expect_grace) {
                    const auto *grace = rewritten_first->grace_notes_after().front();
                    EXPECT_EQ(grace->ownership_parent(), rewritten_first);
                    EXPECT_EQ(grace->tick(), start_tick);
                    EXPECT_EQ(grace->up_note()->pitch(), 65);
                }
                EXPECT_EQ(rewritten_first->end_tick(), continuation_tick);
                ASSERT_NE(rewritten_continuation, nullptr);
                EXPECT_TRUE(rewritten_continuation->grace_notes_after().empty());

                const auto *start = rewritten_first->up_note();
                const auto *end = rewritten_continuation->up_note();
                const auto *rewritten_tie = start->tie_for();
                ASSERT_NE(rewritten_tie, nullptr);
                EXPECT_EQ(rewritten_tie->start_note(), start);
                EXPECT_EQ(rewritten_tie->end_note(), end);
                EXPECT_EQ(end->tie_back(), rewritten_tie);
            }
        }
    }
}

TEST(Read, TimeSigRewriteKeepsNoteLinesOnSplitTupletContinuations) {
    using namespace mu::engraving;

    // Baseline: without an anchored line or grace note, recombining the split generated tuplet absorbs the continuation.
    {
        auto opened = g_engine->open(as_bytes(split_tuplet_xml));
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        auto &document = **opened;
        auto &master = master_of(document);
        ASSERT_TRUE(split_tuplet_into_two_four(master));
        Chord *cont = chord_at(master, Fraction(1, 2));
        ASSERT_NE(cont, nullptr);
        ASSERT_TRUE(cont->tuplet() && cont->tuplet()->generated());
        ASSERT_TRUE(cont->up_note()->tie_back() && cont->up_note()->tie_back()->generated());

        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {4, 4}})}));
        const Chord *c4 = chord_at(master, Fraction(0, 1));
        const Chord *e4 = chord_at(master, Fraction(1, 3));
        const Chord *g4 = chord_at(master, Fraction(2, 3));
        ASSERT_TRUE(c4 && e4 && g4);
        EXPECT_EQ(c4->up_note()->pitch(), 60);
        EXPECT_EQ(e4->up_note()->pitch(), 64);
        EXPECT_EQ(e4->ticks(), Fraction(1, 2));
        EXPECT_EQ(e4->up_note()->tie_for(), nullptr);
        EXPECT_EQ(g4->up_note()->pitch(), 67);
        EXPECT_EQ(chord_at(master, Fraction(1, 2)), nullptr);
    }

    enum class Anchor { ENDS_ON_CONTINUATION, START_TO_CONTINUATION, GRACE_ON_CONTINUATION };
    for (const Anchor anchor : {Anchor::ENDS_ON_CONTINUATION, Anchor::START_TO_CONTINUATION, Anchor::GRACE_ON_CONTINUATION}) {
        SCOPED_TRACE(static_cast<int>(anchor));
        auto opened = g_engine->open(as_bytes(split_tuplet_xml));
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        auto &document = **opened;
        auto &master = master_of(document);
        ASSERT_TRUE(split_tuplet_into_two_four(master));

        Chord *c4 = chord_at(master, Fraction(0, 1));
        Chord *e4_first = chord_at(master, Fraction(1, 3));
        Chord *continuation = chord_at(master, Fraction(1, 2));
        Chord *g4 = chord_at(master, Fraction(2, 3));
        ASSERT_TRUE(c4 && e4_first && continuation && g4);
        ASSERT_TRUE(continuation->tuplet() && continuation->tuplet()->generated());
        ASSERT_TRUE(continuation->up_note()->tie_back() && continuation->up_note()->tie_back()->generated());

        Note *grace_note = nullptr;
        if (anchor == Anchor::GRACE_ON_CONTINUATION) {
            Command cmd(master);
            master.set_grace_note(e4_first, 59, NoteType::ACCIACCATURA, Constants::division / 2);
            grace_note = master.set_grace_note(continuation, 62, NoteType::ACCIACCATURA, Constants::division / 2);
            cmd.commit();
            ASSERT_EQ(continuation->grace_notes().size(), 1u);
        }

        Spanner *line = nullptr;
        switch (anchor) {
            case Anchor::ENDS_ON_CONTINUATION:
                line = Factory::create_glissando(c4->up_note());
                line->set_note_span(c4->up_note(), continuation->up_note());
                break;
            case Anchor::START_TO_CONTINUATION:
                line = Factory::create_note_line(e4_first->up_note());
                line->set_note_span(e4_first->up_note(), continuation->up_note());
                break;
            case Anchor::GRACE_ON_CONTINUATION:
                line = Factory::create_glissando(grace_note);
                line->set_note_span(grace_note, g4->up_note());
                break;
        }
        master.add_element(line);
        engrave::assign_missing_ids(master);

        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {4, 4}})}));

        const Chord *new_c4 = chord_at(master, Fraction(0, 1));
        const Chord *new_e4_first = chord_at(master, Fraction(1, 3));
        const Chord *new_continuation = chord_at(master, Fraction(1, 2));
        const Chord *new_g4 = chord_at(master, Fraction(2, 3));
        ASSERT_TRUE(new_c4 && new_e4_first && new_continuation && new_g4);
        ASSERT_NE(new_continuation->tuplet(), nullptr);
        EXPECT_EQ(new_continuation->tuplet(), new_e4_first->tuplet());
        EXPECT_EQ(new_continuation->tuplet()->elements().size(), 4u);
        ASSERT_NE(new_continuation->up_note()->tie_back(), nullptr);
        EXPECT_EQ(new_continuation->up_note()->tie_back()->start_note(), new_e4_first->up_note());

        const auto lines = live_note_lines(master);
        ASSERT_EQ(lines.size(), 1u);
        switch (anchor) {
            case Anchor::ENDS_ON_CONTINUATION: expect_line_on(lines.front(), 60, Fraction(0, 1), 64, Fraction(1, 2)); break;
            case Anchor::START_TO_CONTINUATION: expect_line_on(lines.front(), 64, Fraction(1, 3), 64, Fraction(1, 2)); break;
            case Anchor::GRACE_ON_CONTINUATION: {
                expect_line_on(lines.front(), 62, Fraction(1, 2), 67, Fraction(2, 3));
                const Note *start = to_note(lines.front()->start_element());
                ASSERT_TRUE(start->chord()->is_grace());
                EXPECT_EQ(start->chord()->ownership_parent(), new_continuation);
                ASSERT_EQ(new_e4_first->grace_notes().size(), 1u);
                EXPECT_EQ(new_e4_first->grace_notes().front()->up_note()->pitch(), 59);
                ASSERT_EQ(new_continuation->grace_notes().size(), 1u);
                EXPECT_EQ(new_continuation->grace_notes().front()->up_note()->pitch(), 62);
                break;
            }
        }
        EXPECT_EQ(parked_note_lines(master), 0u);
        ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    }
}

TEST(Read, TupletAddDoesNotDuplicateExistingElement) {
    using namespace mu::engraving;
    constexpr std::string_view xml = R"(<museScore version="4.60"><Score><Division>480</Division>
<Part><Staff id="1"/><Instrument id="piano"><trackName>Piano</trackName><instrumentId>keyboard.piano</instrumentId></Instrument></Part>
<Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Tuplet><normalNotes>2</normalNotes><actualNotes>3</actualNotes><baseNote>quarter</baseNote></Tuplet>
<Tuplet><normalNotes>2</normalNotes><actualNotes>3</actualNotes><baseNote>eighth</baseNote></Tuplet>
<Chord><durationType>eighth</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Rest><durationType>eighth</durationType></Rest>
<Rest><durationType>eighth</durationType></Rest>
<endTuplet/>
<Chord><durationType>quarter</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
<Rest><durationType>quarter</durationType></Rest>
<endTuplet/>
<Rest><durationType>half</durationType></Rest>
</voice></Measure></Staff></Score></museScore>)";

    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &master = master_of(**opened);
    EXPECT_TRUE(master.shared_parts().empty());

    auto *first_chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    ASSERT_NE(first_chord, nullptr);
    Tuplet *inner = first_chord->tuplet();
    ASSERT_NE(inner, nullptr);
    Tuplet *outer = inner->tuplet();
    ASSERT_NE(outer, nullptr);
    ASSERT_EQ(outer->elements().size(), 3u);
    ASSERT_EQ(inner->elements().size(), 3u);

    const loia::Vec<DurationElement *> expected_outer = outer->elements();
    const loia::Vec<DurationElement *> expected_inner = inner->elements();
#ifdef NDEBUG
    for (DurationElement *el : expected_outer) {
        outer->add(el);
    }
    inner->add(first_chord);
    EXPECT_EQ(outer->elements(), expected_outer);
    EXPECT_EQ(inner->elements(), expected_inner);
#else
    EXPECT_DEATH(outer->add(expected_outer[0]), "contains");
    EXPECT_DEATH(inner->add(first_chord), "contains");
    EXPECT_EQ(outer->elements(), expected_outer);
    EXPECT_EQ(inner->elements(), expected_inner);
#endif
}

TEST(Read, NormalizeRepairsGraceTieTicksAfterMeasureInsertion) {
    using namespace mu::engraving;
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    auto *measure = master.first_measure();
    auto *main = to_chord(measure->first(SegmentType::CHORD_REST)->element(0));
    auto *before = Factory::copy_chord(*main);
    auto *after = Factory::copy_chord(*main);
    before->set_note_type(NoteType::ACCIACCATURA);
    after->set_note_type(NoteType::GRACE8_AFTER);
    for (auto *grace : {before, after}) {
        grace->set_duration_type(DurationType::V_EIGHTH);
        grace->set_ticks(Fraction(1, 8));
    }
    main->add(before);
    main->add(after);
    auto *start = before->notes().front();
    std::unique_ptr<Tie> tie(Factory::create_tie(start));
    tie->set_end_note(after->notes().front());
    start->add(tie.get());
    const Fraction old_tick = tie->tick();
    master.mutation_session()->begin();
    master.insert_measure(measure);
    const auto count = master.layout_state.whole_count + master.layout_state.range_count;
    normalize_score(master);
    EXPECT_GT(before->tick(), old_tick);
    EXPECT_EQ(tie->tick(), before->tick());
    EXPECT_FALSE(tie->has_layout_data());
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
    start->remove(tie.get());
    master.mutation_session()->end(false);
}

TEST(Read, NormalizeCleansInvalidMelismaBeforeRepairingLyricTicks) {
    using namespace mu::engraving;
    for (const auto &[with_separator, ticks] :
         std::array{std::pair{false, Fraction(1, 4)}, std::pair{true, Fraction(1, 4)}, std::pair{false, Lyrics::temp_melisma_ticks},
                    std::pair{true, Lyrics::temp_melisma_ticks}}) {
        for (const auto syllabic : {LyricsSyllabic::BEGIN, LyricsSyllabic::MIDDLE}) {
            auto document = open_path(engrave::fs::join(engrave::fs::parent_path(write470_fixture()), "ties_mismatched.mscx"));
            ASSERT_TRUE(document);
            auto &master = master_of(**document);
            auto *segment = master.first_measure()->first(SegmentType::CHORD_REST);
            auto *first = to_chord(segment->element(0));
            auto *second = to_chord(segment->next(SegmentType::CHORD_REST)->element(0));
            auto *lyrics = Factory::create_lyrics(first);
            lyrics->set_track(0);
            lyrics->set_syllabic(syllabic);
            lyrics->set_ticks(ticks);
            first->add(lyrics);
            auto *following = Factory::create_lyrics(second);
            following->set_track(0);
            second->add(following);
            if (with_separator) {
                auto *separator = Factory::create_lyrics_line(lyrics);
                separator->set_track(0);
                separator->set_track2(0);
                separator->set_start_element(first);
                separator->set_end_element(second);
                separator->set_ticks(Fraction(1, 4));
                lyrics->set_separator(separator);
                master.add_unmanaged_spanner(separator);
            }
            lyrics->set_need_remove_invalid_segments();
            ASSERT_TRUE(lyrics->need_remove_invalid_segments());
            master.set_layout_all();
            const auto count = master.layout_state.whole_count + master.layout_state.range_count;
            normalize_score(master);
            EXPECT_EQ(lyrics->ticks(), Fraction(0, 1));
            EXPECT_EQ(lyrics->syllabic(), syllabic == LyricsSyllabic::BEGIN ? LyricsSyllabic::SINGLE : LyricsSyllabic::END);
            EXPECT_EQ(lyrics->separator(), nullptr);
            EXPECT_FALSE(lyrics->need_remove_invalid_segments());
            EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
        }
    }
}

TEST(Read, MissingNativeDisplayIdentitiesAreFinalizedBeforeSaving) {
    auto source = mmr_source();
    const auto first_measure = source.find("<Measure>") + std::string("<Measure>").size();
    source.insert(first_measure, "<MeasureNumber><text>99</text></MeasureNumber>");
    auto opened = g_engine->open(as_bytes(source));
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    auto *number = master.first_measure()->mstaves().front()->measure_number();
    ASSERT_NE(number, nullptr);
    EXPECT_FALSE(number->generated());
    EXPECT_TRUE(number->eid().is_valid());
    ASSERT_TRUE((*opened)->checkpoint("number"));
    auto legacy = mmr_source();
    const auto after_first = legacy.find("</Measure>") + std::string("</Measure>").size();
    legacy.insert(after_first, "<Measure><multiMeasureRest>2</multiMeasureRest><voice>"
                               "<KeySig><concertKey>3</concertKey><actualKey>3</actualKey></KeySig>"
                               "<Rest><durationType>measure</durationType></Rest></voice></Measure>");
    auto reopened = g_engine->open(as_bytes(legacy));
    ASSERT_TRUE(reopened) << reopened.error().message.c_str();
    auto &restored = master_of(**reopened);
    EXPECT_EQ(restored.first_measure()->mm_rest(), nullptr);
    auto *key = restored.first_measure()->find_segment_r(mu::engraving::SegmentType::KEY_SIG, mu::engraving::Fraction(0, 1));
    ASSERT_NE(key, nullptr);
    ASSERT_NE(key->element(0), nullptr);
    EXPECT_EQ(mu::engraving::to_key_sig(key->element(0))->key(), mu::engraving::Key::A);
    EXPECT_EQ(restored.layout_state.whole_count + restored.layout_state.range_count, 0u);
    EXPECT_TRUE((*reopened)->checkpoint("mmr"));
}

TEST(Read, LegacyMmrLocksAndStaffTextRecoverAcrossEmbeddedExcerpt) {
    using namespace mu::engraving;
    const auto score = [](std::string_view first, std::string_view last, std::string_view display) {
        return to_std_string(
            loia::format(R"(<Score><Division>480</Division><Style><createMultiMeasureRests>1</createMultiMeasureRests></Style>
<Part><Staff id="1"/><Instrument><trackName>Piano</trackName></Instrument></Part><Staff id="1">
<Measure><eid>{}</eid><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig><Rest><durationType>measure</durationType></Rest></voice></Measure>
<Measure><multiMeasureRest>2</multiMeasureRest><eid>{}</eid><mmRestLast>{}</mmRestLast>
<MeasureNumber><text>91</text></MeasureNumber><MMRestRange><text>bars</text></MMRestRange><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>
<Measure><eid>{}</eid><voice><Rest><durationType>measure</durationType></Rest></voice></Measure></Staff>
<SystemLocks><systemLock><startMeasure>{}</startMeasure><endMeasure>{}</endMeasure></systemLock></SystemLocks></Score>)",
                         first, display, last, last, display, last));
    };
    auto input = score("A_A", "B_B", "C_C");
    input.insert(input.rfind("</Score>"), score("D_D", "E_E", "F_F"));
    auto opened = g_engine->open(as_bytes("<museScore version=\"5.00\">" + input + "</museScore>"));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &master = master_of(**opened);
    ASSERT_EQ(master.excerpts().size(), 1u);
    for (auto *source : master.score_list()) {
        EXPECT_EQ(source->first_measure()->mm_rest(), nullptr);
        const auto locks = source->system_locks()->all_locks();
        ASSERT_EQ(locks.size(), 1u);
        EXPECT_EQ(locks.front()->start_mb(), source->first_measure());
        EXPECT_EQ(locks.front()->end_mb(), source->last_measure());
        auto *row = source->first_measure()->mstaves().front();
        ASSERT_NE(row->measure_number(), nullptr);
        ASSERT_NE(row->mm_range_text(), nullptr);
        EXPECT_EQ(row->measure_number()->xml_text(), "91");
        EXPECT_EQ(row->mm_range_text()->xml_text(), "[bars]");
    }
    const auto write = [&] {
        muse::io::Buffer buffer;
        buffer.open(muse::io::IODevice::WRITE_ONLY);
        rw::WriteInOutData inout(&master);
        inout.ctx.set_inline_style(true);
        inout.ctx.set_inline_excerpts(true);
        EXPECT_TRUE(mu::engraving::write::Writer().write_score(&master, &buffer, &inout));
        return std::string(reinterpret_cast<const char *>(buffer.data().data()), buffer.data().size());
    };
    const auto cold = write();
    EXPECT_TRUE((*opened)->checkpoint("legacy-source"));
    ASSERT_TRUE((*opened)->render({.format = engrave::RenderFormat::SVG}));
    EXPECT_EQ(write(), cold);
    for (auto *source : master.score_list()) {
        source->layout_data_store()->clear();
        EXPECT_EQ(source->system_locks()->all_locks().front()->start_mb(), source->first_measure());
    }
}

TEST(Read, BoundedNativeWritePreservesDisabledAutoplace) {
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    master.style().set(mu::engraving::Sid::AUTOPLACE_ENABLED, false);
    auto *chord = mu::engraving::to_chord(master.first_measure()->first(mu::engraving::SegmentType::CHORD_REST)->element(0));
    chord->notes().front()->set_autoplace(false);
    auto complete = (*document)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(complete);
    const auto offset = std::string(reinterpret_cast<const char *>(complete->data()), complete->size()).find("<autoplace>0</autoplace>");
    ASSERT_NE(offset, std::string::npos);
    const auto limited = (*document)->export_score({.format = engrave::Format::MSCX, .capture = {.max_bytes = offset + 5}});
    ASSERT_FALSE(limited);
    EXPECT_EQ(limited.error().code, ErrorCode::RESOURCE_LIMIT);
    EXPECT_FALSE(master.style().style_b(mu::engraving::Sid::AUTOPLACE_ENABLED));
}

TEST(Read, MmrCopiesKeepSourceRepeatsTempoHarmonyAndBeamingGroups) {
    using namespace mu::engraving;
    auto source = read_text(write470_fixture());
    source.insert(source.find("</Style>"), "<createMultiMeasureRests>1</createMultiMeasureRests>");
    const auto begin = source.find("<Chord>");
    const auto end = source.find("</Chord>", begin) + std::string("</Chord>").size();
    source.replace(begin, end - begin, "<Rest><durationType>measure</durationType></Rest>");
    source.insert(source.find("</Measure>") + std::string("</Measure>").size(),
                  "<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>");
    auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    auto *first = master.first_measure();
    auto *last = master.last_measure();
    auto *marker = Factory::create_marker(first);
    marker->set_track(0);
    marker->set_marker_type(MarkerType::SEGNO);
    first->add(marker);
    auto *jump = Factory::create_jump(last);
    jump->set_track(0);
    jump->set_jump_type(JumpType::DS);
    last->add(jump);
    auto *segment = first->first(SegmentType::CHORD_REST);
    auto *tempo = Factory::create_tempo_text(segment);
    tempo->set_track(0);
    tempo->set_tempo(BeatsPerSecond(1.0));
    tempo->set_follow_text(false);
    segment->add(tempo);
    auto *harmony = Factory::create_harmony(segment);
    harmony->set_track(0);
    harmony->set_harmony("C");
    segment->add(harmony);
    master.parts().front()->update_harmony_channels(false);
    master.rebuild_midi_mapping();
    auto *signature = master.staff(0)->time_sig(Fraction(0, 1));
    ASSERT_NE(signature, nullptr);
    Groups custom;
    custom.add_stop(240, DurationType::V_EIGHTH, BeamMode::BEGIN);
    signature->set_groups(custom);
    master.style().set(Sid::CREATE_MULTI_MEASURE_RESTS, true);
    master.do_layout();
    auto *display = first->mm_rest();
    ASSERT_NE(display, nullptr);
    EXPECT_EQ(jump->find_measure(), last);
    EXPECT_EQ(marker->find_measure(), first);
    EXPECT_EQ(tempo->find_measure(), first);
    EXPECT_EQ(harmony->find_measure(), first);
    ASSERT_NE(master.layout_copy(*tempo), nullptr);
    EXPECT_NE(master.layout_copy(*tempo), tempo);
    EXPECT_EQ(master.layout_copy(*tempo)->find_measure(), display);
    EXPECT_TRUE(master.layout_copy(*tempo)->is_layout_copy());
    master.set_layout_all();
    const auto count = master.layout_state.whole_count + master.layout_state.range_count;
    normalize_document(master);
    master.init_automation();
    EXPECT_EQ(master.repeat_list(true).ticks(), 2 * master.end_tick().ticks());
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).tempo(0).val, 1.0);
    EXPECT_EQ(master.staff(0)->time_sig(Fraction(0, 1)), signature);
    EXPECT_EQ(master.staff(0)->group(Fraction(0, 1)), custom);
    const auto annotations = segment->annotations();
    EXPECT_EQ(std::ranges::count(annotations, harmony), 1);
    EXPECT_EQ(std::ranges::count(annotations, tempo), 1);
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
    PlaybackScoreBuilder builder;
    using namespace muse::mpe;
    auto profile = loia::make_arc<ArticulationsProfile>();
    ArticulationPattern pattern;
    pattern.emplace(0, ArticulationPatternSegment(ArrangementPattern(hundred_percent, 0),
                                                  PitchPattern(ArticulationMap::expected_size, ten_percent, 0),
                                                  ExpressionPattern(ArticulationMap::expected_size, ten_percent, 0)));
    profile->set_pattern(ArticulationType::STANDARD, pattern);
    builder.profiles.profiles.fill(profile);
    auto playback = builder.build(&master);
    std::size_t chord_notes = 0;
    for (const auto &[id, events] : playback.tracks) chord_notes += events.notes.size();
    EXPECT_GT(chord_notes, 0u); // The source contains rests only; these are chord-symbol events.
}

TEST(Read, MmrRenderKeepsSemanticQueryAndOutlineSourceIdentity) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(mmr_source()), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *first = master.first_measure();
    auto *segment = first->first(SegmentType::CHORD_REST);
    auto *tempo = Factory::create_tempo_text(segment);
    tempo->set_track(0);
    tempo->set_tempo(BeatsPerSecond(1.0));
    tempo->set_follow_text(false);
    tempo->set_xml_text("Andante");
    segment->add(tempo);
    master.set_layout_all();
    normalize_document(master);
    master.init_automation();
    engrave::assign_missing_ids(master);
    const auto id = engrave::from_engine(tempo->eid());
    const auto before = document.outline();
    ASSERT_TRUE(before);
    engrave::Query query;
    query.types = loia::Vec<loia::String>::of("Tempo", "TimeSig", "Clef");
    const auto before_items = document.query(query);
    ASSERT_TRUE(before_items);
    ASSERT_TRUE(document.page_count());
    ASSERT_NE(first->mm_rest(), nullptr);
    const auto count = master.layout_state.whole_count + master.layout_state.range_count;
    const auto after = document.outline();
    const auto after_items = document.query(query);
    ASSERT_TRUE(after);
    ASSERT_TRUE(after_items);
    ASSERT_EQ(after->signatures.size(), before->signatures.size());
    for (std::size_t i = 0; i < before->signatures.size(); ++i) {
        EXPECT_EQ(after->signatures[i].type, before->signatures[i].type);
        EXPECT_EQ(after->signatures[i].tick, before->signatures[i].tick);
        EXPECT_EQ(after->signatures[i].bpm, before->signatures[i].bpm);
    }
    ASSERT_EQ(after_items->elements.size(), before_items->elements.size());
    for (std::size_t i = 0; i < before_items->elements.size(); ++i) {
        const auto &a = before_items->elements[i];
        const auto &b = after_items->elements[i];
        EXPECT_EQ(a.id, b.id);
        EXPECT_EQ(a.measure, b.measure);
        EXPECT_EQ(a.tick, b.tick);
    }
    EXPECT_EQ(tempo->ownership_parent(), segment);
    EXPECT_TRUE(document.get(id, loia::Vec<loia::String>::of("text")));
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
    query.layout_boxes = true;
    const auto boxes = document.query(query);
    ASSERT_TRUE(boxes);
    const auto found = std::ranges::find(boxes->elements, id, &engrave::ElementInfo::id);
    ASSERT_NE(found, boxes->elements.end());
    EXPECT_TRUE(found->box.has_value());
    ASSERT_NE(master.layout_copy(*tempo), nullptr);
    EXPECT_EQ(master.layout_copy(*tempo)->find_measure(), first->mm_rest());
    // Rebuild and dissolve overlays without deleting or registering source items.
    master.style().set(Sid::CREATE_MULTI_MEASURE_RESTS, false);
    master.set_layout_all();
    ASSERT_TRUE(document.page_count());
    EXPECT_EQ(master.layout_copy(*tempo), nullptr);
    EXPECT_EQ(tempo->ownership_parent(), segment);
    master.style().set(Sid::CREATE_MULTI_MEASURE_RESTS, true);
    master.set_layout_all();
    ASSERT_TRUE(document.page_count());
    ASSERT_NE(master.layout_copy(*tempo), nullptr);
    segment->remove(tempo);
    delete tempo;
    master.set_layout_all();
    ASSERT_TRUE(document.page_count());
    EXPECT_TRUE(first->mm_rest()->first(SegmentType::CHORD_REST)->annotations().empty());
}

TEST(Read, InsertBeforeRenderedMmrKeepsTempoAndRepeatMarkersOnSourceMeasures) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(mmr_source()), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *first = master.first_measure();
    auto *last = master.last_measure();
    auto *marker = Factory::create_marker(first);
    marker->set_track(0);
    marker->set_marker_type(MarkerType::SEGNO);
    first->add(marker);
    auto *jump = Factory::create_jump(last);
    jump->set_track(0);
    jump->set_jump_type(JumpType::DS);
    last->add(jump);
    auto *segment = first->first(SegmentType::CHORD_REST);
    auto *tempo = Factory::create_tempo_text(segment);
    tempo->set_track(0);
    tempo->set_tempo(BeatsPerSecond(1.0));
    tempo->set_follow_text(false);
    segment->add(tempo);
    master.set_layout_all();
    normalize_document(master);
    master.init_automation();
    engrave::assign_missing_ids(master);
    ASSERT_TRUE(document.page_count());
    ASSERT_NE(first->mm_rest(), nullptr);
    const auto count = master.layout_state.whole_count + master.layout_state.range_count;
    ASSERT_TRUE(document.edit(
        {loia::Vec<engrave::Op>::of(engrave::InsertMeasures{.before = engrave::Ref{engrave::from_engine(first->eid())}, .count = 1})}));
    EXPECT_EQ(tempo->find_measure(), first);
    EXPECT_EQ(marker->find_measure(), first);
    EXPECT_EQ(jump->find_measure(), last);
    EXPECT_EQ(tempo->tick(), Fraction(1, 1));
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).tempo(0).val, 2.0);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).tempo(1920).val, 1.0);
    EXPECT_EQ(master.repeat_list(true).ticks(), 5 * whole_note_ticks);
    EXPECT_TRUE(document.get(engrave::from_engine(marker->eid()), loia::Vec<loia::String>::of("text")));
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
}

TEST(Read, MmrBreathPauseSurvivesSourceLengthChangeWithoutLayout) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(mmr_source()), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *first = master.first_measure();
    auto *last = master.last_measure();
    auto *segment = last->get_segment_r(SegmentType::BREATH, last->ticks());
    auto *breath = Factory::create_breath(segment);
    breath->set_track(0);
    breath->set_pause(1.0);
    segment->add(breath);
    master.set_layout_all();
    normalize_document(master);
    master.init_automation();
    const auto before = master.tempo_timeline(false).utick2utime(master.end_tick().ticks());
    ASSERT_TRUE(document.page_count());
    ASSERT_NE(first->mm_rest(), nullptr);
    const auto count = master.layout_state.whole_count + master.layout_state.range_count;
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
        engrave::SetProperty{engrave::Ref{engrave::from_engine(first->eid())}, "timesigActual", engrave::Fraction{2, 1}})}));
    EXPECT_EQ(breath->find_measure(), last);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).utick2utime(master.end_tick().ticks()), before + 2.0);
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
}

TEST(Read, ExcerptClonesSourceAfterRenderedMmrBoundaryBecomesStale) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(mmr_source(true)), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *first = master.first_measure();
    auto *last = master.last_measure();
    auto *jump = Factory::create_jump(last);
    jump->set_track(0);
    jump->set_jump_type(JumpType::DC);
    last->add(jump);
    master.set_layout_all();
    normalize_document(master);
    master.init_automation();
    engrave::assign_missing_ids(master);
    ASSERT_TRUE(document.page_count());
    ASSERT_NE(first->next_measure()->mm_rest(), nullptr);
    const auto count = master.layout_state.whole_count + master.layout_state.range_count;
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
        engrave::SetProperty{engrave::Ref{engrave::from_engine(first->eid())}, "timesigActual", engrave::Fraction{2, 1}})}));
    const auto outline = document.outline();
    ASSERT_TRUE(outline);
    ASSERT_TRUE(
        document.edit({loia::Vec<engrave::Op>::of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(outline->parts.front().id)})}));
    ASSERT_EQ(master.excerpts().size(), 1u);
    auto *part_score = master.excerpts().front()->excerpt_score();
    ASSERT_NE(part_score, nullptr);
    EXPECT_EQ(part_score->end_tick(), master.end_tick());
    EXPECT_EQ(part_score->last_measure()->tick(), master.last_measure()->tick());
    for (auto *measure = part_score->first_measure(); measure; measure = measure->next_measure()) EXPECT_EQ(measure->mm_rest(), nullptr);
    const auto found = std::ranges::find_if(part_score->last_measure()->el(), [](const auto *item) { return item->is_jump(); });
    ASSERT_NE(found, part_score->last_measure()->el().end());
    EXPECT_EQ((*found)->tick(), jump->tick());
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
    EXPECT_EQ(part_score->layout_state.whole_count + part_score->layout_state.range_count, 0u);
}

TEST(Read, NativeMasterExportLeavesGeneratedExcerptsCold) {
    for (const auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
        auto opened = g_engine->open(write470_fixture());
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        const auto outline = document.outline();
        ASSERT_TRUE(outline);
        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(outline->parts.front().id)})}));
        ASSERT_EQ(master.excerpts().size(), 1u);
        auto *part = master.excerpts().front()->excerpt_score();
        ASSERT_NE(part, nullptr);
        EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
        EXPECT_EQ(part->layout_state.whole_count + part->layout_state.range_count, 0u);
        ASSERT_TRUE(document.export_score({.format = format}));
        EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
        EXPECT_EQ(part->layout_state.whole_count + part->layout_state.range_count, 0u);
        EXPECT_TRUE(master.pages().empty());
        EXPECT_TRUE(part->pages().empty());
        ASSERT_TRUE(document.export_score({.format = format}));
        EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
        EXPECT_EQ(part->layout_state.whole_count + part->layout_state.range_count, 0u);
    }
}

TEST(Read, LegacyMmrMarkersRestoreTheCorrectSourceEndpoint) {
    using namespace mu::engraving;
    const auto fixture = engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "engrave/tests/data/mmr/legacy_source_ownership.mscx");
    for (const auto version : {"4.60", "5.00"}) {
        struct MarkerCase {
            const char *type;
            const char *style;
            const char *label;
            bool at_end;
        };

        for (const auto &[type, style, label, at_end] :
             {MarkerCase{"fine", "repeat_right", "fine", true}, MarkerCase{"coda", "repeat_right", "coda", true},
              MarkerCase{"user", "repeat_right", "custom-end", true}, MarkerCase{"user", "repeat_left", "custom-start", false}}) {
            SCOPED_TRACE(std::string(version) + ":" + label);
            auto source = read_text(fixture);
            source.replace(source.find("5.00"), 4, version);
            const auto jump = source.find("<Jump>");
            const auto jump_end = source.find("</Jump>", jump) + std::string("</Jump>").size();
            source.replace(jump, jump_end - jump,
                           loia::format("<Marker><style>{}</style><label>{}</label><markerType>{}</markerType><text>{}</text></Marker>",
                                        style, label, type, label)
                               .c_str());
            const bool fine = std::string_view(type) == "fine";
            source.insert(source.rfind("</Staff>"),
                          std::string("<Measure>") +
                              (fine ? "<Jump><jumpTo>start</jumpTo><playUntil>fine</playUntil><text>D.C. al Fine</text></Jump>" : "") +
                              "<voice><Rest><durationType>measure</durationType></Rest></voice></Measure>");
            auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
            ASSERT_TRUE(opened);
            auto &document = **opened;
            auto &master = master_of(document);
            auto *expected = at_end ? master.first_measure()->next_measure() : master.first_measure();
            const auto found = std::ranges::find_if(expected->el(), [](const auto *item) { return item->is_marker(); });
            ASSERT_NE(found, expected->el().end());
            EXPECT_EQ(to_marker(*found)->label(), label);
            EXPECT_EQ((*found)->tick(), expected->tick());
            if (fine) EXPECT_EQ(master.repeat_list(true).ticks(), 5 * whole_note_ticks);
            EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
            const auto saved = document.export_score({.format = engrave::Format::MSCX});
            ASSERT_TRUE(saved);
            auto reloaded = g_engine->open(*saved, {.format = engrave::Format::MSCX});
            ASSERT_TRUE(reloaded);
            auto &copy = master_of(**reloaded);
            auto *copy_measure = at_end ? copy.first_measure()->next_measure() : copy.first_measure();
            EXPECT_TRUE(std::ranges::any_of(copy_measure->el(), [](const auto *item) { return item->is_marker(); }));
            if (fine) EXPECT_EQ(copy.repeat_list(true).ticks(), 5 * whole_note_ticks);
        }
    }
}

TEST(Read, NativeLoadRestoresLegacyMmrSourceOwnershipBeforePlayback) {
    using namespace mu::engraving;
    const auto path = engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "engrave/tests/data/mmr/legacy_source_ownership.mscx");
    auto opened = g_engine->open(path);
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *first = master.first_measure();
    auto *last = master.last_measure();
    auto *segment = first->first(SegmentType::CHORD_REST);
    const auto tempo = std::ranges::find_if(segment->annotations(), [](const auto *item) { return item->is_tempo_text(); });
    ASSERT_NE(tempo, segment->annotations().end());
    EXPECT_EQ((*tempo)->find_measure(), first);
    const auto jump = std::ranges::find_if(last->el(), [](const auto *item) { return item->is_jump(); });
    ASSERT_NE(jump, last->el().end());
    auto *breaths = last->find_segment_r(SegmentType::BREATH, last->ticks());
    ASSERT_NE(breaths, nullptr);
    ASSERT_NE(breaths->element(0), nullptr);
    EXPECT_EQ(breaths->element(0)->find_measure(), last);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).tempo(0).val, 1.0);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).utick2utime(master.end_tick().ticks()), 9.0);
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
}

TEST(Read, NormalizeResolvesSpannerEndsAgainstRealMeasuresWithMmRests) {
    using namespace mu::engraving;
    auto source = read_text(write470_fixture());
    source.insert(source.find("</Style>"), "<createMultiMeasureRests>1</createMultiMeasureRests>");
    const auto chord_begin = source.find("<Chord>");
    const auto chord_end = source.find("</Chord>", chord_begin) + std::string("</Chord>").size();
    source.replace(chord_begin, chord_end - chord_begin, "<Rest><durationType>measure</durationType></Rest>");
    source.insert(source.find("</Measure>") + std::string("</Measure>").size(),
                  "<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>");
    auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    ASSERT_TRUE((*opened)->page_count());
    auto &master = master_of(**opened);
    ASSERT_NE(master.first_measure(), master.last_measure());
    ASSERT_NE(master.first_measure()->mm_rest(), nullptr);
    std::array<Spanner *, 2> spanners{Factory::create_trill(master.dummy()), Factory::create_ottava(master.dummy())};
    for (auto *spanner : spanners) {
        spanner->set_track(0);
        spanner->set_track2(0);
        spanner->set_tick(Fraction(0, 1));
        spanner->set_tick2(master.end_tick());
        master.add_spanner(spanner, false);
    }
    master.set_layout_all();
    const auto count = master.layout_state.whole_count + master.layout_state.range_count;
    normalize_score(master);
    for (auto *spanner : spanners) {
        ASSERT_NE(spanner->end_element(), nullptr);
        EXPECT_EQ(spanner->end_element()->find_measure(), master.last_measure());
        EXPECT_FALSE(spanner->has_layout_data());
    }
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
    const auto &repeats = master.repeat_list(false);
    ASSERT_EQ(repeats.size(), 1u);
    EXPECT_EQ(repeats.front()->first_measure(), master.first_measure());
    EXPECT_EQ(repeats.front()->last_measure(), master.last_measure());
    for (auto *measure : repeats.front()->measure_list()) EXPECT_FALSE(measure->is_mm_rest());
}

TEST(Read, NormalizeRepairsLyricDurationsAndTieTicksWithoutLayout) {
    using namespace mu::engraving;
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    auto *lyrics = Factory::create_lyrics(chord);
    lyrics->set_track(chord->track());
    lyrics->set_ticks(Fraction(2, 1));
    chord->add(lyrics);
    master.set_layout_all();
    const auto count = master.layout_state.whole_count + master.layout_state.range_count;
    normalize_score(master);
    EXPECT_EQ(lyrics->ticks(), Fraction(0, 1));
    EXPECT_EQ(lyrics->separator(), nullptr);
    EXPECT_FALSE(lyrics->has_layout_data());
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);

    auto tied = open_path(engrave::fs::join(engrave::fs::parent_path(write470_fixture()), "ties_mismatched.mscx"));
    ASSERT_TRUE(tied);
    auto &tie_score = master_of(**tied);
    std::vector<Tie *> ties;
    for (auto *object : engrave::document_objects(tie_score)) {
        if (object->is_note()) {
            if (auto *tie = to_note(object)->tie_for()) {
                ties.push_back(tie);
                tie->set_tick(Fraction(10, 1));
            }
        }
    }
    ASSERT_FALSE(ties.empty());
    tie_score.set_layout_all();
    const auto tie_count = tie_score.layout_state.whole_count + tie_score.layout_state.range_count;
    normalize_score(tie_score);
    for (auto *tie : ties) EXPECT_EQ(tie->tick(), tie->start_note()->chord()->tick());
    EXPECT_EQ(tie_score.layout_state.whole_count + tie_score.layout_state.range_count, tie_count);
}

TEST(Read, NormalizeKeepsOffNoteAnchorsOutOfSourceAndDoesNotLayOut) {
    using namespace mu::engraving;
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    auto *hairpin = Factory::create_hairpin(master.dummy());
    hairpin->set_track(0);
    hairpin->set_track2(0);
    hairpin->set_tick(Fraction(1, 4));
    hairpin->set_tick2(Fraction(3, 4));
    master.add_spanner(hairpin, false);
    master.set_layout_all();
    const auto count = master.layout_state.whole_count + master.layout_state.range_count;
    const auto objects = engrave::document_objects(master);
    normalize_score(master);
    EXPECT_EQ(engrave::document_objects(master), objects);
    EXPECT_EQ(master.first_measure()->find_segment(SegmentType::TIME_TICK, Fraction(1, 4)), nullptr);
    EXPECT_EQ(master.first_measure()->find_segment(SegmentType::TIME_TICK, Fraction(3, 4)), nullptr);
    EXPECT_FALSE(hairpin->has_layout_data());
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
}

TEST(Read, ExplicitFullLayoutNormalizesLegacyDirectPitchChanges) {
    using namespace mu::engraving;
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    auto *note = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0))->notes().front();
    const int line = note->line();
    ASSERT_FALSE(master.normalize_state.dirty);
    note->set_pitch(note->pitch() + 12);
    master.do_layout();
    EXPECT_EQ(note->line(), line - 7);
}

TEST(Read, FullStaffSemanticNormalizationDoesNotLayOut) {
    using namespace mu::engraving;
    auto document = open_path(engrave::fs::join(engrave::fs::parent_path(write470_fixture()), "four_flutes.mscx"));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    master.parts()[1]->set_show(false);
    auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(voices));
    auto *note = chord->notes().front();
    const int expected = note->line();
    note->set_line(invalid_line);
    master.set_layout_all();
    const auto count = master.layout_state.whole_count + master.layout_state.range_count;
    normalize_score(master, {.include_hidden_staves = false});
    EXPECT_EQ(note->line(), invalid_line);
    prepare_semantic_edit(master);
    EXPECT_EQ(note->line(), expected);
    EXPECT_TRUE(master.normalize_state.includes_hidden_staves);
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
}

TEST(Read, SemanticNoteLineAndCrossMeasureUpdatesDoNotAllocateLayout) {
    using namespace mu::engraving;
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    auto *original = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    std::unique_ptr<Chord> chord(Factory::copy_chord(*original));
    auto *note = chord->notes().front();
    ASSERT_FALSE(note->has_layout_data());
    const auto count = master.layout_state.whole_count + master.layout_state.range_count;
    note->set_line(invalid_line);
    note->update_line();
    EXPECT_NE(note->line(), invalid_line);
    EXPECT_FALSE(note->has_layout_data());
    chord->set_cross_measure(CrossMeasure::FIRST);
    EXPECT_TRUE(normalize_cross_measure(*chord, false));
    EXPECT_EQ(chord->cross_measure(), CrossMeasure::UNKNOWN);
    EXPECT_FALSE(normalize_cross_measure(*chord, false));
    EXPECT_FALSE(chord->has_layout_data());
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
}

TEST(Read, UnlaidElementsHaveImmutableTypedLayoutDefaults) {
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    std::unique_ptr<mu::engraving::Chord> first_owner(mu::engraving::Factory::create_chord(master.dummy()));
    auto &first = *first_owner;
    std::unique_ptr<mu::engraving::Chord> second_owner(mu::engraving::Factory::create_chord(master.dummy()));
    auto &second = *second_owner;
    const mu::engraving::Chord &query = first;
    const mu::engraving::EngravingItem &base_query = first;
    EXPECT_FALSE(first.has_layout_data());
    EXPECT_FALSE(second.has_layout_data());
    EXPECT_EQ(query.ldata(), second.ldata());
    EXPECT_EQ(base_query.ldata(), query.ldata());
    EXPECT_EQ(query.pos(), muse::PointF());
    EXPECT_TRUE(query.shape().empty());
    EXPECT_TRUE(query.ldata()->bbox().is_null());
    EXPECT_EQ(query.z(), mu::engraving::default_z(query.type()));
    // Reading a default must leave it unresolved; explicit copies preserve z separately.
    std::unique_ptr<mu::engraving::MeasureRepeat> z_probe(mu::engraving::Factory::create_measure_repeat(master.dummy()));
    EXPECT_EQ(z_probe->z(), mu::engraving::default_z(mu::engraving::ElementType::MEASURE_REPEAT));
    EXPECT_EQ(query.get_property(mu::engraving::Pid::Z).to_int(), query.z());
    EXPECT_FALSE(first.has_layout_data());
    mu::engraving::EngravingItem::disconnect_all_origin_items(&first);
    EXPECT_FALSE(first.has_layout_data());
    auto *data = first.mutldata();
    EXPECT_TRUE(first.has_layout_data());
    EXPECT_NE(data, second.ldata());
    data->set_pos(3.0, 4.0);
    EXPECT_EQ(query.pos(), muse::PointF(3.0, 4.0));
    EXPECT_EQ(second.pos(), muse::PointF());
    EXPECT_FALSE(second.has_layout_data());
}

TEST(Read, MeasureRepeatCopiesPreserveZWhenConvertedToRest) {
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    for (const bool read_source : {false, true}) {
        for (const int explicit_z : {-1, 4321}) {
            std::unique_ptr<mu::engraving::MeasureRepeat> repeat(mu::engraving::Factory::create_measure_repeat(master.dummy()));
            repeat->set_z(explicit_z);
            const int expected = explicit_z == -1 ? mu::engraving::default_z(mu::engraving::ElementType::MEASURE_REPEAT) : explicit_z;
            if (read_source) {
                EXPECT_EQ(repeat->z(), expected);
            }
            std::unique_ptr<mu::engraving::Rest> rest(mu::engraving::Factory::copy_rest(*repeat));
            EXPECT_EQ(rest->type(), mu::engraving::ElementType::REST);
            EXPECT_EQ(rest->z(), expected);
            loia::Vec<loia::u8> bytes;
            muse::io::Buffer buffer(&bytes);
            ASSERT_TRUE(buffer.open(muse::io::IODevice::WRITE_ONLY));
            {
                mu::engraving::XmlWriter xml(&buffer);
                mu::engraving::write::TWrite::write_property(rest.get(), xml, mu::engraving::Pid::Z);
                xml.flush();
            }
            const std::string serialized(reinterpret_cast<const char *>(bytes.data()), bytes.size());
            EXPECT_NE(serialized.find("<z>" + std::to_string(expected) + "</z>"), std::string::npos);
        }
    }
}

TEST(Read, GraceNoteQueryResultsAreIndependent) {
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    std::unique_ptr<mu::engraving::Chord> chord_owner(mu::engraving::Factory::create_chord(master.dummy()));
    auto &chord = *chord_owner;
    auto *grace = mu::engraving::Factory::create_chord(master.dummy());
    grace->set_note_type(mu::engraving::NoteType::ACCIACCATURA);
    chord.add(grace);
    const auto &all = chord.grace_notes_before();
    ASSERT_EQ(all.size(), 1);
    EXPECT_EQ(all.front(), grace);
    EXPECT_TRUE(chord.grace_notes_before(true).empty());
    EXPECT_EQ(all.size(), 1);
    EXPECT_TRUE(chord.grace_notes_before(true).empty());
    auto *after = mu::engraving::Factory::create_chord(master.dummy());
    after->set_note_type(mu::engraving::NoteType::GRACE8_AFTER);
    after->set_grace_index(1);
    chord.add(after);
    auto *last = mu::engraving::Factory::create_chord(master.dummy());
    last->set_note_type(mu::engraving::NoteType::GRACE16_AFTER);
    last->set_grace_index(2);
    chord.add(last);
    const auto &after_all = chord.grace_notes_after();
    ASSERT_EQ(after_all.size(), 2);
    EXPECT_EQ(after_all.front(), last);
    EXPECT_EQ(after_all.back(), after);
    EXPECT_EQ(after_all.at(1), after);
    const loia::Vec<mu::engraving::Chord *> owned = after_all;
    EXPECT_EQ(owned, loia::Vec<mu::engraving::Chord *>::of(last, after));
    EXPECT_TRUE(chord.grace_notes_after(true).empty());
    EXPECT_EQ(after_all.size(), 2);
    EXPECT_FALSE(chord.has_layout_data());
}

TEST(Read, GraceGroupsAreOwnedByLayoutScope) {
    using namespace mu::engraving;
    using namespace mu::engraving::rendering::score;
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    Segment *segment = master.first_measure()->first(SegmentType::CHORD_REST);
    Chord *chord = to_chord(segment->element(0));
    add_test_grace(chord, NoteType::ACCIACCATURA);
    EXPECT_EQ(grace_group_count(&master), 0);
    // A retained segment clone has elements and empty attachment slots.
    std::unique_ptr<Segment> retained(segment->clone());
    {
        LayoutContext context(&master);
        ChordLayout::append_grace_notes(chord, context);
        const GraceNotesGroup *group = context.grace_group(chord, false);
        ASSERT_NE(group, nullptr);
        EXPECT_EQ(group->parent(), chord);
        ASSERT_EQ(segment->pre_appended_item(0), group);
        {
            LayoutContext nested(&master);
            nested.update_grace_group(chord, false);
        }
        EXPECT_EQ(segment->pre_appended_item(0), group);
    }
    EXPECT_EQ(grace_group_count(&master), 0);
    EXPECT_THROW(
        {
            LayoutContext context(&master);
            ChordLayout::append_grace_notes(chord, context);
            throw std::runtime_error("unwind layout");
        },
        std::runtime_error);
    EXPECT_EQ(grace_group_count(&master), 0);
    master.do_layout();
    EXPECT_EQ(grace_group_count(&master), 0);
    // No edit invalidation is needed between runs, even for a hidden staff.
    master.parts().front()->set_show(false);
    Chord *grace = chord->grace_notes().front();
    chord->remove(grace);
    delete grace;
    master.do_layout();
    EXPECT_EQ(grace_group_count(&master), 0);
}

TEST(Read, GraceGroupsDoNotSurviveRepeatedScoreLayout) {
    auto document = open_path(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/tab_grace_prebend.mscx"));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    EXPECT_EQ(grace_group_count(&master), 0);
    auto baseline = (*document)->render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(baseline);
    for (int run = 0; run < 2; ++run) {
        master.do_layout();
        EXPECT_EQ(grace_group_count(&master), 0);
        auto rendered = (*document)->render({.format = engrave::RenderFormat::SVG});
        ASSERT_TRUE(rendered);
        EXPECT_EQ(rendered->pages, baseline->pages);
    }
}

TEST(Read, GraceSpacingIsIndependentOfPreviousLayoutContext) {
    using namespace mu::engraving;
    using namespace mu::engraving::rendering::score;
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    Measure *measure = master.first_measure();
    Segment *segment = measure->first(SegmentType::CHORD_REST);
    add_test_grace(to_chord(segment->element(0)), NoteType::ACCIACCATURA);
    master.do_layout();
    const auto expected = segment->staff_shape(0).size();
    for (int run = 0; run < 2; ++run) {
        {
            LayoutContext context(&master);
            MeasureLayout::update_grace_notes(measure, context);
            EXPECT_EQ(segment->staff_shape(0).size(), expected);
        }
        EXPECT_EQ(grace_group_count(&master), 0);
    }
}

TEST(Read, SlurGraceGroupsDoNotSurviveRepeatedScoreLayout) {
    auto document = open_path(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/slurs.mscz"));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    EXPECT_EQ(grace_group_count(&master), 0);
    auto baseline = (*document)->render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(baseline);
    for (int run = 0; run < 2; ++run) {
        master.do_layout();
        EXPECT_EQ(grace_group_count(&master), 0);
        auto rendered = (*document)->render({.format = engrave::RenderFormat::SVG});
        ASSERT_TRUE(rendered);
        EXPECT_EQ(rendered->pages, baseline->pages);
    }
}

TEST(Read, GraceLayoutScopeClearsMovedSegmentAfterSourceDeletion) {
    using namespace mu::engraving;
    using namespace mu::engraving::rendering::score;
    auto source = read_text(write470_fixture());
    const auto start = source.find("<Measure>");
    const auto end = source.find("</Measure>", start);
    ASSERT_NE(start, std::string::npos);
    ASSERT_NE(end, std::string::npos);
    std::string second = source.substr(start, end + std::string_view("</Measure>").size() - start);
    for (const auto &[from, to] : {std::pair{"C_C", "H_H"}, {"D_D", "I_I"}, {"E_E", "J_J"}, {"F_F", "K_K"}, {"G_G", "L_L"}}) {
        const auto pos = second.find(from);
        ASSERT_NE(pos, std::string::npos);
        second.replace(pos, std::char_traits<char>::length(from), to);
    }
    source.insert(end + std::string_view("</Measure>").size(), second);
    auto opened = g_engine->open(as_bytes(source));
    ASSERT_TRUE(opened);
    auto document = std::move(*opened);
    auto &master = master_of(*document);
    Measure *measure = master.first_measure();
    Measure *next = measure->next_measure();
    ASSERT_NE(next, nullptr);
    Segment *source_segment = measure->first(SegmentType::CHORD_REST);
    Chord *chord = to_chord(source_segment->element(0));
    Chord *grace = add_test_grace(chord, NoteType::GRACE8_AFTER);
    ASSERT_EQ(chord->end_tick(), measure->end_tick());
    Segment *clef_segment = measure->get_segment(SegmentType::CLEF, measure->end_tick());
    if (!clef_segment->element(0)) {
        Clef *clef = Factory::create_clef(clef_segment);
        clef->set_track(0);
        clef_segment->add(clef);
    }
    {
        LayoutContext context(&master);
        ChordLayout::append_grace_notes(chord, context);
        ASSERT_EQ(context.grace_group(chord, true)->appended_segment(), clef_segment);
        ASSERT_EQ(clef_segment->pre_appended_item(0), context.grace_group(chord, true));
        mutate_reparent_segment(clef_segment, next, Fraction(0, 1));
        ASSERT_EQ(clef_segment->measure(), next);
        chord->remove(grace);
        delete grace;
        source_segment->remove(chord);
        delete chord;
    }
    EXPECT_EQ(clef_segment->pre_appended_item(0), nullptr);
    EXPECT_EQ(grace_group_count(&master), 0);
}

TEST(Read, GraceLayoutScopeSurvivesDeletedNonemptyMergedSegment) {
    using namespace mu::engraving;
    using namespace mu::engraving::rendering::score;
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    Measure *measure = master.first_measure();
    Chord *first = to_chord(measure->first(SegmentType::CHORD_REST)->element(0));
    first->set_duration_type(DurationType::V_HALF);
    first->set_ticks(Fraction(1, 2));
    Segment *segment = measure->get_segment(SegmentType::CHORD_REST, measure->tick() + Fraction(1, 2));
    Chord *second = Factory::copy_chord(*first);
    second->set_track(0);
    segment->add(second);
    Chord *after = add_test_grace(first, NoteType::GRACE8_AFTER);
    Chord *before = add_test_grace(second, NoteType::ACCIACCATURA);
    {
        LayoutContext context(&master);
        ChordLayout::append_grace_notes(first, context);
        ChordLayout::append_grace_notes(second, context);
        const GraceNotesGroup *merged = context.grace_group(first, true);
        ASSERT_EQ(segment->pre_appended_item(0), merged);
        ASSERT_EQ(merged->size(), 2);
        EXPECT_NE(std::find(merged->begin(), merged->end(), before), merged->end());
        measure->remove(segment);
        delete segment;
        // Group teardown must not dereference either the freed grace or segment.
    }
    EXPECT_EQ(grace_group_count(&master), 0);
    {
        LayoutContext context(&master);
        const GraceNotesGroup &fresh = context.update_grace_group(first, true);
        ASSERT_EQ(fresh.size(), 1);
        EXPECT_EQ(fresh.front(), after);
    }
    EXPECT_EQ(grace_group_count(&master), 0);
}

// Palette-only elements are ignored by both supported native readers.
TEST(Read, UnknownActionIconIsSkipped) {
    for (const std::string version : {"4.60", "5.00"}) {
        std::string fixture = read_text(write470_fixture());
        fixture.replace(fixture.find("4.70"), 4, version);
        const auto voice = fixture.find("<voice>") + std::string("<voice>").size();
        fixture.insert(voice, "<ActionIcon><action>insert-vbox</action></ActionIcon>");
        auto document = g_engine->open(as_bytes(fixture));
        ASSERT_TRUE(document) << document.error().message.c_str();
        auto saved = (*document)->export_score({.format = engrave::Format::MSCX});
        ASSERT_TRUE(saved) << saved.error().message.c_str();
        const std::string xml(reinterpret_cast<const char *>(saved->data()), saved->size());
        EXPECT_EQ(xml.find("<ActionIcon>"), std::string::npos);
    }
}

TEST(Read, NativeViewModesRenderAsPagesAndRoundTrip) {
    auto baseline = g_engine->open(as_bytes(read_text(write470_fixture())));
    ASSERT_TRUE(baseline);
    auto expected = (*baseline)->render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(expected);
    auto baseline_saved = (*baseline)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(baseline_saved);
    auto baseline_reopened = g_engine->open(*baseline_saved);
    ASSERT_TRUE(baseline_reopened);
    auto expected_reopened = (*baseline_reopened)->render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(expected_reopened);
    for (const std::string version : {"4.60", "5.00"}) {
        for (const std::string mode : {"line", "system"}) {
            std::string fixture = read_text(write470_fixture());
            fixture.replace(fixture.find("4.70"), 4, version);
            fixture.insert(fixture.find("<Score>") + 7, "<layoutMode>" + mode + "</layoutMode>");
            auto document = g_engine->open(as_bytes(fixture));
            ASSERT_TRUE(document) << document.error().message.c_str();
            auto rendered = (*document)->render({.format = engrave::RenderFormat::SVG});
            ASSERT_TRUE(rendered) << rendered.error().message.c_str();
            EXPECT_EQ(rendered->pages, expected->pages);
            auto saved = (*document)->export_score({.format = engrave::Format::MSCX});
            ASSERT_TRUE(saved);
            const std::string xml(reinterpret_cast<const char *>(saved->data()), saved->size());
            EXPECT_NE(xml.find("<layoutMode>" + mode + "</layoutMode>"), std::string::npos);
            auto reopened = g_engine->open(*saved);
            ASSERT_TRUE(reopened);
            auto again = (*reopened)->render({.format = engrave::RenderFormat::SVG});
            ASSERT_TRUE(again);
            EXPECT_EQ(again->pages, expected_reopened->pages);
        }
    }
}

TEST(Read, InstrumentLabelNumberFlags500) {
    const auto path = engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "engrave/tests/data/upstream-label/show-number-short-500.mscx");
    const std::string fixture = read_text(path);
    constexpr std::string_view short_tag = "<showNumberShort>0</showNumberShort>";
    const auto position = fixture.find(short_tag);
    ASSERT_NE(position, std::string::npos);

    const auto check_flags = [](engrave::Document &document, bool long_flag, bool short_flag) {
        const auto &parts = master_of(document).parts();
        ASSERT_EQ(parts.size(), 1u);
        const auto *instrument = parts.front()->instrument();
        ASSERT_NE(instrument, nullptr);
        const auto &label = instrument->instrument_label();
        EXPECT_EQ(label.number(), 1);
        EXPECT_EQ(label.show_number_long(), long_flag);
        EXPECT_EQ(label.show_number_short(), short_flag);
    };
    const auto check_roundtrip = [&](const std::string &xml, bool long_flag, bool short_flag) {
        auto document = g_engine->open(as_bytes(xml), {.format = engrave::Format::MSCX});
        ASSERT_TRUE(document) << document.error().message.c_str();
        check_flags(**document, long_flag, short_flag);
        for (auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
            SCOPED_TRACE(format == engrave::Format::MSCX ? "MSCX" : "MSCZ");
            const auto saved = (*document)->export_score({.format = format, .native_version = "5.00"});
            ASSERT_TRUE(saved) << saved.error().message.c_str();
            auto reopened = g_engine->open(*saved, {.format = format});
            ASSERT_TRUE(reopened) << reopened.error().message.c_str();
            check_flags(**reopened, long_flag, short_flag);
        }
    };

    // The reported file omits showNumberLong: its default must stay true.
    {
        SCOPED_TRACE("short only; long defaults to true");
        check_roundtrip(fixture, true, false);
    }
    for (bool long_false : {false, true}) {
        SCOPED_TRACE(long_false ? "short omitted; long false" : "both flags omitted");
        std::string xml = fixture;
        xml.replace(position, short_tag.size(), long_false ? "<showNumberLong>0</showNumberLong>" : "");
        check_roundtrip(xml, !long_false, true);
    }
    for (bool long_flag : {false, true}) {
        for (bool short_flag : {false, true}) {
            for (bool short_first : {false, true}) {
                SCOPED_TRACE(loia::format("long={}, short={}, short_first={}", long_flag, short_flag, short_first).c_str());
                const auto long_xml = to_std_string(loia::format("<showNumberLong>{}</showNumberLong>", int(long_flag)));
                const auto short_xml = to_std_string(loia::format("<showNumberShort>{}</showNumberShort>", int(short_flag)));
                std::string xml = fixture;
                xml.replace(position, short_tag.size(), short_first ? short_xml + long_xml : long_xml + short_xml);
                check_roundtrip(xml, long_flag, short_flag);
            }
        }
    }
}

TEST(Read, RepeatRepairPublishesExplicitChanges) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(repeat_edit_xml), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    auto *session = master.mutation_session();
    auto *first = master.first_measure()->first(SegmentType::CHORD_REST)->element(0);
    auto *second_measure = master.first_measure()->next_measure();
    auto *second = second_measure->first(SegmentType::CHORD_REST)->element(0);
    auto *slur = Factory::create_slur(master.dummy());
    slur->set_start_element(first);
    slur->set_end_element(second);
    slur->set_track(0);
    slur->set_track2(0);
    slur->set_tick(first->tick());
    slur->set_ticks(second->tick() - first->tick());
    slur->set_incoming(true);
    session->begin();
    master.add_element_linked(slur);
    session->end();
    ASSERT_TRUE(slur->is_incoming());
    session->begin();
    mutate_property(second_measure, Pid::REPEAT_END, false);
    session->prepare_commit();
    EXPECT_FALSE(slur->is_incoming());
    session->end();
    EXPECT_FALSE(second_measure->repeat_end());
    EXPECT_FALSE(slur->is_incoming());
}

TEST(Read, RepeatChangeAndTieInOneBatchMatchSeparateBatches) {
    using namespace mu::engraving;
    std::vector<loia::Tuple<int, bool, bool>> expected;
    loia::Vec<loia::u8> expected_midi;
    for (bool combined : {false, true}) {
        auto opened = g_engine->open(as_bytes(repeat_edit_xml), {.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *repeat_measure = master.first_measure()->next_measure();
        auto *note = to_chord(repeat_measure->first(SegmentType::CHORD_REST)->element(0))->up_note();
        const auto repeat_ref = engrave::Ref{engrave::from_engine(repeat_measure->eid())};
        const auto note_ref = engrave::Ref{engrave::from_engine(note->eid())};
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{repeat_ref, "repeatEnd", false})}));
        if (combined) {
            ASSERT_TRUE(document.edit(
                {loia::Vec<engrave::Op>::of(engrave::SetProperty{repeat_ref, "repeatEnd", true}, engrave::AddTie{note_ref})}));
        } else {
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{repeat_ref, "repeatEnd", true})}));
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::AddTie{note_ref})}));
        }
        ASSERT_NE(note->tie_for(), nullptr);
        ASSERT_NE(note->tie_for()->tie_jump_points(), nullptr);
        std::vector<loia::Tuple<int, bool, bool>> actual;
        for (const auto *point : *note->tie_for()->tie_jump_points()) {
            actual.emplace_back(point->note()->tick().ticks(), point->active(), point->following_note());
        }
        ASSERT_EQ(actual.size(), 2u);
        EXPECT_NE(to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0))->up_note()->incoming_partial_tie(), nullptr);
        const auto midi = document.export_score({.format = engrave::Format::MIDI});
        ASSERT_TRUE(midi);
        if (!combined) {
            expected = actual;
            expected_midi = *midi;
        } else {
            EXPECT_EQ(actual, expected);
            EXPECT_EQ(*midi, expected_midi);
        }
        const auto saved = document.export_score({.format = engrave::Format::MSCX});
        ASSERT_TRUE(saved);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        ASSERT_TRUE(reopened);
        auto &reloaded = master_of(**reopened);
        EXPECT_NE(to_chord(reloaded.first_measure()->first(SegmentType::CHORD_REST)->element(0))->up_note()->incoming_partial_tie(),
                  nullptr);
    }
}

TEST(Read, ActualMeasureLengthRefreshesFollowingTempo) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(repeat_edit_xml), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *measure = master.first_measure()->next_measure();
    auto *following = measure->next_measure();
    EXPECT_EQ(following->tick().ticks(), 3840);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).tempo(3839).val, 2.0);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).tempo(3840).val, 1.0);
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
        engrave::SetProperty{engrave::Ref{engrave::from_engine(measure->eid())}, "timesigActual", engrave::Fraction{1, 2}})}));
    EXPECT_EQ(following->tick().ticks(), 2880);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).tempo(2879).val, 2.0);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).tempo(2880).val, 1.0);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(true).tempo(5760).val, 1.0);
}

TEST(Read, PlaybackFinalizationPublishesStableReadsAndReplay) {
    using namespace mu::engraving;
    constexpr std::string_view xml = R"(<score-partwise version="4.0">
<part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list>
<part id="P1"><measure number="1"><attributes><divisions>1</divisions>
<time><beats>4</beats><beat-type>4</beat-type></time></attributes>
<direction><sound tempo="120"/></direction>
<barline location="left"><repeat direction="forward"/></barline>
<note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note>
<barline location="right"><repeat direction="backward"/></barline></measure></part>
</score-partwise>)";
    auto opened = g_engine->open(as_bytes(xml), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *session = master.mutation_session();
    const auto before = music::dump_json(music::semantic_dump(&master), 1);
    const AutomationCurveMap automation = (*master.automation_data())->curves();
    const auto count = layout_count(master);
    const auto *first = master.repeat_list(true).front();
    for (int i = 0; i < 4; ++i) {
        for (bool expand : {false, true}) {
            const auto &repeats = master.repeat_list(expand);
            const auto &tempo = master.tempo_timeline(expand);
            EXPECT_EQ(repeats.utick2tick(1920), expand ? 0 : 1920);
            EXPECT_DOUBLE_EQ(tempo.utick2utime(1920), 2.0);
            EXPECT_EQ(tempo.utime2utick(2.0), 1920);
            EXPECT_DOUBLE_EQ(tempo.tempo(0).val, 2.0);
        }
    }
    EXPECT_EQ(master.repeat_list(true).front(), first);
    EXPECT_TRUE((*master.automation_data())->curves() == automation);
    EXPECT_EQ(layout_count(master), count);
    EXPECT_EQ(music::dump_json(music::semantic_dump(&master), 1), before);

    session->begin();
    mutate_property(master.first_measure(), Pid::REPEAT_COUNT, 3);
    session->end();
    EXPECT_EQ(master.repeat_list(true).ticks(), 5760);
    EXPECT_EQ(master.repeat_list(false).ticks(), 1920);

    TempoText *mark = nullptr;
    master.scan_elements([&mark](EngravingItem *item) {
        if (item->is_tempo_text()) mark = to_tempo_text(item);
    });
    ASSERT_NE(mark, nullptr);
    const auto midi_before = document.export_score({.format = engrave::Format::MIDI});
    ASSERT_TRUE(midi_before);
    session->begin();
    mutate_property(mark, Pid::TEMPO, BeatsPerSecond(1.0));
    session->end();
    EXPECT_DOUBLE_EQ(master.tempo_timeline(true).utick2utime(1920), 4.0);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).utick2utime(1920), 4.0);
    const auto midi_after = document.export_score({.format = engrave::Format::MIDI});
    ASSERT_TRUE(midi_after);
    EXPECT_NE(*midi_after, *midi_before);
    ASSERT_TRUE(master.set_tempo_multiplier(BeatsPerSecond(2.0)));
    master.init_automation();
    EXPECT_DOUBLE_EQ(master.tempo_timeline(true).utick2utime(1920), 2.0);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).utick2utime(1920), 2.0);
    TempoTimeline override;
    override.rebuild(TempoValues::of(loia::Pair{0, 4.0}), {});
    master.set_tempo_timeline_override(override);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(true).utick2utime(1920), 1.0);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).utick2utime(1920), 1.0);
    master.set_tempo_timeline_override(loia::nullopt);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(true).utick2utime(1920), 2.0);
    AutomationPoint point;
    point.value.out_value = normalize_tempo(BeatsPerSecond(3.0));
    auto edits = AutomationPointEdits::of(AutomationPointEdit{480, AutomationPointEdit::SetPoint{point}});
    master.apply_automation_points(tempo_key, edits);
    const auto authored = (*master.automation_data())->curve(tempo_key).at(480);
    master.init_automation();
    EXPECT_EQ((*master.automation_data())->curve(tempo_key).at(480), authored);
    EXPECT_FALSE((*master.automation_data())->curve(tempo_key).at(480).generated);
    const auto measures = document.query({.types = loia::Vec<loia::String>::of("Measure")});
    ASSERT_TRUE(measures);
    ASSERT_FALSE(measures->elements.empty());
    ASSERT_TRUE(document.edit(
        {loia::Vec<engrave::Op>::of(engrave::InsertMeasures{.before = engrave::Ref{measures->elements.front().id}, .count = 1})}));
    const auto shifted_data = master.automation_data();
    const auto &shifted = (*shifted_data)->curve(tempo_key);
    ASSERT_TRUE(shifted.contains(2400));
    EXPECT_EQ(shifted.at(2400), authored);
}

TEST(Read, VoltaAndJumpReplayPublishesRepeatState) {
    using namespace mu::engraving;

    struct ReplayCase {
        const char *type;
        Pid property;
        PropertyValue replacement;
        const char *fixture;
    };

    for (const auto &[type, property, replacement, fixture] :
         {ReplayCase{"Volta", Pid::VOLTA_ENDING, PropertyValue::from_value(loia::Vec<int>::of(2)),
                     "tests/data/inputs/golden/repeat_with_2_voltas.mscx"},
          ReplayCase{"Jump", Pid::JUMP_TO, PropertyValue(loia::String("invalid-target")),
                     "src/engraving/tests/playback/playbackmodel_data/da_capo_al_fine/da_capo_al_fine.mscx"}}) {
        auto document = open_path(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, fixture));
        ASSERT_TRUE(document) << type;
        auto &master = master_of(**document);
        EngravingItem *target = nullptr;
        master.scan_elements([&](EngravingItem *item) {
            if ((std::string_view(type) == "Volta" && item->is_volta()) || (std::string_view(type) == "Jump" && item->is_jump()))
                target = item;
        });
        if (std::string_view(type) == "Volta") {
            for (const auto &[tick, spanner] : master.spanner()) {
                if (spanner->is_volta() && (!target || spanner->tick() < target->tick())) target = spanner;
            }
        }
        ASSERT_NE(target, nullptr) << type;
        auto signature = [&master] {
            std::vector<int> result;
            for (const auto *segment : master.repeat_list(true)) {
                result.insert(result.end(), {segment->tick, segment->utick, segment->len(), segment->playback_count});
            }
            return result;
        };
        const auto before = signature();
        auto *session = master.mutation_session();
        session->begin();
        mutate_property(target, property, replacement);
        session->end();
        const auto after = signature();
        EXPECT_NE(after, before) << type;
        // An explicit independent rebuild must agree with the already published state.
        master.invalidate_repeat_list();
        master.update_repeat_list(false);
        EXPECT_EQ(signature(), after) << type;
    }
}

TEST(Read, GeometryBoundaryReusesFreshLayout) {
    auto document = open_path(corpus_file({".mscx"}));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    master.invalidate_layout(mu::engraving::Fraction(0, 1), mu::engraving::Fraction(-1, 1));
    const auto count = layout_count(master);
    ASSERT_TRUE((*document)->render({}));
    EXPECT_EQ(layout_count(master), count + 1);
    for (int i = 0; i < 2; ++i) {
        ASSERT_TRUE((*document)->render({}));
        ASSERT_TRUE((*document)->page_count());
        ASSERT_TRUE((*document)->positions(engrave::PositionKind::MEASURE));
        ASSERT_TRUE((*document)->query({.types = loia::Vec<loia::String>::of("Note"), .layout_boxes = true}));
        ASSERT_TRUE((*document)->export_score({.format = engrave::Format::MSCX}));
    }
    EXPECT_EQ(layout_count(master), count + 1);
    ASSERT_TRUE((*document)->edit({loia::Vec<engrave::Op>::of(engrave::SetStyle{{}, "staffDistance", 9.0})}));
    const auto after_edit = layout_count(master);
    EXPECT_EQ(after_edit, count + 1); // Edits preserve pending geometry until the boundary.
    ASSERT_TRUE((*document)->render({}));
    ASSERT_TRUE((*document)->page_count());
    EXPECT_EQ(layout_count(master), after_edit + 1);
}

TEST(Read, DirtyLayoutRangeSurvivesCommandReset) {
    auto document = open_path(corpus_file({".mscx"}));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    ASSERT_TRUE((*document)->page_count());
    using mu::engraving::Fraction;
    master.set_layout(Fraction(1, 4), 0);
    master.cmd_state().reset();
    master.set_layout(Fraction(3, 4), 0);
    master.cmd_state().reset();
    EXPECT_TRUE(master.layout_state.dirty);
    EXPECT_EQ(master.layout_state.start, Fraction(1, 4));
    EXPECT_EQ(master.layout_state.end, Fraction(3, 4));
    const auto count = layout_count(master);
    ASSERT_TRUE((*document)->page_count());
    EXPECT_EQ(layout_count(master), count + 1);
    EXPECT_FALSE(master.layout_state.dirty);
    ASSERT_TRUE((*document)->page_count());
    EXPECT_EQ(layout_count(master), count + 1);
}

TEST(Read, LayoutRangeIncludesEveryOverlappingSpanner) {
    auto document = open_path(corpus_file({".mscx"}));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    using mu::engraving::Fraction;
    // Neither endpoint of the union belongs to every spanner. The previous
    // loop discarded the earlier interval's extension on every iteration.
    for (const auto &range : {std::pair{Fraction(0, 1), Fraction(3, 4)}, std::pair{Fraction(1, 4), Fraction(1, 1)}}) {
        auto *hairpin = mu::engraving::Factory::create_hairpin(master.dummy());
        hairpin->set_track(0);
        hairpin->set_tick(range.first);
        hairpin->set_tick2(range.second);
        master.add_spanner(hairpin);
    }
    master.layout_state.dirty = false; // Isolate expansion from insertion dirtiness.
    master.do_layout_range(Fraction(1, 2), Fraction(5, 8));
    EXPECT_EQ(master.layout_state.last_start, Fraction(0, 1));
    EXPECT_GE(master.layout_state.last_end, Fraction(1, 1));
}

// Replacement keeps a full layout pending. Counter deltas are meaningful within
// each Score lifetime, not across project replacement.

TEST(Read, PositionsExpandRepeatsInRawPageUnitsWithoutEditing) {
    constexpr std::string_view xml = R"(<score-partwise version="4.0">
<part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list>
<part id="P1"><measure number="1"><attributes><divisions>1</divisions>
<time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef>
</attributes><barline location="left"><repeat direction="forward"/></barline>
<note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note>
<barline location="right"><repeat direction="backward"/></barline></measure></part>
</score-partwise>)";
    auto opened = g_engine->open(as_bytes(xml), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    const auto revision = document.revision();
    for (const auto kind : {engrave::PositionKind::MEASURE, engrave::PositionKind::SEGMENT}) {
        const auto positions = document.positions(kind);
        ASSERT_TRUE(positions);
        ASSERT_EQ(positions->elements.size(), 1u);
        ASSERT_EQ(positions->events.size(), 2u);
        EXPECT_EQ(positions->elements[0].id, 0);
        EXPECT_EQ(positions->elements[0].page, 0);
        EXPECT_EQ(positions->events[0].elid, 0);
        EXPECT_EQ(positions->events[0].position, 0);
        EXPECT_EQ(positions->events[1].elid, 0);
        EXPECT_EQ(positions->events[1].position, 2000);
        EXPECT_GT(positions->page_width, 9000.0);
        EXPECT_LT(positions->page_width, 11000.0);
        EXPECT_GT(positions->page_height, 12000.0);
        EXPECT_GT(positions->elements[0].sy, 0.0);
        if (kind == engrave::PositionKind::SEGMENT) {
            EXPECT_EQ(positions->elements[0].x, loia::trunc(positions->elements[0].x));
            EXPECT_EQ(positions->elements[0].y, loia::trunc(positions->elements[0].y));
        }
    }
    EXPECT_EQ(document.revision(), revision);
}

TEST(Read, PositionsUsePageLocalCoordinatesOnLaterPages) {
    const auto it = std::ranges::find_if(g_corpus, [](const auto &path) { return engrave::fs::filename(path) == "slurs.mscz"; });
    ASSERT_NE(it, g_corpus.end());
    auto document = open_path(*it);
    ASSERT_TRUE(document);
    const auto pages = (*document)->page_count();
    ASSERT_TRUE(pages);
    ASSERT_GE(*pages, 2);
    const auto positions = (*document)->positions(engrave::PositionKind::MEASURE);
    ASSERT_TRUE(positions);
    EXPECT_NEAR(positions->page_width, 9921.264, 1.0);
    EXPECT_NEAR(positions->page_height, 1417.32, 1.0);
    const auto second_page = std::ranges::find_if(positions->elements, [](const auto &e) { return e.page == 1; });
    ASSERT_NE(second_page, positions->elements.end());
    EXPECT_NEAR(second_page->x, 708.6612, 1.0);
    EXPECT_NEAR(second_page->y, 578.6674, 1.0);
    EXPECT_LT(second_page->y, positions->page_height);
    for (const auto &element : positions->elements) {
        EXPECT_GE(element.page, 0);
        EXPECT_LT(element.page, *pages);
    }
    EXPECT_EQ((*document)->revision(), 1u);
}

TEST(Read, PositionCaptureLimitsAndCancellation) {
    auto document = open_path(corpus_file({".mscx"}));
    ASSERT_TRUE(document);
    for (const auto kind : {engrave::PositionKind::MEASURE, engrave::PositionKind::SEGMENT}) {
        const auto original = (*document)->positions(kind);
        ASSERT_TRUE(original);
        ASSERT_FALSE(original->elements.empty());
        const auto size = engrave::position_payload_bytes(*original);
        ASSERT_GT(size, 0u);
        const auto rejected = (*document)->positions(kind, {}, {.max_bytes = size - 1});
        expect_code(rejected, ErrorCode::RESOURCE_LIMIT, "position payload limit");
        const auto bounded = (*document)->positions(kind, {}, {.max_bytes = size + 1});
        ASSERT_TRUE(bounded);
        EXPECT_EQ(bounded->page_width, original->page_width);
        EXPECT_EQ(bounded->page_height, original->page_height);
        ASSERT_EQ(bounded->elements.size(), original->elements.size());
        ASSERT_EQ(bounded->events.size(), original->events.size());
        for (std::size_t i = 0; i < bounded->elements.size(); ++i) {
            const auto &a = bounded->elements[i];
            const auto &b = original->elements[i];
            EXPECT_EQ(a.id, b.id);
            EXPECT_EQ(a.page, b.page);
            EXPECT_DOUBLE_EQ(a.x, b.x);
            EXPECT_DOUBLE_EQ(a.y, b.y);
            EXPECT_DOUBLE_EQ(a.sx, b.sx);
            EXPECT_DOUBLE_EQ(a.sy, b.sy);
        }
        for (std::size_t i = 0; i < bounded->events.size(); ++i) {
            EXPECT_EQ(bounded->events[i].elid, original->events[i].elid);
            EXPECT_EQ(bounded->events[i].position, original->events[i].position);
        }
        ASSERT_FALSE(original->events.empty());
        const std::size_t elements = original->elements.size();
        const auto pass = elements + original->events.size();
        for (const std::size_t stop : {3uz, 3 + elements, 3 + pass, 3 + pass + elements, 3 + 2 * pass}) {
            std::size_t checks = 0;
            const auto cancelled = (*document)->positions(kind, {}, {.cancelled = [&] { return ++checks == stop; }});
            ASSERT_FALSE(cancelled);
            EXPECT_EQ(cancelled.error().code, ErrorCode::CANCELLED);
            EXPECT_EQ(cancelled.error().message, "position capture cancelled");
            EXPECT_EQ(checks, stop);
        }
    }
}

TEST(Read, ExcerptPositionsMatchTheLegacyWriterAndSelectionErrors) {
    const auto it = std::ranges::find_if(g_corpus, [](const auto &path) { return engrave::fs::filename(path) == "linked_parts.mscx"; });
    ASSERT_NE(it, g_corpus.end());
    auto document = open_path(*it);
    ASSERT_TRUE(document);
    const auto outline = (*document)->outline();
    ASSERT_TRUE(outline);
    ASSERT_FALSE(outline->excerpts.empty());
    const engrave::ScoreSel excerpt{outline->excerpts.front().id};
    const auto revision = (*document)->revision();
    for (const auto kind : {engrave::PositionKind::MEASURE, engrave::PositionKind::SEGMENT}) {
        const auto positions = (*document)->positions(kind, excerpt);
        ASSERT_TRUE(positions);
        ASSERT_FALSE(positions->elements.empty());
        const auto pages = (*document)->page_count(excerpt);
        ASSERT_TRUE(pages);
        auto selected = engrave::select_score(master_of(**document), excerpt);
        ASSERT_TRUE(selected);
        const auto legacy = music::score_positions(*selected, kind == engrave::PositionKind::SEGMENT);
        EXPECT_DOUBLE_EQ(positions->page_width, music::json_as<double>(music::json_at(music::json_at(legacy, "pageSize"), "width")));
        EXPECT_DOUBLE_EQ(positions->page_height, music::json_as<double>(music::json_at(music::json_at(legacy, "pageSize"), "height")));
        EXPECT_NEAR(positions->page_width, 9921.2598, 0.1);
        EXPECT_NEAR(positions->page_height, 14031.4961, 0.1);
        const auto &legacy_elements = music::json_at(legacy, "elements");
        const auto &legacy_events = music::json_at(legacy, "events");
        ASSERT_EQ(positions->elements.size(), legacy_elements.size());
        ASSERT_EQ(positions->events.size(), legacy_events.size());
        for (std::size_t i = 0; i < positions->elements.size(); ++i) {
            const auto &element = positions->elements[i];
            const auto &expected = legacy_elements[i];
            EXPECT_EQ(element.id, static_cast<int>(i));
            EXPECT_GE(element.page, 0);
            EXPECT_LT(element.page, *pages);
            EXPECT_DOUBLE_EQ(element.x, music::json_as<double>(music::json_at(expected, "x")));
            EXPECT_DOUBLE_EQ(element.y, music::json_as<double>(music::json_at(expected, "y")));
            EXPECT_DOUBLE_EQ(element.sx, music::json_as<double>(music::json_at(expected, "sx")));
            EXPECT_DOUBLE_EQ(element.sy, music::json_as<double>(music::json_at(expected, "sy")));
            EXPECT_EQ(element.page, music::json_as<int>(music::json_at(expected, "page")));
            if (kind == engrave::PositionKind::SEGMENT) {
                EXPECT_EQ(element.x, loia::trunc(element.x));
                EXPECT_EQ(element.y, loia::trunc(element.y));
            }
        }
        for (std::size_t i = 0; i < positions->events.size(); ++i) {
            EXPECT_EQ(positions->events[i].elid, music::json_as<int>(music::json_at(legacy_events[i], "elid")));
            EXPECT_EQ(positions->events[i].position, music::json_as<int>(music::json_at(legacy_events[i], "position")));
        }
    }
    EXPECT_EQ((*document)->revision(), revision);
    const ElementId missing{0x1234, 0x5678};
    expect_code((*document)->positions(engrave::PositionKind::MEASURE, {missing}), ErrorCode::NOT_FOUND, "missing score");
    const auto notes = (*document)->query({.types = loia::Vec<loia::String>::of("Note"), .limit = 1});
    ASSERT_TRUE(notes);
    ASSERT_FALSE(notes->elements.empty());
    expect_code((*document)->positions(engrave::PositionKind::MEASURE, {notes->elements.front().id}), ErrorCode::INVALID_ARGUMENT,
                "note is not a score");
    expect_code((*document)->positions(static_cast<engrave::PositionKind>(99)), ErrorCode::INVALID_ARGUMENT, "unknown kind");

    // Keep the removed score alive in the engine's id registry while checking
    // that it is no longer reachable from the document, then restore ownership.
    MasterScore &master = master_of(**document);
    auto *removed = master.excerpts().front();
    master.remove_excerpt(removed);
    expect_code((*document)->outline(excerpt), ErrorCode::STALE_HANDLE, "stale outline");
    expect_code((*document)->positions(engrave::PositionKind::MEASURE, excerpt), ErrorCode::STALE_HANDLE, "stale score");
    master.add_excerpt(removed);
}

TEST(Read, ExcerptExportsReopenAsIndependentScores) {
    const auto it = std::ranges::find_if(g_corpus, [](const auto &path) { return engrave::fs::filename(path) == "chordline_path.mscx"; });
    ASSERT_NE(it, g_corpus.end());
    auto document = open_path(*it);
    ASSERT_TRUE(document);
    const auto full = (*document)->outline();
    ASSERT_TRUE(full);
    ASSERT_GE(full->parts.size(), 2u);
    const engrave::Batch create{loia::Vec<engrave::Op>::of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(full->parts[1].id)})};
    ASSERT_TRUE((*document)->edit(create));
    const auto with_excerpt = (*document)->outline();
    ASSERT_TRUE(with_excerpt);
    ASSERT_EQ(with_excerpt->excerpts.size(), 1u);
    const engrave::ScoreSel selection{with_excerpt->excerpts.front().id};
    ASSERT_TRUE((*document)->edit({loia::Vec<engrave::Op>::of(engrave::SetStyle{selection, "staffDistance", 9.0})}));
    const auto source = (*document)->outline(selection);
    ASSERT_TRUE(source);
    ASSERT_EQ(source->parts.size(), 1u);
    const auto source_notes = (*document)->query(
        {.score = selection, .types = loia::Vec<loia::String>::of("Note"), .props = loia::Vec<loia::String>::of("pitch")});
    ASSERT_TRUE(source_notes);
    ASSERT_FALSE(source_notes->elements.empty());
    const auto pitches = [](const engrave::QueryResult &notes) {
        std::vector<std::int64_t> result;
        for (const auto &note : notes.elements) {
            if (!note.props.empty()) result.push_back(loia::get<std::int64_t>(note.props.front().value));
        }
        std::ranges::sort(result);
        return result;
    };
    const auto revision = (*document)->revision();
    for (const auto format :
         {engrave::Format::MSCX, engrave::Format::MSCZ, engrave::Format::MUSIC_XML, engrave::Format::MXL, engrave::Format::MIDI}) {
        SCOPED_TRACE(to_std_view(engrave::to_string(format)));
        const auto exported = (*document)->export_score({.format = format, .score = selection});
        ASSERT_TRUE(exported);
        if (format == engrave::Format::MSCX) {
            const std::string xml(reinterpret_cast<const char *>(exported->data()), exported->size());
            EXPECT_EQ(xml.find("<linkedTo>"), std::string::npos) << "this one-staff excerpt must not refer to master-score elements";
            const auto bounded =
                (*document)->export_score({.format = format, .score = selection, .capture = {.max_bytes = exported->size() + 1}});
            ASSERT_TRUE(bounded);
            EXPECT_EQ(*bounded, *exported);
            expect_code((*document)->export_score({.format = format, .score = selection, .capture = {.max_bytes = exported->size() - 1}}),
                        ErrorCode::RESOURCE_LIMIT, "standalone excerpt output limit");
        }
        auto reopened = g_engine->open(*exported, {.format = format});
        ASSERT_TRUE(reopened) << reopened.error().message.c_str();
        const auto part = (*reopened)->outline();
        ASSERT_TRUE(part);
        EXPECT_EQ(part->parts.size(), 1u);
        EXPECT_TRUE(part->excerpts.empty());
        if (format != engrave::Format::MIDI) {
            EXPECT_EQ(part->parts.front().name, source->parts.front().name);
            EXPECT_EQ(part->measure_count, source->measure_count);
            EXPECT_EQ(part->title, source->title);
        }
        const auto notes =
            (*reopened)->query({.types = loia::Vec<loia::String>::of("Note"), .props = loia::Vec<loia::String>::of("pitch")});
        ASSERT_TRUE(notes);
        EXPECT_EQ(pitches(*notes), pitches(*source_notes));
        if (format == engrave::Format::MSCX || format == engrave::Format::MSCZ) {
            EXPECT_DOUBLE_EQ(master_of(**reopened).style().style_s(mu::engraving::Sid::STAFF_DISTANCE).val(), 9.0);
            EXPECT_EQ(master_of(**reopened).meta_tag("workTitle"), master_of(**document).meta_tag("workTitle"));
            EXPECT_EQ(master_of(**reopened).meta_tag("partName"), with_excerpt->excerpts.front().name);
        }
    }
    EXPECT_EQ((*document)->revision(), revision);
    const ElementId missing{0x1234, 0x5678};
    expect_code((*document)->export_score({.format = engrave::Format::MSCZ, .score = {missing}}), ErrorCode::NOT_FOUND,
                "missing excerpt export");
    const auto master_notes = (*document)->query({.types = loia::Vec<loia::String>::of("Note"), .limit = 1});
    ASSERT_TRUE(master_notes);
    ASSERT_FALSE(master_notes->elements.empty());
    expect_code((*document)->export_score({.format = engrave::Format::MUSIC_XML, .score = {master_notes->elements.front().id}}),
                ErrorCode::INVALID_ARGUMENT, "note is not an excerpt");
    auto *removed = master_of(**document).excerpts().front();
    master_of(**document).remove_excerpt(removed);
    expect_code((*document)->export_score({.format = engrave::Format::MSCZ, .score = selection}), ErrorCode::STALE_HANDLE,
                "stale excerpt export");
    master_of(**document).add_excerpt(removed);
}

TEST(Read, MscxMasterExportRetainsStyle) {
    const auto it = std::ranges::find_if(g_corpus, [](const auto &path) { return engrave::fs::filename(path) == "linked_parts.mscx"; });
    ASSERT_NE(it, g_corpus.end());
    auto document = open_path(*it);
    ASSERT_TRUE(document);
    const auto original = (*document)->outline();
    ASSERT_TRUE(original);
    ASSERT_FALSE(original->excerpts.empty());
    ASSERT_TRUE((*document)->edit({loia::Vec<engrave::Op>::of(engrave::SetStyle{{}, "staffDistance", 9.0})}));
    const auto exported = (*document)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(exported);
    auto reopened = g_engine->open(*exported, {.format = engrave::Format::MSCX});
    ASSERT_TRUE(reopened);
    EXPECT_DOUBLE_EQ(master_of(**reopened).style().style_s(mu::engraving::Sid::STAFF_DISTANCE).val(), 9.0);
    const auto outline = (*reopened)->outline();
    ASSERT_TRUE(outline);
    ASSERT_EQ(outline->excerpts.size(), original->excerpts.size());
    EXPECT_EQ(outline->excerpts.front().name, original->excerpts.front().name);
}

TEST(Read, ScoreCaptureLimitsAndCancellation) {
    auto document = open_path(corpus_file({".mscx"}));
    ASSERT_TRUE(document);
    for (const auto format :
         {engrave::Format::MSCX, engrave::Format::MSCZ, engrave::Format::MUSIC_XML, engrave::Format::MXL, engrave::Format::MIDI}) {
        SCOPED_TRACE(to_std_view(engrave::to_string(format)));
        auto tick = std::time(nullptr) / 2;
        auto original = (*document)->export_score({.format = format});
        ASSERT_TRUE(original);
        ASSERT_FALSE(original->empty());
        auto bounded = (*document)->export_score({.format = format, .capture = {.max_bytes = original->size() + 1}});
        // ZIP stores the current time in two-second units. Retry a pair that
        // happened to straddle that boundary, so identical writers compare
        // exactly without masking any archive bytes.
        for (int attempt = 0;
             attempt < 2 && (format == engrave::Format::MSCZ || format == engrave::Format::MXL) && tick != std::time(nullptr) / 2;
             ++attempt) {
            tick = std::time(nullptr) / 2;
            original = (*document)->export_score({.format = format});
            ASSERT_TRUE(original);
            bounded = (*document)->export_score({.format = format, .capture = {.max_bytes = original->size() + 1}});
        }
        ASSERT_TRUE(bounded) << bounded.error().message.c_str();
        EXPECT_EQ(*bounded, *original);
        const auto rejected = (*document)->export_score({.format = format, .capture = {.max_bytes = original->size() - 1}});
        expect_code(rejected, ErrorCode::RESOURCE_LIMIT, "score output limit");
        const auto workspace = (*document)->export_score({.format = format, .capture = {.max_working_bytes = 64}});
        expect_code(workspace, ErrorCode::RESOURCE_LIMIT, "score workspace limit");
        int checks = 0;
        const auto cancelled = (*document)->export_score({.format = format, .capture = {.cancelled = [&] { return ++checks == 20; }}});
        expect_code(cancelled, ErrorCode::CANCELLED, "cancelled score capture");
        EXPECT_EQ(checks, 20);
    }
    int checks = 0;
    EXPECT_THROW(std::ignore = (*document)->export_score({.format = engrave::Format::MSCZ, .capture = {.cancelled = [&]() -> bool {
                                                                                               if (++checks == 20)
                                                                                                   throw std::runtime_error(
                                                                                                       "capture callback failure");
                                                                                               return false;
                                                                                           }}}),
                 std::runtime_error);
    EXPECT_EQ(checks, 20);
    EXPECT_TRUE((*document)->export_score({.format = engrave::Format::MSCZ}));
}

TEST(Read, MpeMidiExportRendersGuitarBendAndHonorsOptions) {
    using namespace mu::engraving;
    using namespace mu::iex::midi;
    const auto parse_smf = [](loia::Span<const loia::u8> bytes) {
        auto raw = loia::Vec<loia::u8>::from_span(bytes);
        muse::io::Buffer buf(&raw);
        EXPECT_TRUE(buf.open(muse::io::IODevice::READ_ONLY));
        MidiFile mf;
        EXPECT_TRUE(mf.read(&buf));
        return mf;
    };

    // Defect 032: modern GuitarBend renders pitch-bend curves in MIDI export too.
    {
        auto opened = g_engine->open(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/bend.gp"));
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        auto &doc = **opened;
        const auto rpn_on = doc.export_score({.format = engrave::Format::MIDI, .midi_rpns = true});
        const auto rpn_off = doc.export_score({.format = engrave::Format::MIDI, .midi_rpns = false});
        ASSERT_TRUE(rpn_on && rpn_off);
        EXPECT_NE(*rpn_on, *rpn_off);

        const MidiFile mf_on = parse_smf(*rpn_on);
        const MidiFile mf_off = parse_smf(*rpn_off);
        ASSERT_EQ(mf_on.tracks().size(), master_of(doc).nstaves());
        int non_center_bends = 0;
        int center_resets = 0;
        bool saw_rpn_range_12 = false;
        int note_ons_on = 0;
        for (const MidiTrack &tr : mf_on.tracks()) {
            for (const auto &[tick, ev] : tr.events()) {
                if (ev.type() == ME_PITCHBEND) {
                    if (ev.data_a() == 0 && ev.data_b() == 64)
                        ++center_resets;
                    else
                        ++non_center_bends;
                } else if (ev.type() == ME_CONTROLLER && ev.controller() == CTRL_HDATA && ev.value() == 12) {
                    saw_rpn_range_12 = true;
                } else if (ev.type() == ME_NOTEON && ev.velo() > 0) {
                    ++note_ons_on;
                }
            }
        }
        EXPECT_GT(non_center_bends, 0) << "GuitarBend must emit non-center SMF pitch-bend events";
        EXPECT_GT(center_resets, 0) << "GuitarBend must reset pitch bend back to center";
        EXPECT_TRUE(saw_rpn_range_12);
        EXPECT_GT(note_ons_on, 0);

        int rpn_ccs_off = 0;
        int note_ons_off = 0;
        for (const MidiTrack &tr : mf_off.tracks()) {
            for (const auto &[tick, ev] : tr.events()) {
                if (ev.type() == ME_CONTROLLER &&
                    (ev.controller() == CTRL_LRPN || ev.controller() == CTRL_HRPN || ev.controller() == CTRL_HDATA)) {
                    ++rpn_ccs_off;
                } else if (ev.type() == ME_NOTEON && ev.velo() > 0) {
                    ++note_ons_off;
                }
            }
        }
        EXPECT_EQ(rpn_ccs_off, 0);
        EXPECT_EQ(note_ons_off, note_ons_on);
    }

    // Repeat expansion toggle.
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
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        const auto exp = (*opened)->export_score({.format = engrave::Format::MIDI, .midi_expand_repeats = true});
        const auto unexp = (*opened)->export_score({.format = engrave::Format::MIDI, .midi_expand_repeats = false});
        ASSERT_TRUE(exp && unexp);
        const auto count_notes = [&](loia::Span<const loia::u8> b) {
            int n = 0;
            for (const MidiTrack &tr : parse_smf(b).tracks()) {
                for (const auto &[tick, ev] : tr.events()) {
                    if (ev.type() == ME_NOTEON && ev.velo() > 0) ++n;
                }
            }
            return n;
        };
        EXPECT_GT(count_notes(*exp), count_notes(*unexp));
        EXPECT_GT(count_notes(*unexp), 0);
    }
}

TEST(Read, LargeScoreCaptureStopsBeforeMaterializingTheOutput) {
    auto document = open_path(corpus_file({".mscx"}));
    ASSERT_TRUE(document);
    master_of(**document).set_meta_tag("workTitle", loia::String::repeated('x', 512 * 1024));
    const auto rejected = (*document)->export_score({.format = engrave::Format::MSCX, .capture = {.max_bytes = 1024}});
    expect_code(rejected, ErrorCode::RESOURCE_LIMIT, "large score output limit");
    const auto success = (*document)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(success);
    ASSERT_GT(success->size(), 512u * 1024u);
    const auto bounded = (*document)->export_score({.format = engrave::Format::MSCX, .capture = {.max_bytes = success->size() + 1}});
    ASSERT_TRUE(bounded);
    EXPECT_EQ(*bounded, *success);
    auto tick = std::time(nullptr) / 2;
    auto archive = (*document)->export_score({.format = engrave::Format::MSCZ});
    ASSERT_TRUE(archive);
    auto bounded_archive = (*document)->export_score(
        {.format = engrave::Format::MSCZ, .capture = {.max_bytes = archive->size() + 1, .max_working_bytes = 16 * 1024 * 1024}});
    for (int attempt = 0; attempt < 2 && tick != std::time(nullptr) / 2; ++attempt) {
        tick = std::time(nullptr) / 2;
        archive = (*document)->export_score({.format = engrave::Format::MSCZ});
        ASSERT_TRUE(archive);
        bounded_archive = (*document)->export_score(
            {.format = engrave::Format::MSCZ, .capture = {.max_bytes = archive->size() + 1, .max_working_bytes = 16 * 1024 * 1024}});
    }
    ASSERT_TRUE(bounded_archive);
    EXPECT_EQ(*bounded_archive, *archive);
}

TEST(Read, StandaloneExcerptKeepsLinksBetweenItsOwnStaves) {
    const auto it = std::ranges::find_if(g_corpus, [](const auto &path) { return engrave::fs::filename(path) == "linked_parts.mscx"; });
    ASSERT_NE(it, g_corpus.end());
    auto document = open_path(*it);
    ASSERT_TRUE(document);
    const auto full = (*document)->outline();
    ASSERT_TRUE(full);
    ASSERT_FALSE(full->excerpts.empty());
    const engrave::ScoreSel selection{full->excerpts.front().id};
    const auto exported = (*document)->export_score({.format = engrave::Format::MSCX, .score = selection});
    ASSERT_TRUE(exported);
    const std::string xml(reinterpret_cast<const char *>(exported->data()), exported->size());
    loia::HashSet<std::string> seen;
    std::size_t cursor = 0, links = 0;
    while (cursor < xml.size()) {
        const auto eid = xml.find("<eid>", cursor);
        const auto link = xml.find("<linkedTo>", cursor);
        if (eid == std::string::npos && link == std::string::npos) break;
        if (eid < link) {
            const auto end = xml.find("</eid>", eid);
            ASSERT_NE(end, std::string::npos);
            seen.insert(xml.substr(eid + 5, end - eid - 5));
            cursor = end + 6;
        } else {
            const auto end = xml.find("</linkedTo>", link);
            ASSERT_NE(end, std::string::npos);
            EXPECT_TRUE(seen.contains(xml.substr(link + 10, end - link - 10))) << "a standalone link points outside the score or forward";
            ++links;
            cursor = end + 11;
        }
    }
    ASSERT_GT(links, 0u);
    auto reopened = g_engine->open(*exported, {.format = engrave::Format::MSCX});
    ASSERT_TRUE(reopened);
    const auto outline = (*reopened)->outline();
    ASSERT_TRUE(outline);
    ASSERT_EQ(outline->parts.size(), 1u);
    EXPECT_EQ(outline->parts.front().staves.size(), 2u);
    const auto notes = (*reopened)->query({.types = loia::Vec<loia::String>::of("Note")});
    ASSERT_TRUE(notes);
    EXPECT_TRUE(std::ranges::any_of(notes->elements, [](const auto &note) { return note.links.size() >= 2; }));
}

TEST(Read, MatchesTheSemanticOracle) {
    ASSERT_FALSE(g_corpus.empty());
    int scores = 0;
    std::size_t rows = 0;
    for (const auto &path : g_corpus) {
        auto document = open_path(path);
        if (!document) continue;
        SCOPED_TRACE(path.c_str());
        const music::Json dump = music::semantic_dump(&master_of(**document));

        const auto outline = (*document)->outline();
        ASSERT_TRUE(outline) << outline.error().message.c_str();
        const std::size_t measures = outline->measures.size();

        loia::BTreeMultiSet<Row> expected;
        oracle_rows(dump, expected);
        loia::BTreeMultiSet<Row> actual;
        query_rows(read_all(**document, {}, measures), actual);
        expect_same_rows(expected, actual, "the master score");
        rows += expected.size();
        ++scores;

        // The excerpts are separate scores with ids of their own; the dump lists each
        // one's body under its name, in master order.  Two excerpts of one part name are
        // told apart by their order, which both lists keep.
        std::size_t next = 0;
        for (const music::Json &listed : music::json_at(dump, "excerpts").elements()) {
            if (!listed.contains("score")) continue;
            const loia::String name = music::json_as<loia::String>(music::json_at(listed, "name"));
            while (next < outline->excerpts.size() && outline->excerpts[next].name != name) ++next;
            if (next == outline->excerpts.size()) {
                ADD_FAILURE() << "the outline has no excerpt named '" << name.c_str() << "'";
                continue;
            }
            const engrave::ExcerptInfo &excerpt = outline->excerpts[next++];
            const auto excerpt_outline = (*document)->outline(engrave::ScoreSel{excerpt.id});
            ASSERT_TRUE(excerpt_outline) << excerpt_outline.error().message.c_str();
            loia::BTreeMultiSet<Row> excerpt_expected;
            oracle_rows(music::json_at(listed, "score"), excerpt_expected);
            loia::BTreeMultiSet<Row> excerpt_actual;
            query_rows(read_all(**document, engrave::ScoreSel{excerpt.id}, excerpt_outline->measures.size()), excerpt_actual);
            expect_same_rows(excerpt_expected, excerpt_actual, "the excerpt '" + excerpt.name + "'");
            rows += excerpt_expected.size();
        }
    }
    ASSERT_GT(scores, 0) << "no corpus score opens";
    std::printf("corpus: %d score(s), %zu compared row(s)\n", scores, rows);
    ASSERT_GT(rows, 0u) << "the corpus comparison saw no element";
}

TEST(Read, OutlineDescribesTheScore) {
    ASSERT_FALSE(g_corpus.empty());
    for (const auto &path : g_corpus) {
        auto document = open_path(path);
        if (!document) continue;
        SCOPED_TRACE(path.c_str());
        MasterScore &master = master_of(**document);
        const auto metadata = music::score_metadata(&master, loia::Span<const music::ScoreMetadataTrack>{});
        const auto outline = (*document)->outline();
        ASSERT_TRUE(outline) << outline.error().message.c_str();

        // The metadata fields are the engine's own derivation.
        EXPECT_EQ(outline->title, music::json_as<loia::String>(music::json_at(metadata, "title")));
        EXPECT_EQ(outline->subtitle, music::json_as<loia::String>(music::json_at(metadata, "subtitle")));
        EXPECT_EQ(outline->composer, music::json_as<loia::String>(music::json_at(metadata, "composer")));
        EXPECT_EQ(outline->poet, music::json_as<loia::String>(music::json_at(metadata, "poet")));
        EXPECT_EQ(outline->timesig, music::json_as<loia::String>(music::json_at(metadata, "timesig")));
        EXPECT_EQ(outline->mscore_version, music::json_as<loia::String>(music::json_at(metadata, "mscoreVersion")));
        EXPECT_EQ(outline->file_version, music::json_as<int>(music::json_at(metadata, "fileVersion")));
        EXPECT_EQ(outline->pages, music::json_as<int>(music::json_at(metadata, "pages")));
        EXPECT_EQ(outline->measure_count, music::json_as<int>(music::json_at(metadata, "measures")));
        EXPECT_EQ(outline->key, music::json_as<int>(music::json_at(metadata, "keysig")));
        EXPECT_EQ(outline->duration, music::json_as<double>(music::json_at(metadata, "duration")));

        // Parts and staves are named as the metadata names them, and every id it hands
        // out resolves.
        const auto &parts = music::json_at(metadata, "parts");
        ASSERT_EQ(outline->parts.size(), parts.size());
        for (std::size_t i = 0; i < outline->parts.size(); ++i) {
            const engrave::PartInfo &part = outline->parts[i];
            EXPECT_EQ(part.name, music::json_as<loia::String>(music::json_at(parts[i], "name")));
            EXPECT_EQ(part.instrument_id, music::json_as<loia::String>(music::json_at(parts[i], "instrumentId")));
            EXPECT_TRUE((*document)->get(part.id).has_value()) << "the part id does not resolve";
            ASSERT_FALSE(part.staves.empty());
            for (const engrave::StaffInfo &staff : part.staves) {
                EXPECT_TRUE((*document)->get(staff.id).has_value()) << "the staff id does not resolve";
                EXPECT_EQ(staff.part, static_cast<std::int32_t>(i));
                EXPECT_GE(staff.lines, 0);
            }
        }

        // The measures are the score's own list, in order, and each id names the
        // measure at that index.
        ASSERT_EQ(outline->measures.size(), master.nmeasures());
        for (std::size_t i = 0; i < outline->measures.size(); ++i) {
            const engrave::MeasureInfo &measure = outline->measures[i];
            EXPECT_EQ(measure.index, static_cast<std::int32_t>(i));
            EXPECT_GT(measure.duration.num, 0);
            if (i > 0) EXPECT_LE(ticks_of(outline->measures[i - 1].tick), ticks_of(measure.tick));
            const auto read = (*document)->get(measure.id);
            ASSERT_TRUE(read) << "measure " << i << ": " << read.error().message.c_str();
        }

        // The signatures are the dump's, which walks them independently: same type,
        // tick and staff.  The dump's clefs are left out: a clef change is an element
        // of its own that a query reports, and the outline covers time, key and tempo.
        const auto dump = music::semantic_dump(&master);
        loia::BTreeMultiSet<std::string> expected;
        for (const music::Json &signature : music::json_at(dump, "signatures").elements()) {
            const loia::String type = music::json_as<loia::String>(music::json_at(signature, "type"));
            if (type == "Clef") continue;
            expected.insert(to_std_string(loia::format("{} tick={} staff={}", type, music::json_as<int>(music::json_at(signature, "tick")),
                                                       music::json_as<std::size_t>(music::json_at(signature, "staff")))));
        }
        loia::BTreeMultiSet<std::string> actual;
        for (const engrave::SignatureInfo &signature : outline->signatures) {
            if (signature.type == "Tempo") continue;
            actual.insert(to_std_string(
                loia::format("{} tick={} staff={}", signature.type, static_cast<int>(ticks_of(signature.tick)), signature.staff)));
        }
        EXPECT_EQ(expected, actual) << "the outline's signatures are not the dump's";

        // The tempo markings are the dump's annotations of that type.
        loia::BTreeMultiSet<std::string> expected_tempi;
        for (const music::Json &annotation : music::json_at(dump, "annotations").elements()) {
            if (music::json_as<loia::StrView>(music::json_at(annotation, "type")) != "Tempo") continue;
            expected_tempi.insert(
                to_std_string(loia::format("tick={} bpm={} text={}", music::json_as<int>(music::json_at(annotation, "tick")),
                                           music::json_as<double>(music::json_at(annotation, "bpm")),
                                           music::json_as<loia::StrView>(music::json_at(annotation, "text")))));
        }
        loia::BTreeMultiSet<std::string> actual_tempi;
        for (const engrave::SignatureInfo &signature : outline->signatures) {
            if (signature.type != "Tempo") continue;
            actual_tempi.insert(to_std_string(
                loia::format("tick={} bpm={} text={}", static_cast<int>(ticks_of(signature.tick)), signature.bpm, signature.text)));
        }
        EXPECT_EQ(expected_tempi, actual_tempi) << "the outline's tempo markings are not the dump's";
    }
}

TEST(Read, FiltersAndPagingAgree) {
    auto document = open_path(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/layout_elements.mscx"));
    ASSERT_TRUE(document);
    const auto outline = (*document)->outline();
    ASSERT_TRUE(outline) << outline.error().message.c_str();
    const auto measures = static_cast<std::size_t>(outline->measures.size());
    ASSERT_GT(measures, 1u);

    // Every element of the score, in one call.
    engrave::Query all;
    all.limit = engrave::max_query_results;
    const auto full = (*document)->query(all);
    ASSERT_TRUE(full) << full.error().message.c_str();
    ASSERT_EQ(full->total, full->elements.size());
    ASSERT_GT(full->total, 20u) << "the corpus score is too small to page";
    EXPECT_FALSE(full->next_cursor);

    const auto ids = [](loia::Span<const engrave::ElementInfo> elements) {
        std::vector<loia::String> result;
        for (const auto &element : elements) result.push_back(engrave::to_string(element.id));
        return result;
    };
    const std::vector<loia::String> order = ids(full->elements);

    // The same query twice is the same answer, in the same order.
    const auto again = (*document)->query(all);
    ASSERT_TRUE(again) << again.error().message.c_str();
    EXPECT_EQ(ids(again->elements), order) << "a repeated query reordered its results";

    // Page by page, the results concatenate to the one call's, in the same order.
    engrave::Query paged;
    paged.limit = 7;
    std::vector<engrave::ElementInfo> pages;
    std::size_t calls = 0;
    for (std::size_t cursor = 0;;) {
        paged.cursor = cursor;
        const auto page = (*document)->query(paged);
        ASSERT_TRUE(page) << page.error().message.c_str();
        EXPECT_EQ(page->total, full->total) << "paging changed the total";
        pages.insert(pages.end(), page->elements.begin(), page->elements.end());
        if (!page->next_cursor) break;
        EXPECT_EQ(*page->next_cursor, pages.size()) << "the next cursor is not where the page ended";
        cursor = *page->next_cursor;
        if (++calls > full->total) ADD_FAILURE() << "paging does not end";
    }
    EXPECT_EQ(ids(pages), order) << "the pages are not the whole query";

    // A type filter selects exactly the rows of that type.
    engrave::Query typed;
    typed.types = loia::Vec<loia::String>::of("Note");
    typed.limit = engrave::max_query_results;
    const auto notes = (*document)->query(typed);
    ASSERT_TRUE(notes) << notes.error().message.c_str();
    std::size_t notes_in_full = 0;
    for (const auto &element : full->elements) notes_in_full += element.type == "Note";
    EXPECT_EQ(notes->total, notes_in_full);
    for (const auto &element : notes->elements) EXPECT_EQ(element.type, "Note");

    // Adjacent measure windows tile the score.
    std::vector<loia::String> tiled;
    for (std::size_t first = 0; first < measures; ++first) {
        engrave::Query window;
        window.first_measure = static_cast<std::int32_t>(first);
        window.measure_count = 1;
        window.limit = engrave::max_query_results;
        const auto part = (*document)->query(window);
        ASSERT_TRUE(part) << part.error().message.c_str();
        for (const auto &element : part->elements) {
            EXPECT_EQ(element.measure_index, static_cast<std::int32_t>(first));
            tiled.push_back(engrave::to_string(element.id));
        }
    }
    // Every element the whole-score query reported for a measure is in exactly one
    // window; the score and its parts and staves are in none.
    std::vector<loia::String> in_measures;
    for (const auto &element : full->elements) {
        if (element.measure_index >= 0) in_measures.push_back(engrave::to_string(element.id));
    }
    std::ranges::sort(in_measures);
    std::ranges::sort(tiled);
    EXPECT_EQ(tiled, in_measures) << "the measure windows do not tile the score";

    // A staff or a voice filter keeps the elements of that staff or voice and drops
    // the rest.
    if (master_of(**document).nstaves() > 1) {
        engrave::Query staff;
        staff.staves = loia::Vec<loia::i32>::of(1);
        staff.limit = engrave::max_query_results;
        const auto on_staff = (*document)->query(staff);
        ASSERT_TRUE(on_staff) << on_staff.error().message.c_str();
        std::size_t expected = 0;
        for (const auto &element : full->elements) expected += element.staff == 1;
        EXPECT_EQ(on_staff->total, expected);
        for (const auto &element : on_staff->elements) EXPECT_EQ(element.staff, 1);
    }
    engrave::Query voice;
    voice.voices = loia::Vec<loia::i32>::of(2);
    voice.limit = engrave::max_query_results;
    const auto in_voice = (*document)->query(voice);
    ASSERT_TRUE(in_voice) << in_voice.error().message.c_str();
    for (const auto &element : in_voice->elements) EXPECT_EQ(element.voice, 2);

    // A tick range keeps the elements that start inside it.
    engrave::Query ticks;
    ticks.from_tick = engrave::Fraction{1, 4};
    ticks.to_tick = engrave::Fraction{1, 2};
    ticks.limit = engrave::max_query_results;
    const auto in_ticks = (*document)->query(ticks);
    ASSERT_TRUE(in_ticks) << in_ticks.error().message.c_str();
    std::size_t expected = 0;
    for (const auto &element : full->elements) {
        const double start = static_cast<double>(element.tick.num) / static_cast<double>(element.tick.den);
        expected += start >= 0.25 && start < 0.5;
    }
    EXPECT_EQ(in_ticks->total, expected);
}

TEST(Read, ExtremeTickRangesAndMeasureWindows) {
    const auto fixture =
        std::ranges::find_if(g_corpus, [](const auto &path) { return engrave::fs::filename(path) == "linked_parts.mscx"; });
    ASSERT_NE(fixture, g_corpus.end());
    auto document = open_path(*fixture);
    ASSERT_TRUE(document);
    const auto max = loia::max_value<std::int64_t>();
    const auto min = loia::min_value<std::int64_t>();

    engrave::Query request;
    request.types = loia::Vec<loia::String>::of("Note");
    const auto all = (*document)->query(request);
    ASSERT_TRUE(all);
    ASSERT_GT(all->total, 0u);

    // Zero with an extreme denominator must select the same notes as zero/1.
    request.from_tick = engrave::Fraction{0, max};
    const auto zero = (*document)->query(request);
    ASSERT_TRUE(zero);
    EXPECT_EQ(zero->total, all->total);
    request.from_tick = engrave::Fraction{min, max};
    request.to_tick = engrave::Fraction{max, 1};
    const auto wide = (*document)->query(request);
    ASSERT_TRUE(wide);
    EXPECT_EQ(wide->total, all->total);
    request.from_tick = engrave::Fraction{max, 1};
    request.to_tick.reset();
    const auto beyond = (*document)->query(request);
    ASSERT_TRUE(beyond);
    EXPECT_EQ(beyond->total, 0u);

    // Bounds within one unit in the last place of 1 straddle exactly the
    // notes at tick 1, even though cross products would require 128 bits.
    request.from_tick = engrave::Fraction{max - 1, max};
    request.to_tick = engrave::Fraction{max, max - 1};
    const auto narrow = (*document)->query(request);
    ASSERT_TRUE(narrow);
    const auto at_one = std::ranges::count_if(all->elements, [](const auto &element) { return element.tick.num == element.tick.den; });
    ASSERT_GT(at_one, 0);
    EXPECT_EQ(narrow->total, static_cast<std::size_t>(at_one));
    std::swap(request.from_tick, request.to_tick);
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "reversed extreme bounds");

    request.from_tick = engrave::Fraction{1, 2};
    request.to_tick.reset();
    const auto reduced = (*document)->query(request);
    ASSERT_TRUE(reduced);
    request.from_tick = engrave::Fraction{(max - 1) / 2, max - 1};
    const auto unreduced = (*document)->query(request);
    ASSERT_TRUE(unreduced);
    EXPECT_EQ(unreduced->total, reduced->total);

    for (const std::int64_t denominator : {std::int64_t{0}, std::int64_t{-1}, min}) {
        request.from_tick = engrave::Fraction{0, denominator};
        expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "invalid lower denominator");
        request.from_tick.reset();
        request.to_tick = engrave::Fraction{0, denominator};
        expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "invalid upper denominator");
        request.to_tick.reset();
    }
    const auto max32 = loia::max_value<std::int32_t>();
    const auto min32 = loia::min_value<std::int32_t>();
    for (const auto [first, count] :
         {std::pair{max32, std::int32_t{1}}, std::pair{max32, max32}, std::pair{min32, min32}, std::pair{std::int32_t{0}, min32}}) {
        request.first_measure = first;
        request.measure_count = count;
        expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "out-of-range measure window");
    }
}

TEST(Read, SubTickPositionStaysInTheMeasureBeforeTheBarline) {
    auto made = g_engine->create_document({.template_id = "Treble_Clef"});
    ASSERT_TRUE(made);
    auto &document = **made;
    auto &master = master_of(document);
    auto *first = master.first_measure();
    ASSERT_NE(first->next_measure(), nullptr);
    const auto first_id = engrave::from_engine(first->eid());
    const engrave::SegmentAddress at{first_id, 0, 0, {3, 4}, "ChordRest"};
    const auto entered = document.edit(
        {loia::Vec<engrave::Op>::of(engrave::EnterNotes{at, {1, 4}, loia::Vec<engrave::Pitch>::of(engrave::Pitch{60, loia::nullopt})})});
    ASSERT_TRUE(entered) << entered.error().message.c_str();
    ASSERT_FALSE(entered->rejection) << entered->rejection->error.message.c_str();
    auto *chord = master.find_cr({3, 4}, 0);
    ASSERT_TRUE(chord && chord->is_chord());
    chord->segment()->set_rtick({7679, 7680});

    const auto query = document.query({.types = loia::Vec<loia::String>::of("Chord"), .first_measure = 0, .measure_count = 1});
    ASSERT_TRUE(query);
    ASSERT_EQ(query->elements.size(), 1u);
    EXPECT_EQ(query->elements.front().tick, (engrave::Fraction{7679, 7680}));
    EXPECT_EQ(query->elements.front().measure, first_id);
    EXPECT_EQ(query->elements.front().measure_index, 0);
}

TEST(Read, FractionPropertyDefaultsKeepWrittenTerms) {
    const auto fixture =
        std::ranges::find_if(g_corpus, [](const auto &path) { return engrave::fs::filename(path) == "linked_parts.mscx"; });
    ASSERT_NE(fixture, g_corpus.end());
    auto document = open_path(*fixture);
    ASSERT_TRUE(document);
    engrave::Query request;
    request.types = loia::Vec<loia::String>::of("TimeSig");
    const auto signatures = (*document)->query(request);
    ASSERT_TRUE(signatures);
    ASSERT_FALSE(signatures->elements.empty());
    const auto id = signatures->elements.front().id;
    const auto found = engrave::resolve(master_of(**document), id);
    ASSERT_TRUE(found);
    auto *signature = static_cast<mu::engraving::TimeSig *>(found->object);
    signature->set_sig(mu::engraving::Fraction(2, 2));
    const auto written = (*document)->get(id, loia::Vec<loia::String>::of("timesig"));
    ASSERT_TRUE(written);
    ASSERT_EQ(written->size(), 1u);
    const auto actual = loia::get<engrave::Fraction>(written->front().value);
    EXPECT_EQ(actual.num, 2);
    EXPECT_EQ(actual.den, 2);
    EXPECT_FALSE(written->front().is_default); // the default is written as 4/4

    signature->set_sig(mu::engraving::Fraction(4, 4));
    const auto default_value = (*document)->get(id, loia::Vec<loia::String>::of("timesig"));
    ASSERT_TRUE(default_value);
    ASSERT_EQ(default_value->size(), 1u);
    EXPECT_TRUE(default_value->front().is_default);
}

TEST(Read, LimitsAreEnforced) {
    auto document = open_path(corpus_file({".mscx"}));
    ASSERT_TRUE(document);
    MasterScore &master = master_of(**document);
    const auto outline = (*document)->outline();
    ASSERT_TRUE(outline) << outline.error().message.c_str();
    const auto measures = static_cast<std::int32_t>(outline->measures.size());

    engrave::Query request;
    request.limit = 0;
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "a limit of 0");
    request.limit = engrave::max_query_results + 1;
    expect_code((*document)->query(request), ErrorCode::RESOURCE_LIMIT, "a limit over the cap");
    request.limit = engrave::max_query_results;
    request.types = loia::Vec<loia::String>::of("NoSuchType");
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "an unknown type");
    request.types = {};
    request.props = loia::Vec<loia::String>::of("noSuchProperty");
    expect_code((*document)->query(request), ErrorCode::NOT_FOUND, "an unknown property name");
    request.props = {};
    request.staves = loia::Vec<loia::i32>::of(99);
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "a staff the score has not");
    request.staves = {};
    request.voices = loia::Vec<loia::i32>::of(4);
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "a voice over 3");
    request.voices = {};
    request.first_measure = 0;
    request.measure_count = static_cast<std::int32_t>(engrave::max_query_measures) + 1;
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "a window over the measure cap");
    request.measure_count = measures + 1;
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "a window past the last measure");
    request.measure_count.reset();
    request.first_measure = measures + 1;
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "a window that starts past the end");
    request.first_measure.reset();
    request.from_tick = engrave::Fraction{1, 2};
    request.to_tick = engrave::Fraction{1, 4};
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "a reversed tick range");
    request.from_tick.reset();
    request.to_tick.reset();
    request.cursor = 100000;
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "a cursor past the end");
    request.cursor = 0;

    // A score with more elements than one query may report is a ResourceLimit, not a
    // partial answer.  Measures are appended through the engine's own command; the
    // batch API that would do this for a client is S6's.
    {
        Command command(master);
        for (std::size_t i = 0; i <= engrave::max_query_results; ++i) {
            if (!master.Score::insert_measure(mu::engraving::ElementType::MEASURE, nullptr)) {
                GTEST_SKIP() << "the engine did not append a measure";
            }
        }
        command.commit();
    }
    engrave::Query everything;
    everything.types = loia::Vec<loia::String>::of("Measure");
    const auto too_many = (*document)->query(everything);
    ASSERT_FALSE(too_many) << "a query over " << everything.types.front().c_str() << " elements succeeded";
    EXPECT_EQ(too_many.error().code, ErrorCode::RESOURCE_LIMIT);
    EXPECT_FALSE(too_many.error().message.empty());

    // The same score narrowed to a measure window fits again.
    everything.first_measure = 0;
    everything.measure_count = 16;
    const auto window = (*document)->query(everything);
    ASSERT_TRUE(window) << window.error().message.c_str();
    EXPECT_LE(window->total, 16u);
}

TEST(Read, GetReadsProperties) {
    auto document = open_with("Dynamic");
    ASSERT_TRUE(document) << "no corpus score has a dynamic";
    MasterScore &master = master_of(**document);

    // A note: the properties the catalogue lists for its type, and pitch among them.
    engrave::Query notes;
    notes.types = loia::Vec<loia::String>::of("Note");
    const auto found = (*document)->query(notes);
    ASSERT_TRUE(found) << found.error().message.c_str();
    ASSERT_FALSE(found->elements.empty()) << "no note in the corpus score";
    const ElementId note_id = found->elements.front().id;

    const auto all = (*document)->get(note_id);
    ASSERT_TRUE(all) << all.error().message.c_str();
    loia::HashSet<std::string> names;
    for (const PropertyRead &read : *all) names.insert(to_std_string(read.name));
    EXPECT_EQ(names.size(), all->size()) << "a property is reported twice";
    EXPECT_TRUE(names.contains("pitch"));
    const auto pitch = (*document)->get(note_id, loia::Vec<loia::String>::of("pitch"));
    ASSERT_TRUE(pitch) << pitch.error().message.c_str();
    ASSERT_EQ(pitch->size(), 1u);
    EXPECT_EQ((*pitch)[0].name, "pitch");
    EXPECT_TRUE(loia::holds_alternative<std::int64_t>((*pitch)[0].value));
    EXPECT_FALSE((*pitch)[0].styled);
    EXPECT_FALSE((*pitch)[0].is_default) << "pitch has no default to be";

    // A dynamic: minDistance is a style's value until the element sets one.
    engrave::Query dynamics;
    dynamics.types = loia::Vec<loia::String>::of("Dynamic");
    const auto dynamic_found = (*document)->query(dynamics);
    ASSERT_TRUE(dynamic_found) << dynamic_found.error().message.c_str();
    ASSERT_FALSE(dynamic_found->elements.empty()) << "no dynamic in the corpus score";
    const ElementId dynamic_id = dynamic_found->elements.front().id;
    {
        // Whatever the file holds, start from the style's value.
        Command command(master);
        const auto dynamic = engrave::resolve(master, dynamic_id);
        ASSERT_TRUE(dynamic) << dynamic.error().message.c_str();
        dynamic->object->reset_property_linked(mu::engraving::Pid::MIN_DISTANCE);
        command.commit();
    }
    auto styled = (*document)->get(dynamic_id, loia::Vec<loia::String>::of("minDistance"));
    ASSERT_TRUE(styled) << styled.error().message.c_str();
    ASSERT_EQ(styled->size(), 1u);
    EXPECT_TRUE((*styled)[0].styled) << "minDistance is not reported as styled";
    EXPECT_TRUE((*styled)[0].is_default) << "an untouched style value is not the default";

    {
        Command command(master);
        const auto dynamic = engrave::resolve(master, dynamic_id);
        ASSERT_TRUE(dynamic) << dynamic.error().message.c_str();
        dynamic->object->change_property(mu::engraving::Pid::MIN_DISTANCE, mu::engraving::PropertyValue::from_value(2.5),
                                         mu::engraving::PropertyFlags::UNSTYLED);
        command.commit();
    }
    auto changed = (*document)->get(dynamic_id, loia::Vec<loia::String>::of("minDistance"));
    ASSERT_TRUE(changed) << changed.error().message.c_str();
    EXPECT_FALSE((*changed)[0].styled) << "a value the element sets is still reported as styled";
    EXPECT_FALSE((*changed)[0].is_default) << "a value the element sets is reported as the default";
    EXPECT_EQ(loia::get<double>((*changed)[0].value), 2.5);

    {
        Command command(master);
        const auto dynamic = engrave::resolve(master, dynamic_id);
        ASSERT_TRUE(dynamic) << dynamic.error().message.c_str();
        dynamic->object->reset_property_linked(mu::engraving::Pid::MIN_DISTANCE);
        command.commit();
    }
    auto reset = (*document)->get(dynamic_id, loia::Vec<loia::String>::of("minDistance"));
    ASSERT_TRUE(reset) << reset.error().message.c_str();
    EXPECT_TRUE((*reset)[0].styled) << "a reset property did not go back to its style";
    EXPECT_TRUE((*reset)[0].is_default) << "a reset property is not the default again";

    // A property name the catalogue does not know, and one the type does not have.
    const auto unknown = (*document)->get(note_id, loia::Vec<loia::String>::of("noSuchProperty"));
    expect_code(unknown, ErrorCode::NOT_FOUND, "an unknown property name");
    const auto foreign = (*document)->get(dynamic_id, loia::Vec<loia::String>::of("concertClefType"));
    expect_code(foreign, ErrorCode::INVALID_ARGUMENT, "a property of another type");
    // A reference only a batch can use.
    expect_code((*document)->get(engrave::OpRef{}), ErrorCode::INVALID_ARGUMENT, "an OpRef");
}

TEST(Read, LayoutBoxesComeFromTheLayout) {
    auto document = open_path(corpus_file({".mscx"}));
    ASSERT_TRUE(document);
    const auto outline = (*document)->outline();
    ASSERT_TRUE(outline) << outline.error().message.c_str();
    ASSERT_TRUE(outline->pages.has_value());
    ASSERT_GT(*outline->pages, 0);

    engrave::Query request;
    request.types = loia::Vec<loia::String>::of("Measure");
    request.layout_boxes = true;
    const auto measures = (*document)->query(request);
    ASSERT_TRUE(measures) << measures.error().message.c_str();
    ASSERT_EQ(measures->total, outline->measures.size());

    std::int32_t page = 0;
    for (const auto &measure : measures->elements) {
        ASSERT_TRUE(measure.box) << "a laid-out measure has no box";
        EXPECT_GE(measure.box->page, page) << "the pages of the measures go backwards";
        page = measure.box->page;
        EXPECT_LT(measure.box->page, *outline->pages);
        EXPECT_GT(measure.box->width, 0.0);
        EXPECT_GE(measure.box->height, 0.0);
        EXPECT_GE(measure.box->x, 0.0);
        EXPECT_GE(measure.box->y, 0.0);
    }

    // Without the flag, no box is filled in.
    engrave::Query plain;
    plain.types = loia::Vec<loia::String>::of("Measure");
    const auto bare = (*document)->query(plain);
    ASSERT_TRUE(bare) << bare.error().message.c_str();
    for (const auto &measure : bare->elements) EXPECT_FALSE(measure.box);
}

TEST(Read, ErrorsForStaleAndMissingReferences) {
    const auto path = corpus_file({".mscx"});
    ASSERT_FALSE(path.empty());
    auto document = open_path(path);
    ASSERT_TRUE(document);
    const auto outline = (*document)->outline();
    ASSERT_TRUE(outline) << outline.error().message.c_str();

    engrave::Query notes;
    notes.types = loia::Vec<loia::String>::of("Note");
    const auto found = (*document)->query(notes);
    ASSERT_TRUE(found) << found.error().message.c_str();
    ASSERT_FALSE(found->elements.empty());
    const ElementId note_id = found->elements.front().id;

    // An id that names nothing is NotFound, in get() and in a measure window alike.
    const ElementId missing{0x1234, 0x5678};
    expect_code((*document)->get(missing), ErrorCode::NOT_FOUND, "an id nothing has");
    engrave::Query window;
    window.from_measure = missing;
    expect_code((*document)->query(window), ErrorCode::NOT_FOUND, "a measure id nothing has");
    // A selection has to name a score.
    engrave::Query wrong_score;
    wrong_score.score = engrave::ScoreSel{note_id};
    expect_code((*document)->query(wrong_score), ErrorCode::INVALID_ARGUMENT, "a selection that names a note");
    wrong_score.score = engrave::ScoreSel{missing};
    expect_code((*document)->query(wrong_score), ErrorCode::NOT_FOUND, "a selection nothing has");
    expect_code((*document)->outline(engrave::ScoreSel{missing}), ErrorCode::NOT_FOUND, "an outline of nothing");
    expect_code((*document)->outline(engrave::ScoreSel{note_id}), ErrorCode::INVALID_ARGUMENT, "an outline of a note");
    // A measure window names a measure of this score.
    engrave::Query not_a_measure;
    not_a_measure.from_measure = note_id;
    expect_code((*document)->query(not_a_measure), ErrorCode::INVALID_ARGUMENT, "a window that names a note");
    engrave::Query both_forms;
    both_forms.first_measure = 0;
    both_forms.from_measure = outline->measures.front().id;
    expect_code((*document)->query(both_forms), ErrorCode::INVALID_ARGUMENT, "a window named twice");

    // A page, a system and a segment that the layout does not have are stale.
    expect_code((*document)->get(engrave::Address{engrave::PageAddress{.score = {}, .index = 9999}}), ErrorCode::STALE_HANDLE,
                "a page past the end");
    expect_code((*document)->get(engrave::Address{engrave::SystemAddress{.score = {}, .page = 9999, .index = 0}}), ErrorCode::STALE_HANDLE,
                "a system on no page");
    expect_code((*document)->get(engrave::Address{engrave::SegmentAddress{
                    .measure = outline->measures.front().id, .tick = engrave::Fraction{1000, 1}, .kind = "ChordRest"}}),
                ErrorCode::STALE_HANDLE, "a segment at no tick");
    // The first page and the first measure's own segment do resolve.
    const auto first_page = (*document)->get(engrave::Address{engrave::PageAddress{.score = {}, .index = 0}});
    ASSERT_TRUE(first_page) << first_page.error().message.c_str();
    EXPECT_FALSE(first_page->empty());
    const auto first_segment = (*document)->get(engrave::Address{
        engrave::SegmentAddress{.measure = outline->measures.front().id, .tick = engrave::Fraction{0, 1}, .kind = "ChordRest"}});
    ASSERT_TRUE(first_segment) << first_segment.error().message.c_str();

    // An id of a document that is gone names nothing in another one.
    const auto other = corpus_file({".musicxml"});
    ASSERT_FALSE(other.empty());
    auto second = open_path(other);
    ASSERT_TRUE(second);
    expect_code((*second)->get(note_id), ErrorCode::NOT_FOUND, "an id of another document");
}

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

TEST(Read, S16RemovingDuplicatePageBreakPreservesFollowingRepeat) {
    using namespace mu::engraving;
    for (bool remove_all : {false, true}) {
        for (bool warm : {false, true}) {
            SCOPED_TRACE(remove_all);
            SCOPED_TRACE(warm);
            auto xml = legacy_segment_fixture("");
            xml.insert(xml.find("</voice>"), "<BarLine><subtype>double</subtype></BarLine>");
            const std::string ending = "</voice></Measure></Staff>";
            xml.replace(xml.find(ending), ending.size(),
                        "</voice><LayoutBreak><subtype>section</subtype></LayoutBreak>"
                        "<LayoutBreak><subtype>page</subtype></LayoutBreak></Measure>"
                        "<Measure><startRepeat/><voice><Rest><durationType>whole</durationType></Rest></voice></Measure></Staff>");
            auto opened = g_engine->open(as_bytes(xml));
            ASSERT_TRUE(opened);
            auto &document = **opened;
            auto &master = master_of(document);
            auto *measure = master.first_measure();
            auto *bar = measure->end_bar_line();
            ASSERT_NE(bar, nullptr);
            ASSERT_TRUE(measure->section_break());
            ASSERT_TRUE(measure->page_break());
            auto *section = measure->section_break_element();
            ASSERT_NE(section, nullptr);
            LayoutBreak *page = nullptr;
            for (auto *item : measure->el())
                if (item->is_layout_break() && to_layout_break(item)->is_page_break()) page = to_layout_break(item);
            ASSERT_NE(page, nullptr);
            const auto section_id = engrave::from_engine(section->eid());
            const auto page_id = engrave::from_engine(page->eid());
            if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
            const auto layouts = layout_count(master);
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::Remove{section_id})}));
            EXPECT_FALSE(measure->section_break());
            EXPECT_TRUE(measure->page_break());
            if (remove_all) ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::Remove{page_id})}));
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                engrave::SetProperty{engrave::from_engine(bar->eid()), "BARLINE_TYPE", engrave::Enum{"end"}})}));
            EXPECT_EQ(measure->next_measure()->repeat_start(), !remove_all);
            EXPECT_EQ(measure->page_break(), !remove_all);
            EXPECT_EQ(layout_count(master), layouts);
        }
    }
}

TEST(Read, S16RestAnchorUsesEffectiveBeamMode) {
    using namespace mu::engraving;
    for (const std::string mode : {"auto", "no", "begin", "mid"}) {
        for (bool warm : {false, true}) {
            SCOPED_TRACE(mode);
            SCOPED_TRACE(warm);
            auto xml = legacy_segment_fixture("");
            for (size_t at; (at = xml.find("<durationType>half</durationType>")) != std::string::npos;)
                xml.replace(at, 33, "<durationType>eighth</durationType>");
            xml.insert(xml.find("<Chord>"), "<Beam><eid>F_F</eid></Beam><Rest><durationType>quarter</durationType>"
                                            "<BeamMode>begin</BeamMode></Rest>");
            auto opened = g_engine->open(as_bytes(xml));
            ASSERT_TRUE(opened);
            auto &document = **opened;
            auto &master = master_of(document);
            auto *rest = to_rest(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
            auto *first = to_chord(rest->segment()->next(SegmentType::CHORD_REST)->element(0));
            auto *second = to_chord(first->segment()->next(SegmentType::CHORD_REST)->element(0));
            auto *beam = rest->authored_beam();
            ASSERT_NE(beam, nullptr);
            if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
            const auto layouts = layout_count(master);
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                engrave::SetProperty{engrave::from_engine(rest->eid()), "BeamMode", engrave::Enum{loia::String(mode)}})}));
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                engrave::SetProperty{engrave::from_engine(beam->eid()), "StemDirection", engrave::Enum{"down"}})}));
            const auto expected = mode == "begin" || mode == "mid" ? DirectionV::DOWN : DirectionV::AUTO;
            EXPECT_EQ(first->stem_direction(), expected);
            EXPECT_EQ(second->stem_direction(), expected);
            EXPECT_EQ(layout_count(master), layouts);
            ASSERT_TRUE(document.page_count());
            if (mode == "auto" || mode == "no") {
                EXPECT_EQ(rest->beam(), nullptr);
                EXPECT_NE(first->beam(), nullptr);
                EXPECT_EQ(first->beam(), second->beam());
            } else {
                ASSERT_NE(rest->beam(), nullptr);
                EXPECT_EQ(first->beam(), rest->beam());
                EXPECT_EQ(second->beam(), rest->beam());
            }
        }
    }
}

TEST(Read, S16GraceBeamValidationIncludesPrecedingMembers) {
    using namespace mu::engraving;
    for (bool after : {false, true}) {
        for (int anchor_index : {0, 1}) {
            for (bool warm : {false, true}) {
                SCOPED_TRACE(after);
                SCOPED_TRACE(anchor_index);
                SCOPED_TRACE(warm);
                auto xml = cross_staff_grace_beam_fixture(after, anchor_index);
                auto opened = g_engine->open(as_bytes(xml));
                ASSERT_TRUE(opened);
                auto &document = **opened;
                auto &master = master_of(document);
                auto *main = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
                const auto notes = after ? main->grace_notes_after() : main->grace_notes_before();
                ASSERT_EQ(notes.size(), 3u);
                ASSERT_EQ(notes.front()->staff_move(), 1);
                auto *beam = notes[anchor_index]->authored_beam();
                ASSERT_NE(beam, nullptr);
                if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                const auto layouts = layout_count(master);
                const auto id = engrave::from_engine(beam->eid());
                ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{id, "crossStaffMove", int64_t{-1}})}));
                EXPECT_EQ(beam->cross_staff_move(), -1);
                ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{id, "crossStaffMove", int64_t{-2}})}));
                EXPECT_EQ(beam->cross_staff_move(), -1);
                ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{id, "StemDirection", engrave::Enum{"down"}})}));
                EXPECT_EQ(beam->direction(), DirectionV::AUTO);
                for (auto *note : notes) EXPECT_EQ(note->stem_direction(), DirectionV::AUTO);
                EXPECT_EQ(layout_count(master), layouts);
            }
        }
    }
}

TEST(Read, S16GraceAnchorRespectsBeamBoundaries) {
    using namespace mu::engraving;
    for (bool after : {false, true}) {
        for (const std::string boundary : {"begin", "no", "quarter", "end"}) {
            for (bool warm : {false, true}) {
                SCOPED_TRACE(after);
                SCOPED_TRACE(boundary);
                SCOPED_TRACE(warm);
                auto xml = cross_staff_grace_beam_fixture(after, 1);
                const auto anchor = xml.find("<Chord>", xml.find("<Beam>"));
                if (boundary == "quarter")
                    xml.replace(xml.find("<durationType>eighth</durationType>", anchor), 35, "<durationType>quarter</durationType>");
                else
                    xml.insert(anchor + 7, "<BeamMode>" + boundary + "</BeamMode>");
                auto opened = g_engine->open(as_bytes(xml));
                ASSERT_TRUE(opened);
                auto &document = **opened;
                auto &master = master_of(document);
                auto *main = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
                const auto notes = after ? main->grace_notes_after() : main->grace_notes_before();
                ASSERT_EQ(notes.size(), 3u);
                auto *beam = notes[1]->authored_beam();
                ASSERT_NE(beam, nullptr);
                if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                const auto layouts = layout_count(master);
                const auto id = engrave::from_engine(beam->eid());
                ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{id, "crossStaffMove", int64_t{-1}},
                                                                      engrave::SetProperty{id, "StemDirection", engrave::Enum{"down"}})}));
                const bool cross = boundary == "end";
                EXPECT_EQ(beam->cross_staff_move(), cross ? -1 : 0);
                EXPECT_EQ(beam->direction(), cross ? DirectionV::AUTO : DirectionV::DOWN);
                EXPECT_EQ(notes[0]->stem_direction(), DirectionV::AUTO);
                EXPECT_EQ(notes[1]->stem_direction(), cross ? DirectionV::AUTO : DirectionV::DOWN);
                EXPECT_EQ(notes[2]->stem_direction(), boundary == "begin" ? DirectionV::DOWN : DirectionV::AUTO);
                EXPECT_EQ(layout_count(master), layouts);
            }
        }
    }
}

TEST(Read, S17LayoutBreakReplacementRemovesConflictingElements) {
    using namespace mu::engraving;
    const std::array<std::string, 4> kinds{"line", "page", "section", "nobreak"};
    for (const auto &old : kinds) {
        for (const auto &replacement : kinds) {
            for (bool warm : {false, true}) {
                SCOPED_TRACE(old + " -> " + replacement);
                SCOPED_TRACE(warm);
                auto xml = legacy_segment_fixture("");
                xml.insert(xml.find("</Measure>"), "<LayoutBreak><subtype>" + old + "</subtype></LayoutBreak>");
                auto opened = g_engine->open(as_bytes(xml));
                ASSERT_TRUE(opened);
                auto &document = **opened;
                auto &master = master_of(document);
                auto *measure = master.first_measure();
                if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                const auto layouts = layout_count(master);
                ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                    engrave::SetLayoutBreak{engrave::from_engine(measure->eid()), loia::String(replacement), true})}));
                EXPECT_EQ(layout_count(master), layouts);
                const bool coexist = (old == "page" && replacement == "section") || (old == "section" && replacement == "page");
                const auto check = [&](bool on) {
                    std::array<int, 4> counts{};
                    for (auto *item : measure->el()) {
                        if (!item->is_layout_break()) continue;
                        const auto *br = to_layout_break(item);
                        if (br->is_line_break()) ++counts[0];
                        if (br->is_page_break()) ++counts[1];
                        if (br->is_section_break()) ++counts[2];
                        if (br->is_no_break()) ++counts[3];
                    }
                    const std::array<bool, 4> flags{measure->line_break(), measure->page_break(), measure->section_break(),
                                                    measure->no_break()};
                    for (size_t i = 0; i < kinds.size(); ++i) {
                        const bool expected = (on && kinds[i] == replacement) || (coexist && kinds[i] == old);
                        EXPECT_EQ(counts[i], expected ? 1 : 0) << kinds[i];
                        EXPECT_EQ(flags[i], expected) << kinds[i];
                    }
                };
                check(true);
                ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                check(true);
                ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                    engrave::SetLayoutBreak{engrave::from_engine(measure->eid()), loia::String(replacement), false})}));
                check(false);
                ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                check(false);
            }
        }
    }
}

TEST(Read, S17SectionReplacementInvalidatesRepeatTraversal) {
    using namespace mu::engraving;
    const std::string xml = R"(<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff><StaffType group="pitched"/></Staff><Instrument id="piano"><Channel/></Instrument></Part>
<Staff id="1"><Measure len="1/4"><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Rest><durationType>quarter</durationType></Rest></voice><LayoutBreak><subtype>section</subtype></LayoutBreak></Measure>
<Measure len="1/4"><endRepeat>2</endRepeat><voice><Rest><durationType>quarter</durationType></Rest></voice></Measure>
</Staff></Score></museScore>)";
    for (bool warm : {false, true}) {
        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        master.update_repeat_list(false);
        // The first quarter plays once, the second repeats within its section.
        EXPECT_EQ(master.repeat_list(true).ticks(), 1440);
        const auto layouts = layout_count(master);
        const auto id = engrave::from_engine(master.first_measure()->eid());
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetLayoutBreak{id, "nobreak", true})}));
        master.update_repeat_list(false);
        EXPECT_EQ(master.repeat_list(true).ticks(), 1920);
        EXPECT_EQ(layout_count(master), layouts);
        ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        EXPECT_EQ(master.repeat_list(true).ticks(), 1920);
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetLayoutBreak{id, "section", true})}));
        master.update_repeat_list(false);
        EXPECT_EQ(master.repeat_list(true).ticks(), 1440);
    }
}

TEST(Read, S18ImportBreakConflictsUseIncomingOrderWithoutLayout) {
    using enum mu::engraving::LayoutBreakType;

    struct Case {
        std::vector<std::string> incoming;
        std::vector<mu::engraving::LayoutBreakType> expected;
    };

    const std::vector<Case> cases{
        {{"section", "nobreak"}, {NOBREAK}},
        {{"nobreak", "section"}, {SECTION}},
        {{"line", "page"}, {PAGE}},
        {{"page", "line"}, {LINE}},
        {{"line", "section"}, {SECTION}},
        {{"section", "line"}, {LINE}},
        {{"page", "nobreak"}, {NOBREAK}},
        {{"nobreak", "page"}, {PAGE}},
        {{"line", "nobreak"}, {NOBREAK}},
        {{"nobreak", "line"}, {LINE}},
        {{"page", "section"}, {PAGE, SECTION}},
        {{"section", "page"}, {SECTION, PAGE}},
        {{"line", "page", "section"}, {PAGE, SECTION}},
        {{"page", "line", "section"}, {SECTION}},
        {{"page", "section", "nobreak"}, {NOBREAK}},
    };
    for (const std::string version : {"4.60", "5.00"}) {
        for (const auto &spec : cases) {
            SCOPED_TRACE(version);
            std::string breaks;
            for (const auto &type : spec.incoming) breaks += s18_break_xml(type);
            SCOPED_TRACE(breaks);
            auto xml = s18_break_fixture(breaks);
            xml.replace(xml.find("5.00"), 4, version);
            auto opened = g_engine->open(as_bytes(xml));
            ASSERT_TRUE(opened);
            auto &master = master_of(**opened);
            expect_s18_breaks(master.first_measure(), spec.expected);
            EXPECT_EQ(layout_count(master), 0u);
        }
    }
}

TEST(Read, S18BreakSubtypeEditsRemoveSiblingsAndRepeatBoundary) {
    using namespace mu::engraving;
    for (const std::string selected : {"page", "section"}) {
        for (const std::string replacement : {"nobreak", "line"}) {
            for (bool warm : {false, true}) {
                SCOPED_TRACE(selected + " -> " + replacement);
                SCOPED_TRACE(warm);
                auto opened = g_engine->open(as_bytes(s18_break_fixture(s18_break_xml("section") + s18_break_xml("page"))));
                ASSERT_TRUE(opened);
                auto &document = **opened;
                auto &master = master_of(document);
                auto *measure = master.first_measure();
                LayoutBreak *target = nullptr;
                LayoutBreak *sibling = nullptr;
                for (auto *item : measure->el()) {
                    if (!item->is_layout_break()) continue;
                    auto *br = to_layout_break(item);
                    if (br->is_page_break() == (selected == "page"))
                        target = br;
                    else
                        sibling = br;
                }
                ASSERT_NE(target, nullptr);
                ASSERT_NE(sibling, nullptr);
                const auto target_id = engrave::from_engine(target->eid());
                const auto sibling_id = engrave::from_engine(sibling->eid());
                if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                master.update_repeat_list(false);
                // Without a section boundary the end repeat includes both quarters.
                EXPECT_EQ(master.repeat_list(true).ticks(), 1440);
                const auto layouts = layout_count(master);
                const auto result = document.edit({loia::Vec<engrave::Op>::of(
                    engrave::SetProperty{target_id, "LAYOUT_BREAK", engrave::Enum{loia::String(replacement)}})});
                ASSERT_TRUE(result);
                ASSERT_FALSE(result->rejection);
                EXPECT_FALSE(engrave::resolve(master, sibling_id));
                EXPECT_TRUE(engrave::resolve(master, target_id));
                const auto expected = replacement == "line" ? LayoutBreakType::LINE : LayoutBreakType::NOBREAK;
                expect_s18_breaks(measure, {expected});
                EXPECT_EQ(layout_count(master), layouts);
                master.update_repeat_list(false);
                EXPECT_EQ(master.repeat_list(true).ticks(), 1920);
                for (const auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
                    auto saved = document.export_score({.format = format});
                    ASSERT_TRUE(saved);
                    auto reopened = g_engine->open(*saved, {.format = format});
                    ASSERT_TRUE(reopened);
                    auto &copy = master_of(**reopened);
                    expect_s18_breaks(copy.first_measure(), {expected});
                    copy.update_repeat_list(false);
                    EXPECT_EQ(copy.repeat_list(true).ticks(), 1920);
                    ASSERT_TRUE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
                    expect_s18_breaks(copy.first_measure(), {expected});
                }
                ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                expect_s18_breaks(measure, {expected});
            }
        }
    }
}

TEST(Read, S18BreakSubtypeBatchFailurePreservesTheBatchContract) {
    using namespace mu::engraving;
    for (bool warm : {false, true}) {
        SCOPED_TRACE(warm);
        auto opened = g_engine->open(as_bytes(s18_break_fixture(s18_break_xml("section") + s18_break_xml("page"))));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *measure = master.first_measure();
        const auto section = engrave::from_engine(measure->section_break_element()->eid());
        LayoutBreak *page = nullptr;
        for (auto *item : measure->el())
            if (item->is_layout_break() && to_layout_break(item)->is_page_break()) page = to_layout_break(item);
        ASSERT_NE(page, nullptr);
        const auto page_id = engrave::from_engine(page->eid());
        if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        const auto layouts = layout_count(master);
        const auto preflight =
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{page_id, "LAYOUT_BREAK", engrave::Enum{"line"}},
                                                      engrave::SetProperty{section, "unknown-property", int64_t{1}})});
        ASSERT_FALSE(preflight);
        EXPECT_FALSE(preflight.error().poisoned);
        expect_s18_breaks(measure, {LayoutBreakType::SECTION, LayoutBreakType::PAGE});
        const auto prefix = document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{page_id, "LAYOUT_BREAK", engrave::Enum{"line"}}, engrave::Remove{section})});
        ASSERT_TRUE(prefix);
        ASSERT_TRUE(prefix->rejection);
        EXPECT_EQ(prefix->applied, 1u);
        EXPECT_EQ(prefix->rejection->op_index, 1u);
        EXPECT_FALSE(prefix->rejection->error.poisoned);
        expect_s18_breaks(measure, {LayoutBreakType::LINE});
        EXPECT_FALSE(engrave::resolve(master, section));
        EXPECT_EQ(layout_count(master), layouts);
        ASSERT_TRUE(document.edit({}));
        ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    }
}

TEST(Read, S18DirectBreakSubtypeEditsRemoveLinkedSiblings) {
    using namespace mu::engraving;
    for (bool active : {false, true}) {
        SCOPED_TRACE(active);
        auto opened = g_engine->open(as_bytes(s18_break_fixture(s18_break_xml("section") + s18_break_xml("page"))));
        ASSERT_TRUE(opened);
        auto &master = master_of(**opened);
        ASSERT_TRUE((*opened)->edit({loia::Vec<engrave::Op>::of(
            engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
        ASSERT_EQ(master.excerpts().size(), 1u);
        auto *part = master.excerpts().front()->excerpt_score();
        ASSERT_NE(part, nullptr);
        auto *measure = master.first_measure();
        auto *other = part->first_measure();
        ASSERT_NE(other->section_break_element(), nullptr);
        ASSERT_NE(other->section_break_element()->links(), nullptr);
        auto *page = to_layout_break(measure->el().back());
        // Generated excerpts omit page breaks; attach a linked authored copy.
        auto *page_copy = page->linked_clone();
        page_copy->set_ownership_parent(other);
        other->add(page_copy);
        expect_s18_breaks(other, {LayoutBreakType::SECTION, LayoutBreakType::PAGE});
        if (active) {
            ASSERT_TRUE((*opened)->edit({loia::Vec<engrave::Op>::of(
                engrave::SetProperty{engrave::from_engine(page->eid()), "LAYOUT_BREAK", engrave::Enum{"line"}})}));
        } else {
            page->set_layout_break_type(LayoutBreakType::LINE);
        }
        expect_s18_breaks(measure, {LayoutBreakType::LINE});
        if (active)
            expect_s18_breaks(other, {LayoutBreakType::LINE});
        else
            expect_s18_breaks(other, {LayoutBreakType::SECTION, LayoutBreakType::PAGE});
        master.update_repeat_list(false);
        EXPECT_EQ(master.repeat_list(true).ticks(), 1920);
        ASSERT_TRUE((*opened)->render({.format = engrave::RenderFormat::SVG}));
        ASSERT_TRUE((*opened)->render({.score = {engrave::from_engine(part->eid())}, .format = engrave::RenderFormat::SVG}));
    }
}

TEST(Read, S19DuplicateSubtypeEditPreservesIdentityAndFollowingRepeat) {
    using namespace mu::engraving;
    for (bool warm : {false, true}) {
        SCOPED_TRACE(warm);
        auto xml = s18_break_fixture(s18_break_xml("section") + s18_break_xml("page"));
        xml.insert(xml.find("</voice>"), "<BarLine><subtype>double</subtype></BarLine>");
        xml.insert(xml.find("<endRepeat>"), "<startRepeat/>");
        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *measure = master.first_measure();
        auto *section = measure->section_break_element();
        ASSERT_NE(section, nullptr);
        const auto section_id = engrave::from_engine(section->eid());
        const auto page_id = engrave::from_engine(measure->el().back()->eid());
        if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        const auto layouts = layout_count(master);
        const auto edited =
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{section_id, "LAYOUT_BREAK", engrave::Enum{"page"}})});
        ASSERT_TRUE(edited);
        ASSERT_FALSE(edited->rejection);
        const auto check = [&](engrave::Document &doc) {
            auto &score = master_of(doc);
            auto *first = score.first_measure();
            expect_s18_breaks(first, {LayoutBreakType::PAGE});
            ASSERT_EQ(first->el().size(), 1u);
            EXPECT_EQ(engrave::from_engine(first->el().front()->eid()), section_id);
            EXPECT_TRUE(doc.get(section_id));
            EXPECT_FALSE(doc.get(page_id));
            EXPECT_TRUE(first->next_measure()->repeat_start());
        };
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
            engrave::SetProperty{engrave::from_engine(measure->end_bar_line()->eid()), "BARLINE_TYPE", engrave::Enum{"end"}})}));
        check(document);
        EXPECT_EQ(layout_count(master), layouts);
        ASSERT_TRUE(document.checkpoint("single page"));
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::Remove{section_id})}));
        ASSERT_TRUE(document.restore_checkpoint("single page"));
        check(document);
        for (const auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
            SCOPED_TRACE(static_cast<int>(format));
            const auto saved = document.export_score({.format = format});
            ASSERT_TRUE(saved);
            auto reopened = g_engine->open(*saved, {.format = format});
            ASSERT_TRUE(reopened);
            check(**reopened);
            ASSERT_TRUE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
            check(**reopened);
        }
    }
}

TEST(Read, S19LocalReplacementPreservesIndependentExcerptBreak) {
    using namespace mu::engraving;
    for (bool measure_break : {false, true}) {
        for (bool warm : {false, true}) {
            SCOPED_TRACE(measure_break);
            SCOPED_TRACE(warm);
            auto opened = g_engine->open(as_bytes(s18_break_fixture(s18_break_xml("section") + s18_break_xml("page"))));
            ASSERT_TRUE(opened);
            auto &document = **opened;
            auto &master = master_of(document);
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
            ASSERT_EQ(master.excerpts().size(), 1u);
            auto *part = master.excerpts().front()->excerpt_score();
            ASSERT_NE(part, nullptr);
            auto *section = part->first_measure()->section_break_element();
            ASSERT_NE(section, nullptr);
            ASSERT_NE(section->links(), nullptr);
            const auto excerpt_break_id = engrave::from_engine(section->eid());
            const auto excerpt_id = engrave::from_engine(part->eid());
            auto *measure = master.first_measure();
            const auto page_id = engrave::from_engine(measure->el().back()->eid());
            if (warm) {
                ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                ASSERT_TRUE(document.render({.score = {excerpt_id}, .format = engrave::RenderFormat::SVG}));
            }
            const auto layouts = layout_count(master);
            const auto part_layouts = layout_count(*part);
            const auto independent =
                document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{excerpt_break_id, "LAYOUT_BREAK", engrave::Enum{"page"}})});
            ASSERT_TRUE(independent);
            ASSERT_FALSE(independent->rejection);
            expect_s18_breaks(measure, {LayoutBreakType::SECTION, LayoutBreakType::PAGE});
            expect_s18_breaks(part->first_measure(), {LayoutBreakType::PAGE});
            const auto replaced =
                measure_break ?
                    document.edit(
                        {loia::Vec<engrave::Op>::of(engrave::SetLayoutBreak{engrave::from_engine(measure->eid()), "line", true})}) :
                    document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{page_id, "LAYOUT_BREAK", engrave::Enum{"line"}})});
            ASSERT_TRUE(replaced);
            ASSERT_FALSE(replaced->rejection);
            const auto check = [&](engrave::Document &doc) {
                auto &score = master_of(doc);
                expect_s18_breaks(score.first_measure(), {LayoutBreakType::LINE});
                if (!measure_break) EXPECT_TRUE(doc.get(page_id));
                ASSERT_EQ(score.excerpts().size(), 1u);
                auto *excerpt = score.excerpts().front()->excerpt_score();
                ASSERT_NE(excerpt, nullptr);
                expect_s18_breaks(excerpt->first_measure(), {LayoutBreakType::PAGE});
                ASSERT_EQ(excerpt->first_measure()->el().size(), 1u);
                EXPECT_EQ(engrave::from_engine(excerpt->first_measure()->el().front()->eid()), excerpt_break_id);
                EXPECT_TRUE(doc.get(excerpt_break_id));
            };
            check(document);
            EXPECT_EQ(layout_count(master), layouts);
            EXPECT_EQ(layout_count(*part), part_layouts);
            ASSERT_TRUE(document.checkpoint("independent excerpt"));
            ASSERT_TRUE(document.restore_checkpoint("independent excerpt"));
            check(document);
            for (const auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
                SCOPED_TRACE(static_cast<int>(format));
                const auto saved = document.export_score({.format = format});
                ASSERT_TRUE(saved);
                auto reopened = g_engine->open(*saved, {.format = format});
                ASSERT_TRUE(reopened);
                check(**reopened);
                ASSERT_TRUE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
                const auto restored_excerpt = engrave::from_engine(master_of(**reopened).excerpts().front()->excerpt_score()->eid());
                ASSERT_TRUE((*reopened)->render({.score = {restored_excerpt}, .format = engrave::RenderFormat::SVG}));
                check(**reopened);
            }
        }
    }
}

TEST(Read, S20MasterSectionTogglePreservesIndependentExcerptPage) {
    using namespace mu::engraving;
    for (bool warm : {false, true}) {
        SCOPED_TRACE(warm);
        auto opened = g_engine->open(as_bytes(s18_break_fixture(s18_break_xml("section") + s18_break_xml("page"))));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
            engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
        auto *part = master.excerpts().front()->excerpt_score();
        auto *section = part->first_measure()->section_break_element();
        ASSERT_NE(section, nullptr);
        const auto excerpt_break_id = engrave::from_engine(section->eid());
        const auto master_section_id = engrave::from_engine(master.first_measure()->section_break_element()->eid());
        const auto master_page_id = engrave::from_engine(master.first_measure()->el().back()->eid());
        if (warm) ASSERT_NO_FATAL_FAILURE(render_s20_scores(document));
        const auto independent =
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{excerpt_break_id, "LAYOUT_BREAK", engrave::Enum{"page"}})});
        ASSERT_TRUE(independent);
        ASSERT_FALSE(independent->rejection);
        EXPECT_FALSE(section->is_property_linked_to_master(Pid::LAYOUT_BREAK));
        expect_s18_breaks(master.first_measure(), {LayoutBreakType::SECTION, LayoutBreakType::PAGE});
        expect_s18_breaks(part->first_measure(), {LayoutBreakType::PAGE});
        const auto removed = document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetLayoutBreak{engrave::from_engine(master.first_measure()->eid()), "section", false})});
        ASSERT_TRUE(removed);
        ASSERT_FALSE(removed->rejection);
        const auto check = [&](engrave::Document &doc) {
            auto &score = master_of(doc);
            expect_s18_breaks(score.first_measure(), {LayoutBreakType::PAGE});
            EXPECT_FALSE(doc.get(master_section_id));
            EXPECT_TRUE(doc.get(master_page_id));
            ASSERT_EQ(score.excerpts().size(), 1u);
            auto *measure = score.excerpts().front()->excerpt_score()->first_measure();
            expect_s18_breaks(measure, {LayoutBreakType::PAGE});
            ASSERT_EQ(measure->el().size(), 1u);
            EXPECT_EQ(engrave::from_engine(measure->el().front()->eid()), excerpt_break_id);
            EXPECT_TRUE(doc.get(excerpt_break_id));
        };
        ASSERT_NO_FATAL_FAILURE(check_s20_roundtrips(document, check));
    }
}

TEST(Read, S20MasterSectionReadditionRetainsSingleExcerptSection) {
    using namespace mu::engraving;
    for (bool measure_break : {false, true}) {
        for (bool warm : {false, true}) {
            SCOPED_TRACE(measure_break);
            SCOPED_TRACE(warm);
            auto opened = g_engine->open(as_bytes(s18_break_fixture(s18_break_xml("section") + s18_break_xml("page"))));
            ASSERT_TRUE(opened);
            auto &document = **opened;
            auto &master = master_of(document);
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
            auto *part = master.excerpts().front()->excerpt_score();
            const auto excerpt_break_id = engrave::from_engine(part->first_measure()->section_break_element()->eid());
            const auto measure_id = engrave::from_engine(master.first_measure()->eid());
            const auto page_id = engrave::from_engine(master.first_measure()->el().back()->eid());
            if (warm) ASSERT_NO_FATAL_FAILURE(render_s20_scores(document));
            const auto replaced =
                measure_break ?
                    document.edit({loia::Vec<engrave::Op>::of(engrave::SetLayoutBreak{measure_id, "line", true})}) :
                    document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{page_id, "LAYOUT_BREAK", engrave::Enum{"line"}})});
            ASSERT_TRUE(replaced);
            ASSERT_FALSE(replaced->rejection);
            expect_s18_breaks(master.first_measure(), {LayoutBreakType::LINE});
            expect_s18_breaks(part->first_measure(), {LayoutBreakType::SECTION});
            const auto added = document.edit({loia::Vec<engrave::Op>::of(engrave::SetLayoutBreak{measure_id, "section", true})});
            ASSERT_TRUE(added);
            ASSERT_FALSE(added->rejection);
            const auto master_break_id = engrave::from_engine(master.first_measure()->section_break_element()->eid());
            const auto check = [&](engrave::Document &doc) {
                auto &score = master_of(doc);
                expect_s18_breaks(score.first_measure(), {LayoutBreakType::SECTION});
                EXPECT_TRUE(doc.get(master_break_id));
                EXPECT_FALSE(doc.get(page_id));
                ASSERT_EQ(score.excerpts().size(), 1u);
                auto *measure = score.excerpts().front()->excerpt_score()->first_measure();
                expect_s18_breaks(measure, {LayoutBreakType::SECTION});
                ASSERT_EQ(measure->el().size(), 1u);
                EXPECT_EQ(engrave::from_engine(measure->el().front()->eid()), excerpt_break_id);
                EXPECT_TRUE(doc.get(excerpt_break_id));
            };
            ASSERT_NO_FATAL_FAILURE(check_s20_roundtrips(document, check));
        }
    }
}

TEST(Read, S20MasterSectionAdditionDisplacesExcerptConflictsAndKeepsPage) {
    using namespace mu::engraving;
    for (const std::string type : {"line", "nobreak", "page"}) {
        for (bool warm : {false, true}) {
            SCOPED_TRACE(type);
            SCOPED_TRACE(warm);
            auto opened = g_engine->open(as_bytes(s18_break_fixture("")));
            ASSERT_TRUE(opened);
            auto &document = **opened;
            auto &master = master_of(document);
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
            auto *part = master.excerpts().front()->excerpt_score();
            if (warm) ASSERT_NO_FATAL_FAILURE(render_s20_scores(document));
            const auto independent = document.edit({loia::Vec<engrave::Op>::of(
                engrave::SetLayoutBreak{engrave::from_engine(part->first_measure()->eid()), loia::String(type), true})});
            ASSERT_TRUE(independent);
            ASSERT_FALSE(independent->rejection);
            ASSERT_EQ(part->first_measure()->el().size(), 1u);
            const auto excerpt_break_id = engrave::from_engine(part->first_measure()->el().front()->eid());
            expect_s18_breaks(master.first_measure(), {});
            const auto added = document.edit({loia::Vec<engrave::Op>::of(
                engrave::SetLayoutBreak{engrave::from_engine(master.first_measure()->eid()), "section", true})});
            ASSERT_TRUE(added);
            ASSERT_FALSE(added->rejection);
            auto *section = part->first_measure()->section_break_element();
            ASSERT_NE(section, nullptr);
            const auto excerpt_section_id = engrave::from_engine(section->eid());
            const auto check = [&](engrave::Document &doc) {
                auto &score = master_of(doc);
                expect_s18_breaks(score.first_measure(), {LayoutBreakType::SECTION});
                ASSERT_EQ(score.excerpts().size(), 1u);
                auto *measure = score.excerpts().front()->excerpt_score()->first_measure();
                if (type == "page") {
                    expect_s18_breaks(measure, {LayoutBreakType::PAGE, LayoutBreakType::SECTION});
                    ASSERT_EQ(measure->el().size(), 2u);
                    EXPECT_EQ(engrave::from_engine(measure->el().front()->eid()), excerpt_break_id);
                    EXPECT_TRUE(doc.get(excerpt_break_id));
                } else {
                    expect_s18_breaks(measure, {LayoutBreakType::SECTION});
                    EXPECT_FALSE(doc.get(excerpt_break_id));
                }
                ASSERT_NE(measure->section_break_element(), nullptr);
                EXPECT_EQ(engrave::from_engine(measure->section_break_element()->eid()), excerpt_section_id);
                EXPECT_TRUE(doc.get(excerpt_section_id));
            };
            ASSERT_NO_FATAL_FAILURE(check_s20_roundtrips(document, check));
        }
    }
}

TEST(Read, S19DuplicateImportAndCleanupKeepTheIncomingBreak) {
    using namespace mu::engraving;
    const std::vector<std::pair<std::string, LayoutBreakType>> cases{{"page", LayoutBreakType::PAGE},
                                                                     {"section", LayoutBreakType::SECTION},
                                                                     {"line", LayoutBreakType::LINE},
                                                                     {"nobreak", LayoutBreakType::NOBREAK}};
    for (const auto &[type, subtype] : cases) {
        for (const std::string version : {"4.60", "5.00"}) {
            SCOPED_TRACE(type);
            SCOPED_TRACE(version);
            auto xml = s18_break_fixture("<LayoutBreak><eid>A_A</eid><subtype>" + type + "</subtype></LayoutBreak>" +
                                         "<LayoutBreak><eid>B_B</eid><subtype>" + type + "</subtype></LayoutBreak>");
            xml.replace(xml.find("5.00"), 4, version);
            auto opened = g_engine->open(as_bytes(xml));
            ASSERT_TRUE(opened);
            auto &master = master_of(**opened);
            auto *measure = master.first_measure();
            ASSERT_EQ(measure->el().size(), 1u);
            EXPECT_EQ(measure->el().front()->eid().to_string(), "B_B");
            EXPECT_FALSE((*opened)->get(*engrave::element_id_from_string("A_A")));
            EXPECT_TRUE((*opened)->get(*engrave::element_id_from_string("B_B")));
            expect_s18_breaks(measure, {subtype});
            for (bool undo : {false, true}) {
                SCOPED_TRACE(undo);
                auto *incoming = Factory::create_layout_break(measure);
                incoming->set_layout_break_type(subtype);
                incoming->set_track(0);
                measure->add(incoming);
                measure->cleanup_layout_breaks(undo);
                expect_s18_breaks(measure, {subtype});
                ASSERT_EQ(measure->el().size(), 1u);
                EXPECT_EQ(measure->el().front(), incoming);
            }
            EXPECT_EQ(layout_count(master), 0u);
        }
    }
}

TEST(Read, S17GraceBeamEditsRespectSeparateAuthoredOwnership) {
    using namespace mu::engraving;
    for (bool after : {false, true}) {
        for (bool warm : {false, true}) {
            loia::Vec<loia::u8> unslashed_svg;
            for (bool slashed : {false, true}) {
                SCOPED_TRACE(slashed);
                SCOPED_TRACE(after);
                SCOPED_TRACE(warm);
                auto xml = cross_staff_grace_beam_fixture(after, 1);
                if (!slashed) {
                    for (size_t pos; (pos = xml.find("<acciaccatura/>")) != std::string::npos;) xml.replace(pos, 15, "<appoggiatura/>");
                }
                if (after && slashed) {
                    for (size_t pos = 0; (pos = xml.find("<grace8after/>", pos)) != std::string::npos;) {
                        xml.insert(pos + 14, "<showStemSlash>1</showStemSlash>");
                        pos += 44;
                    }
                }
                const auto first_chord = xml.find("<Chord>");
                const auto next_chord = xml.find("<Chord>", first_chord + 7);
                xml.insert(after ? xml.find("<Chord>", next_chord + 7) : first_chord, "<Beam><eid>G_G</eid></Beam>");
                auto opened = g_engine->open(as_bytes(xml));
                ASSERT_TRUE(opened);
                auto &document = **opened;
                auto &master = master_of(document);
                auto *main = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
                const auto notes = after ? main->grace_notes_after() : main->grace_notes_before();
                ASSERT_EQ(notes.size(), 3u);
                ASSERT_NE(notes[0]->authored_beam(), nullptr);
                auto *beam = notes[1]->authored_beam();
                ASSERT_NE(beam, nullptr);
                ASSERT_NE(beam, notes[0]->authored_beam());
                const auto expected = loia::Vec<ChordRest *>::of(notes[1], notes[2]);
                EXPECT_EQ(beam->source_elements(), expected);
                const auto rendered_expected = loia::Vec<ChordRest *>::of(notes[0], notes[1], notes[2]);
                const auto check_slashes = [&]() {
                    auto *rendered_beam = notes[1]->beam();
                    ASSERT_NE(rendered_beam, nullptr);
                    EXPECT_EQ(rendered_beam, notes[0]->beam());
                    EXPECT_EQ(rendered_beam, notes[2]->beam());
                    EXPECT_EQ(rendered_beam->rendered_elements(), rendered_expected);
                    EXPECT_EQ(notes[0]->stem_slash() != nullptr, slashed);
                    EXPECT_EQ(notes[1]->stem_slash(), nullptr);
                    EXPECT_EQ(notes[2]->stem_slash(), nullptr);
                    if (slashed) {
                        ASSERT_NE(notes[0]->stem_slash(), nullptr);
                        EXPECT_FALSE(notes[0]->stem_slash()->bbox.is_empty());
                    }
                };
                if (warm) {
                    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                    check_slashes();
                }
                const auto layouts = layout_count(master);
                const auto id = engrave::from_engine(beam->eid());
                ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{id, "crossStaffMove", int64_t{-1}},
                                                                      engrave::SetProperty{id, "StemDirection", engrave::Enum{"down"}})}));
                EXPECT_EQ(beam->cross_staff_move(), 0);
                EXPECT_EQ(beam->direction(), DirectionV::DOWN);
                EXPECT_EQ(notes[0]->stem_direction(), DirectionV::AUTO);
                EXPECT_EQ(notes[1]->stem_direction(), DirectionV::DOWN);
                EXPECT_EQ(notes[2]->stem_direction(), DirectionV::DOWN);
                EXPECT_EQ(layout_count(master), layouts);
                const auto rendered = document.render({.format = engrave::RenderFormat::SVG});
                ASSERT_TRUE(rendered);
                ASSERT_EQ(rendered->pages.size(), 1u);
                EXPECT_EQ(beam->source_elements(), expected);
                EXPECT_EQ(notes[0]->stem_direction(), DirectionV::AUTO);
                EXPECT_EQ(notes[1]->hook(), nullptr);
                EXPECT_EQ(notes[2]->hook(), nullptr);
                check_slashes();
                if (!slashed) {
                    unslashed_svg = rendered->pages.front();
                } else {
                    EXPECT_NE(rendered->pages.front(), unslashed_svg);
                }
            }
        }
    }
}

TEST(Read, S18AuthoredBeamOwnersPartitionUnanchoredMembers) {
    using namespace mu::engraving;
    for (int grace : {-1, 0, 1}) {
        for (bool cross_staff : {false, true}) {
            for (bool warm : {false, true}) {
                SCOPED_TRACE(grace);
                SCOPED_TRACE(cross_staff);
                SCOPED_TRACE(warm);
                std::string voice;
                for (int i = 0; i < 4; ++i) {
                    const int index = grace == 1 ? 3 - i : i;
                    if (index == 0) voice += "<Beam><eid>F_F</eid></Beam>";
                    if (index == 2) voice += "<Beam><eid>G_G</eid></Beam>";
                    voice += "<Chord>";
                    if (grace != 0) voice += grace == -1 ? "<appoggiatura/>" : "<grace8after/>";
                    voice += "<durationType>eighth</durationType><BeamMode>";
                    voice += index == 0 ? "begin" : "mid";
                    voice += "</BeamMode>";
                    if (cross_staff && index == 0) voice += "<staffMove>1</staffMove>";
                    voice += "<Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>";
                }
                if (grace != 0) voice += "<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>";
                auto opened = g_engine->open(as_bytes(s17_beam_fixture(voice)));
                ASSERT_TRUE(opened);
                auto &document = **opened;
                auto &master = master_of(document);
                auto *measure = master.first_measure();
                std::vector<ChordRest *> notes;
                if (grace == 0) {
                    for (auto *seg = measure->first(SegmentType::CHORD_REST); seg; seg = seg->next(SegmentType::CHORD_REST))
                        if (auto *cr = to_chord_rest(seg->element(0)); cr && cr->is_chord()) notes.push_back(cr);
                } else {
                    auto *main = to_chord(measure->first(SegmentType::CHORD_REST)->element(0));
                    const auto graces = grace == -1 ? main->grace_notes_before() : main->grace_notes_after();
                    for (auto *cr : graces) notes.push_back(cr);
                }
                ASSERT_EQ(notes.size(), 4u);
                auto *first = notes[0]->authored_beam();
                auto *second = notes[2]->authored_beam();
                ASSERT_NE(first, nullptr);
                ASSERT_NE(second, nullptr);
                ASSERT_NE(first, second);
                const auto first_members = loia::Vec<ChordRest *>::of(notes[0], notes[1]);
                const auto second_members = loia::Vec<ChordRest *>::of(notes[2], notes[3]);
                const auto check = [&] {
                    EXPECT_EQ(first->source_elements(), first_members);
                    EXPECT_EQ(second->source_elements(), second_members);
                };
                check();
                EXPECT_EQ(layout_count(master), 0u);
                if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                check();
                const auto layouts = layout_count(master);
                ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                    engrave::SetProperty{engrave::from_engine(second->eid()), "StemDirection", engrave::Enum{"down"}})}));
                EXPECT_EQ(to_chord(notes[0])->stem_direction(), DirectionV::AUTO);
                EXPECT_EQ(to_chord(notes[1])->stem_direction(), DirectionV::AUTO);
                ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                    engrave::SetProperty{engrave::from_engine(first->eid()), "StemDirection", engrave::Enum{"up"}})}));
                EXPECT_EQ(to_chord(notes[0])->stem_direction(), cross_staff ? DirectionV::AUTO : DirectionV::UP);
                EXPECT_EQ(to_chord(notes[1])->stem_direction(), cross_staff ? DirectionV::AUTO : DirectionV::UP);
                EXPECT_EQ(to_chord(notes[2])->stem_direction(), DirectionV::DOWN);
                EXPECT_EQ(to_chord(notes[3])->stem_direction(), DirectionV::DOWN);
                EXPECT_EQ(layout_count(master), layouts);
                ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                check();
                EXPECT_EQ(to_chord(notes[1])->stem_direction(), cross_staff ? DirectionV::AUTO : DirectionV::UP);
                EXPECT_EQ(to_chord(notes[2])->stem_direction(), DirectionV::DOWN);
            }
        }
    }
}

TEST(Read, S17SourceBeamGroupsMatchRenderedTransitions) {
    using namespace mu::engraving;

    struct Case {
        std::array<std::string, 3> modes;
        std::array<int, 3> groups;
    };

    const std::array<Case, 8> cases{{
        {{{"auto", "mid", "mid"}}, {0, 0, 0}},
        {{{"begin", "end", "mid"}}, {0, 0, 0}},
        {{{"begin", "mid", "end"}}, {0, 0, 0}},
        {{{"end", "mid", "mid"}}, {0, 0, 0}},
        {{{"begin", "begin", "mid"}}, {0, 1, 1}},
        {{{"begin", "no", "mid"}}, {0, 1, 2}},
        {{{"begin", "mid", "begin"}}, {0, 0, 1}},
        {{{"begin", "begin16", "begin32"}}, {0, 0, 0}},
    }};
    for (const auto &spec : cases) {
        for (int grace : {-1, 0, 1}) {
            for (int anchor = 0; anchor < 3; ++anchor) {
                for (bool warm : {false, true}) {
                    SCOPED_TRACE(spec.modes[0] + "/" + spec.modes[1] + "/" + spec.modes[2]);
                    SCOPED_TRACE(grace);
                    SCOPED_TRACE(anchor);
                    SCOPED_TRACE(warm);
                    std::string voice;
                    for (int i = 0; i < 3; ++i) {
                        const int index = grace == 1 ? 2 - i : i;
                        if (index == anchor) voice += "<Beam><eid>F_F</eid></Beam>";
                        voice += "<Chord>";
                        if (grace != 0) voice += grace == -1 ? "<appoggiatura/>" : "<grace8after/>";
                        voice += "<durationType>eighth</durationType><BeamMode>" + spec.modes[index] +
                                 "</BeamMode><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>";
                    }
                    if (grace != 0)
                        voice += "<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>";
                    auto opened = g_engine->open(as_bytes(s17_beam_fixture(voice)));
                    ASSERT_TRUE(opened);
                    auto &document = **opened;
                    auto &master = master_of(document);
                    auto *measure = master.first_measure();
                    std::vector<ChordRest *> notes;
                    if (grace == 0) {
                        for (auto *seg = measure->first(SegmentType::CHORD_REST); seg; seg = seg->next(SegmentType::CHORD_REST))
                            if (auto *cr = to_chord_rest(seg->element(0)); cr && cr->is_chord()) notes.push_back(cr);
                    } else {
                        auto *main = to_chord(measure->first(SegmentType::CHORD_REST)->element(0));
                        const auto grace_notes = grace == -1 ? main->grace_notes_before() : main->grace_notes_after();
                        for (auto *cr : grace_notes) notes.push_back(cr);
                    }
                    ASSERT_EQ(notes.size(), 3u);
                    loia::Vec<ChordRest *> expected;
                    for (int i = 0; i < 3; ++i)
                        if (spec.groups[i] == spec.groups[anchor]) expected.push_back(notes[i]);
                    auto *beam = notes[anchor]->authored_beam();
                    ASSERT_NE(beam, nullptr);
                    EXPECT_EQ(beam->source_elements(), expected);
                    EXPECT_EQ(layout_count(master), 0u);
                    if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                    const auto layouts = layout_count(master);
                    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                        engrave::SetProperty{engrave::from_engine(beam->eid()), "StemDirection", engrave::Enum{"down"}})}));
                    for (int i = 0; i < 3; ++i)
                        EXPECT_EQ(to_chord(notes[i])->stem_direction(),
                                  spec.groups[i] == spec.groups[anchor] ? DirectionV::DOWN : DirectionV::AUTO);
                    EXPECT_EQ(layout_count(master), layouts);
                    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                    EXPECT_EQ(beam->source_elements(), expected);
                    if (expected.size() > 1) {
                        ASSERT_NE(notes[anchor]->beam(), nullptr);
                        EXPECT_EQ(notes[anchor]->beam()->rendered_elements(), expected);
                    } else {
                        EXPECT_EQ(notes[anchor]->beam(), nullptr);
                    }
                }
            }
        }
    }
}

TEST(Read, S17MiddleBeamAnchorIncludesPrecedingCrossStaffChord) {
    using namespace mu::engraving;
    for (bool warm : {false, true}) {
        auto opened = g_engine->open(as_bytes(s17_beam_fixture(R"(
<Chord><durationType>eighth</durationType><staffMove>1</staffMove><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Beam><eid>F_F</eid></Beam><Chord><durationType>eighth</durationType><BeamMode>mid</BeamMode><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><BeamMode>mid</BeamMode><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>)")));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *segment = master.first_measure()->first(SegmentType::CHORD_REST);
        auto *first = to_chord(segment->element(0));
        auto *second = to_chord(segment->next(SegmentType::CHORD_REST)->element(0));
        auto *third = to_chord(second->segment()->next(SegmentType::CHORD_REST)->element(0));
        auto *beam = second->authored_beam();
        ASSERT_NE(beam, nullptr);
        const auto expected = loia::Vec<ChordRest *>::of(first, second, third);
        EXPECT_EQ(beam->source_elements(), expected);
        EXPECT_FALSE(first->has_layout_data());
        if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        const auto layouts = layout_count(master);
        const auto id = engrave::from_engine(beam->eid());
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{id, "crossStaffMove", int64_t{-1}},
                                                              engrave::SetProperty{id, "StemDirection", engrave::Enum{"down"}})}));
        EXPECT_EQ(beam->cross_staff_move(), -1);
        EXPECT_EQ(beam->direction(), DirectionV::AUTO);
        for (auto *chord : {first, second, third}) EXPECT_EQ(chord->stem_direction(), DirectionV::AUTO);
        EXPECT_EQ(layout_count(master), layouts);
        ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        ASSERT_NE(first->beam(), nullptr);
        EXPECT_EQ(first->beam()->rendered_elements(), expected);
        EXPECT_EQ(beam->source_elements(), expected);
    }
}

TEST(Read, S17EndRestAnchorIncludesFollowingMidChords) {
    using namespace mu::engraving;
    for (const std::string duration : {"quarter", "eighth"}) {
        for (bool warm : {false, true}) {
            SCOPED_TRACE(duration);
            SCOPED_TRACE(warm);
            auto opened = g_engine->open(as_bytes(s17_beam_fixture("<Beam><eid>F_F</eid></Beam><Rest><durationType>" + duration +
                                                                   R"(</durationType><BeamMode>end</BeamMode></Rest>
<Chord><durationType>eighth</durationType><BeamMode>mid</BeamMode><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><BeamMode>mid</BeamMode><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>)")));
            ASSERT_TRUE(opened);
            auto &document = **opened;
            auto &master = master_of(document);
            auto *rest = to_rest(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
            auto *first = to_chord(rest->segment()->next(SegmentType::CHORD_REST)->element(0));
            auto *second = to_chord(first->segment()->next(SegmentType::CHORD_REST)->element(0));
            auto *beam = rest->authored_beam();
            ASSERT_NE(beam, nullptr);
            const auto expected = loia::Vec<ChordRest *>::of(rest, first, second);
            EXPECT_EQ(beam->source_elements(), expected);
            EXPECT_FALSE(rest->has_layout_data());
            if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
            const auto layouts = layout_count(master);
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                engrave::SetProperty{engrave::from_engine(beam->eid()), "StemDirection", engrave::Enum{"down"}})}));
            EXPECT_EQ(beam->direction(), DirectionV::DOWN);
            EXPECT_EQ(first->stem_direction(), DirectionV::DOWN);
            EXPECT_EQ(second->stem_direction(), DirectionV::DOWN);
            EXPECT_EQ(layout_count(master), layouts);
            ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
            ASSERT_NE(rest->beam(), nullptr);
            EXPECT_EQ(rest->beam()->rendered_elements(), expected);
            EXPECT_EQ(beam->source_elements(), expected);
        }
    }
}

TEST(Read, S16SemanticArticulationsDistinguishTextTappingAndSymbols) {
    const std::array<std::pair<std::string_view, std::string_view>, 5> cases{{
        {"<Articulation><subtype>Slap</subtype></Articulation>", "Slap"},
        {"<Articulation><subtype>Pop</subtype></Articulation>", "Pop"},
        {"<Tapping><hand>left</hand></Tapping>", "tapping:left"},
        {"<Tapping><hand>right</hand></Tapping>", "tapping:right"},
        {"<Articulation><subtype>articStaccatoBelow</subtype></Articulation>", "articStaccatoAbove"},
    }};
    for (const auto &[element, expected] : cases) {
        SCOPED_TRACE(expected);
        auto xml = legacy_segment_fixture("");
        xml.insert(xml.find("</Chord>"), element);
        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        const auto before = layout_count(master);
        const auto dump = music::semantic_dump(&master);
        EXPECT_EQ(layout_count(master), before);
        const auto &articulations = music::json_at(music::json_at(dump, "events")[0][0][0], "articulations");
        ASSERT_EQ(articulations.size(), 1u);
        EXPECT_EQ(music::json_as<loia::String>(articulations[0]), loia::StrView(expected.data(), expected.size()));
        ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        EXPECT_TRUE(music::json_equal(dump, music::semantic_dump(&master)));
    }
}

TEST(Read, NativeBeamDirectionRespectsCrossMeasureBoundaries) {
    using namespace mu::engraving;
    for (const std::string boundary : {"", "line", "page", "section", "frame", "other-beam", "end-mode"}) {
        for (bool warm : {false, true}) {
            SCOPED_TRACE(boundary);
            SCOPED_TRACE(warm);
            std::string xml = R"(<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff><StaffType group="pitched"/></Staff><Instrument id="piano"><Channel/></Instrument></Part>
<Staff id="1"><Measure len="1/8"><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Beam><eid>F_F</eid></Beam><Chord><durationType>eighth</durationType>)";
            if (boundary == "end-mode") xml += "<BeamMode>end</BeamMode>";
            xml += "<Note><pitch>60</pitch><tpc>14</tpc></Note></Chord></voice>";
            if (boundary == "line" || boundary == "page" || boundary == "section")
                xml += "<LayoutBreak><subtype>" + boundary + "</subtype></LayoutBreak>";
            xml += "</Measure>";
            if (boundary == "frame") xml += "<VBox><height>4</height></VBox>";
            xml += "<Measure len=\"1/8\"><voice>";
            if (boundary == "other-beam") xml += "<Beam><eid>G_G</eid></Beam>";
            xml += "<Chord><durationType>eighth</durationType><BeamMode>mid</BeamMode>"
                   "<Note><pitch>62</pitch><tpc>16</tpc></Note></Chord></voice></Measure></Staff></Score></museScore>";
            auto opened = g_engine->open(as_bytes(xml));
            ASSERT_TRUE(opened);
            auto &document = **opened;
            auto &master = master_of(document);
            auto *first = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
            auto *second = to_chord(master.last_measure()->first(SegmentType::CHORD_REST)->element(0));
            ASSERT_NE(first->authored_beam(), nullptr);
            if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
            const auto layouts = layout_count(master);
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                engrave::SetProperty{engrave::from_engine(first->authored_beam()->eid()), "StemDirection", engrave::Enum{"down"}})}));
            EXPECT_EQ(first->stem_direction(), DirectionV::DOWN);
            EXPECT_EQ(second->stem_direction(), boundary.empty() ? DirectionV::DOWN : DirectionV::AUTO);
            EXPECT_EQ(layout_count(master), layouts);
        }
    }
}

TEST(Read, NativeGraceBeamDirectionFollowsSourceGraceList) {
    using namespace mu::engraving;
    for (bool warm : {false, true}) {
        auto xml = legacy_segment_fixture("");
        xml.insert(xml.find("<Chord>"), R"(<Beam><eid>F_F</eid></Beam>
<Chord><acciaccatura/><durationType>eighth</durationType><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord>
<Chord><acciaccatura/><durationType>eighth</durationType><Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>)");
        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *main = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
        ASSERT_EQ(main->grace_notes().size(), 2u);
        auto *beam = main->grace_notes().front()->authored_beam();
        ASSERT_NE(beam, nullptr);
        if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        const auto layouts = layout_count(master);
        ASSERT_TRUE(document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(beam->eid()), "StemDirection", engrave::Enum{"down"}})}));
        for (const auto *grace : main->grace_notes()) EXPECT_EQ(grace->stem_direction(), DirectionV::DOWN);
        EXPECT_EQ(main->stem_direction(), DirectionV::AUTO);
        EXPECT_EQ(layout_count(master), layouts);
    }
}

TEST(Read, S14DormantBeamDirectionUsesAuthoredMembers) {
    using namespace mu::engraving;
    for (bool warm : {false, true}) {
        auto xml = legacy_segment_fixture("");
        for (size_t at; (at = xml.find("<durationType>half</durationType>")) != std::string::npos;)
            xml.replace(at, 33, "<durationType>eighth</durationType>");
        xml.insert(xml.find("<Chord>"), "<Beam><eid>F_F</eid></Beam>");
        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *first = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
        auto *second = to_chord(first->segment()->next(SegmentType::CHORD_REST)->element(0));
        auto *beam = first->authored_beam();
        ASSERT_NE(beam, nullptr);
        ASSERT_TRUE(document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(second->eid()), "BeamMode", engrave::Enum{"no"}})}));
        if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        const auto layouts = layout_count(master);
        ASSERT_TRUE(document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(beam->eid()), "StemDirection", engrave::Enum{"down"}})}));
        EXPECT_EQ(beam->direction(), DirectionV::DOWN);
        EXPECT_EQ(first->stem_direction(), DirectionV::DOWN);
        EXPECT_EQ(second->stem_direction(), DirectionV::AUTO);
        EXPECT_EQ(layout_count(master), layouts);
    }
}

TEST(Read, S14MovedBeamRenderingPreservesSourceTrackAndRevision) {
    using namespace mu::engraving;
    auto xml = legacy_segment_fixture("");
    xml.insert(xml.find("</Part>"), "<Staff><StaffType group=\"pitched\"/></Staff>");
    xml.insert(xml.find("<SpannerMap>"),
               "<Staff id=\"2\"><Measure><voice><Rest><durationType>whole</durationType></Rest></voice></Measure></Staff>");
    for (size_t at; (at = xml.find("<durationType>half</durationType>")) != std::string::npos;)
        xml.replace(at, 33, "<durationType>eighth</durationType><staffMove>1</staffMove>");
    xml.insert(xml.find("<Chord>"), "<Beam><eid>F_F</eid></Beam>");
    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    auto *beam = chord->authored_beam();
    ASSERT_NE(beam, nullptr);
    const auto id = engrave::from_engine(beam->eid());
    const auto revision = document.revision();
    for (int pass = 0; pass != 3; ++pass) {
        const auto track = document.get(id, loia::Vec<loia::String>::of("TRACK"));
        ASSERT_TRUE(track);
        EXPECT_EQ(loia::get<int64_t>(track->front().value), 0);
        const auto found = document.query({.types = loia::Vec<loia::String>::of("Beam"), .staves = loia::Vec<loia::i32>::of(0)});
        ASSERT_TRUE(found);
        ASSERT_EQ(found->elements.size(), 1u);
        EXPECT_EQ(found->elements.front().id, id);
        EXPECT_EQ(found->elements.front().staff, 0);
        EXPECT_EQ(document.revision(), revision);
        ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        EXPECT_EQ(beam->v_staff_idx(), 1u);
        if (pass == 1) engrave::DocumentAccess::impl(document).discard_layout_output(master);
    }
}

TEST(Read, S14EndBarlinePreservesRepeatOnlyAtAuthoredBoundaries) {
    using namespace mu::engraving;
    for (const std::string boundary : {"", "line", "page", "section", "frame", "removed-line"}) {
        for (bool warm : {false, true}) {
            SCOPED_TRACE(boundary);
            SCOPED_TRACE(warm);
            auto xml = legacy_segment_fixture("");
            const std::string subtype = boundary == "removed-line" ? "line" : boundary;
            std::string measure_end = "</voice>";
            if (!boundary.empty() && boundary != "frame") measure_end += "<LayoutBreak><subtype>" + subtype + "</subtype></LayoutBreak>";
            measure_end += "</Measure>";
            if (boundary == "frame") measure_end += "<VBox><height>4</height></VBox>";
            measure_end += "<Measure><startRepeat/><voice><Rest><durationType>whole</durationType></Rest></voice></Measure></Staff>";
            xml.insert(xml.find("</voice>"), "<BarLine><subtype>double</subtype></BarLine>");
            const std::string ending = "</voice></Measure></Staff>";
            xml.replace(xml.find(ending), ending.size(), measure_end);
            auto opened = g_engine->open(as_bytes(xml));
            ASSERT_TRUE(opened);
            auto &document = **opened;
            auto &master = master_of(document);
            auto *measure = master.first_measure();
            ASSERT_TRUE(measure->next_measure()->repeat_start());
            auto *bar = measure->end_bar_line();
            ASSERT_NE(bar, nullptr);
            ASSERT_EQ(bar->bar_line_type(), BarLineType::DOUBLE);
            if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
            if (boundary == "removed-line") {
                const auto breaks = document.query({.types = loia::Vec<loia::String>::of("LayoutBreak")});
                ASSERT_TRUE(breaks);
                ASSERT_EQ(breaks->elements.size(), 1u);
                ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::Remove{breaks->elements.front().id})}));
            }
            const auto layouts = layout_count(master);
            const auto changed = document.edit(
                {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(bar->eid()), "BARLINE_TYPE", engrave::Enum{"end"}})});
            ASSERT_TRUE(changed) << changed.error().message.c_str();
            EXPECT_EQ(measure->next_measure()->repeat_start(), !boundary.empty() && boundary != "removed-line");
            EXPECT_EQ(layout_count(master), layouts);
        }
    }
}

TEST(Read, LayoutBreakSubtypeEditsControlFollowingRepeatWithoutLayout) {
    using namespace mu::engraving;
    for (const std::string target : {"nobreak", "line", "page", "section"}) {
        for (bool warm : {false, true}) {
            SCOPED_TRACE(target);
            SCOPED_TRACE(warm);
            auto xml = legacy_segment_fixture("");
            xml.insert(xml.find("</voice>"), "<BarLine><subtype>double</subtype></BarLine>");
            const std::string ending = "</voice></Measure></Staff>";
            const std::string initial = target == "nobreak" ? "line" : "nobreak";
            xml.replace(xml.find(ending), ending.size(),
                        "</voice><LayoutBreak><subtype>" + initial +
                            "</subtype></LayoutBreak></Measure><Measure><startRepeat/><voice><Rest>"
                            "<durationType>whole</durationType></Rest></voice></Measure></Staff>");
            auto opened = g_engine->open(as_bytes(xml));
            ASSERT_TRUE(opened);
            auto &document = **opened;
            auto &master = master_of(document);
            auto *measure = master.first_measure();
            const auto breaks = document.query({.types = loia::Vec<loia::String>::of("LayoutBreak")});
            ASSERT_TRUE(breaks);
            ASSERT_EQ(breaks->elements.size(), 1u);
            if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
            const auto layouts = layout_count(master);
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                engrave::SetProperty{breaks->elements.front().id, "LAYOUT_BREAK", engrave::Enum{loia::String(target)}})}));
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                engrave::SetProperty{engrave::from_engine(measure->end_bar_line()->eid()), "BARLINE_TYPE", engrave::Enum{"end"}})}));
            EXPECT_EQ(measure->next_measure()->repeat_start(), target != "nobreak");
            EXPECT_EQ(layout_count(master), layouts);
            const auto saved = document.export_score({.format = engrave::Format::MSCX});
            ASSERT_TRUE(saved);
            auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
            ASSERT_TRUE(reopened);
            auto *restored = master_of(**reopened).first_measure();
            EXPECT_EQ(restored->line_break(), target == "line");
            EXPECT_EQ(restored->page_break(), target == "page");
            EXPECT_EQ(restored->section_break(), target == "section");
            EXPECT_EQ(restored->no_break(), target == "nobreak");
            EXPECT_EQ(restored->next_measure()->repeat_start(), target != "nobreak");
        }
    }
}

TEST(Read, StartRepeatBarlineEditsUseAuthoredBoundaries) {
    using namespace mu::engraving;
    for (const std::string boundary : {"first", "line", "page", "section", "frame", "wrapped"}) {
        for (const std::string type : {"end", "normal", "end-repeat"}) {
            for (bool warm : {false, true}) {
                SCOPED_TRACE(boundary + ":" + type);
                SCOPED_TRACE(warm);
                auto xml = legacy_segment_fixture("");
                const std::string ending = "</voice></Measure></Staff>";
                if (boundary != "first") {
                    xml.insert(xml.find("</voice>"), "<BarLine><subtype>double</subtype></BarLine>");
                    std::string tail = "</voice>";
                    if (boundary == "line" || boundary == "page" || boundary == "section")
                        tail += "<LayoutBreak><subtype>" + boundary + "</subtype></LayoutBreak>";
                    tail += "</Measure>";
                    if (boundary == "frame") tail += "<VBox><height>4</height></VBox>";
                    tail += "<Measure><voice><Rest><durationType>whole</durationType></Rest></voice></Measure></Staff>";
                    xml.replace(xml.find(ending), ending.size(), tail);
                }
                const auto voice = boundary == "first" ? xml.find("<voice>") : xml.rfind("<voice>");
                xml.insert(voice + 7, "<BarLine><subtype>start-repeat</subtype></BarLine>");
                xml.insert(voice, "<startRepeat/>");
                if (boundary == "wrapped") {
                    xml.insert(xml.find("<Style>") + 7,
                               "<pageWidth>4</pageWidth><pagePrintableWidth>2</pagePrintableWidth><minMeasureWidth>16</minMeasureWidth>");
                }
                auto opened = g_engine->open(as_bytes(xml));
                ASSERT_TRUE(opened);
                auto &document = **opened;
                auto &master = master_of(document);
                auto *measure = boundary == "first" ? master.first_measure() : master.first_measure()->next_measure();
                auto *bar = to_bar_line(measure->first(SegmentType::START_REPEAT_BAR_LINE)->element(0));
                ASSERT_NE(bar, nullptr);
                const auto bar_id = engrave::from_engine(bar->eid());
                if (warm) {
                    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
                    if (boundary == "wrapped") EXPECT_NE(measure->system(), measure->prev_measure()->system());
                }
                const auto layouts = layout_count(master);
                ASSERT_TRUE(document.edit(
                    {loia::Vec<engrave::Op>::of(engrave::SetProperty{bar_id, "BARLINE_TYPE", engrave::Enum{loia::String(type)}})}));
                EXPECT_EQ(measure->repeat_start(), type == "end-repeat" && boundary != "wrapped");
                if (auto *prev = measure->prev_measure()) {
                    EXPECT_EQ(prev->repeat_end(), boundary == "wrapped" && type == "end-repeat");
                    if (boundary != "wrapped") EXPECT_EQ(prev->end_bar_line()->bar_line_type(), BarLineType::DOUBLE);
                }
                EXPECT_EQ(layout_count(master), layouts);
                const auto saved = document.export_score({.format = engrave::Format::MSCX});
                ASSERT_TRUE(saved);
                auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
                ASSERT_TRUE(reopened);
                auto *restored = master_of(**reopened).first_measure();
                if (boundary != "first") restored = restored->next_measure();
                EXPECT_EQ(restored->repeat_start(), type == "end-repeat" && boundary != "wrapped");
                if (auto *prev = restored->prev_measure()) EXPECT_EQ(prev->repeat_end(), boundary == "wrapped" && type == "end-repeat");
            }
        }
    }
}

TEST(Read, S14BeamCrossStaffValidationUsesCurrentSourceMoves) {
    using namespace mu::engraving;
    auto xml = legacy_segment_fixture("");
    xml.insert(xml.find("</Part>"), "<Staff><StaffType group=\"pitched\"/></Staff>");
    xml.insert(xml.find("<SpannerMap>"),
               "<Staff id=\"2\"><Measure><voice><Rest><durationType>whole</durationType></Rest></voice></Measure></Staff>");
    for (size_t at; (at = xml.find("<durationType>half</durationType>")) != std::string::npos;)
        xml.replace(at, 33, "<durationType>eighth</durationType>");
    xml.insert(xml.find("<Chord>"), "<Beam><eid>F_F</eid></Beam>");
    for (bool warm : {false, true}) {
        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *first = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
        auto *second = to_chord(first->segment()->next(SegmentType::CHORD_REST)->element(0));
        auto *beam = first->authored_beam();
        ASSERT_NE(beam, nullptr);
        ASSERT_TRUE(document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(second->eid()), "staffMove", int64_t{1}})}));
        if (warm) ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        const auto layouts = layout_count(master);
        const auto id = engrave::from_engine(beam->eid());
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{id, "crossStaffMove", int64_t{-1}},
                                                              engrave::SetProperty{id, "StemDirection", engrave::Enum{"down"}})}));
        EXPECT_EQ(beam->cross_staff_move(), -1);
        EXPECT_EQ(beam->direction(), DirectionV::AUTO);
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
            engrave::SetProperty{engrave::from_engine(second->eid()), "staffMove", int64_t{0}},
            engrave::SetProperty{id, "crossStaffMove", int64_t{0}}, engrave::SetProperty{id, "StemDirection", engrave::Enum{"down"}})}));
        EXPECT_EQ(beam->cross_staff_move(), 0);
        EXPECT_EQ(beam->direction(), DirectionV::DOWN);
        EXPECT_EQ(first->stem_direction(), DirectionV::DOWN);
        EXPECT_EQ(second->stem_direction(), DirectionV::DOWN);
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{id, "crossStaffMove", int64_t{-1}})}));
        EXPECT_EQ(beam->cross_staff_move(), 0);
        EXPECT_EQ(layout_count(master), layouts);
    }
}

TEST(Read, AuthoredBeamPositionSurvivesRegroupingAndFullLayout) {
    using namespace mu::engraving;
    auto xml = legacy_segment_fixture("");
    for (size_t at; (at = xml.find("<durationType>half</durationType>")) != std::string::npos;)
        xml.replace(at, 33, "<durationType>eighth</durationType>");
    xml.insert(xml.find("<Chord>"), "<Beam><eid>F_F</eid><Fragment><y1>1.25</y1><y2>2.5</y2></Fragment></Beam>");
    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *first = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    auto *second = to_chord(first->segment()->next(SegmentType::CHORD_REST)->element(0));
    auto *authored = first->authored_beam();
    ASSERT_NE(authored, nullptr);
    ASSERT_TRUE(document.page_count());
    ASSERT_TRUE(document.edit(
        {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(second->eid()), "BeamMode", engrave::Enum{"no"}})}));
    ASSERT_TRUE(document.page_count());
    EXPECT_EQ(first->beam(), nullptr);
    ASSERT_TRUE(document.edit(
        {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(second->eid()), "BeamMode", engrave::Enum{"auto"}})}));
    const auto range = document.render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(range);
    EXPECT_EQ(first->beam(), authored);
    ASSERT_FALSE(authored->beam_fragments().empty());
    EXPECT_DOUBLE_EQ(authored->beam_fragments().front()->py1[0] / authored->spatium(), 1.25);
    EXPECT_DOUBLE_EQ(authored->beam_fragments().front()->py2[0] / authored->spatium(), 2.5);
    master.do_layout();
    const auto full = document.render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(full);
    EXPECT_EQ(range->pages, full->pages);
    EXPECT_EQ(first->beam(), authored);
    EXPECT_TRUE(engrave::resolve(master, engrave::from_engine(authored->eid())));
    ASSERT_TRUE(document.edit(
        {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(authored->eid()), "BEAM_POS", engrave::Point{5.25, 6.75}},
                                    engrave::SetProperty{engrave::from_engine(authored->eid()), "noSlope", true})}));
    ASSERT_TRUE(document.page_count());
    EXPECT_DOUBLE_EQ(authored->beam_fragments().front()->py1[0] / authored->spatium(), 6.0);
    EXPECT_DOUBLE_EQ(authored->beam_fragments().front()->py2[0] / authored->spatium(), 6.0);
    ASSERT_TRUE(document.edit(
        {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(first->eid()), "color", engrave::Color{20, 40, 60}},
                                    engrave::SetProperty{engrave::from_engine(authored->eid()), "StemDirection", engrave::Enum{"down"}})}));
    EXPECT_EQ(first->stem_direction(), DirectionV::DOWN);
    EXPECT_EQ(second->stem_direction(), DirectionV::DOWN);
    ASSERT_TRUE(document.edit(
        {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(second->eid()), "BeamMode", engrave::Enum{"no"}})}));
    ASSERT_TRUE(document.page_count());
    EXPECT_EQ(second->stem_direction(), DirectionV::DOWN);
    const auto saved = document.export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(saved);
    auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
    ASSERT_TRUE(reopened);
    const auto restored = engrave::resolve(master_of(**reopened), engrave::from_engine(second->eid()));
    ASSERT_TRUE(restored);
    EXPECT_EQ(to_chord(restored->object)->stem_direction(), DirectionV::DOWN);
}

TEST(Read, IndividualTabStemSuppressionOnlyDetachesRenderedBeams) {
    using namespace mu::engraving;
    for (bool authored : {false, true}) {
        auto xml = legacy_segment_fixture("");
        xml.replace(xml.find("<StaffType group=\"pitched\"/>"), 28,
                    "<StaffType group=\"tablature\"><lines>6</lines><stemless>0</stemless><stemsThrough>1</stemsThrough></StaffType>");
        xml.insert(xml.find("<Channel>"), "<StringData><frets>24</frets><string>40</string><string>45</string>"
                                          "<string>50</string><string>55</string><string>59</string><string>64</string></StringData>");
        for (size_t at; (at = xml.find("<durationType>half</durationType>")) != std::string::npos;)
            xml.replace(at, 33, "<durationType>eighth</durationType>");
        if (authored) xml.insert(xml.find("<Chord>"), "<Beam><eid>F_F</eid><Fragment><y1>1.25</y1><y2>2.5</y2></Fragment></Beam>");
        xml.insert(xml.find("<durationType>"), "<noStem>1</noStem>");
        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *first = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
        const auto cold = document.export_score({.format = engrave::Format::MSCX});
        ASSERT_TRUE(cold);
        ASSERT_TRUE(document.page_count());
        EXPECT_EQ(first->beam(), nullptr);
        const auto warm = document.export_score({.format = engrave::Format::MSCX});
        ASSERT_TRUE(warm);
        EXPECT_EQ(*cold, *warm);
        if (authored) EXPECT_TRUE(engrave::resolve(master, engrave::from_engine(first->authored_beam()->eid())));
        ASSERT_TRUE(document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(first->eid()), "color", engrave::Color{20, 40, 60}})}));
        ASSERT_TRUE(document.page_count());
        master.layout_data_store()->clear();
        ASSERT_TRUE(document.page_count());
        EXPECT_EQ(first->beam(), nullptr);
    }
}

TEST(Read, AutomaticBeamsStayOutsideSourceAndHandlesAcrossRegrouping) {
    using namespace mu::engraving;
    auto xml = legacy_segment_fixture("");
    for (size_t at; (at = xml.find("<durationType>half</durationType>")) != std::string::npos;)
        xml.replace(at, 33, "<durationType>eighth</durationType>");
    xml.replace(xml.find("<durationType>eighth</durationType>"), 35, "<durationType>16th</durationType>");
    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *first = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    auto *second = to_chord(first->segment()->next(SegmentType::CHORD_REST)->element(0));
    const auto cold = document.export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(cold);
    const auto cold_beams = document.query({.types = loia::Vec<loia::String>::of("Beam")});
    ASSERT_TRUE(cold_beams);
    EXPECT_TRUE(cold_beams->elements.empty());
    ASSERT_TRUE(document.page_count());
    ASSERT_NE(first->beam(), nullptr);
    EXPECT_EQ(first->beam(), second->beam());
    ASSERT_NE(first->beamlet(), nullptr);
    EXPECT_EQ(first->authored_beam(), nullptr);
    EXPECT_EQ(second->authored_beam(), nullptr);
    EXPECT_FALSE(source_object(*first->beam()));
    EXPECT_FALSE(engrave::takes_id(*first->beam()));
    EXPECT_FALSE(engrave::address_of(*first->beam()));
    engrave::assign_missing_ids(master);
    EXPECT_FALSE(engrave::resolve(master, engrave::from_engine(first->beam()->eid())));
    EXPECT_FALSE(
        document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(first->beam()->eid()), "growLeft", 0.5})}));
    const auto warm_beams = document.query({.types = loia::Vec<loia::String>::of("Beam")});
    ASSERT_TRUE(warm_beams);
    EXPECT_TRUE(warm_beams->elements.empty());
    const auto warm = document.export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(warm);
    EXPECT_EQ(*cold, *warm);
    master.layout_data_store()->clear();
    EXPECT_EQ(first->beamlet(), nullptr);
    EXPECT_EQ(first->beam(), nullptr);
    ASSERT_TRUE(document.page_count());
    ASSERT_NE(first->beamlet(), nullptr);
    const auto edited = document.edit(
        {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::from_engine(second->eid()), "BeamMode", engrave::Enum{"no"}})});
    ASSERT_TRUE(edited) << edited.error().message.c_str();
    EXPECT_EQ(first->beam(), nullptr);
    master.do_layout_range(Fraction(0, 1), Fraction(1, 1));
    EXPECT_EQ(first->beam(), nullptr);
    EXPECT_EQ(second->beam(), nullptr);
    const auto range = document.render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(range);
    master.do_layout();
    const auto full = document.render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(full);
    EXPECT_EQ(range->pages, full->pages);
    master.layout_data_store()->clear();
    EXPECT_EQ(first->beamlet(), nullptr);
    EXPECT_EQ(first->beam(), nullptr);
}

TEST(Read, BeamManualLegacyOrdinalsAndDirectionsSurviveLayout) {
    using namespace mu::engraving;
    for (const std::string version : {"4.60", "5.00"}) {
        auto input = read_text(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/layout_elements.mscx"));
        const auto score_version = input.find("version=\"", input.find("<museScore"));
        input.replace(score_version + 9, 4, version);
        input.insert(input.find("<Beam>") + 6, R"(<Fragment><y1>1.25</y1><y2>2.5</y2></Fragment>
<Fragment no="2"><y1>3.75</y1><y2>4.5</y2></Fragment>
<Fragment no="0" direction="1"><y1>-1.25</y1><y2>-2.5</y2></Fragment>)");
        auto document = g_engine->open(as_bytes(input));
        ASSERT_TRUE(document) << document.error().message.c_str();
        const auto find = [](Score &score) {
            Beam *result = nullptr;
            score.scan_elements([&](EngravingItem *item) {
                if (!item->is_note()) return;
                auto *beam = to_note(item)->chord()->beam();
                if (beam && beam->authored_overrides.find({AuthoredChildRole::BEAM_FRAGMENT, 2, 0}, Pid::BEAM_POS)) result = beam;
            });
            return result;
        };
        auto *beam = find(master_of(**document));
        ASSERT_NE(beam, nullptr);
        EXPECT_TRUE(beam->beam_fragments().empty());
        EXPECT_TRUE(beam->beam_segments().empty());
        EXPECT_DOUBLE_EQ(beam->beam_pos().first, 3.75);
        EXPECT_DOUBLE_EQ(beam->beam_pos().second, 4.5);
        const auto beam_id = engrave::from_engine(beam->eid());
        const auto source = beam->authored_overrides.entries;
        const auto bytes = legacy_override_write(beam);
        EXPECT_NE(bytes.find("no=\"2\""), std::string::npos);
        EXPECT_NE(bytes.find("direction=\"1\""), std::string::npos);
        ASSERT_TRUE((*document)->page_count());
        beam = find(master_of(**document));
        ASSERT_NE(beam, nullptr);
        EXPECT_EQ(legacy_override_write(beam), bytes);
        ASSERT_FALSE(beam->beam_fragments().empty());
        EXPECT_DOUBLE_EQ(beam->beam_fragments().front()->py1[0] / beam->spatium(), 1.25);
        EXPECT_DOUBLE_EQ(beam->beam_fragments().front()->py2[0] / beam->spatium(), 2.5);
        ASSERT_EQ(beam->authored_overrides.entries.size(), source.size());
        for (size_t i = 0; i < source.size(); ++i) EXPECT_EQ(beam->authored_overrides.entries[i].value, source[i].value);
        for (auto *fragment : beam->beam_fragments()) {
            fragment->py1[0] = 99;
            fragment->py2[0] = -99;
        }
        EXPECT_EQ(legacy_override_write(beam), bytes);
        auto saved = (*document)->export_score({.format = engrave::Format::MSCX, .native_version = "5.00"});
        ASSERT_TRUE(saved) << saved.error().message.c_str();
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        ASSERT_TRUE(reopened) << reopened.error().message.c_str();
        auto *restored = find(master_of(**reopened));
        ASSERT_NE(restored, nullptr);
        EXPECT_EQ(legacy_override_write(restored), bytes);
        std::unique_ptr<Beam> copy(restored->clone());
        EXPECT_EQ(copy->authored_overrides.entries.size(), source.size());
        const auto edited = (*document)->edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{beam_id, "BEAM_POS", engrave::Point{5.25, 6.75}},
                                        engrave::SetProperty{beam_id, "noSlope", true}, engrave::SetProperty{beam_id, "growLeft", 0.5})});
        ASSERT_TRUE(edited) << edited.error().message.c_str();
        EXPECT_DOUBLE_EQ(beam->beam_pos().first, 6.0);
        EXPECT_DOUBLE_EQ(beam->beam_pos().second, 6.0);
        EXPECT_DOUBLE_EQ(beam->grow_left(), 0.5);
        const auto same =
            (*document)->edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{beam_id, "BEAM_POS", engrave::Point{6.0, 6.0}})});
        ASSERT_TRUE(same);
        EXPECT_EQ(same->revision, edited->revision);
        const auto authored = beam->elements();
        master_of(**document).layout_data_store()->clear();
        EXPECT_TRUE(beam->beam_fragments().empty());
        EXPECT_TRUE(beam->beam_segments().empty());
        ASSERT_TRUE((*document)->page_count());
        EXPECT_EQ(beam->elements(), authored);
        EXPECT_TRUE(engrave::resolve(master_of(**document), beam_id));
    }
}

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
        const auto *group = chord->note_parentheses().front();
        ASSERT_EQ(group->notes().size(), 1u);
        EXPECT_EQ(group->notes().front(), chord->notes().front());
        EXPECT_TRUE(chord->layout_parentheses().empty());
        const auto bytes = legacy_override_write(chord);
        const auto source = chord->authored_overrides.entries;
        std::unique_ptr<mu::engraving::Chord> copy(chord->clone());
        EXPECT_FALSE(copy->has_layout_data());
        EXPECT_TRUE(copy->layout_parentheses().empty());
        EXPECT_EQ(copy->note_parentheses().front()->notes().front(), copy->notes().front());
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
    auto *removed = clone->note_parentheses().front();
    clone->remove_note_parenthesis_info(removed);
    delete removed;
    const auto shifted = legacy_override_write(clone);
    EXPECT_NE(shifted.find("<linkedTo>G_G</linkedTo>"), std::string::npos);
    EXPECT_NE(shifted.find("<linkedTo>H_H</linkedTo>"), std::string::npos);
    EXPECT_EQ(shifted.find("<linkedTo>D_D</linkedTo>"), std::string::npos);
    removed = source->note_parentheses().back();
    source->remove_note_parenthesis_info(removed);
    delete removed;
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
    const_cast<NoteParenthesisInfo *>(clone->note_parentheses().front())->insert_note(clone->find_note(64));
    source->find_note(60)->set_parentheses_mode(ParenthesesMode::NONE);
    ASSERT_EQ(clone->note_parentheses().front()->notes().size(), 2u);
    EXPECT_EQ(clone->note_parentheses().front()->notes().front()->pitch(), 60);
    EXPECT_EQ(clone->note_parentheses().front()->notes().back()->pitch(), 64);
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

namespace {

bool valid_utf8(std::string_view text) { return loia::utf8::is_valid(loia::StrView(text.data(), text.size())); }

std::string replace_once(std::string text, std::string_view from, std::string_view to) {
    const auto pos = text.find(from);
    EXPECT_NE(pos, std::string::npos) << from;
    if (pos != std::string::npos) text.replace(pos, from.size(), to);
    return text;
}

// Transcodes well-formed UTF-8 without the engine's codec.
std::string utf16_from_utf8(std::string_view utf8, bool little_endian, bool bom) {
    std::string out;
    const auto put = [&](char32_t unit) {
        const char low = static_cast<char>(unit & 0xFF);
        const char high = static_cast<char>((unit >> 8) & 0xFF);
        out.push_back(little_endian ? low : high);
        out.push_back(little_endian ? high : low);
    };
    if (bom) put(0xFEFF);
    for (size_t i = 0; i < utf8.size();) {
        const auto lead = static_cast<unsigned char>(utf8[i]);
        const size_t length = lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
        char32_t scalar = length == 1 ? lead : lead & (0x7Fu >> length);
        for (size_t k = 1; k < length; ++k) scalar = (scalar << 6) | (static_cast<unsigned char>(utf8[i + k]) & 0x3Fu);
        i += length;
        if (scalar >= 0x10000) {
            scalar -= 0x10000;
            put(0xD800 + (scalar >> 10));
            put(0xDC00 + (scalar & 0x3FF));
        } else {
            put(scalar);
        }
    }
    return out;
}

std::string staff_text_source(std::string_view markup) {
    auto source = formatted_text_fixture();
    const auto begin = source.find("<text><b>");
    const auto end = source.find("</text>", begin);
    source.replace(begin, end - begin, "<text>" + std::string(markup));
    return source;
}

std::string before_first_chord(std::string_view element) {
    auto source = read_text(write470_fixture());
    source.insert(source.find("<Chord>"), element);
    return source;
}

template <typename T, typename Is, typename To>
std::vector<T *> elements_of(MasterScore &master, Is is, To to) {
    std::vector<T *> found;
    for (auto *object : engrave::document_objects(master)) {
        if ((object->*is)()) found.push_back(to(object));
    }
    return found;
}

std::vector<mu::engraving::Lyrics *> lyrics_of(MasterScore &master) {
    return elements_of<mu::engraving::Lyrics>(master, &mu::engraving::EngravingObject::is_lyrics,
                                              [](auto *object) { return mu::engraving::to_lyrics(object); });
}

// Offset from the chord origin to the centre of the sung syllable `core`, which
// follows `leading`. Verse-number alignment exists to make this independent of the
// decoration around the syllable.
loia::Optional<double> lyric_syllable_centre(std::string_view lyric, const loia::String &leading, const loia::String &core) {
    using namespace mu::engraving;
    auto source = read_text(write470_fixture());
    source.insert(source.find("<Note>"), "<Lyrics><text>" + std::string(lyric) + "</text></Lyrics>");
    auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
    EXPECT_TRUE(opened);
    if (!opened) return loia::nullopt;
    auto &document = **opened;
    auto &master = master_of(document);
    master.style().set(Sid::LYRICS_CENTER_DASHED_SYLLABLES, true);
    master.set_layout_all();
    EXPECT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    const auto lyrics = lyrics_of(master);
    EXPECT_EQ(lyrics.size(), 1u);
    if (lyrics.size() != 1 || !lyrics.front()->has_layout_data() || lyrics.front()->ldata()->blocks.empty()) {
        ADD_FAILURE() << "lyric has no laid out block: " << lyric;
        return loia::nullopt;
    }
    const Lyrics *item = lyrics.front();
    EXPECT_EQ(to_std_string(item->plain_text()), lyric);
    const TextBlock &block = item->ldata()->blocks.front();
    const TextFragment &fragment = block.fragments().front();
    const muse::draw::FontMetrics metrics(fragment.font(item));
    return item->ldata()->pos().x() + item->chord_rest()->x() + fragment.pos.x() + metrics.width(leading) + metrics.width(core) / 2;
}

std::string smf_with_meta(std::initializer_list<std::pair<int, std::string_view>> metas) {
    std::string track;
    for (const auto &[type, text] : metas) {
        track.append("\x00\xFF", 2);
        track.push_back(static_cast<char>(type));
        track.push_back(static_cast<char>(text.size()));
        track.append(text);
    }
    track.append("\x00\x90\x3C\x40", 4);     // C4 on at tick 0
    track.append("\x83\x60\x80\x3C\x40", 5); // off 480 ticks later
    track.append("\x00\xFF\x2F\x00", 4);
    std::string file("MThd\x00\x00\x00\x06\x00\x00\x00\x01\x01\xE0MTrk", 18);
    for (int shift = 24; shift >= 0; shift -= 8) file.push_back(static_cast<char>((track.size() >> shift) & 0xFF));
    return file + track;
}

constexpr int ink_width = 640;
constexpr int ink_height = 360;
using Ink = std::vector<unsigned char>;

// The alpha plane of what `draw` paints with 20 px Edwin on a transparent image.
// Painter::set_font() scales point sizes from the 1200 dpi layout space to the device.
template <typename Draw>
Ink ink_of(engrave::Document &document, const Draw &draw) {
    using namespace muse::draw;
    auto surface = std::unique_ptr<cairo_surface_t, decltype(&cairo_surface_destroy)>(
        cairo_image_surface_create(CAIRO_FORMAT_ARGB32, ink_width, ink_height), cairo_surface_destroy);
    auto cr = std::unique_ptr<cairo_t, decltype(&cairo_destroy)>(cairo_create(surface.get()), cairo_destroy);
    {
        Painter painter(cr.get(), engrave::DocumentAccess::context(document).assets().cairo_fonts(), 72);
        Font font("Edwin", Font::Type::TEXT);
        font.set_point_size_f(20.0 * 72.0 / 1200.0);
        painter.set_font(font);
        draw(painter);
    }
    EXPECT_EQ(cairo_status(cr.get()), CAIRO_STATUS_SUCCESS);
    cairo_surface_flush(surface.get());
    const unsigned char *data = cairo_image_surface_get_data(surface.get());
    const int stride = cairo_image_surface_get_stride(surface.get());
    Ink ink(static_cast<size_t>(ink_width) * ink_height);
    for (int y = 0; y < ink_height; ++y) {
        for (int x = 0; x < ink_width; ++x) {
            std::uint32_t pixel = 0;
            std::memcpy(&pixel, data + y * stride + x * 4, sizeof(pixel));
            ink[static_cast<size_t>(y) * ink_width + x] = static_cast<unsigned char>(pixel >> 24);
        }
    }
    return ink;
}

struct InkBand {
    int top = 0;
    int bottom = 0; // exclusive
    int left = ink_width;
    int right = -1; // inclusive
};

// Runs of rows that contain ink, with their horizontal extent.
std::vector<InkBand> ink_bands(const Ink &ink) {
    std::vector<InkBand> bands;
    bool open = false;
    for (int y = 0; y < ink_height; ++y) {
        int left = ink_width;
        int right = -1;
        for (int x = 0; x < ink_width; ++x) {
            if (ink[static_cast<size_t>(y) * ink_width + x] == 0) continue;
            left = std::min(left, x);
            right = x;
        }
        if (right < 0) {
            open = false;
            continue;
        }
        if (!open) bands.push_back({.top = y, .bottom = y});
        open = true;
        bands.back().bottom = y + 1;
        bands.back().left = std::min(bands.back().left, left);
        bands.back().right = std::max(bands.back().right, right);
    }
    return bands;
}

int ink_right(const Ink &ink) {
    int right = -1;
    for (const InkBand &band : ink_bands(ink)) right = std::max(right, band.right);
    return right;
}

// Advance of `text`, read off the displacement of a bar drawn after it.
double advance_of(engrave::Document &document, const std::string &text) {
    const auto bar_after = [&](const std::string &prefix) {
        return ink_right(ink_of(document, [&](muse::draw::Painter &painter) {
            const std::string bar = prefix + "|";
            painter.draw_text(muse::PointF(8, 40), loia::String(bar.data(), bar.size()));
        }));
    };
    return bar_after(text) - bar_after("");
}

} // namespace

TEST(Utf8Score, LyricsVerseNumberAndPunctuationWidthsCountScalars) {
    // Bytes and scalars coincide in this lyric, so it shows where the syllable belongs.
    const auto ascii = lyric_syllable_centre("1. La.", loia::String("1. "), loia::String("La"));
    ASSERT_TRUE(ascii);
    // IDEOGRAPHIC SPACE after the number and IDEOGRAPHIC FULL STOP after the syllable:
    // five and three bytes around the same syllable.
    const auto numbered = lyric_syllable_centre("1.\u3000La\u3002", loia::String("1.\u3000"), loia::String("La"));
    ASSERT_TRUE(numbered);
    EXPECT_NEAR(*numbered, *ascii, 1e-6);
    const auto supplementary =
        lyric_syllable_centre("\U0001D11E\u00A0La\U0001D11E\U0001D11E", loia::String("\U0001D11E\u00A0"), loia::String("La"));
    ASSERT_TRUE(supplementary);
    EXPECT_NEAR(*supplementary, *ascii, 1e-6);
}

TEST(Utf8Score, TextBlockXposMeasuresScalarPrefixes) {
    using namespace mu::engraving;
    const std::u32string scalars = U"日本語abc\U0001D11Eé\u00A0♭";
    auto opened = g_engine->open(as_bytes(staff_text_source("日本語abc\U0001D11Eé\u00A0♭")), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    const TextBase *text = staff_text_of(master_of(document));
    ASSERT_NE(text, nullptr);
    ASSERT_TRUE(text->has_layout_data());
    ASSERT_EQ(text->ldata()->blocks.size(), 1u);
    const TextBlock &block = text->ldata()->blocks.front();
    ASSERT_EQ(block.fragments().size(), 1u);
    const TextFragment &fragment = block.fragments().front();
    EXPECT_EQ(block.columns(), scalars.size());
    EXPECT_EQ(fragment.columns(), static_cast<int>(scalars.size()));

    const muse::draw::FontMetrics metrics(fragment.font(text));
    loia::String prefix;
    double previous = block.xpos(0, text);
    EXPECT_DOUBLE_EQ(previous, fragment.pos.x());
    for (size_t column = 1; column <= scalars.size(); ++column) {
        loia::utf8::append(prefix, scalars[column - 1]);
        const double x = block.xpos(column, text);
        EXPECT_NEAR(x, fragment.pos.x() + metrics.width(prefix), 1e-9) << column;
        EXPECT_GE(x, previous) << column;
        previous = x;
    }
}

TEST(Utf8Score, SourceTextResetRoundTripsSupplementaryScalarsAndSymbols) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(formatted_text_fixture()), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto *text = staff_text_of(master_of(document));
    ASSERT_NE(text, nullptr);
    const auto id = engrave::from_engine(text->eid());
    // U+F0041 lies in the plane the source parser borrows for symbol ids, U+10FFFD is
    // the last private-use scalar; both are ordinary text outside a <sym> run.
    const engrave::Op set = engrave::SetProperty{
        id, "text", loia::String("<b>\U0001D11E<sym>gClef</sym>日&lt;</b><sym>accidentalFlat</sym>\U000F0041\U0010FFFDz")};
    const engrave::Op reset = engrave::ResetProperty{id, "fontStyle"};
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(set, reset)}));
    // Which font-face tags separate the runs is not at issue here.
    std::string markup = to_std_string(text->xml_text());
    for (auto tag = markup.find("<font face=\""); tag != std::string::npos; tag = markup.find("<font face=\"", tag)) {
        markup.erase(tag, markup.find("/>", tag) + 2 - tag);
    }
    EXPECT_EQ(markup, "\U0001D11E<sym>gClef</sym>日&lt;<sym>accidentalFlat</sym>\U000F0041\U0010FFFDz");
    // SMuFL: gClef U+E050, accidentalFlat U+E260.
    EXPECT_EQ(text->plain_text(), "\U0001D11E\uE050日<\uE260\U000F0041\U0010FFFDz");

    TextBase::LayoutData source;
    text->create_blocks(&source, true);
    ASSERT_EQ(source.blocks.size(), 1u);
    EXPECT_EQ(source.blocks.front().columns(), 8u);
    ASSERT_EQ(source.blocks.front().fragments().size(), 5u);
    EXPECT_EQ(source.blocks.front().fragments()[0].text, "\U0001D11E");
    EXPECT_EQ(source.blocks.front().fragments()[1].columns(), 1);
    EXPECT_EQ(source.blocks.front().fragments()[1].format.font_family(), "ScoreText");
    EXPECT_EQ(source.blocks.front().fragments()[2].text, "日<");
    EXPECT_EQ(source.blocks.front().fragments()[4].text, "\U000F0041\U0010FFFDz");

    const auto saved = document.export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(saved);
    EXPECT_TRUE(valid_utf8(as_text(*saved)));
    auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
    ASSERT_TRUE(reopened);
    auto *reread = staff_text_of(master_of(**reopened));
    ASSERT_NE(reread, nullptr);
    EXPECT_EQ(reread->xml_text(), text->xml_text());
}

TEST(Utf8Score, HeaderEscapesAndMacrosNextToMultibyteScalars) {
    using namespace mu::engraving;
    auto opened = g_engine->open(write470_fixture());
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    master.set_meta_tag("workTitle", loia::String("交响曲 № 5"));
    // '<' before NO-BREAK SPACE or a digit is text, "$$" a dollar sign, "$日" no macro.
    master.style().set(Sid::ODD_HEADER_C, loia::String("日<\u00A05 & $$♭$:workTitle:\U0001D11E <1 $P页 $日$"));
    master.set_layout_all();
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    auto *header = master.pages().front()->header_text(1);
    ASSERT_NE(header, nullptr);
    EXPECT_EQ(header->plain_text(), "日<\u00A05 & $♭交响曲 № 5\U0001D11E <1 1页 $日$");
}

TEST(Utf8Score, Utf16NativeAndMusicXmlIngressYieldsTheSameUtf8) {
    const std::string title = "日本語 B♭ C♯ \U0001D11E";
    const std::string part_name = "二胡 \U0001D11E";
    auto mscx = read_text(write470_fixture());
    mscx = replace_once(mscx, "encoding=\"UTF-8\"", "encoding=\"UTF-16\"");
    mscx = replace_once(mscx, "Version header fixture", title);
    mscx = replace_once(mscx, "<longName>Piano</longName>", "<longName>" + part_name + "</longName>");
    const std::string musicxml =
        "<?xml version=\"1.0\" encoding=\"UTF-16\"?><score-partwise version=\"4.0\"><work><work-title>" + title +
        "</work-title></work><part-list><score-part id=\"P1\"><part-name>" + part_name +
        "</part-name></score-part></part-list><part id=\"P1\"><measure number=\"1\"><attributes><divisions>1</divisions>"
        "<time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef></attributes>"
        "<note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type>"
        "<lyric><syllabic>single</syllabic><text>你好。\U0001D11E</text></lyric></note></measure></part></score-partwise>";

    for (const auto format : {engrave::Format::MSCX, engrave::Format::MUSIC_XML}) {
        const std::string &source = format == engrave::Format::MSCX ? mscx : musicxml;
        for (const bool little_endian : {true, false}) {
            for (const bool bom : {false, true}) {
                SCOPED_TRACE(loia::format("format={} little_endian={} bom={}", static_cast<int>(format), little_endian, bom).c_str());
                auto opened = g_engine->open(as_bytes(utf16_from_utf8(source, little_endian, bom)), {.format = format});
                ASSERT_TRUE(opened) << opened.error().message.c_str();
                auto &master = master_of(**opened);
                EXPECT_EQ(master.meta_tag("workTitle"), title.c_str());
                ASSERT_FALSE(master.parts().empty());
                EXPECT_EQ(master.parts().front()->long_name(), part_name.c_str());
                if (format == engrave::Format::MUSIC_XML) {
                    const auto lyrics = lyrics_of(master);
                    ASSERT_EQ(lyrics.size(), 1u);
                    EXPECT_EQ(lyrics.front()->plain_text(), "你好。\U0001D11E");
                }
                ASSERT_TRUE((*opened)->render({.format = engrave::RenderFormat::SVG}));
                const auto saved = (*opened)->export_score({.format = engrave::Format::MSCX});
                ASSERT_TRUE(saved);
                const auto xml = as_text(*saved);
                EXPECT_TRUE(valid_utf8(xml));
                EXPECT_NE(xml.find(title), std::string_view::npos);
                EXPECT_NE(xml.find(part_name), std::string_view::npos);
            }
        }
    }

    // An unpaired high surrogate inside the title becomes one U+FFFD.
    const auto cut = mscx.find(title) + std::string("日本語").size();
    for (const bool little_endian : {true, false}) {
        std::string bytes = utf16_from_utf8(mscx.substr(0, cut), little_endian, true);
        bytes.append(little_endian ? "\x34\xD8" : "\xD8\x34", 2);
        bytes += utf16_from_utf8(mscx.substr(cut), little_endian, false);
        auto opened = g_engine->open(as_bytes(bytes), {.format = engrave::Format::MSCX});
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        EXPECT_EQ(master_of(**opened).meta_tag("workTitle"), "日本語\uFFFD B♭ C♯ \U0001D11E");
    }
}

// Scores may only hold well-formed UTF-8: outline(), the semantic dump and every text
// export hand these strings to consumers that require it (JSON, XML).
TEST(Utf8Score, IllFormedUtf8IngressIsRejectedOrRepaired) {
    auto mscx = read_text(write470_fixture());
    // A Latin-1 e-acute, then a four-byte sequence cut after three bytes.
    mscx = replace_once(mscx, "Version header fixture", "Caf\xE9 \xF0\x9D\x84 fin");
    mscx = replace_once(mscx, "<longName>Piano</longName>", "<longName>Pno \xFF</longName>");
    mscx.insert(mscx.find("<Chord>"), "<StaffText><text>na\xEFve</text></StaffText>");
    ASSERT_FALSE(valid_utf8(mscx));
    auto opened = g_engine->open(as_bytes(mscx), {.format = engrave::Format::MSCX});
    if (!opened) return;
    auto &document = **opened;
    auto &master = master_of(document);
    EXPECT_TRUE(loia::utf8::is_valid(master.meta_tag("workTitle").view()));
    EXPECT_TRUE(loia::utf8::is_valid(master.parts().front()->long_name().view()));
    const auto *text = staff_text_of(master);
    ASSERT_NE(text, nullptr);
    EXPECT_TRUE(loia::utf8::is_valid(text->xml_text().view()));
    EXPECT_TRUE(loia::utf8::is_valid(text->plain_text().view()));
    const auto outline = document.outline();
    ASSERT_TRUE(outline);
    EXPECT_TRUE(loia::utf8::is_valid(outline->title.view()));
    ASSERT_FALSE(outline->parts.empty());
    EXPECT_TRUE(loia::utf8::is_valid(outline->parts.front().name.view()));
    EXPECT_TRUE(loia::utf8::is_valid(music::dump_json(music::semantic_dump(&master), 1).view()));
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    for (const auto format : {engrave::Format::MSCX, engrave::Format::MUSIC_XML}) {
        const auto saved = document.export_score({.format = format});
        ASSERT_TRUE(saved) << static_cast<int>(format);
        EXPECT_TRUE(valid_utf8(as_text(*saved))) << static_cast<int>(format);
    }
}

TEST(Utf8Score, MusicXmlPartNameDisplayOnlyForMusicalAccidentals) {
    struct Case {
        std::string name;
        std::string abbreviation;
        std::string plain_name;
        std::vector<std::string> name_display;
        std::string plain_abbreviation;
        std::vector<std::string> abbreviation_display;
    };

    // EN DASH, MUSIC NATURAL SIGN, EIGHTH NOTE and TRADE MARK SIGN share lead bytes
    // with the flat and sharp signs; only those two get an accidental display.
    const Case cases[] = {
        {"Violin – Solo", "Vln. –", "Violin – Solo", {}, "Vln. –", {}},
        {"Flute ♮ ♪ ™ 日本", "Fl. ♮", "Flute ♮ ♪ ™ 日本", {}, "Fl. ♮", {}},
        {"Clarinet in B♭",
         "B♭ Cl.",
         "Clarinet in Bb",
         {"<display-text>Clarinet in B</display-text>", "<accidental-text>flat</accidental-text>"},
         "Bb Cl.",
         {"<display-text>B</display-text>", "<accidental-text>flat</accidental-text>", "<display-text> Cl.</display-text>"}},
        {"Horn F♯ – 日本",
         "Hn.",
         "Horn F# – 日本",
         {"<display-text>Horn F</display-text>", "<accidental-text>sharp</accidental-text>", "<display-text> – 日本</display-text>"},
         "Hn.",
         {}},
    };

    // The child elements of the first `tag` element, one per line as written, or
    // nullopt without such an element.
    const auto display_children = [](std::string_view xml, const std::string &tag) -> loia::Optional<std::vector<std::string>> {
        const auto begin = xml.find("<" + tag);
        if (begin == std::string_view::npos) return loia::nullopt;
        const auto end = xml.find("</" + tag + ">", begin);
        EXPECT_NE(end, std::string_view::npos);
        std::vector<std::string> children;
        for (auto pos = xml.find('\n', begin); pos != std::string_view::npos && pos < end;) {
            const auto first = xml.find('<', pos);
            if (first >= end) break;
            const auto line_end = xml.find('\n', first);
            children.emplace_back(xml.substr(first, xml.find_last_not_of("\r\n", line_end) + 1 - first));
            pos = line_end;
        }
        return children;
    };

    for (const Case &c : cases) {
        SCOPED_TRACE(c.name);
        auto opened = g_engine->open(write470_fixture());
        ASSERT_TRUE(opened);
        auto *part = master_of(**opened).parts().front();
        part->set_long_name(loia::String(c.name.data(), c.name.size()));
        part->set_short_name(loia::String(c.abbreviation.data(), c.abbreviation.size()));
        const auto saved = (*opened)->export_score({.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(saved);
        const auto xml = as_text(*saved);
        ASSERT_TRUE(valid_utf8(xml));
        EXPECT_NE(xml.find(">" + c.plain_name + "</part-name>"), std::string_view::npos);
        EXPECT_NE(xml.find(">" + c.plain_abbreviation + "</part-abbreviation>"), std::string_view::npos);
        const auto name_display = display_children(xml, "part-name-display");
        EXPECT_EQ(name_display.has_value(), !c.name_display.empty());
        if (name_display) EXPECT_EQ(*name_display, c.name_display);
        const auto abbreviation_display = display_children(xml, "part-abbreviation-display");
        EXPECT_EQ(abbreviation_display.has_value(), !c.abbreviation_display.empty());
        if (abbreviation_display) EXPECT_EQ(*abbreviation_display, c.abbreviation_display);

        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(reopened) << reopened.error().message.c_str();
        const auto *reimported = master_of(**reopened).parts().front();
        EXPECT_EQ(reimported->long_name(), c.name.c_str());
        EXPECT_EQ(reimported->short_name(), c.abbreviation.c_str());
    }
}

TEST(Utf8Score, MusicXmlMetronomeSplitsAfterMultibytePrefix) {
    struct Case {
        std::string_view markup;
        std::string_view parentheses;
        std::string_view left;
        std::string_view right;
    };

    const Case cases[] = {
        {"\U0001D11E 日本 <sym>metNoteQuarterUp</sym> = 120 très", "parentheses=\"no\"", ">\U0001D11E 日本 </words>", "> très</words>"},
        {"\U0001D11E\u00A0(<sym>metNoteQuarterUp</sym> = 120) 日本", "parentheses=\"yes\"", ">\U0001D11E\u00A0</words>", "> 日本</words>"},
    };
    for (const Case &c : cases) {
        SCOPED_TRACE(c.markup);
        const auto source =
            before_first_chord("<Tempo><tempo>2</tempo><followText>1</followText><text>" + std::string(c.markup) + "</text></Tempo>");
        auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
        ASSERT_TRUE(opened);
        const auto saved = (*opened)->export_score({.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(saved);
        const auto xml = as_text(*saved);
        ASSERT_TRUE(valid_utf8(xml));
        const auto left = xml.find(c.left);
        const auto metronome = xml.find("<metronome");
        const auto right = xml.find(c.right);
        ASSERT_NE(left, std::string_view::npos) << xml;
        ASSERT_NE(metronome, std::string_view::npos);
        ASSERT_NE(right, std::string_view::npos) << xml;
        EXPECT_LT(left, metronome);
        EXPECT_LT(metronome, right);
        EXPECT_NE(xml.find(c.parentheses, metronome), std::string_view::npos);
        EXPECT_NE(xml.find("<beat-unit>quarter</beat-unit>", metronome), std::string_view::npos);
        EXPECT_NE(xml.find("<per-minute>120</per-minute>", metronome), std::string_view::npos);
    }
}

TEST(Utf8Score, ChordSymbolsKeepUnicodeTextThroughRenderAndReopen) {
    using namespace mu::engraving;

    struct Case {
        const char *text;
        int root;
        const char *extension;
    };

    // The parser spells accidentals with ASCII only, so these roots are naturals and
    // everything after the letter is the chord's literal text.
    const Case cases[] = {{"C♯m7", TPC_C, "♯m7"}, {"B♭Δ9", TPC_B, "♭Δ9"}, {"Fø7", TPC_F, "ø7"}};
    for (const Case &c : cases) {
        SCOPED_TRACE(c.text);
        const auto source = before_first_chord(to_std_string(
            loia::format("<Harmony><harmonyInfo><root>{}</root><name>{}</name></harmonyInfo></Harmony>", c.root, c.extension)));
        auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        const auto harmony_of = [](MasterScore &score) -> Harmony * {
            const auto found = elements_of<Harmony>(score, &EngravingObject::is_harmony, [](auto *object) { return to_harmony(object); });
            return found.size() == 1 ? found.front() : nullptr;
        };
        Harmony *harmony = harmony_of(master);
        ASSERT_NE(harmony, nullptr);
        EXPECT_EQ(harmony->harmony_name(), c.text);

        std::unique_ptr<Harmony> typed(Factory::create_harmony(master.dummy()));
        typed->set_harmony(c.text);
        ASSERT_EQ(typed->chords().size(), 1u);
        EXPECT_EQ(typed->chords().front()->root_tpc(), c.root);
        EXPECT_EQ(typed->harmony_name(), c.text);

        for (const auto format : {engrave::RenderFormat::SVG, engrave::RenderFormat::PNG}) {
            const auto rendered = document.render({.format = format});
            ASSERT_TRUE(rendered) << rendered.error().message.c_str();
            ASSERT_EQ(rendered->pages.size(), 1u);
            EXPECT_FALSE(rendered->pages.front().empty());
        }
        EXPECT_EQ(harmony->harmony_name(), c.text);
        const auto saved = document.export_score({.format = engrave::Format::MSCX});
        ASSERT_TRUE(saved);
        EXPECT_NE(as_text(*saved).find("<name>" + std::string(c.extension) + "</name>"), std::string_view::npos);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        ASSERT_TRUE(reopened);
        Harmony *reread = harmony_of(master_of(**reopened));
        ASSERT_NE(reread, nullptr);
        EXPECT_EQ(reread->harmony_name(), c.text);
    }
}

TEST(Utf8Score, NashvilleHarmonyParsesUnicodeAccidentalsAndPreservesUnsupportedInput) {
    using namespace mu::engraving;

    struct Case {
        const char *input;
        int expected_root;
        const char *expected_name;
    };

    const Case cases[] = {
        {"♭3", TPC_E_B, "b3"}, {"♯4", TPC_F_S, "#4"},    {"♭♭7", TPC_B_BB, "bb7"},  {"♯♯4", TPC_F_SS, "##4"},  {"b3", TPC_E_B, "b3"},
        {"#4", TPC_F_S, "#4"}, {"##4", TPC_F_SS, "##4"}, {"♭3m7", TPC_E_B, "b3m7"}, {"♮3", TPC_INVALID, "♮3"},
    };

    const auto harmony_of = [](MasterScore &score) -> Harmony * {
        const auto found = elements_of<Harmony>(score, &EngravingObject::is_harmony, [](auto *object) { return to_harmony(object); });
        return found.size() == 1 ? found.front() : nullptr;
    };

    for (const Case &c : cases) {
        SCOPED_TRACE(c.input);
        auto opened = g_engine->open(write470_fixture());
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        auto &document = **opened;
        auto &master = master_of(document);
        Segment *seg = master.first_measure()->first(SegmentType::CHORD_REST);
        ASSERT_NE(seg, nullptr);

        Harmony *harmony = Factory::create_harmony(seg);
        harmony->set_track(0);
        harmony->set_harmony_type(HarmonyType::NASHVILLE);
        seg->add(harmony);
        harmony->assign_new_eid();
        harmony->set_harmony(c.input);

        ASSERT_EQ(harmony->chords().size(), 1u);
        EXPECT_EQ(harmony->chords().front()->root_tpc(), c.expected_root);
        EXPECT_EQ(harmony->harmony_name(), c.expected_name);
        EXPECT_TRUE(loia::utf8::is_valid(harmony->harmony_name().view()));
        EXPECT_FALSE(muse::text_ops::contains_char(harmony->harmony_name(), muse::text_ops::SpecialChar::REPLACEMENT_CHARACTER));

        const auto saved = document.export_score({.format = engrave::Format::MSCX});
        ASSERT_TRUE(saved);
        const auto xml = as_text(*saved);
        EXPECT_TRUE(valid_utf8(xml));
        EXPECT_EQ(xml.find("\uFFFD"), std::string_view::npos);

        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        ASSERT_TRUE(reopened);
        ASSERT_TRUE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
        Harmony *reread = harmony_of(master_of(**reopened));
        ASSERT_NE(reread, nullptr);
        EXPECT_EQ(reread->harmony_type(), HarmonyType::NASHVILLE);
        ASSERT_EQ(reread->chords().size(), 1u);
        EXPECT_EQ(reread->chords().front()->root_tpc(), c.expected_root);
        EXPECT_EQ(reread->harmony_name(), c.expected_name);
        EXPECT_FALSE(muse::text_ops::contains_char(reread->harmony_name(), muse::text_ops::SpecialChar::REPLACEMENT_CHARACTER));
    }
}

TEST(Utf8Score, FiguredBassDisplayTextUsesWholePrivateUseGlyphs) {
    using namespace mu::engraving;
    const std::string no_brackets = "<brackets b0=\"0\" b1=\"0\" b2=\"0\" b3=\"0\" b4=\"0\"/>";
    // Modifier codes: 1 double flat, 2 flat, 4 sharp, 7 backslash.
    const auto source = before_first_chord("<FiguredBass><ticks>1/1</ticks><FiguredBassItem>" + no_brackets +
                                           "<prefix>2</prefix><digit>6</digit></FiguredBassItem><FiguredBassItem>" + no_brackets +
                                           "<digit>5</digit><suffix>7</suffix></FiguredBassItem><FiguredBassItem>" + no_brackets +
                                           "<prefix>4</prefix></FiguredBassItem>"
                                           "<FiguredBassItem><brackets b0=\"1\" b1=\"0\" b2=\"0\" b3=\"0\" b4=\"0\"/>"
                                           "<prefix>1</prefix><digit>10</digit></FiguredBassItem></FiguredBass>");
    // Glyphs of the first font in fonts/fonts_figuredbass.xml: flat U+E114, the
    // backslashed 5 U+E211, sharp U+E10E, double flat U+E11A.
    const std::vector<std::string> expected{"\uE1146", "\uE211", "\uE10E", "(\uE11A10"};
    const auto display_texts = [](engrave::Document &document) {
        std::vector<std::string> texts;
        const auto basses = elements_of<FiguredBass>(master_of(document), &EngravingObject::is_figured_bass,
                                                     [](auto *object) { return to_figured_bass(object); });
        EXPECT_EQ(basses.size(), 1u);
        if (basses.size() != 1) return texts;
        for (const FiguredBassItem *item : basses.front()->items()) {
            EXPECT_TRUE(item->has_layout_data());
            if (item->has_layout_data()) texts.push_back(to_std_string(item->ldata()->display_text));
        }
        return texts;
    };

    auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    for (const auto format : {engrave::RenderFormat::SVG, engrave::RenderFormat::PNG}) {
        const auto rendered = (*opened)->render({.format = format});
        ASSERT_TRUE(rendered) << rendered.error().message.c_str();
        EXPECT_FALSE(rendered->pages.front().empty());
    }
    EXPECT_EQ(display_texts(**opened), expected);

    const auto saved = (*opened)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(saved);
    EXPECT_TRUE(valid_utf8(as_text(*saved)));
    auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
    ASSERT_TRUE(reopened);
    ASSERT_TRUE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
    EXPECT_EQ(display_texts(**reopened), expected);
}

TEST(Utf8Score, MidiWindows1252TextDecodesAndSurvivesNativeRoundTrip) {
    // Windows-1252: DF sharp s, 80 euro, 93/94 curly quotes, 97 em dash, EF i-diaeresis,
    // 85 ellipsis. None of these byte strings is well-formed UTF-8.
    const auto midi = smf_with_meta({{0x03, "Stra\xDF"
                                            "e \x80 \x93q\x94 \x97"},
                                     {0x05, "na\xEFve\x85"}});
    const loia::String name("Straße € “q” —");
    const loia::String lyric("naïve…");
    const auto check = [&](engrave::Document &document) {
        auto &master = master_of(document);
        ASSERT_FALSE(master.parts().empty());
        const loia::String long_name = master.parts().front()->long_name();
        EXPECT_TRUE(loia::utf8::is_valid(long_name.view()));
        EXPECT_TRUE(long_name.contains(name)) << long_name.c_str();
        const auto lyrics = lyrics_of(master);
        ASSERT_EQ(lyrics.size(), 1u);
        EXPECT_EQ(lyrics.front()->plain_text(), lyric);
    };

    auto opened = g_engine->open(as_bytes(midi), {.format = engrave::Format::MIDI});
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    ASSERT_NO_FATAL_FAILURE(check(**opened));
    const auto saved = (*opened)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(saved);
    const auto xml = as_text(*saved);
    EXPECT_TRUE(valid_utf8(xml));
    EXPECT_NE(xml.find(to_std_string(name)), std::string_view::npos);
    EXPECT_NE(xml.find(to_std_string(lyric)), std::string_view::npos);
    auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
    ASSERT_TRUE(reopened);
    ASSERT_NO_FATAL_FAILURE(check(**reopened));

    // Well-formed UTF-8 meta text is taken as is.
    auto utf8 =
        g_engine->open(as_bytes(smf_with_meta({{0x03, "二胡 B♭ \U0001D11E"}, {0x05, "你好。"}})), {.format = engrave::Format::MIDI});
    ASSERT_TRUE(utf8) << utf8.error().message.c_str();
    EXPECT_TRUE(master_of(**utf8).parts().front()->long_name().contains("二胡 B♭ \U0001D11E"));
    const auto utf8_lyrics = lyrics_of(master_of(**utf8));
    ASSERT_EQ(utf8_lyrics.size(), 1u);
    EXPECT_EQ(utf8_lyrics.front()->plain_text(), "你好。");
}

TEST(Utf8Score, MidiWindows1252CopyrightDecodesLikeOtherMetaText) {
    // Windows-1252: A9 copyright sign, FC u-diaeresis, 99 trade mark sign.
    auto opened = g_engine->open(as_bytes(smf_with_meta({{0x02, "\xA9 2024 M\xFCller \x99"}})), {.format = engrave::Format::MIDI});
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    const loia::String copyright = master_of(**opened).meta_tag("copyright");
    EXPECT_TRUE(loia::utf8::is_valid(copyright.view()));
    EXPECT_EQ(copyright, "© 2024 Müller ™");
    const auto saved = (*opened)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(saved);
    EXPECT_TRUE(valid_utf8(as_text(*saved)));
    EXPECT_TRUE(loia::utf8::is_valid(music::dump_json(music::semantic_dump(&master_of(**opened)), 1).view()));
}

TEST(Utf8Score, SemanticDumpAndOutlineStripTagsAroundMultibyteNames) {
    auto opened = g_engine->open(write470_fixture());
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *part = master.parts().front();
    part->set_long_name(loia::String("<b>日本語♭\U0001D11E</b>"));
    part->set_short_name(loia::String("<i>é &amp; \u00A0ü</i>"));

    const loia::String dump = music::dump_json(music::semantic_dump(&master), 1);
    EXPECT_TRUE(loia::utf8::is_valid(dump.view()));
    EXPECT_TRUE(dump.view().contains("\"日本語♭\U0001D11E\""));
    EXPECT_TRUE(dump.view().contains("\"é & \u00A0ü\""));
    EXPECT_FALSE(dump.view().contains("<b>"));
    // "日" re-encoded from its bytes read as Latin-1.
    EXPECT_FALSE(dump.view().contains("æ\u0097¥"));

    const auto outline = document.outline();
    ASSERT_TRUE(outline);
    ASSERT_EQ(outline->parts.size(), 1u);
    EXPECT_TRUE(loia::utf8::is_valid(outline->parts.front().name.view()));
    EXPECT_TRUE(outline->parts.front().name.view().contains("日本語♭\U0001D11E"));
}

TEST(Utf8Score, CjkAndSupplementaryTextRendersInEveryFormat) {
    using Pages = loia::Vec<loia::Vec<loia::u8>>;
    const auto pages_of = [](std::string_view markup, std::string_view lyric, engrave::RenderFormat format) -> Pages {
        auto source = staff_text_source(markup);
        source.insert(source.find("<Note>"), "<Lyrics><text>" + std::string(lyric) + "</text></Lyrics>");
        auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
        EXPECT_TRUE(opened);
        if (!opened) return {};
        auto rendered = (*opened)->render({.format = format});
        EXPECT_TRUE(rendered);
        if (!rendered) return {};
        if (format == engrave::RenderFormat::PDF) return Pages::of(loia::move(rendered->document));
        return loia::move(rendered->pages);
    };
    for (const auto format : {engrave::RenderFormat::SVG, engrave::RenderFormat::PNG, engrave::RenderFormat::PDF}) {
        SCOPED_TRACE(static_cast<int>(format));
        const auto full = pages_of("<b>日本語</b> abc \U0001D11E é B♭\n<i>中文\u3000第二行</i>", "1.\u3000你好。", format);
        const auto shorter = pages_of("<b>日本</b> abc \U0001D11E é B♭\n<i>中文\u3000第二行</i>", "1.\u3000你好。", format);
        ASSERT_EQ(full.size(), 1u);
        ASSERT_EQ(shorter.size(), 1u);
        EXPECT_FALSE(full.front().empty());
        // One ideograph fewer must change what is drawn.
        EXPECT_NE(full.front(), shorter.front());
        if (format == engrave::RenderFormat::SVG) EXPECT_TRUE(valid_utf8(as_text(full.front())));
    }
}

TEST(Utf8Score, PainterWrapsAnywhereBetweenWholeScalars) {
    using namespace muse::draw;
    auto opened = g_engine->open(write470_fixture());
    ASSERT_TRUE(opened);
    auto &document = **opened;

    // Two-, three- and four-byte scalars alternate with digits.
    const std::u32string scalars = U"日0本1語2\U0001D11E3é4€5日6本7語8\U0001D11E9é0€1";
    std::vector<std::string> encoded;
    std::vector<double> advances;
    std::string text;
    for (const char32_t scalar : scalars) {
        loia::String one;
        loia::utf8::append(one, scalar);
        encoded.emplace_back(one.data(), one.size());
        text += encoded.back();
        std::string run;
        for (int i = 0; i < 8; ++i) run += encoded.back();
        advances.push_back(advance_of(document, run) / 8.0);
        ASSERT_GT(advances.back(), 1.0) << encoded.back();
    }

    // Greedy filling by whole scalars; a width is usable when every fit/overflow
    // decision clears the one-pixel resolution of the measured advances.
    const auto fill = [&](double width) -> loia::Optional<std::string> {
        std::string lines;
        double used = 0;
        for (size_t i = 0; i < encoded.size(); ++i) {
            if (used > 0 && used + advances[i] > width) {
                if (used + advances[i] < width + 2.0) return loia::nullopt;
                lines += "\n";
                used = 0;
            } else if (used > 0 && used + advances[i] > width - 2.0) {
                return loia::nullopt;
            }
            lines += encoded[i];
            used += advances[i];
        }
        return lines;
    };
    int checked = 0;
    for (double width = 60.0; width < 200.0 && checked < 3; width += 3.7) {
        const auto lines = fill(width);
        if (!lines || lines->find('\n') == std::string::npos) continue;
        SCOPED_TRACE(width);
        ++checked;
        const muse::RectF rect(8, 8, width, 340);
        const Ink wrapped = ink_of(document, [&](Painter &painter) {
            painter.draw_text(rect, ALIGN_LEFT | ALIGN_TOP, TEXT_WRAP_ANYWHERE | TEXT_DONT_CLIP, loia::String(text.data(), text.size()));
        });
        const Ink broken = ink_of(document, [&](Painter &painter) {
            painter.draw_text(rect, ALIGN_LEFT | ALIGN_TOP, TextFlags(TEXT_DONT_CLIP), loia::String(lines->data(), lines->size()));
        });
        ASSERT_GE(ink_right(wrapped), 0);
        EXPECT_TRUE(wrapped == broken) << *lines;
        EXPECT_LE(ink_right(wrapped), rect.right() + 2.0);
    }
    EXPECT_EQ(checked, 3);
}

TEST(Utf8Score, PainterWordWrapAndJustificationTreatUnicodeSpacesAsSpaces) {
    using namespace muse::draw;
    auto opened = g_engine->open(write470_fixture());
    ASSERT_TRUE(opened);
    auto &document = **opened;

    // Lines end at a NO-BREAK SPACE and an IDEOGRAPHIC SPACE. The ASCII space inside
    // each line is its fifth scalar but starts at byte 10, the cluster HarfBuzz reports.
    const std::string line = "x日本語 abc";
    const std::string text = line + "\u00A0" + line + "\u3000" + line;
    const double fits = advance_of(document, line);
    const double overflows = std::min(advance_of(document, line + "\u00A0x"), advance_of(document, line + "\u3000x"));
    ASSERT_GT(overflows, fits + 4.0);
    const double width = fits + 0.8 * (overflows - fits);
    const muse::RectF rect(8, 8, width, 340);
    const auto draw = [&](Alignment alignment, TextFlags flags, const std::string &content) {
        return ink_of(document,
                      [&](Painter &painter) { painter.draw_text(rect, alignment, flags, loia::String(content.data(), content.size())); });
    };

    const Ink wrapped = draw(ALIGN_LEFT | ALIGN_TOP, TEXT_WORD_WRAP | TEXT_DONT_CLIP, text);
    const Ink broken = draw(ALIGN_LEFT | ALIGN_TOP, TextFlags(TEXT_DONT_CLIP), line + "\n" + line + "\n" + line);
    const auto lines = ink_bands(broken);
    ASSERT_EQ(lines.size(), 3u);
    EXPECT_TRUE(wrapped == broken);

    const auto justified = ink_bands(draw(ALIGN_JUSTIFY | ALIGN_TOP, TEXT_WORD_WRAP | TEXT_DONT_CLIP, text));
    ASSERT_EQ(justified.size(), 3u);
    for (size_t i = 0; i < 3; ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(justified[i].left, lines[i].left);
        // Every line but the last stretches its one space to the full width.
        EXPECT_NEAR(justified[i].right - lines[i].right, i < 2 ? width - fits : 0.0, 2.0);
    }
}

TEST(Read, MusicXmlMalformedPartGroupAndPitchStepReturnInvalidInput) {
    auto make_musicxml = [](std::string_view part_list_body, std::string_view step_text) {
        std::string xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<score-partwise version="3.1">
  <part-list>
)";
        xml += part_list_body;
        xml += R"(  </part-list>
  <part id="P1">
    <measure number="1">
      <attributes><divisions>1</divisions><key><fifths>0</fifths></key><time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef></attributes>
      <note><pitch><step>)";
        xml += step_text;
        xml +=
            R"(</step><octave>4</octave></pitch><duration>4</duration><type>whole</type><notehead-text><display-text>Do</display-text></notehead-text></note>
    </measure>
  </part>
</score-partwise>)";
        return xml;
    };

    const std::string valid_xml = make_musicxml(R"(    <part-group type="start" number="1"><group-symbol>bracket</group-symbol></part-group>
    <score-part id="P1"><part-name>Music</part-name></score-part>
    <part-group type="stop" number="1"/>
)",
                                                "C");
    auto valid = g_engine->open(as_bytes(valid_xml), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(valid) << valid.error().message.c_str();

    const std::string empty_tail_group = make_musicxml(R"(    <score-part id="P1"><part-name>Music</part-name></score-part>
    <part-group type="start" number="1"><group-symbol>bracket</group-symbol></part-group>
    <part-group type="stop" number="1"/>
)",
                                                       "C");
    auto res_empty_tail = g_engine->open(as_bytes(empty_tail_group), {.format = engrave::Format::MUSIC_XML});
    ASSERT_FALSE(res_empty_tail);
    EXPECT_EQ(res_empty_tail.error().code, engrave::ErrorCode::INVALID_INPUT);

    const std::string dup_part_group =
        make_musicxml(R"(    <part-group type="start" number="1"><group-symbol>bracket</group-symbol></part-group>
    <score-part id="P1"><part-name>Music</part-name></score-part>
    <score-part id="P1"><part-name>Dup</part-name></score-part>
    <part-group type="stop" number="1"/>
)",
                      "C");
    auto res_dup_part = g_engine->open(as_bytes(dup_part_group), {.format = engrave::Format::MUSIC_XML});
    ASSERT_FALSE(res_dup_part);
    EXPECT_EQ(res_dup_part.error().code, engrave::ErrorCode::INVALID_INPUT);

    const std::string invalid_step = make_musicxml(R"(    <score-part id="P1"><part-name>Music</part-name></score-part>
)",
                                                   "2");
    auto res_invalid_step = g_engine->open(as_bytes(invalid_step), {.format = engrave::Format::MUSIC_XML});
    ASSERT_FALSE(res_invalid_step);
    EXPECT_EQ(res_invalid_step.error().code, engrave::ErrorCode::INVALID_INPUT);
}
