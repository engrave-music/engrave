#include <loia/string.h>

#include "handles_test_fixture.h"

using namespace handles_test;

namespace {

std::vector<Segment *> source_segments(MasterScore &master) {
    std::vector<Segment *> out;
    for (auto *m = master.first_measure(); m; m = m->next_measure())
        for (auto *s = m->first(); s; s = s->next()) out.push_back(s);
    return out;
}

std::string write_inline_score(MasterScore &master) {
    muse::io::Buffer buffer;
    buffer.open(muse::io::IODevice::WRITE_ONLY);
    mu::engraving::rw::WriteInOutData inout(&master);
    inout.ctx.set_inline_style(true);
    EXPECT_TRUE(mu::engraving::write::Writer().write_score(&master, &buffer, &inout));
    return std::string(reinterpret_cast<const char *>(buffer.data().data()), buffer.data().size());
}

} // namespace

TEST(MmrOutput, BoundaryRenderDiscardAndTogglePreserveSource) {
    using namespace mu::engraving;
    auto document = open_path(engrave::fs::join(g_source_root, "tests/data/inputs/mmr-boundary.mscx"));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    auto *first = master.first_measure();
    auto *second = first->next_measure();
    auto *third = second->next_measure();
    auto *last = third->next_measure();
    ASSERT_NE(last, nullptr);
    EXPECT_EQ(first->mm_rest(), nullptr);
    EXPECT_EQ(last->next(), nullptr);
    auto *key = third->find_segment_r(SegmentType::KEY_SIG, Fraction(0, 1));
    auto *time = third->find_segment_r(SegmentType::TIME_SIG, Fraction(0, 1));
    auto *clef = second->find_segment_r(SegmentType::CLEF, second->ticks());
    ASSERT_TRUE(key && time && clef);
    EXPECT_EQ(to_key_sig(key->element(0))->key(), Key::D);
    EXPECT_EQ(to_clef(clef->element(0))->clef_type(), ClefType::F);
    const auto objects = engrave::document_objects(master);
    const auto segments = source_segments(master);
    const auto cold = write_inline_score(master);
    for (const auto *tag : {"<multiMeasureRest>", "<mmRestLast>", "<MMRest>", "<MMRestRange>"})
        EXPECT_EQ(cold.find(tag), std::string::npos);
    loia::Vec<loia::Vec<loia::u8>> baseline;
    for (int cycle = 0; cycle < 2; ++cycle) {
        auto svg = (*document)->render({.format = engrave::RenderFormat::SVG});
        ASSERT_TRUE(svg) << svg.error().message.c_str();
        ASSERT_FALSE(svg->pages.empty());
        auto *display = first->mm_rest();
        ASSERT_NE(display, nullptr);
        EXPECT_EQ(display->mm_rest_count(), 2);
        EXPECT_EQ(display->mm_rest_first(), first);
        EXPECT_EQ(display->mm_rest_last(), second);
        EXPECT_EQ(first->next(), second);
        EXPECT_EQ(second->next(), third);
        EXPECT_FALSE(source_object(*display));
        EXPECT_EQ(engrave::id_class(*display->first(SegmentType::CHORD_REST)), IdClass::LAYOUT);
        auto *rest = display->first(SegmentType::CHORD_REST)->effective_element(0);
        ASSERT_NE(rest, nullptr);
        EXPECT_TRUE(rest->is_mm_rest());
        EXPECT_GT(rest->width(), 0.0);
        const auto *shown_clef = master.layout_copy(*clef->element(0));
        ASSERT_NE(shown_clef, nullptr);
        EXPECT_EQ(shown_clef->find_measure(), display);
        EXPECT_EQ(shown_clef->tick(), display->end_tick());
        EXPECT_GT(shown_clef->width(), 0.0);
        for (auto *signature : {key->element(0), time->element(0)}) {
            auto *copy = master.layout_copy(*signature);
            ASSERT_NE(copy, nullptr);
            EXPECT_EQ(copy->find_measure(), third->mm_rest());
            EXPECT_GT(copy->width(), 0.0);
        }
        EXPECT_EQ(write_inline_score(master), cold);
        EXPECT_EQ(engrave::document_objects(master), objects);
        EXPECT_EQ(source_segments(master), segments);
        if (cycle == 0)
            baseline = svg->pages;
        else
            EXPECT_EQ(svg->pages, baseline);
        master.layout_data_store()->clear();
        EXPECT_EQ(first->mm_rest(), nullptr);
        EXPECT_EQ(master.layout_copy(*clef->element(0)), nullptr);
        EXPECT_EQ(write_inline_score(master), cold);
    }
    master.style().set(Sid::CREATE_MULTI_MEASURE_RESTS, false);
    master.invalidate_layout(third->tick(), third->end_tick());
    ASSERT_TRUE((*document)->render({.format = engrave::RenderFormat::SVG}));
    EXPECT_EQ(first->mm_rest(), nullptr);
    master.style().set(Sid::CREATE_MULTI_MEASURE_RESTS, true);
    master.invalidate_layout(third->tick(), third->end_tick());
    auto ranged = (*document)->render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(ranged);
    master.layout_data_store()->clear();
    auto full = (*document)->render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(full);
    EXPECT_EQ(ranged->pages, full->pages);
    EXPECT_EQ(full->pages, baseline);
}

TEST(SegmentOutput, MixedBarlineKeepsAuthoredContentAndSourceIdentity) {
    using namespace mu::engraving;
    auto document = open_path(engrave::fs::join(g_source_root, "tests/data/inputs/segment-purity.mscx"));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    auto *measure = master.first_measure();
    auto *end = measure->find_segment_r(SegmentType::END_BAR_LINE, measure->ticks());
    ASSERT_NE(end, nullptr);
    ASSERT_NE(end->element(0), nullptr);
    ASSERT_EQ(end->annotations().size(), 1u);
    EXPECT_TRUE(end->annotations().front()->is_fermata());
    EXPECT_EQ(to_bar_line(end->element(0))->bar_line_type(), BarLineType::DOUBLE);
    EXPECT_EQ(to_bar_line(end->element(0))->span_from(), 1);
    EXPECT_EQ(to_bar_line(end->element(0))->span_to(), 2);
    EXPECT_EQ(end->element(4), nullptr);
    const auto source = source_segments(master);
    const auto objects = engrave::document_objects(master);
    auto authored_query = (*document)->query({.types = loia::Vec<loia::String>::of("BarLine", "Fermata")});
    ASSERT_TRUE(authored_query);
    ASSERT_EQ(authored_query->elements.size(), 2u);
    const auto cold = write_inline_score(master);
    EXPECT_NE(cold.find("<subtype>double</subtype>"), std::string::npos);
    EXPECT_NE(cold.find("<Fermata>"), std::string::npos);
    for (int cycle = 0; cycle < 2; ++cycle) {
        auto rendered = (*document)->render({.format = engrave::RenderFormat::SVG});
        ASSERT_TRUE(rendered) << rendered.error().message.c_str();
        ASSERT_NE(end->effective_element(4), nullptr);
        EXPECT_TRUE(end->effective_element(4)->generated());
        EXPECT_GT(end->effective_element(4)->width(), 0.0);
        EXPECT_EQ(end->element(4), nullptr);
        EXPECT_FALSE(source_object(*end->effective_element(4)));
        EXPECT_EQ(write_inline_score(master), cold);
        EXPECT_EQ(source_segments(master), source);
        EXPECT_EQ(engrave::document_objects(master), objects);
        auto query = (*document)->query({.types = loia::Vec<loia::String>::of("BarLine", "Fermata")});
        ASSERT_TRUE(query);
        ASSERT_EQ(query->elements.size(), 2u);
        for (size_t i = 0; i < query->elements.size(); ++i) EXPECT_EQ(query->elements[i].id, authored_query->elements[i].id);
        master.layout_data_store()->clear();
        EXPECT_EQ(write_inline_score(master), cold);
        EXPECT_EQ(engrave::document_objects(master), objects);
    }
}
