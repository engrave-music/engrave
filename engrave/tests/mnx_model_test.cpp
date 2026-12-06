// SPDX-License-Identifier: GPL-3.0-only
// The MNX document model: every MNX test input reads, round-trips and indexes; reading rejects
// schema violations with a located error, and indexing rejects semantic ones.
#include <gtest/gtest.h>
#include <loia/algo.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/utility.h>
#include <loia/variant.h>
#include <loia/vec.h>

#include "model/document.h"
#include "model/index.h"
#include "model/layout.h"
#include <engrave/fs.h>

namespace model = mu::iex::mnxio::model;

namespace {

const loia::String data = engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "src/importexport/mnx/tests/data");

loia::String read_file(loia::StrView path) {
    const auto text = engrave::fs::read_file_string(path);
    return text ? *text : loia::String{};
}

void collect_mnx(loia::StrView dir, loia::Vec<loia::String> &out) {
    const auto entries = engrave::fs::list_directory(dir);
    if (!entries) return;
    for (const auto &entry : *entries) {
        if (engrave::fs::is_directory(entry.path))
            collect_mnx(entry.path, out);
        else if (engrave::fs::extension(entry.path) == ".mnx")
            out.push_back(entry.path);
    }
}

loia::Vec<loia::String> inputs() {
    loia::Vec<loia::String> out;
    collect_mnx(data, out);
    return out;
}

// Keep line count fixed: ErrorsAreLocated asserts the error lands on line 6.
constexpr loia::StrView minimal = R"({
  "mnx": {"version": 1},
  "global": {"measures": [{"time": {"count": 4, "unit": 4}}]},
  "parts": [{"measures": [{"sequences": [{"content": [%]}]}]}]
})";
constexpr loia::StrView whole_rest = R"({"duration": {"base": "whole"}, "rest": {}})";

loia::String replace_first(loia::StrView base, loia::StrView target, loia::StrView replacement) {
    const auto pos = base.find(target);
    if (!pos) return loia::String(base);
    loia::String out;
    out.reserve(base.size() - target.size() + replacement.size());
    out += base.substr(0, *pos);
    out += replacement;
    out += base.substr(*pos + target.size());
    return out;
}

loia::String insert_before(loia::StrView base, loia::StrView anchor, loia::StrView inserted) {
    return replace_first(base, anchor, loia::String(inserted) + anchor);
}

loia::String with_content(loia::StrView content) { return replace_first(minimal, "%", content); }

loia::String rejection(loia::StrView text) {
    auto result = model::read_document(text);
    EXPECT_FALSE(result) << loia::String(text).c_str();
    return result ? loia::String() : result.error().message;
}

model::Root parse(loia::StrView text) {
    auto root = model::read_document(text);
    EXPECT_TRUE(root) << root.error().message.c_str();
    return root ? *loia::move(root) : model::Root{};
}

loia::Vec<loia::String> semantic_errors(const model::Root &root) {
    const auto indexed = model::build_index(root);
    EXPECT_FALSE(indexed);
    loia::Vec<loia::String> pointers;
    if (!indexed)
        for (const auto &d : indexed.error())
            if (d.severity == model::Severity::ERROR) pointers.push_back(d.pointer);
    return pointers;
}

loia::Vec<loia::String> semantic_errors(loia::StrView text) { return semantic_errors(parse(text)); }

bool contains(const loia::Vec<loia::String> &pointers, loia::StrView pointer) {
    return loia::find(pointers.begin(), pointers.end(), pointer) != pointers.end();
}

bool has_error(loia::StrView text, loia::StrView pointer) { return contains(semantic_errors(text), pointer); }

} // namespace

TEST(MnxModel, TestInputsReadAndRoundTrip) {
    const auto files = inputs();
    ASSERT_GE(files.size(), 30U);
    for (const auto &path : files) {
        SCOPED_TRACE(path.c_str());
        const auto first = model::read_document(read_file(path));
        ASSERT_TRUE(first) << first.error().message.c_str();
        const loia::String written = model::write_document(*first);
        const auto second = model::read_document(written);
        ASSERT_TRUE(second) << second.error().message.c_str();
        EXPECT_EQ(model::write_document(*second), written);
    }
}

TEST(MnxModel, ContentAlternativesFollowTheirType) {
    // An element without "type" is an event even when its keys also fit a space.
    const auto root = model::read_document(with_content(R"({"duration": {"base": "half"}},
        {"type": "space", "duration": [1, 4]},
        {"type": "event", "duration": {"base": "quarter"}, "rest": {}},
        {"type": "grace", "content": [{"type": "event", "duration": {"base": "eighth"}, "notes": [{"pitch": {"step": "C", "octave": 4}}]}]},
        {"type": "tuplet", "inner": {"duration": {"base": "eighth"}, "multiple": 3}, "outer": {"duration": {"base": "quarter"}, "multiple": 1},
         "content": [{"duration": {"base": "eighth"}, "rest": {}}]})"));
    ASSERT_TRUE(root) << root.error().message.c_str();
    const auto &content = root->parts[0].measures[0].sequences[0].content;
    ASSERT_EQ(content.size(), 5U);
    EXPECT_TRUE(content[0].is<model::Event>());
    EXPECT_TRUE(content[1].is<model::Space>());
    EXPECT_EQ(content[1].get<model::Space>().duration, (model::Fraction{1, 4}));
    EXPECT_TRUE(content[2].is<model::Event>());
    EXPECT_TRUE(content[3].is<model::Grace>());
    EXPECT_TRUE(content[4].is<model::Tuplet>());
    EXPECT_TRUE(content[4].get<model::Tuplet>().content[0].is<model::Event>());
}

TEST(MnxModel, RejectsSchemaViolations) {
    EXPECT_TRUE(rejection(R"({"mnx": {"version": 1}, "parts": []})").contains("MissingKey"));
    EXPECT_TRUE(rejection(with_content(R"({"duration": {"base": "whole"}, "rest": {}, "colour": "red"})")).contains("UnknownKey"));
    rejection(with_content(R"({"duration": {"base": "whole", "dots": "1"}, "rest": {}})"));
    rejection(with_content(R"({"duration": {"base": "sixteenth"}, "rest": {}})"));
    rejection(with_content(R"({"type": "chord", "duration": {"base": "whole"}})"));
    rejection(with_content(R"({"type": "space", "duration": {"base": "whole"}})"));
    EXPECT_TRUE(rejection(with_content(R"({"id": "has space", "duration": {"base": "whole"}, "rest": {}})")).contains("id must be"));
    rejection(with_content(R"({"id": "", "duration": {"base": "whole"}, "rest": {}})"));
    EXPECT_TRUE(rejection(replace_first(minimal, "\"unit\": 4", "\"unit\": 3")).contains("time.unit"));
    EXPECT_TRUE(rejection(R"({"mnx": {"version": 1}, "global": {"measures": [{}], "sounds": {"a": {}, "a": {}}}, "parts": []})")
                    .contains("DuplicateKey"));
    // Integers reject fractional, exponent, and out-of-range values.
    EXPECT_TRUE(rejection(with_content(R"({"duration": {"base": "whole", "dots": 1.0}, "rest": {}})")).contains("ExpectedInt"));
    const loia::String sci_int = rejection(with_content(R"({"duration": {"base": "whole", "dots": 1e2}, "rest": {}})"));
    EXPECT_TRUE(sci_int.contains("ExpectedInt")) << sci_int.c_str();
    EXPECT_TRUE(sci_int.contains("duration.dots")) << sci_int.c_str();
    EXPECT_TRUE(rejection(with_content(R"({"duration": {"base": "whole", "dots": 5e-1}, "rest": {}})")).contains("ExpectedInt"));
    rejection(with_content(R"({"duration": {"base": "whole", "dots": 18446744073709551615}, "rest": {}})"));
    rejection(with_content(R"({"type": "space", "duration": []})"));
    rejection(with_content(R"({"type": "space", "duration": [1, 2, 3]})"));
    rejection(with_content(whole_rest) + " {}");
}

TEST(MnxModel, AcceptsTheDocumentedLeniencies) {
    EXPECT_TRUE(model::read_document("\xEF\xBB\xBF" + with_content(whole_rest)));
    EXPECT_TRUE(model::read_document(with_content(R"({"duration": {"base": "whole"}, "rest": {}, "staff": null})")));
    EXPECT_TRUE(
        model::read_document(with_content(R"({"_c": "note", "_x": {"v": {"a": [1]}}, "duration": {"base": "whole"}, "rest": {}})")));
}

TEST(MnxModel, ErrorsAreLocated) {
    const loia::String text = with_content(R"({"duration": {"base": "whole"}, "rest": {}},
      {"type": "tuplet", "inner": {"duration": {"base": "eighth"}, "multiple": 3}, "outer": {"duration": {"base": "quarter"}, "multiple": 1},
       "content": [{"duration": {"base": "eighth"}, "rest": {}, "bogus": 1}]})");
    const auto result = model::read_document(text);
    ASSERT_FALSE(result);
    EXPECT_EQ(text.substr(result.error().offset, 5), "bogus") << result.error().message.c_str();
    EXPECT_TRUE(result.error().message.starts_with("6:")) << result.error().message.c_str();
    EXPECT_TRUE(result.error().message.contains("UnknownKey")) << result.error().message.c_str();

    const loia::String bom = loia::String("\xEF\xBB\xBF") + text + "outside the view";
    const auto bounded = model::read_document(bom.view().substr(0, text.size() + 3));
    ASSERT_FALSE(bounded);
    EXPECT_EQ(bounded.error().offset, result.error().offset + 3);
    EXPECT_EQ(bounded.error().message, result.error().message);
}

TEST(MnxModel, ReadsBoundedDocument) {
    const loia::String text = with_content(whole_rest);
    const loia::String buffer = text + "trailing data";
    EXPECT_TRUE(model::read_document(buffer.view().substr(0, text.size())));
    EXPECT_FALSE(model::read_document(buffer));
    EXPECT_FALSE(model::read_document(buffer.view().substr(0, text.size() - 1)));

    // Exact-size heap allocations with no trailing NUL catch over-reads under ASan.
    auto check_exact = [](loia::StrView sample, bool expect_ok) {
        loia::Vec<char> exact(sample.begin(), sample.end());
        const auto parsed = model::read_document(loia::StrView(exact.data(), exact.size()));
        EXPECT_EQ(parsed.is_ok(), expect_ok) << loia::String(sample).c_str();
    };
    check_exact(text, true);
    check_exact(text + "  \n\t", true);
    check_exact(text.view().substr(0, text.size() - 1), false);
    check_exact(" \n\t", false);
    check_exact(loia::String("\xEF\xBB\xBF") + text + "!", false);
}

TEST(MnxIndex, TestInputsIndexWithoutErrors) {
    for (const auto &path : inputs()) {
        SCOPED_TRACE(path.c_str());
        const auto root = model::read_document(read_file(path));
        ASSERT_TRUE(root);
        const auto indexed = model::build_index(*root);
        if (!indexed)
            for (const auto &d : indexed.error()) ADD_FAILURE() << d.pointer.c_str() << ": " << d.message.c_str();
    }
}

TEST(MnxIndex, EventTimingFollowsTupletsAndGraces) {
    const auto root = parse(with_content(R"(
        {"type": "grace", "content": [
            {"id": "g1", "duration": {"base": "16th"}, "notes": [{"pitch": {"step": "D", "octave": 4}}]},
            {"id": "g2", "duration": {"base": "16th"}, "notes": [{"pitch": {"step": "E", "octave": 4}}]}]},
        {"id": "q", "duration": {"base": "quarter"}, "notes": [{"pitch": {"step": "C", "octave": 4}}]},
        {"type": "tuplet", "inner": {"duration": {"base": "eighth"}, "multiple": 3}, "outer": {"duration": {"base": "quarter"}, "multiple": 1},
         "content": [{"id": "t1", "duration": {"base": "eighth"}, "rest": {}}, {"id": "t2", "duration": {"base": "eighth"}, "rest": {}},
                     {"id": "t3", "duration": {"base": "eighth"}, "rest": {}}]},
        {"type": "space", "duration": [1, 4]},
        {"id": "last", "duration": {"base": "quarter"}, "rest": {}})"));
    const auto indexed = model::build_index(root);
    ASSERT_TRUE(indexed);
    const auto event = [&](loia::StrView id) { return *indexed->index.find_event(id); };
    EXPECT_EQ(event("g1").grace_index, 2U);
    EXPECT_EQ(event("g2").grace_index, 1U);
    EXPECT_EQ(event("g2").container, model::EventContainer::GRACE);
    EXPECT_EQ(event("g2").duration, model::Rational(0));
    EXPECT_EQ(event("q").start, model::Rational(0));
    EXPECT_EQ(event("q").grace_index, 0U);
    EXPECT_EQ(event("t1").start, model::Rational(1, 4));
    EXPECT_EQ(event("t2").start, model::Rational(1, 3));
    EXPECT_EQ(event("t3").duration, model::Rational(1, 12));
    EXPECT_EQ(event("t3").container, model::EventContainer::TUPLET);
    EXPECT_EQ(event("last").start, model::Rational(3, 4));
    EXPECT_EQ(event("last").pointer, "/parts/0/measures/0/sequences/0/content/4");
    ASSERT_EQ(indexed->warnings.size(), 1U);
    EXPECT_EQ(indexed->warnings[0].severity, model::Severity::WARNING);
}

TEST(MnxIndex, RejectsSemanticErrors) {
    EXPECT_TRUE(has_error(with_content(R"({"duration": {"base": "whole"}, "rest": {}}, {"duration": {"base": "quarter"}, "rest": {}})"),
                          "/parts/0/measures/0/sequences/0"));
    EXPECT_TRUE(has_error(with_content(R"({"type": "tuplet", "inner": {"duration": {"base": "eighth"}, "multiple": 3},
        "outer": {"duration": {"base": "quarter"}, "multiple": 1}, "content": [{"duration": {"base": "half"}, "rest": {}}]})"),
                          "/parts/0/measures/0/sequences/0/content/0"));
    // Duplicate map keys constructed programmatically since read_document rejects them at parse time.
    model::Root dup_sounds;
    dup_sounds.mnx.version = 1;
    dup_sounds.global.measures.emplace_back();
    dup_sounds.global.sounds.emplace();
    dup_sounds.global.sounds->push_back({"a", model::Sound{}});
    dup_sounds.global.sounds->push_back({"a", model::Sound{}});
    EXPECT_TRUE(contains(semantic_errors(dup_sounds), "/global/sounds/a"));

    EXPECT_TRUE(has_error(
        with_content(R"({"id": "a", "duration": {"base": "half"}, "rest": {}}, {"id": "a", "duration": {"base": "half"}, "rest": {}})"),
        "/parts/0/measures/0/sequences/0/content/1"));
    EXPECT_TRUE(has_error(with_content(R"({"duration": {"base": "whole"}, "staff": 2, "rest": {}})"),
                          "/parts/0/measures/0/sequences/0/content/0/staff"));
    EXPECT_TRUE(has_error(
        with_content(
            R"({"duration": {"base": "whole"}, "notes": [{"pitch": {"step": "C", "octave": 4}, "ties": [{"target": "nowhere"}]}]})"),
        "/parts/0/measures/0/sequences/0/content/0/notes/0/ties/0/target"));
    EXPECT_TRUE(has_error(with_content(R"({"duration": {"base": "whole"}})"), "/parts/0/measures/0/sequences/0/content/0"));
    EXPECT_TRUE(has_error(with_content(R"({"type": "space", "duration": [1, 0]})"), "/parts/0/measures/0/sequences/0/content/0/duration"));
    const loia::String beam =
        replace_first(insert_before(minimal, "\"sequences\"", R"("beams": [{"events": ["x", "y"]}], )"), "%",
                      R"({"id": "x", "duration": {"base": "eighth"}, "notes": [{"pitch": {"step": "C", "octave": 4}}]})");
    EXPECT_TRUE(has_error(beam, "/parts/0/measures/0/beams/0"));
}

TEST(MnxIndex, RejectsValuesTheImporterCannotHandle) {
    rejection(with_content(R"({"type": "space", "duration": [1]})"));
    const loia::String beams =
        replace_first(insert_before(minimal, "\"sequences\"", R"("beams": [{"events": ["a", "b"], "beams": [{"events": ["c"]}]}], )"), "%",
                      R"({"id": "a", "duration": {"base": "16th"}, "rest": {}}, {"id": "b", "duration": {"base": "16th"}, "rest": {}},
        {"id": "c", "duration": {"base": "16th"}, "rest": {}}, {"duration": {"base": "half"}, "rest": {}},
        {"duration": {"base": "eighth"}, "rest": {}}, {"duration": {"base": "16th"}, "rest": {}})");
    EXPECT_TRUE(has_error(beams, "/parts/0/measures/0/beams/0/beams/0"));
    EXPECT_FALSE(
        semantic_errors(with_content(R"({"type": "space", "duration": [1, 2147483647]}, {"type": "space", "duration": [1, 2147483629]},
        {"type": "space", "duration": [1, 2147483587]}, {"duration": {"base": "quarter"}, "rest": {}})"))
            .empty());
    EXPECT_TRUE(
        has_error(replace_first(insert_before(minimal, "\"measures\": [{\"sequences\"", R"("staves": 10000000, )"), "%", whole_rest),
                  "/parts/0/staves"));
    EXPECT_TRUE(has_error(with_content(R"({"duration": {"base": "whole"}, "notes": [{"pitch": {"step": "C", "octave": 2147483647}}]})"),
                          "/parts/0/measures/0/sequences/0/content/0/notes/0/pitch/octave"));
    EXPECT_TRUE(has_error(
        with_content(
            R"({"duration": {"base": "whole"}, "notes": [{"pitch": {"step": "C", "octave": 4}, "written": {"diatonicDelta": 2147483647}}]})"),
        "/parts/0/measures/0/sequences/0/content/0/notes/0/written/diatonicDelta"));
    const loia::String tempo = replace_first(
        insert_before(minimal, "\"time\"", R"("tempos": [{"bpm": 120, "value": {"base": "quarter"}, "location": {"fraction": [1, 0]}}], )"),
        "%", whole_rest);
    EXPECT_TRUE(has_error(tempo, "/global/measures/0/tempos/0/location/fraction"));
}

TEST(MnxIndex, RejectsDegenerateTiesSlursAndSizes) {
    EXPECT_TRUE(has_error(
        with_content(
            R"({"duration": {"base": "whole"}, "notes": [{"id": "n", "pitch": {"step": "C", "octave": 4}, "ties": [{"target": "n"}]}]})"),
        "/parts/0/measures/0/sequences/0/content/0/notes/0/ties/0"));
    EXPECT_TRUE(has_error(
        with_content(
            R"({"id": "a", "duration": {"base": "half"}, "rest": {}}, {"id": "b", "duration": {"base": "half"}, "rest": {}, "slurs": [{"target": "a"}]})"),
        "/parts/0/measures/0/sequences/0/content/1/slurs/0/target"));
    EXPECT_TRUE(
        has_error(replace_first(replace_first(minimal, "\"count\": 4", "\"count\": 2000000"), "%", ""), "/global/measures/0/time/count"));
    EXPECT_TRUE(has_error(with_content(R"({"type": "space", "duration": [2147483646, 2147483647]})"),
                          "/parts/0/measures/0/sequences/0/content/0/duration"));
}

TEST(MnxIndex, OttavaShiftsCoverTheirSpan) {
    const auto root = parse(R"({
      "mnx": {"version": 1},
      "global": {"measures": [{"id": "m1", "time": {"count": 2, "unit": 4}}, {"id": "m2"}]},
      "parts": [{"measures": [
        {"clefs": [{"clef": {"sign": "G", "staffPosition": -2}}],
         "ottavas": [{"value": 1, "position": {"fraction": [1, 4]}, "end": {"measure": "m1", "position": {"fraction": [2, 4]}}}],
         "sequences": [{"content": [{"id": "a", "duration": {"base": "quarter"}, "notes": [{"pitch": {"step": "C", "octave": 5}}]},
                                    {"id": "b", "duration": {"base": "quarter"}, "notes": [{"pitch": {"step": "C", "octave": 5}}]}]}]},
        {"sequences": [{"content": [{"id": "c", "duration": {"base": "half"}, "notes": [{"pitch": {"step": "C", "octave": 5}}]}]}]}]}]
    })");
    const auto indexed = model::build_index(root);
    ASSERT_TRUE(indexed) << indexed.error().front().message.c_str();
    EXPECT_EQ(indexed->index.find_event("a")->ottava_shift, 0);
    EXPECT_EQ(indexed->index.find_event("b")->ottava_shift, -1);
    EXPECT_EQ(indexed->index.find_event("c")->ottava_shift, 0);
    EXPECT_EQ(model::current_time(root, indexed->index, 1)->count, 2); // inherited from m1
}

TEST(MnxLayout, SpansOfNestedGroupsAndDefaults) {
    const auto root = parse(R"({
      "mnx": {"version": 1},
      "global": {"measures": [{}]},
      "parts": [{"id": "P1", "name": "Flute", "measures": [{"sequences": []}]},
                {"id": "P2", "name": "Piano", "staves": 2, "measures": [{"sequences": []}]}],
      "layouts": [{"id": "full", "content": [
        {"type": "staff", "sources": [{"part": "P1"}]},
        {"type": "group", "symbol": "brace", "content": [
          {"type": "staff", "sources": [{"part": "P2", "staff": 1}]},
          {"type": "staff", "sources": [{"part": "P2", "staff": 2}]}]}]}]
    })");
    const auto *layout = model::full_score_layout(root);
    ASSERT_NE(layout, nullptr);
    const auto spans = model::layout_spans(*layout);
    ASSERT_EQ(spans.size(), 4U);
    EXPECT_EQ(spans[0].kind, model::LayoutSpan::Kind::STAFF);
    EXPECT_EQ(spans[1].kind, model::LayoutSpan::Kind::GROUP);
    EXPECT_EQ(spans[1].start, 1U);
    EXPECT_EQ(spans[1].end, 2U);
    EXPECT_EQ(spans[1].depth, 0U);
    EXPECT_EQ(spans[1].barline, model::BarlineOverride::UNIFIED);
    EXPECT_EQ(spans[2].depth, 2U);
    const auto defaults = model::default_layout_spans(root);
    ASSERT_EQ(defaults.size(), 4U);
    EXPECT_EQ(defaults[0].label, "Flute");
    EXPECT_EQ(defaults[1].symbol, model::StaffSymbol::BRACE);
    EXPECT_FALSE(defaults[2].label.has_value());
}
