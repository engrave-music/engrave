// SPDX-License-Identifier: GPL-3.0-only
// The MNX document model: every MNX test input reads, round-trips and indexes; reading rejects
// schema violations with a located error, and indexing rejects semantic ones.

#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.fs;
import engrave.mnx.model;
import engrave.test_source;

namespace model = mu::iex::mnxio::model;

namespace {

const loia::String data = engrave::fs::join(engrave::test::source_root(), "src/importexport/mnx/tests/data");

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
    CHECK(!result, "{}", loia::String(text).c_str());
    return result ? loia::String() : result.error().message;
}

model::Root parse(loia::StrView text) {
    auto root = model::read_document(text);
    CHECK(root, "{}", root.error().message.c_str());
    return root ? *loia::move(root) : model::Root{};
}

loia::Vec<loia::String> semantic_errors(const model::Root &root) {
    const auto indexed = model::build_index(root);
    CHECK(!indexed);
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

TEST("MnxModel/TestInputsReadAndRoundTrip") {
    const auto files = inputs();
    REQUIRE(files.size() >= 30U);
    for (const auto &path : files) {
        INFO("{}", path.c_str());
        const auto first = model::read_document(read_file(path));
        REQUIRE(first, "{}", first.error().message.c_str());
        const loia::String written = model::write_document(*first);
        const auto second = model::read_document(written);
        REQUIRE(second, "{}", second.error().message.c_str());
        CHECK(model::write_document(*second) == written);
    }
}

TEST("MnxModel/ContentAlternativesFollowTheirType") {
    // An element without "type" is an event even when its keys also fit a space.
    const auto root = model::read_document(with_content(R"({"duration": {"base": "half"}},
        {"type": "space", "duration": [1, 4]},
        {"type": "event", "duration": {"base": "quarter"}, "rest": {}},
        {"type": "grace", "content": [{"type": "event", "duration": {"base": "eighth"}, "notes": [{"pitch": {"step": "C", "octave": 4}}]}]},
        {"type": "tuplet", "inner": {"duration": {"base": "eighth"}, "multiple": 3}, "outer": {"duration": {"base": "quarter"}, "multiple": 1},
         "content": [{"duration": {"base": "eighth"}, "rest": {}}]})"));
    REQUIRE(root, "{}", root.error().message.c_str());
    const auto &content = root->parts[0].measures[0].sequences[0].content;
    REQUIRE(content.size() == 5U);
    CHECK((content[0].is<model::Event>()));
    CHECK((content[1].is<model::Space>()));
    CHECK((content[1].get<model::Space>().duration) == (model::Fraction{1, 4}));
    CHECK((content[2].is<model::Event>()));
    CHECK((content[3].is<model::Grace>()));
    CHECK((content[4].is<model::Tuplet>()));
    CHECK((content[4].get<model::Tuplet>().content[0].is<model::Event>()));
}

TEST("MnxModel/RejectsSchemaViolations") {
    CHECK(rejection(R"({"mnx": {"version": 1}, "parts": []})").contains("MissingKey"));
    CHECK(rejection(with_content(R"({"duration": {"base": "whole"}, "rest": {}, "colour": "red"})")).contains("UnknownKey"));
    rejection(with_content(R"({"duration": {"base": "whole", "dots": "1"}, "rest": {}})"));
    rejection(with_content(R"({"duration": {"base": "sixteenth"}, "rest": {}})"));
    rejection(with_content(R"({"type": "chord", "duration": {"base": "whole"}})"));
    rejection(with_content(R"({"type": "space", "duration": {"base": "whole"}})"));
    CHECK(rejection(with_content(R"({"id": "has space", "duration": {"base": "whole"}, "rest": {}})")).contains("id must be"));
    rejection(with_content(R"({"id": "", "duration": {"base": "whole"}, "rest": {}})"));
    CHECK(rejection(replace_first(minimal, "\"unit\": 4", "\"unit\": 3")).contains("time.unit"));
    CHECK(rejection(R"({"mnx": {"version": 1}, "global": {"measures": [{}], "sounds": {"a": {}, "a": {}}}, "parts": []})")
              .contains("DuplicateKey"));
    // Integers reject fractional, exponent, and out-of-range values.
    CHECK(rejection(with_content(R"({"duration": {"base": "whole", "dots": 1.0}, "rest": {}})")).contains("ExpectedInt"));
    const loia::String sci_int = rejection(with_content(R"({"duration": {"base": "whole", "dots": 1e2}, "rest": {}})"));
    CHECK(sci_int.contains("ExpectedInt"), "{}", sci_int.c_str());
    CHECK(sci_int.contains("duration.dots"), "{}", sci_int.c_str());
    CHECK(rejection(with_content(R"({"duration": {"base": "whole", "dots": 5e-1}, "rest": {}})")).contains("ExpectedInt"));
    rejection(with_content(R"({"duration": {"base": "whole", "dots": 18446744073709551615}, "rest": {}})"));
    rejection(with_content(R"({"type": "space", "duration": []})"));
    rejection(with_content(R"({"type": "space", "duration": [1, 2, 3]})"));
    rejection(with_content(whole_rest) + " {}");
}

TEST("MnxModel/AcceptsTheDocumentedLeniencies") {
    CHECK(model::read_document("\xEF\xBB\xBF" + with_content(whole_rest)));
    CHECK(model::read_document(with_content(R"({"duration": {"base": "whole"}, "rest": {}, "staff": null})")));
    CHECK(model::read_document(with_content(R"({"_c": "note", "_x": {"v": {"a": [1]}}, "duration": {"base": "whole"}, "rest": {}})")));
}

TEST("MnxModel/ErrorsAreLocated") {
    const loia::String text = with_content(R"({"duration": {"base": "whole"}, "rest": {}},
      {"type": "tuplet", "inner": {"duration": {"base": "eighth"}, "multiple": 3}, "outer": {"duration": {"base": "quarter"}, "multiple": 1},
       "content": [{"duration": {"base": "eighth"}, "rest": {}, "bogus": 1}]})");
    const auto result = model::read_document(text);
    REQUIRE(!result);
    CHECK(text.substr(result.error().offset, 5) == "bogus", "{}", result.error().message.c_str());
    CHECK(result.error().message.starts_with("6:"), "{}", result.error().message.c_str());
    CHECK(result.error().message.contains("UnknownKey"), "{}", result.error().message.c_str());

    const loia::String bom = loia::String("\xEF\xBB\xBF") + text + "outside the view";
    const auto bounded = model::read_document(bom.view().substr(0, text.size() + 3));
    REQUIRE(!bounded);
    CHECK(bounded.error().offset == result.error().offset + 3);
    CHECK(bounded.error().message == result.error().message);
}

TEST("MnxModel/ReadsBoundedDocument") {
    const loia::String text = with_content(whole_rest);
    const loia::String buffer = text + "trailing data";
    CHECK(model::read_document(buffer.view().substr(0, text.size())));
    CHECK(!model::read_document(buffer));
    CHECK(!model::read_document(buffer.view().substr(0, text.size() - 1)));

    // Exact-size heap allocations with no trailing NUL catch over-reads under ASan.
    auto check_exact = [](loia::StrView sample, bool expect_ok) {
        loia::Vec<char> exact(sample.begin(), sample.end());
        const auto parsed = model::read_document(loia::StrView(exact.data(), exact.size()));
        CHECK(parsed.is_ok() == expect_ok, "{}", loia::String(sample).c_str());
    };
    check_exact(text, true);
    check_exact(text + "  \n\t", true);
    check_exact(text.view().substr(0, text.size() - 1), false);
    check_exact(" \n\t", false);
    check_exact(loia::String("\xEF\xBB\xBF") + text + "!", false);
}

TEST("MnxIndex/TestInputsIndexWithoutErrors") {
    for (const auto &path : inputs()) {
        INFO("{}", path.c_str());
        const auto root = model::read_document(read_file(path));
        REQUIRE(root);
        const auto indexed = model::build_index(*root);
        if (!indexed)
            for (const auto &d : indexed.error()) CHECK(false, "{}: {}", d.pointer.c_str(), d.message.c_str());
    }
}

TEST("MnxIndex/EventTimingFollowsTupletsAndGraces") {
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
    REQUIRE(indexed);
    const auto event = [&](loia::StrView id) { return *indexed->index.find_event(id); };
    CHECK(event("g1").grace_index == 2U);
    CHECK(event("g2").grace_index == 1U);
    CHECK(event("g2").container == model::EventContainer::GRACE);
    CHECK(event("g2").duration == model::Rational(0));
    CHECK(event("q").start == model::Rational(0));
    CHECK(event("q").grace_index == 0U);
    CHECK(event("t1").start == model::Rational(1, 4));
    CHECK(event("t2").start == model::Rational(1, 3));
    CHECK(event("t3").duration == model::Rational(1, 12));
    CHECK(event("t3").container == model::EventContainer::TUPLET);
    CHECK(event("last").start == model::Rational(3, 4));
    CHECK(event("last").pointer == "/parts/0/measures/0/sequences/0/content/4");
    REQUIRE(indexed->warnings.size() == 1U);
    CHECK(indexed->warnings[0].severity == model::Severity::WARNING);
}

// Only validate() and load_document() pair a root with its index: there is no default, copy or
// field-wise construction, so arbitrary root/index pairs do not compile.
static_assert(!loia::is_default_constructible_v<model::ValidatedMnxIndex>);
static_assert(!loia::is_copy_constructible_v<model::ValidatedMnxIndex>);
static_assert(!loia::is_copy_assignable_v<model::ValidatedMnxIndex>);
static_assert(!loia::is_constructible_v<model::ValidatedMnxIndex, model::Root, model::Index, loia::Vec<model::Diagnostic>>);
static_assert(!loia::is_constructible_v<model::ValidatedMnxIndex, const model::Root &, const model::Index &>);
static_assert(!loia::is_constructible_v<model::ValidatedMnxIndex, model::Indexed>);
static_assert(loia::is_nothrow_move_constructible_v<model::ValidatedMnxIndex>);

TEST("MnxValidated/OwnsTheRootItIndexes") {
    auto validated = model::validate(parse(with_content(R"({"id": "e", "duration": {"base": "whole"}, "rest": {}})")));
    REQUIRE(validated);
    const model::EventEntry *entry = validated->find_event("e");
    REQUIRE(entry);
    const model::Root *root = &validated->root();
    // The checked lookups find entities of this document and report everything else as absent.
    CHECK(validated->find_event(*entry->event) == entry);
    CHECK(!validated->find_event("missing"));
    CHECK(!validated->find_note("missing"));
    CHECK(!validated->find_kit_note("missing"));
    CHECK(!validated->find_beam("e"));
    CHECK(!validated->find_measure("missing"));
    CHECK(!validated->find_part("missing"));
    model::Event foreign{};
    CHECK(!validated->find_event(foreign));
    CHECK(validated->measure_length(0) == model::Rational(1));
    CHECK(validated->measure_length(7) == model::Rational(1));
    CHECK(!validated->current_key(7));
    // Moving keeps the indexed root in place, so entries stay valid.
    model::ValidatedMnxIndex moved = loia::move(*validated);
    CHECK(&moved.root() == root);
    CHECK(moved.find_event("e") == entry);
    CHECK(moved.find_event(*entry->event) == entry);
}

TEST("MnxValidated/RejectsUnresolvableDocuments") {
    const auto errors = [](loia::StrView text) {
        loia::Vec<loia::String> pointers;
        auto validated = model::validate(parse(text));
        CHECK(!validated, "{}", loia::String(text).c_str());
        if (!validated)
            for (const auto &d : validated.error())
                if (d.severity == model::Severity::ERROR) pointers.push_back(d.pointer);
        return pointers;
    };
    // Unmatched destination IDs: slur, tie and beam targets, hairpin and ottava end measures.
    CHECK(contains(errors(with_content(R"({"duration": {"base": "whole"}, "rest": {}, "slurs": [{"target": "nowhere"}]})")),
                   "/parts/0/measures/0/sequences/0/content/0/slurs/0/target"));
    CHECK(contains(errors(with_content(R"({"duration": {"base": "whole"}, "notes": [{"pitch": {"step": "C", "octave": 4},
        "ties": [{"target": "nowhere"}]}]})")),
                   "/parts/0/measures/0/sequences/0/content/0/notes/0/ties/0/target"));
    CHECK(contains(errors(replace_first(insert_before(minimal, "\"sequences\"", R"("beams": [{"events": ["nowhere", "e"]}], )"), "%",
                                        R"({"id": "e", "duration": {"base": "whole"}, "rest": {}})")),
                   "/parts/0/measures/0/beams/0"));
    CHECK(
        contains(errors(replace_first(insert_before(minimal, "\"sequences\"", R"("dynamics": [{"type": "gradual", "wedgeType": "increasing",
        "position": {"fraction": [0, 1]}, "end": {"measure": "nowhere", "position": {"fraction": [1, 2]}}}], )"),
                                      "%", whole_rest)),
                 "/parts/0/measures/0/dynamics/0/end/measure"));
    CHECK(
        contains(errors(replace_first(insert_before(minimal, "\"sequences\"", R"("ottavas": [{"value": 1, "position": {"fraction": [0, 1]},
        "end": {"measure": "nowhere", "position": {"fraction": [1, 2]}}}], )"),
                                      "%", whole_rest)),
                 "/parts/0/measures/0/ottavas/0/end/measure"));
    // Invalid staff endpoints: a sequence, an event and a clef on staves the part does not have.
    CHECK(!errors(replace_first(replace_first(minimal, "\"sequences\": [{", "\"sequences\": [{\"staff\": 3, "), "%", whole_rest)).empty());
    CHECK(contains(errors(with_content(R"({"duration": {"base": "whole"}, "staff": 0, "rest": {}})")),
                   "/parts/0/measures/0/sequences/0/content/0/staff"));
    CHECK(!errors(replace_first(
                      insert_before(minimal, "\"sequences\"", R"("clefs": [{"staff": 2, "clef": {"sign": "G", "staffPosition": -2}}], )"),
                      "%", whole_rest))
               .empty());
    // A part with a different number of measures than the global measure list.
    CHECK(contains(errors(replace_first(replace_first(minimal, "{\"sequences\": [{\"content\": [%]}]}",
                                                      "{\"sequences\": [{\"content\": [%]}]}, {\"sequences\": []}"),
                                        "%", whole_rest)),
                   "/parts/0"));
    // Malformed nested content: a tuplet inside a tuplet whose content overflows it.
    CHECK(!errors(with_content(R"({"type": "tuplet", "inner": {"duration": {"base": "eighth"}, "multiple": 3},
        "outer": {"duration": {"base": "quarter"}, "multiple": 1}, "content": [
          {"type": "tuplet", "inner": {"duration": {"base": "16th"}, "multiple": 3}, "outer": {"duration": {"base": "eighth"}, "multiple": 1},
           "content": [{"duration": {"base": "quarter"}, "rest": {}}]},
          {"duration": {"base": "quarter"}, "rest": {}}]}, {"duration": {"base": "half", "dots": 1}, "rest": {}})"))
               .empty());
}

TEST("MnxIndex/RejectsSemanticErrors") {
    CHECK(has_error(with_content(R"({"duration": {"base": "whole"}, "rest": {}}, {"duration": {"base": "quarter"}, "rest": {}})"),
                    "/parts/0/measures/0/sequences/0"));
    CHECK(has_error(with_content(R"({"type": "tuplet", "inner": {"duration": {"base": "eighth"}, "multiple": 3},
        "outer": {"duration": {"base": "quarter"}, "multiple": 1}, "content": [{"duration": {"base": "half"}, "rest": {}}]})"),
                    "/parts/0/measures/0/sequences/0/content/0"));
    // Duplicate map keys constructed programmatically since read_document rejects them at parse time.
    model::Root dup_sounds;
    dup_sounds.mnx.version = 1;
    dup_sounds.global.measures.emplace_back();
    dup_sounds.global.sounds.emplace();
    dup_sounds.global.sounds->push_back({"a", model::Sound{}});
    dup_sounds.global.sounds->push_back({"a", model::Sound{}});
    CHECK(contains(semantic_errors(dup_sounds), "/global/sounds/a"));

    CHECK(has_error(
        with_content(R"({"id": "a", "duration": {"base": "half"}, "rest": {}}, {"id": "a", "duration": {"base": "half"}, "rest": {}})"),
        "/parts/0/measures/0/sequences/0/content/1"));
    CHECK(has_error(with_content(R"({"duration": {"base": "whole"}, "staff": 2, "rest": {}})"),
                    "/parts/0/measures/0/sequences/0/content/0/staff"));
    CHECK(has_error(
        with_content(
            R"({"duration": {"base": "whole"}, "notes": [{"pitch": {"step": "C", "octave": 4}, "ties": [{"target": "nowhere"}]}]})"),
        "/parts/0/measures/0/sequences/0/content/0/notes/0/ties/0/target"));
    CHECK(has_error(with_content(R"({"duration": {"base": "whole"}})"), "/parts/0/measures/0/sequences/0/content/0"));
    CHECK(has_error(with_content(R"({"type": "space", "duration": [1, 0]})"), "/parts/0/measures/0/sequences/0/content/0/duration"));
    const loia::String beam =
        replace_first(insert_before(minimal, "\"sequences\"", R"("beams": [{"events": ["x", "y"]}], )"), "%",
                      R"({"id": "x", "duration": {"base": "eighth"}, "notes": [{"pitch": {"step": "C", "octave": 4}}]})");
    CHECK(has_error(beam, "/parts/0/measures/0/beams/0"));
}

TEST("MnxIndex/RejectsValuesTheImporterCannotHandle") {
    rejection(with_content(R"({"type": "space", "duration": [1]})"));
    const loia::String beams =
        replace_first(insert_before(minimal, "\"sequences\"", R"("beams": [{"events": ["a", "b"], "beams": [{"events": ["c"]}]}], )"), "%",
                      R"({"id": "a", "duration": {"base": "16th"}, "rest": {}}, {"id": "b", "duration": {"base": "16th"}, "rest": {}},
        {"id": "c", "duration": {"base": "16th"}, "rest": {}}, {"duration": {"base": "half"}, "rest": {}},
        {"duration": {"base": "eighth"}, "rest": {}}, {"duration": {"base": "16th"}, "rest": {}})");
    CHECK(has_error(beams, "/parts/0/measures/0/beams/0/beams/0"));
    CHECK(!semantic_errors(with_content(R"({"type": "space", "duration": [1, 2147483647]}, {"type": "space", "duration": [1, 2147483629]},
        {"type": "space", "duration": [1, 2147483587]}, {"duration": {"base": "quarter"}, "rest": {}})"))
               .empty());
    CHECK(has_error(replace_first(insert_before(minimal, "\"measures\": [{\"sequences\"", R"("staves": 10000000, )"), "%", whole_rest),
                    "/parts/0/staves"));
    CHECK(has_error(with_content(R"({"duration": {"base": "whole"}, "notes": [{"pitch": {"step": "C", "octave": 2147483647}}]})"),
                    "/parts/0/measures/0/sequences/0/content/0/notes/0/pitch/octave"));
    CHECK(has_error(
        with_content(
            R"({"duration": {"base": "whole"}, "notes": [{"pitch": {"step": "C", "octave": 4}, "written": {"diatonicDelta": 2147483647}}]})"),
        "/parts/0/measures/0/sequences/0/content/0/notes/0/written/diatonicDelta"));
    const loia::String tempo = replace_first(
        insert_before(minimal, "\"time\"", R"("tempos": [{"bpm": 120, "value": {"base": "quarter"}, "location": {"fraction": [1, 0]}}], )"),
        "%", whole_rest);
    CHECK(has_error(tempo, "/global/measures/0/tempos/0/location/fraction"));
}

TEST("MnxIndex/RejectsDegenerateTiesSlursAndSizes") {
    CHECK(has_error(
        with_content(
            R"({"duration": {"base": "whole"}, "notes": [{"id": "n", "pitch": {"step": "C", "octave": 4}, "ties": [{"target": "n"}]}]})"),
        "/parts/0/measures/0/sequences/0/content/0/notes/0/ties/0"));
    CHECK(has_error(
        with_content(
            R"({"id": "a", "duration": {"base": "half"}, "rest": {}}, {"id": "b", "duration": {"base": "half"}, "rest": {}, "slurs": [{"target": "a"}]})"),
        "/parts/0/measures/0/sequences/0/content/1/slurs/0/target"));
    CHECK(has_error(replace_first(replace_first(minimal, "\"count\": 4", "\"count\": 2000000"), "%", ""), "/global/measures/0/time/count"));
    CHECK(has_error(with_content(R"({"type": "space", "duration": [2147483646, 2147483647]})"),
                    "/parts/0/measures/0/sequences/0/content/0/duration"));
}

TEST("MnxIndex/OttavaShiftsCoverTheirSpan") {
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
    REQUIRE(indexed, "{}", indexed.error().front().message.c_str());
    CHECK(indexed->index.find_event("a")->ottava_shift == 0);
    CHECK(indexed->index.find_event("b")->ottava_shift == -1);
    CHECK(indexed->index.find_event("c")->ottava_shift == 0);
    CHECK(model::current_time(root, indexed->index, 1)->count == 2); // inherited from m1
}

TEST("MnxLayout/SpansOfNestedGroupsAndDefaults") {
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
    REQUIRE(layout != nullptr);
    const auto spans = model::layout_spans(*layout);
    REQUIRE(spans.size() == 4U);
    CHECK(spans[0].kind == model::LayoutSpan::Kind::STAFF);
    CHECK(spans[1].kind == model::LayoutSpan::Kind::GROUP);
    CHECK(spans[1].start == 1U);
    CHECK(spans[1].end == 2U);
    CHECK(spans[1].depth == 0U);
    CHECK(spans[1].barline == model::BarlineOverride::UNIFIED);
    CHECK(spans[2].depth == 2U);
    const auto defaults = model::default_layout_spans(root);
    REQUIRE(defaults.size() == 4U);
    CHECK(defaults[0].label == "Flute");
    CHECK(defaults[1].symbol == model::StaffSymbol::BRACE);
    CHECK(!defaults[2].label.has_value());
}
