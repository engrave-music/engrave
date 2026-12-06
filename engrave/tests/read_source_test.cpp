#include "read_test_fixture.h"

using namespace read_test;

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
