#include <cstddef>
#include <string_view>

#include <gtest/gtest.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "engrave/tests/harness/harness.h"
#include "engraving/dom/excerpt.h"
#include "engraving/dom/masterscore.h"
#include "engraving/style/style.h"

namespace {

using engrave::Format;
using engrave::PositionKind;
using engrave::harness::open_golden;
using engrave::harness::reopen_doc;
using mu::engraving::MStyle;
using mu::engraving::Sid;

const MStyle &style_of(engrave::Document &document) { return engrave::harness::master_of(document).style(); }

void expect_style(const MStyle &actual, const MStyle &expected) {
    for (int i = 0; i < static_cast<int>(Sid::STYLES); ++i) {
        const auto sid = static_cast<Sid>(i);
        EXPECT_TRUE(actual.value(sid) == expected.value(sid)) << MStyle::value_name(sid);
    }
}

void expect_same_layout(engrave::Document &actual_doc, engrave::Document &expected_doc) {
    const auto expected = expected_doc.positions(PositionKind::SEGMENT);
    const auto actual = actual_doc.positions(PositionKind::SEGMENT);
    ASSERT_TRUE(expected && actual);
    EXPECT_EQ(actual->page_width, expected->page_width);
    EXPECT_EQ(actual->page_height, expected->page_height);
    ASSERT_EQ(actual->elements.size(), expected->elements.size());
    for (std::size_t i = 0; i < actual->elements.size(); ++i) {
        const auto &a = actual->elements[i];
        const auto &e = expected->elements[i];
        EXPECT_EQ(a.page, e.page) << "segment " << i;
        EXPECT_EQ(a.x, e.x) << "segment " << i;
        EXPECT_EQ(a.y, e.y) << "segment " << i;
        EXPECT_EQ(a.sx, e.sx) << "segment " << i;
        EXPECT_EQ(a.sy, e.sy) << "segment " << i;
    }
    const auto actual_pages = actual_doc.page_count();
    const auto expected_pages = expected_doc.page_count();
    ASSERT_TRUE(actual_pages && expected_pages);
    EXPECT_EQ(*actual_pages, *expected_pages);
}

// Scores whose defaultsVersion predates the current defaults: an optimized style
// omits values that the reader then takes from the current defaults.
TEST(StandaloneMscx, LegacyDefaultsScoresReopenWithTheirStyleAndLayout) {
    for (const std::string_view name : {"lyrics.mscx", "repeat70.mscx", "layout_elements.mscx"}) {
        SCOPED_TRACE(name);
        auto source = open_golden(name);
        ASSERT_TRUE(source);
        ASSERT_LT(style_of(**source).default_style_version(), 500);
        auto mscx = reopen_doc(**source, Format::MSCX);
        auto mscz = reopen_doc(**source, Format::MSCZ);
        ASSERT_TRUE(mscx && mscz);
        expect_style(style_of(**mscx), style_of(**source));
        expect_same_layout(**mscx, **mscz);
    }
}

TEST(StandaloneMscx, LegacyDefaultsExcerptReopensWithItsStyleAndLayout) {
    auto source = open_golden("lyrics.mscx");
    ASSERT_TRUE(source);
    ASSERT_TRUE((*source)->edit(engrave::harness::make_batch(
        engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::Ref{engrave::harness::find_id(**source, "Part")})})));
    const auto excerpt = engrave::harness::excerpt(**source, 0);
    ASSERT_LT(engrave::harness::master_of(**source).excerpts().front()->excerpt_score()->style().default_style_version(), 500);

    auto mscz = reopen_doc(**source, Format::MSCZ, excerpt);
    ASSERT_TRUE(mscz);
    // A byte limit selects the writer that streams the excerpt's score XML directly.
    for (const bool limited : {false, true}) {
        SCOPED_TRACE(limited ? "byte limit" : "no limit");
        engrave::CaptureOptions capture;
        if (limited) capture.max_bytes = 64u * 1024 * 1024;
        auto mscx = reopen_doc(**source, Format::MSCX, excerpt, loia::move(capture));
        ASSERT_TRUE(mscx);
        expect_style(style_of(**mscx), style_of(**mscz));
        expect_same_layout(**mscx, **mscz);
    }
}

} // namespace
