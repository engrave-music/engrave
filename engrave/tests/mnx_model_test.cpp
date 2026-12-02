// SPDX-License-Identifier: GPL-3.0-only
// The MNX document model: every MNX test input reads, round-trips and indexes; reading rejects
// schema violations with a located error, and indexing rejects semantic ones.
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>
#include <loia/algo.h>

#include "model/document.h"
#include "model/index.h"
#include "model/layout.h"
#include <engrave/fs.h>

namespace model = mu::iex::mnxio::model;

namespace {

const loia::String data = engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "src/importexport/mnx/tests/data");

std::string read_file(loia::StrView path) {
    const auto text = engrave::fs::read_file_string(path);
    return text ? std::string(text->data(), text->size()) : std::string{};
}

void collect_mnx(loia::StrView dir, std::vector<loia::String> &out) {
    const auto entries = engrave::fs::list_directory(dir);
    if (!entries) return;
    for (const auto &entry : *entries) {
        if (engrave::fs::is_directory(entry.path)) {
            collect_mnx(entry.path, out);
        } else if (engrave::fs::extension(entry.path) == ".mnx") {
            out.push_back(entry.path);
        }
    }
}

std::vector<loia::String> inputs() {
    std::vector<loia::String> out;
    collect_mnx(data, out);
    return out;
}

// The smallest valid document; tests splice their case into it.
constexpr std::string_view minimal = R"({
  "mnx": {"version": 1},
  "global": {"measures": [{"time": {"count": 4, "unit": 4}}]},
  "parts": [{"measures": [{"sequences": [{"content": [%]}]}]}]
})";

std::string with_content(std::string_view content) {
    std::string text(minimal);
    text.replace(text.find('%'), 1, content);
    return text;
}

// Expects the read to fail and returns the message.
loia::String rejection(loia::StrView text) {
    auto result = model::read_document(text);
    EXPECT_FALSE(result) << std::string_view(text.data(), text.size());
    return result ? loia::String() : result.error().message;
}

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

TEST(MnxModel, ReadsTheMinimalDocument) {
    const auto root = model::read_document(with_content(R"({"duration": {"base": "whole"}, "rest": {}})"));
    ASSERT_TRUE(root) << root.error().message.c_str();
    ASSERT_EQ(root->parts.size(), 1U);
    const auto &content = root->parts[0].measures[0].sequences[0].content;
    ASSERT_EQ(content.size(), 1U);
    const auto *event = std::get_if<model::Event>(&content[0]);
    ASSERT_NE(event, nullptr);
    EXPECT_EQ(event->duration.base, model::NoteValueBase::WHOLE);
    EXPECT_TRUE(event->rest.has_value());
    EXPECT_EQ(root->global.measures[0].time->unit, model::TimeSignatureUnit::QUARTER);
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
    EXPECT_TRUE(std::holds_alternative<model::Event>(content[0]));
    EXPECT_TRUE(std::holds_alternative<model::Space>(content[1]));
    EXPECT_EQ(std::get<model::Space>(content[1]).duration, (model::Fraction{1, 4}));
    EXPECT_TRUE(std::holds_alternative<model::Event>(content[2]));
    EXPECT_TRUE(std::holds_alternative<model::Grace>(content[3]));
    EXPECT_TRUE(std::holds_alternative<model::Tuplet>(content[4]));
    EXPECT_TRUE(std::holds_alternative<model::Event>(std::get<model::Tuplet>(content[4]).content[0]));
}

TEST(MnxModel, RejectsSchemaViolations) {
    const std::string rest = R"({"duration": {"base": "whole"}, "rest": {}})";
    // Missing required member, unknown member, wrong type, unknown enum value.
    EXPECT_TRUE(rejection(R"({"mnx": {"version": 1}, "parts": []})").contains("MissingKey"));
    EXPECT_TRUE(rejection(with_content(R"({"duration": {"base": "whole"}, "rest": {}, "colour": "red"})")).contains("UnknownKey"));
    rejection(with_content(R"({"duration": {"base": "whole", "dots": "1"}, "rest": {}})"));
    rejection(with_content(R"({"duration": {"base": "sixteenth"}, "rest": {}})"));
    // Literal tags and unknown alternatives.
    rejection(with_content(R"({"type": "chord", "duration": {"base": "whole"}})"));
    rejection(with_content(R"({"type": "space", "duration": {"base": "whole"}})"));
    // Patterns and integer enums.
    EXPECT_TRUE(rejection(with_content(R"({"id": "has space", "duration": {"base": "whole"}, "rest": {}})")).contains("id must be"));
    rejection(with_content(R"({"id": "", "duration": {"base": "whole"}, "rest": {}})"));
    std::string time_unit(minimal);
    time_unit.replace(time_unit.find("\"unit\": 4"), 9, "\"unit\": 3");
    EXPECT_TRUE(rejection(time_unit).contains("time.unit"));
    // Duplicate map keys are rejected during decoding.
    EXPECT_TRUE(rejection(R"({"mnx": {"version": 1}, "global": {"measures": [{}], "sounds": {"a": {}, "a": {}}}, "parts": []})")
                    .contains("DuplicateKey"));
    // Integers must be integers in range (no fractional or exponent parts; see docs/mnx.md).
    EXPECT_TRUE(rejection(with_content(R"({"duration": {"base": "whole", "dots": 1.0}, "rest": {}})")).contains("ExpectedInt"));
    const loia::String sci_int = rejection(with_content(R"({"duration": {"base": "whole", "dots": 1e2}, "rest": {}})"));
    EXPECT_TRUE(sci_int.contains("ExpectedInt")) << sci_int.c_str();
    EXPECT_TRUE(sci_int.contains("duration.dots")) << sci_int.c_str();
    EXPECT_TRUE(rejection(with_content(R"({"duration": {"base": "whole", "dots": 5e-1}, "rest": {}})")).contains("ExpectedInt"));
    rejection(with_content(R"({"duration": {"base": "whole", "dots": 18446744073709551615}, "rest": {}})"));
    // Fractions have exactly two elements.
    rejection(with_content(R"({"type": "space", "duration": []})"));
    rejection(with_content(R"({"type": "space", "duration": [1, 2, 3]})"));
    // Nothing may follow the document.
    rejection(with_content(rest) + " {}");
}

TEST(MnxModel, AcceptsTheDocumentedLeniencies) {
    // A byte order mark, null for an absent optional member, and arbitrary comments and
    // vendor extensions.
    EXPECT_TRUE(model::read_document("\xEF\xBB\xBF" + with_content(R"({"duration": {"base": "whole"}, "rest": {}})")));
    EXPECT_TRUE(model::read_document(with_content(R"({"duration": {"base": "whole"}, "rest": {}, "staff": null})")));
    EXPECT_TRUE(
        model::read_document(with_content(R"({"_c": "note", "_x": {"v": {"a": [1]}}, "duration": {"base": "whole"}, "rest": {}})")));
}

TEST(MnxModel, ErrorsAreLocated) {
    // The error points at the offending line even inside nested content.
    const std::string text = with_content(R"({"duration": {"base": "whole"}, "rest": {}},
      {"type": "tuplet", "inner": {"duration": {"base": "eighth"}, "multiple": 3}, "outer": {"duration": {"base": "quarter"}, "multiple": 1},
       "content": [{"duration": {"base": "eighth"}, "rest": {}, "bogus": 1}]})");
    const auto result = model::read_document(text);
    ASSERT_FALSE(result);
    // An unknown key is reported at its first character.
    EXPECT_EQ(text.substr(result.error().offset, 5), "bogus") << result.error().message.c_str();
    EXPECT_TRUE(result.error().message.starts_with("6:")) << result.error().message.c_str();
    EXPECT_TRUE(result.error().message.contains("UnknownKey")) << result.error().message.c_str();

    const std::string bom = "\xEF\xBB\xBF" + text + "outside the view";
    const auto bounded = model::read_document(std::string_view(bom).substr(0, text.size() + 3));
    ASSERT_FALSE(bounded);
    EXPECT_EQ(bounded.error().offset, result.error().offset + 3);
    EXPECT_EQ(bounded.error().message, result.error().message);
}

TEST(MnxModel, ReadsBoundedDocument) {
    const auto text = with_content(R"({"duration": {"base": "whole"}, "rest": {}})");
    const std::string buffer = text + "trailing data";
    EXPECT_TRUE(model::read_document(std::string_view(buffer).substr(0, text.size())));
    EXPECT_FALSE(model::read_document(buffer));
    EXPECT_FALSE(model::read_document(std::string_view(buffer).substr(0, text.size() - 1)));

    // Exact-size heap allocations with no trailing NUL catch over-reads under ASan.
    auto check_exact = [](std::string_view sample, bool expect_ok) {
        std::vector<char> exact(sample.begin(), sample.end());
        const auto parsed = model::read_document(loia::StrView(exact.data(), exact.size()));
        EXPECT_EQ(parsed.is_ok(), expect_ok) << sample;
    };
    check_exact(text, true);
    check_exact(text + "  \n\t", true);
    check_exact(std::string_view(text).substr(0, text.size() - 1), false);
    check_exact(" \n\t", false);
    check_exact("\xEF\xBB\xBF" + text + "!", false);
}

namespace {

model::Root parse(loia::StrView text) {
    auto root = model::read_document(text);
    EXPECT_TRUE(root) << root.error().message.c_str();
    return root ? *loia::move(root) : model::Root{};
}

// Expects indexing to fail and returns the error pointers.
loia::Vec<loia::String> semantic_errors(loia::StrView text) {
    const auto root = parse(text);
    const auto indexed = model::build_index(root);
    EXPECT_FALSE(indexed) << std::string_view(text.data(), text.size());
    loia::Vec<loia::String> pointers;
    if (!indexed)
        for (const auto &d : indexed.error())
            if (d.severity == model::Severity::ERROR) pointers.push_back(d.pointer);
    return pointers;
}

bool contains(const loia::Vec<loia::String> &pointers, loia::StrView pointer) {
    return loia::find(pointers.begin(), pointers.end(), pointer) != pointers.end();
}

} // namespace

TEST(MnxIndex, TestInputsIndexWithoutErrors) {
    for (const auto &path : inputs()) {
        SCOPED_TRACE(path.c_str());
        const auto root = model::read_document(read_file(path));
        ASSERT_TRUE(root);
        const auto indexed = model::build_index(*root);
        if (!indexed) {
            for (const auto &d : indexed.error()) ADD_FAILURE() << d.pointer.c_str() << ": " << d.message.c_str();
        }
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
    const auto &index = indexed->index;
    const auto event = [&](std::string_view id) { return *index.find_event(id); };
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
    // Only the missing clef is reported, as a warning.
    ASSERT_EQ(indexed->warnings.size(), 1U);
    EXPECT_EQ(indexed->warnings[0].severity, model::Severity::WARNING);
}

TEST(MnxIndex, RejectsSemanticErrors) {
    const std::string note = R"("notes": [{"pitch": {"step": "C", "octave": 4}}])";
    // Content longer than the bar, and a tuplet whose content overflows its inner value.
    EXPECT_TRUE(contains(
        semantic_errors(with_content(R"({"duration": {"base": "whole"}, "rest": {}}, {"duration": {"base": "quarter"}, "rest": {}})")),
        "/parts/0/measures/0/sequences/0"));
    EXPECT_TRUE(contains(semantic_errors(with_content(R"({"type": "tuplet", "inner": {"duration": {"base": "eighth"}, "multiple": 3},
        "outer": {"duration": {"base": "quarter"}, "multiple": 1}, "content": [{"duration": {"base": "half"}, "rest": {}}]})")),
                         "/parts/0/measures/0/sequences/0/content/0"));
    // Duplicate ids, duplicate map keys (constructed programmatically since read_document rejects them at parse time),
    // a staff the part does not have, and a tie to a missing note.
    {
        model::Root dup_sounds;
        dup_sounds.mnx.version = 1;
        dup_sounds.global.measures.emplace_back();
        dup_sounds.global.sounds.emplace();
        dup_sounds.global.sounds->push_back({"a", model::Sound{}});
        dup_sounds.global.sounds->push_back({"a", model::Sound{}});
        const auto indexed = model::build_index(dup_sounds);
        ASSERT_FALSE(indexed);
        loia::Vec<loia::String> pointers;
        for (const auto &d : indexed.error())
            if (d.severity == model::Severity::ERROR) pointers.push_back(d.pointer);
        EXPECT_TRUE(contains(pointers, "/global/sounds/a"));
    }
    EXPECT_TRUE(
        contains(semantic_errors(with_content(
                     R"({"id": "a", "duration": {"base": "half"}, "rest": {}}, {"id": "a", "duration": {"base": "half"}, "rest": {}})")),
                 "/parts/0/measures/0/sequences/0/content/1"));
    EXPECT_TRUE(contains(semantic_errors(with_content(R"({"duration": {"base": "whole"}, "staff": 2, "rest": {}})")),
                         "/parts/0/measures/0/sequences/0/content/0/staff"));
    EXPECT_TRUE(contains(
        semantic_errors(with_content(
            R"({"duration": {"base": "whole"}, "notes": [{"pitch": {"step": "C", "octave": 4}, "ties": [{"target": "nowhere"}]}]})")),
        "/parts/0/measures/0/sequences/0/content/0/notes/0/ties/0/target"));
    // An event that is neither a rest nor has notes, and a zero denominator.
    EXPECT_TRUE(contains(semantic_errors(with_content(R"({"duration": {"base": "whole"}})")), "/parts/0/measures/0/sequences/0/content/0"));
    EXPECT_TRUE(contains(semantic_errors(with_content(R"({"type": "space", "duration": [1, 0]})")),
                         "/parts/0/measures/0/sequences/0/content/0/duration"));
    // A beam naming an event that does not exist.
    std::string beam(minimal);
    beam.replace(beam.find("\"sequences\""), 0, R"("beams": [{"events": ["x", "y"]}], )");
    beam.replace(beam.find('%'), 1, R"({"id": "x", "duration": {"base": "eighth"}, )" + note + "}");
    EXPECT_TRUE(contains(semantic_errors(beam), "/parts/0/measures/0/beams/0"));
}

TEST(MnxIndex, RejectsValuesTheImporterCannotHandle) {
    // A fraction has exactly two elements.
    rejection(with_content(R"({"type": "space", "duration": [1]})"));
    // A sub-beam names only events of its parent beam.
    std::string beams(minimal);
    beams.replace(beams.find("\"sequences\""), 0, R"("beams": [{"events": ["a", "b"], "beams": [{"events": ["c"]}]}], )");
    beams.replace(beams.find('%'), 1,
                  R"({"id": "a", "duration": {"base": "16th"}, "rest": {}}, {"id": "b", "duration": {"base": "16th"}, "rest": {}},
        {"id": "c", "duration": {"base": "16th"}, "rest": {}}, {"duration": {"base": "half"}, "rest": {}},
        {"duration": {"base": "eighth"}, "rest": {}}, {"duration": {"base": "16th"}, "rest": {}})");
    EXPECT_TRUE(contains(semantic_errors(beams), "/parts/0/measures/0/beams/0/beams/0"));
    // Durations whose sum cannot be represented.
    EXPECT_FALSE(
        semantic_errors(with_content(R"({"type": "space", "duration": [1, 2147483647]}, {"type": "space", "duration": [1, 2147483629]},
        {"type": "space", "duration": [1, 2147483587]}, {"duration": {"base": "quarter"}, "rest": {}})"))
            .empty());
    // Absurd staff counts, octaves and diatonic deltas, and a tempo at an invalid position.
    std::string staves(minimal);
    staves.replace(staves.find("\"measures\": [{\"sequences\""), 0, R"("staves": 10000000, )");
    staves.replace(staves.find('%'), 1, R"({"duration": {"base": "whole"}, "rest": {}})");
    EXPECT_TRUE(contains(semantic_errors(staves), "/parts/0/staves"));
    EXPECT_TRUE(contains(
        semantic_errors(with_content(R"({"duration": {"base": "whole"}, "notes": [{"pitch": {"step": "C", "octave": 2147483647}}]})")),
        "/parts/0/measures/0/sequences/0/content/0/notes/0/pitch/octave"));
    EXPECT_TRUE(contains(
        semantic_errors(with_content(
            R"({"duration": {"base": "whole"}, "notes": [{"pitch": {"step": "C", "octave": 4}, "written": {"diatonicDelta": 2147483647}}]})")),
        "/parts/0/measures/0/sequences/0/content/0/notes/0/written/diatonicDelta"));
    std::string tempo(minimal);
    tempo.replace(tempo.find("\"time\""), 0,
                  R"("tempos": [{"bpm": 120, "value": {"base": "quarter"}, "location": {"fraction": [1, 0]}}], )");
    tempo.replace(tempo.find('%'), 1, R"({"duration": {"base": "whole"}, "rest": {}})");
    EXPECT_TRUE(contains(semantic_errors(tempo), "/global/measures/0/tempos/0/location/fraction"));
}

TEST(MnxIndex, RejectsDegenerateTiesSlursAndSizes) {
    // A tie to a note of its own event, and a slur that ends before it starts.
    EXPECT_TRUE(contains(
        semantic_errors(with_content(
            R"({"duration": {"base": "whole"}, "notes": [{"id": "n", "pitch": {"step": "C", "octave": 4}, "ties": [{"target": "n"}]}]})")),
        "/parts/0/measures/0/sequences/0/content/0/notes/0/ties/0"));
    EXPECT_TRUE(contains(
        semantic_errors(with_content(
            R"({"id": "a", "duration": {"base": "half"}, "rest": {}}, {"id": "b", "duration": {"base": "half"}, "rest": {}, "slurs": [{"target": "a"}]})")),
        "/parts/0/measures/0/sequences/0/content/1/slurs/0/target"));
    // A huge time signature and a needlessly fine position.
    std::string time(minimal);
    time.replace(time.find("\"count\": 4"), 10, "\"count\": 2000000");
    time.replace(time.find('%'), 1, "");
    EXPECT_TRUE(contains(semantic_errors(time), "/global/measures/0/time/count"));
    EXPECT_TRUE(contains(semantic_errors(with_content(R"({"type": "space", "duration": [2147483646, 2147483647]})")),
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
    EXPECT_EQ(spans[1].kind, model::LayoutSpan::Kind::GROUP); // the group sorts before its first staff
    EXPECT_EQ(spans[1].start, 1U);
    EXPECT_EQ(spans[1].end, 2U);
    EXPECT_EQ(spans[1].depth, 0U);                                // a root-level group
    EXPECT_EQ(spans[1].barline, model::BarlineOverride::UNIFIED); // instrument style, one part
    EXPECT_EQ(spans[2].depth, 2U);
    const auto defaults = model::default_layout_spans(root);
    ASSERT_EQ(defaults.size(), 4U);
    EXPECT_EQ(defaults[0].label, "Flute");
    EXPECT_EQ(defaults[1].symbol, model::StaffSymbol::BRACE);
    EXPECT_FALSE(defaults[2].label.has_value());
}
