#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.api.internal;
import engrave.test_core;

using namespace read_test;

TEST("Read/TypedRunsSurviveLayoutAndLiteralMarkup") {
    using namespace engrave::score;
    auto opened = g_engine->open(as_bytes(formatted_text_fixture()), {.format = engrave::Format::MSCX});
    REQUIRE(opened);
    auto *text = staff_text_of(master_of(**opened));
    REQUIRE(text);
    StyledText content("<b>literal</b> &amp;");
    content.append_symbol(SymId::ACCIDENTAL_SHARP);
    content.append_text("\nnext");
    text->set_styled_text(content);
    const auto expected = "<b>literal</b> &amp;\uE262\nnext";
    CHECK(text->plain_text() == expected);
    REQUIRE((*opened)->render({.format = engrave::RenderFormat::SVG}));
    REQUIRE(text->ldata()->blocks.size() == 2u);
    const auto &fragments = text->ldata()->blocks.front().fragments();
    REQUIRE(fragments.size() == 2u);
    CHECK(fragments.front().text == "<b>literal</b> &amp;");
    CHECK(fragments.back().text == "\uE262");
    CHECK(text->plain_text() == expected);
    CHECK(text->styled_text() == content);
}

TEST("Read/LongSourceTextPreservesFormattedBlocks") {
    using namespace engrave::score;
    auto opened = g_engine->open(as_bytes(formatted_text_fixture()), {.format = engrave::Format::MSCX});
    REQUIRE(opened);
    auto *text = staff_text_of(master_of(**opened));
    REQUIRE(text != nullptr);

    const loia::String long_run = loia::String::repeated('x', 65'536);
    const loia::String markup = "<b>" + long_run + "&lt;\U0001D11E</b>\n\n<i>tail</i><sym>accidentalSharp</sym>";
    text->set_xml_text(markup);
    TextBase::LayoutData data;
    const auto start = loia::SteadyClock::now();
    text->create_blocks(&data, true);
    const auto plain = text->plain_text();
    const auto elapsed = loia::SteadyClock::now() - start;
    CHECK(elapsed < loia::Duration::s(1), "parse_and_read_ms={}", elapsed.as_s_f64() * 1000.0);

    CHECK(text->xml_text() == markup);
    CHECK(plain == long_run + "<\U0001D11E\n\ntail\uE262");
    REQUIRE(data.rows() == 3u);
    CHECK(data.blocks[0].eol());
    REQUIRE(data.blocks[0].fragments().size() == 1u);
    const auto &first = data.blocks[0].fragments().front();
    CHECK(first.text == long_run + "<\U0001D11E");
    CHECK(data.blocks[0].columns() == 65'538u);
    CHECK(first.format.bold());
    CHECK(data.blocks[1].eol());
    REQUIRE(data.blocks[1].fragments().size() == 1u);
    CHECK(data.blocks[1].fragments().front().text.empty());
    CHECK(!data.blocks[1].fragments().front().format.bold());
    CHECK(!data.blocks[2].eol());
    REQUIRE(data.blocks[2].fragments().size() == 2u);
    CHECK(data.blocks[2].fragments().front().text == "tail");
    CHECK(data.blocks[2].fragments().front().format.italic());
    CHECK(data.blocks[2].fragments().back().format.font_family() == "ScoreText");
}

TEST("Read/OutlineCountsAreAbsentUntilCurrentAndMetadataIgnoresDisplayPositions") {
    using namespace engrave::score;
    auto source = read_text(write470_fixture());
    for (const char *key : {"composer", "workTitle"}) {
        const auto begin = position_of(source, loia::format("<metaTag name=\"{}\">", key));
        erase_range(source, begin, position_of(source, "</metaTag>", begin) + loia::StrView("</metaTag>").size() - begin);
    }
    const auto staff_pos = source.rfind("<Staff id=\"1\">");
    REQUIRE(staff_pos.has_value());
    insert_at(source, *staff_pos + loia::StrView("<Staff id=\"1\">").size(),
              "<VBox>"
              "<Text><style>Frame</style><fontSize>20</fontSize><text>First title</text></Text>"
              "<Text><style>Frame</style><fontSize>20</fontSize><text>Second title</text></Text>"
              "<Text><style>Frame</style><align>right,top</align><text>Source composer</text></Text>"
              "</VBox>");
    auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
    REQUIRE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    ItemLayoutSpy spy;
    auto initial = document.outline();
    REQUIRE(initial);
    CHECK(initial->title == "First title");
    CHECK(initial->composer == "Source composer");
    CHECK(!initial->pages.has_value());
    int index = 0;
    for (auto *item : master.first()->el()) {
        item->set_pos(PointF(10000 - index * 1000, -1000 * index));
        ++index;
    }
    auto moved = document.outline();
    REQUIRE(moved);
    CHECK(moved->title == initial->title);
    CHECK(moved->composer == initial->composer);
    CHECK(ItemLayoutSpy::count == 0u);
    CHECK(master.layout_data_store()->layout_state.whole_count + master.layout_data_store()->layout_state.range_count == 0u);
    auto count = document.page_count();
    REQUIRE(count);
    auto current = document.outline();
    REQUIRE(current);
    CHECK(current->pages == *count);
    CHECK(current->title == initial->title);
    const auto notes = document.query({.types = loia::Vec<loia::String>::of("Note"), .limit = 1});
    REQUIRE(notes);
    REQUIRE(!notes->elements.empty());
    REQUIRE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetPitch{notes->elements.front().id, 67})}));
    auto dirty = document.outline();
    REQUIRE(dirty);
    CHECK(!dirty->pages.has_value());
    CHECK(master.layout_data_store()->layout_state.whole_count + master.layout_data_store()->layout_state.range_count == 1u);
}

TEST("Read/SpannerSegmentAddressReadsAndRejectsEdits") {
    const auto find_prop = [](const loia::Vec<engrave::PropertyRead> &props, loia::StrView name) -> const engrave::PropertyRead * {
        for (const auto &prop : props) {
            if (prop.name == name) return &prop;
        }
        return nullptr;
    };

    {
        auto opened = g_engine->open(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/golden/hairpins_and_repeats.mscx"));
        REQUIRE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        const auto hairpins = document.query({.types = loia::Vec<loia::String>::of("HairPin")});
        REQUIRE(hairpins);
        REQUIRE(!hairpins->elements.empty());
        const auto id = hairpins->elements.front().id;

        // Cold/dirty score must still reject a valid SpannerSegmentAddress edit as INVALID_ARGUMENT.
        REQUIRE(master.layout_data_store()->layout_state.whole_count + master.layout_data_store()->layout_state.range_count == 0u);
        const auto edit_cold = document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::Address{engrave::SpannerSegmentAddress{id, 0}}, "visible", false})});
        REQUIRE(!edit_cold);
        CHECK(edit_cold.error().code == engrave::ErrorCode::INVALID_ARGUMENT);
        CHECK(edit_cold.error().message.contains("layout builds this element"));

        engrave::DocAccess::impl(document).discard_layout_output(master);
        const auto edit_after_discard = document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::Address{engrave::SpannerSegmentAddress{id, 0}}, "visible", false})});
        REQUIRE(!edit_after_discard);
        CHECK(edit_after_discard.error().code == engrave::ErrorCode::INVALID_ARGUMENT);
        CHECK(edit_after_discard.error().message.contains("layout builds this element"));

        engrave::DocAccess::impl(document).discard_layout_output(master);
        const auto edit_oob_cold = document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::Address{engrave::SpannerSegmentAddress{id, 99}}, "visible", false})});
        REQUIRE(!edit_oob_cold);
        CHECK(edit_oob_cold.error().code == engrave::ErrorCode::STALE_HANDLE);
        CHECK(master.layout_data_store()->layout_state.whole_count + master.layout_data_store()->layout_state.range_count == 0u);
    }

    {
        auto opened = g_engine->open(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/golden/hairpins_and_repeats.mscx"));
        REQUIRE(opened);
        auto &document = **opened;
        const auto hairpins = document.query({.types = loia::Vec<loia::String>::of("HairPin")});
        REQUIRE(hairpins);
        REQUIRE(!hairpins->elements.empty());
        const auto id = hairpins->elements.front().id;

        const auto all = document.get(engrave::Address{engrave::SpannerSegmentAddress{id, 0}});
        REQUIRE(all, "{}", all.error().message.c_str());
        CHECK(all->size() == 19u);
        const auto *min_dist = find_prop(*all, "minDistance");
        REQUIRE(min_dist != nullptr);
        CHECK(min_dist->styled);
        CHECK(min_dist->is_default);
        const auto *visible = find_prop(*all, "visible");
        REQUIRE(visible != nullptr);
        CHECK(loia::get<bool>(visible->value));
        CHECK(visible->is_default);
        CHECK(!visible->styled);

        const auto oob = document.get(engrave::Address{engrave::SpannerSegmentAddress{id, 99}});
        REQUIRE(!oob);
        CHECK(oob.error().code == engrave::ErrorCode::STALE_HANDLE);

        const auto edit_valid = document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::Address{engrave::SpannerSegmentAddress{id, 0}}, "visible", false})});
        REQUIRE(!edit_valid);
        CHECK(edit_valid.error().code == engrave::ErrorCode::INVALID_ARGUMENT);
        CHECK(edit_valid.error().message.contains("layout builds this element"));

        const auto edit_oob = document.edit(
            {loia::Vec<engrave::Op>::of(engrave::SetProperty{engrave::Address{engrave::SpannerSegmentAddress{id, 99}}, "visible", false})});
        REQUIRE(!edit_oob);
        CHECK(edit_oob.error().code == engrave::ErrorCode::STALE_HANDLE);
    }

    {
        auto opened = g_engine->open(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/golden/slurs.mscz"));
        REQUIRE(opened);
        auto &document = **opened;
        const auto slurs = document.query({.types = loia::Vec<loia::String>::of("Slur")});
        REQUIRE(slurs);
        REQUIRE(!slurs->elements.empty());
        const auto all = document.get(engrave::Address{engrave::SpannerSegmentAddress{slurs->elements.front().id, 0}});
        REQUIRE(all, "{}", all.error().message.c_str());
        CHECK(all->size() == 23u);
        CHECK(find_prop(*all, "o1") != nullptr);
        CHECK(find_prop(*all, "o4") != nullptr);
        const auto *min_dist = find_prop(*all, "minDistance");
        REQUIRE(min_dist != nullptr);
        CHECK(!min_dist->styled);
    }

    {
        auto opened = g_engine->open(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/golden/tab_grace_prebend.mscx"));
        REQUIRE(opened);
        auto &document = **opened;
        const auto bends = document.query({.types = loia::Vec<loia::String>::of("GuitarBend")});
        REQUIRE(bends);
        REQUIRE(!bends->elements.empty());
        const auto all = document.get(engrave::Address{engrave::SpannerSegmentAddress{bends->elements.front().id, 0}});
        REQUIRE(all, "{}", all.error().message.c_str());
        CHECK(all->size() == 20u);
        CHECK(find_prop(*all, "bendVertexOffset") != nullptr);
    }
}

TEST("Read/DerivedClefAndTimeSigFlagsRejectPropertyEdits") {
    using namespace engrave::score;
    auto opened = g_engine->open(write470_fixture());
    REQUIRE(opened);
    auto &master = master_of(**opened);
    for (const auto [type, pid] : {loia::Pair{"Clef", Pid::SMALL}, loia::Pair{"TimeSig", Pid::SYSTEM_FLAG}}) {
        const auto found = (*opened)->query({.types = loia::Vec<loia::String>::of(type), .limit = 1});
        REQUIRE(found);
        REQUIRE(!found->elements.empty());
        const auto id = found->elements.front().id;
        const auto resolved = engrave::resolve(master, id);
        REQUIRE(resolved);
        auto *item = to_engraving_item(resolved->object);
        CHECK(engrave::api::settable(type, pid) == false);
        CHECK(!item->set_property(pid, true));
        auto edit = (*opened)->edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{id, loia::String(engrave::api::name_of(pid)), true})});
        REQUIRE(!edit);
        CHECK(edit.error().code == engrave::ErrorCode::INVALID_ARGUMENT);
    }
    CHECK(master.layout_data_store()->layout_state.whole_count + master.layout_data_store()->layout_state.range_count == 0u);
}

TEST("Read/DeletingSnappedItemDisconnectsTheSurvivingItem") {
    auto opened = g_engine->open(write470_fixture());
    REQUIRE(opened);
    auto &master = master_of(**opened);
    auto *segment = master.first_measure()->first(engrave::score::SegmentType::CHORD_REST);
    DeletePtr<engrave::score::Dynamic> first(engrave::score::Factory::create_dynamic(segment));
    auto *second = engrave::score::Factory::create_dynamic(segment);
    first->mutldata()->connect_snapped_after(engrave::score::SnapNode{second});
    delete second;
    CHECK(!first->ldata()->snapped_after());
    CHECK(master.layout_data_store()->layout_state.whole_count + master.layout_data_store()->layout_state.range_count == 0u);
}

TEST("Read/OutlineMetadataAndMeasureIdsMatchForMasterAndExcerpt") {
    auto opened = g_engine->open(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/golden/linked_parts.mscx"));
    REQUIRE(opened);
    auto &doc = **opened;
    auto &master = master_of(doc);
    REQUIRE(!master.excerpts().empty());
    for (auto *score : master.score_list()) {
        auto selection = engrave::selection_of(*score);
        const auto outline = doc.outline(selection);
        const auto ids = doc.measure_ids(selection);
        REQUIRE(outline);
        REQUIRE(ids);
        REQUIRE(ids->size() == outline->measures.size());
        for (loia::usize i = 0; i < ids->size(); ++i) CHECK((*ids)[i] == outline->measures[i].id);
        const auto metadata = engrave::runtime::score_metadata(score, loia::Span<const engrave::runtime::ScoreMetadataTrack>{});
        const auto text = [&](loia::StrView key) {
            return engrave::runtime::json_as<loia::String>(engrave::runtime::json_at(metadata, key));
        };
        CHECK(outline->title == text("title"));
        CHECK(outline->subtitle == text("subtitle"));
        CHECK(outline->composer == text("composer"));
        CHECK(outline->poet == text("poet"));
        CHECK(outline->timesig == text("timesig"));
        CHECK(outline->mscore_version == text("mscoreVersion"));
        CHECK(outline->file_version == engrave::runtime::json_as<int>(engrave::runtime::json_at(metadata, "fileVersion")));
        CHECK(outline->key == engrave::runtime::json_as<int>(engrave::runtime::json_at(metadata, "keysig")));
        CHECK(outline->measure_count == engrave::runtime::json_as<int>(engrave::runtime::json_at(metadata, "measures")));
        CHECK(outline->duration == engrave::runtime::json_as<double>(engrave::runtime::json_at(metadata, "duration")));
        CHECK(!outline->pages);
        CHECK(layout_count(*score) == 0u);
    }
}

TEST("Read/PagedGeometryValidatesCursorBeforeLayout") {
    auto opened = g_engine->open(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/golden/linked_parts.mscx"));
    REQUIRE(opened);
    auto &doc = **opened;
    auto &master = master_of(doc);
    engrave::Query query;
    query.types = loia::Vec<loia::String>::of("Note");
    query.props = loia::Vec<loia::String>::of("pitch");
    query.layout_boxes = true;
    query.cursor = loia::max_value<loia::usize>();
    expect_code(doc.query(query), ErrorCode::INVALID_ARGUMENT, "cursor past last note");
    CHECK(layout_count(master) == 0u);
    query.cursor = 0;
    query.limit = engrave::max_query_results;
    const auto full = doc.query(query);
    REQUIRE(full);
    REQUIRE(full->elements.size() > 1u);
    query.cursor = 1;
    query.limit = 1;
    const auto page = doc.query(query);
    REQUIRE(page);
    REQUIRE(page->elements.size() == 1u);
    CHECK(page->total == full->total);
    const auto &row = page->elements.front();
    const auto &expected = full->elements[1];
    CHECK(row.id == expected.id);
    CHECK(row.tick == expected.tick);
    CHECK(row.parent == expected.parent);
    CHECK(row.links == expected.links);
    REQUIRE(row.box);
    REQUIRE(expected.box);
    CHECK(row.box->page == expected.box->page);
    CHECK(row.box->x == expected.box->x);
    REQUIRE(row.props.size() == 1u);
    CHECK(row.props.front().value == expected.props.front().value);
}
