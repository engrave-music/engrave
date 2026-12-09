#include <loia/initializer_list.h>
#include <loia/test.h>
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
        CHECK(actual.value(sid) == expected.value(sid), "{}", MStyle::value_name(sid));
    }
}

void expect_same_layout(engrave::Document &actual_doc, engrave::Document &expected_doc) {
    const auto expected = expected_doc.positions(PositionKind::SEGMENT);
    const auto actual = actual_doc.positions(PositionKind::SEGMENT);
    REQUIRE((expected && actual));
    CHECK(actual->page_width == expected->page_width);
    CHECK(actual->page_height == expected->page_height);
    REQUIRE(actual->elements.size() == expected->elements.size());
    for (loia::usize i = 0; i < actual->elements.size(); ++i) {
        const auto &a = actual->elements[i];
        const auto &e = expected->elements[i];
        CHECK(a.page == e.page, "segment {}", i);
        CHECK(a.x == e.x, "segment {}", i);
        CHECK(a.y == e.y, "segment {}", i);
        CHECK(a.sx == e.sx, "segment {}", i);
        CHECK(a.sy == e.sy, "segment {}", i);
    }
    const auto actual_pages = actual_doc.page_count();
    const auto expected_pages = expected_doc.page_count();
    REQUIRE((actual_pages && expected_pages));
    CHECK(*actual_pages == *expected_pages);
}

// Scores whose defaultsVersion predates the current defaults: an optimized style
// omits values that the reader then takes from the current defaults.
TEST("StandaloneMscx/LegacyDefaultsScoresReopenWithTheirStyleAndLayout") {
    for (const loia::StrView name : {"lyrics.mscx", "repeat70.mscx", "layout_elements.mscx"}) {
        INFO("{}", name);
        auto source = open_golden(name);
        REQUIRE(source);
        REQUIRE(style_of(**source).default_style_version() < 500);
        auto mscx = reopen_doc(**source, Format::MSCX);
        auto mscz = reopen_doc(**source, Format::MSCZ);
        REQUIRE((mscx && mscz));
        expect_style(style_of(**mscx), style_of(**source));
        expect_same_layout(**mscx, **mscz);
    }
}

TEST("StandaloneMscx/LegacyDefaultsExcerptReopensWithItsStyleAndLayout") {
    auto source = open_golden("lyrics.mscx");
    REQUIRE(source);
    REQUIRE((*source)->edit(engrave::harness::make_batch(
        engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::Ref{engrave::harness::find_id(**source, "Part")})})));
    const auto excerpt = engrave::harness::excerpt(**source, 0);
    REQUIRE(engrave::harness::master_of(**source).excerpts().front()->excerpt_score()->style().default_style_version() < 500);

    auto mscz = reopen_doc(**source, Format::MSCZ, excerpt);
    REQUIRE(mscz);
    // A byte limit selects the writer that streams the excerpt's score XML directly.
    for (const bool limited : {false, true}) {
        INFO("{}", limited ? "byte limit" : "no limit");
        engrave::CaptureOptions capture;
        if (limited) capture.max_bytes = 64u * 1024 * 1024;
        auto mscx = reopen_doc(**source, Format::MSCX, excerpt, loia::move(capture));
        REQUIRE(mscx);
        expect_style(style_of(**mscx), style_of(**mscz));
        expect_same_layout(**mscx, **mscz);
    }
}

} // namespace
