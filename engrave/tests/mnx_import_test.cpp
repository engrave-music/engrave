// SPDX-License-Identifier: GPL-3.0-only
// Existing upstream project examples retain the repository GPL-3.0-only licence.
#include <cstdio>
#include <string>
#include <vector>

#include <gtest/gtest.h>
#include <loia/span.h>

#include "core_test_env.h"
#include "engrave/src/api/state.h"
#include "engrave/src/score/score_semantic.h"
#include "engraving/dom/masterscore.h"
#include "importexport/mnx/internal/export/mnxexporter.h"
#include "model/document.h"
#include <engrave/engrave.h>
#include <engrave/fs.h>

namespace {
auto &engine = engrave::test::core_env().engine;
const loia::String data = engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "src/importexport/mnx/tests/data/project_examples");
using Json = music::Json;

Json events(engrave::Document &doc) { return music::json_at(music::semantic_dump(engrave::DocumentAccess::master_score(doc)), "events"); }

// The MSCX reader subdivides gap rests (including the historical 1/3-tick
// rounding in tupletHiddenRest). Compare sounding events with all their note,
// duration, tie, lyric and articulation semantics; byte/path equality below
// still compares the complete event dump, including every imported rest.
Json sounding_events(const Json &dump) {
    loia::JsonArray out_staves;
    for (const auto &staff : dump.elements()) {
        loia::JsonArray out_voices;
        for (const auto &voice : staff.elements()) {
            loia::JsonArray notes;
            for (const auto &event : voice.elements())
                if (music::json_as<loia::String>(music::json_at(event, "kind")) == "chord") notes.push_back(event);
            out_voices.push_back(loia::move(notes));
        }
        out_staves.push_back(loia::move(out_voices));
    }
    return Json(loia::move(out_staves));
}

TEST(MnxImport, UpstreamSemanticReferences) {
    unsigned count = 0;
    const auto entries = engrave::fs::list_directory(data);
    ASSERT_TRUE(entries);
    for (const auto &entry : *entries) {
        if (engrave::fs::extension(entry.path) != ".mnx") continue;
        ++count;
        SCOPED_TRACE(entry.name.c_str());
        auto opened = engine->open(entry.path);
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        const loia::StrView stem = engrave::fs::stem(entry.path);
        auto reference = engine->open(engrave::fs::join(data, loia::String(stem) + "_ref.mscx"));
        ASSERT_TRUE(reference) << reference.error().message.c_str();
        if (stem == "tupletHiddenRest") {
            // This retained MSCX reference loses A4 at tick 1280 when the native
            // reader fills its leading tuplet gap. Use the MNX source's explicit
            // two 3:2 groups as the independent oracle, without changing that reader.
            const auto dump = events(**opened);
            loia::JsonArray actual;
            for (unsigned voice = 0; voice < 2; ++voice)
                for (const auto &event : dump[0][voice].elements())
                    if (music::json_as<loia::String>(music::json_at(event, "kind")) == "chord")
                        actual.push_back(music::json_array_of(voice, music::json_at(event, "tick"), music::json_at(event, "ticks"),
                                                              music::json_at(music::json_at(event, "notes")[0], "pitch")));
            const Json expected = music::json_array_of(music::json_array_of(0, 320, 320, 74), music::json_array_of(0, 640, 320, 72),
                                                       music::json_array_of(0, 960, 320, 72), music::json_array_of(0, 1280, 320, 69),
                                                       music::json_array_of(0, 1600, 320, 67), music::json_array_of(1, 0, 320, 64),
                                                       music::json_array_of(1, 320, 640, 65));
            EXPECT_TRUE(music::json_equal(Json(loia::move(actual)), expected));
            EXPECT_EQ(music::json_as<loia::String>(music::json_at(dump[0][0][0], "kind")), "rest");
            EXPECT_EQ(music::json_as<int>(music::json_at(dump[0][0][0], "ticks")), 320);
            const auto voice1 = dump[0][1].elements();
            ASSERT_FALSE(voice1.empty());
            EXPECT_EQ(music::json_as<int>(music::json_at(voice1.back(), "ticks")), 960);
            EXPECT_TRUE(
                music::json_equal(music::json_at(music::json_at(dump[0][0][2], "notes")[0], "tieTo"), music::json_array_of(960, 0, 72)));
        } else {
            EXPECT_TRUE(music::json_equal(sounding_events(events(**opened)), sounding_events(events(**reference))));
        }
        // Byte input without a name exercises JSON content detection.
        const auto bytes = engrave::fs::read_file_bytes(entry.path);
        ASSERT_TRUE(bytes);
        auto sniffed = engine->open(bytes->as_span());
        ASSERT_TRUE(sniffed) << sniffed.error().message.c_str();
        EXPECT_TRUE(music::json_equal(events(**opened), events(**sniffed)));
    }
    EXPECT_EQ(count, 37u);
}

TEST(MnxImport, IndependentSemanticOracle) {
    auto opened = engine->open(engrave::fs::join(engrave::fs::parent_path(data), "engine/two-notes.mnx"));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    const auto all_events = events(**opened);
    const auto dump = all_events[0][0];
    ASSERT_EQ(dump.size(), 2u);
    for (unsigned i = 0; i < 2; ++i) {
        EXPECT_EQ(music::json_as<loia::String>(music::json_at(dump[i], "kind")), "chord");
        EXPECT_EQ(music::json_as<int>(music::json_at(dump[i], "tick")), static_cast<int>(i * 960));
        EXPECT_EQ(music::json_as<int>(music::json_at(dump[i], "ticks")), 960);
        EXPECT_EQ(music::json_as<int>(music::json_at(music::json_at(dump[i], "notes")[0], "pitch")), i == 0 ? 60 : 62);
    }
}

// Optional directory for the exported MNX files; the engine gate also validates
// them with an independent draft 2020-12 schema validator.
auto &mnx_out = engrave::test::core_env().mnx_out;

// Compare the importer-supported core independently of engraving/layout details:
// every chord with its pitches and every rest, each with its position and length.
Json core_content(engrave::Document &doc) {
    const auto dump = music::semantic_dump(engrave::DocumentAccess::master_score(doc));
    const auto &events_arr = music::json_at(dump, "events");
    loia::JsonArray notes;
    loia::JsonArray rests;
    for (size_t staff = 0; staff < events_arr.size(); ++staff)
        for (size_t voice = 0; voice < events_arr[staff].size(); ++voice)
            for (const auto &event : events_arr[staff][voice].elements()) {
                const auto kind = music::json_as<loia::StrView>(music::json_at(event, "kind"));
                if (kind == "rest") {
                    rests.push_back(music::json_array_of(staff, voice, music::json_at(event, "tick"), music::json_at(event, "ticks")));
                    continue;
                }
                if (kind != "chord") continue;
                loia::JsonArray pitches;
                for (const auto &note : music::json_at(event, "notes").elements()) pitches.push_back(music::json_at(note, "pitch"));
                notes.push_back(
                    music::json_array_of(staff, voice, music::json_at(event, "tick"), music::json_at(event, "ticks"), loia::move(pitches)));
            }
    loia::JsonObject result;
    result.set("parts", music::json_at(dump, "parts").size());
    result.set("measures", music::json_at(dump, "measures").size());
    result.set("notes", loia::move(notes));
    result.set("rests", loia::move(rests));
    return Json(loia::move(result));
}

TEST(MnxExport, SchemaAndCoreRoundtrip) {
    const auto references = engrave::fs::join(engrave::fs::parent_path(data), "mscx_reference_examples");
    for (const char *fixture : {"hello-world", "two-bar-c-major-scale", "three-note-chord-and-half-rest", "dotted-notes", "grand-staff",
                                "parts", "multiple-voices", "tuplets"}) {
        SCOPED_TRACE(fixture);
        auto opened = engine->open(engrave::fs::join(references, loia::String(fixture) + "_ref.mscx"));
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        const auto before = core_content(**opened);
        ASSERT_FALSE(music::json_at(before, "notes").empty());
        mu::iex::mnxio::MnxExporter exporter(engrave::DocumentAccess::master_score(**opened));
        const auto result = exporter.export_mnx();
        ASSERT_TRUE(result) << result.error().c_str();
        const loia::String bytes = mu::iex::mnxio::model::write_document(exporter.document());
        // The written document must read back and pass the semantic rules.
        const auto reloaded = mu::iex::mnxio::model::load_document(bytes);
        ASSERT_TRUE(reloaded) << reloaded.error().message.c_str();
        if (!mnx_out.empty()) {
            const auto written = engrave::fs::write_file_string(engrave::fs::join(mnx_out, loia::String(fixture) + ".mnx"), bytes);
            ASSERT_TRUE(written);
        }
        auto imported = engine->open(loia::as_bytes(loia::Span<const char>(bytes.data(), bytes.size())), {.format = engrave::Format::MNX});
        ASSERT_TRUE(imported) << imported.error().message.c_str();
        EXPECT_TRUE(music::json_equal(core_content(**imported), before));
    }
}

// Every project example, and a percussion score with notes its drumset does not define,
// re-export to a document that loads again.
TEST(MnxExport, ProjectExamplesExportLoadableDocuments) {
    std::vector<loia::String> inputs;
    const auto entries = engrave::fs::list_directory(data);
    ASSERT_TRUE(entries);
    for (const auto &entry : *entries)
        if (engrave::fs::extension(entry.path) == ".mnx") inputs.push_back(entry.path);
    inputs.push_back(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/named_noteheads_perc.musicxml"));
    unsigned count = 0;
    for (const auto &path : inputs) {
        const loia::StrView fname = engrave::fs::filename(path);
        SCOPED_TRACE(std::string(fname.data(), fname.size()));
        auto opened = engine->open(path);
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        mu::iex::mnxio::MnxExporter exporter(engrave::DocumentAccess::master_score(**opened));
        ASSERT_TRUE(exporter.export_mnx());
        const auto reloaded = mu::iex::mnxio::model::load_document(mu::iex::mnxio::model::write_document(exporter.document()));
        EXPECT_TRUE(reloaded) << (reloaded ? "" : reloaded.error().message.c_str());
        ++count;
    }
    EXPECT_GE(count, 30U);
}

// A tuplet MuseScore cannot represent is imported without it (it used to unbalance the importer).
TEST(MnxImport, UnrepresentableTuplet) {
    const std::string input =
        R"({"mnx":{"version":1},"global":{"measures":[{"time":{"count":4,"unit":4}}]},"parts":[{"measures":[{"sequences":[
        {"content":[{"type":"tuplet","inner":{"multiple":2,"duration":{"base":"quarter"}},"outer":{"multiple":1,"duration":{"base":"quarter","dots":5}},
        "content":[{"duration":{"base":"quarter"},"notes":[{"pitch":{"step":"C","octave":5}}]},{"duration":{"base":"quarter"},"notes":[{"pitch":{"step":"D","octave":5}}]}]},
        {"duration":{"base":"half"},"rest":{}},{"duration":{"base":"128th"},"rest":{}}]}]}]}]})";
    EXPECT_TRUE(engine->open(loia::as_bytes(loia::Span<const char>(input)), {.format = engrave::Format::MNX}));
}

// Valid documents with content MuseScore cannot represent as written import without failing:
// content under a measure repeat, a space-only tuplet inside a tuplet, a three-event tremolo,
// and a gap no single note value spells.
TEST(MnxImport, UnrepresentableContentImports) {
    const auto open = [](const std::string &content, const std::string &measure_extra = "") {
        // The case goes in the second measure, so a measure repeat there has a measure to repeat.
        const std::string input = R"({"mnx":{"version":1},"global":{"measures":[{"time":{"count":4,"unit":4}},{}]},"parts":[{"measures":[)"
                                  R"({"sequences":[]},{)" +
                                  measure_extra + R"("sequences":[{"content":[)" + content + R"(]}]}]}]})";
        auto opened = engine->open(loia::as_bytes(loia::Span<const char>(input)), {.format = engrave::Format::MNX});
        EXPECT_TRUE(opened) << (opened ? "" : opened.error().message.c_str()) << "\n" << input;
    };
    const std::string chord =
        R"({"id":"e1","duration":{"base":"quarter"},"notes":[{"id":"n1","pitch":{"step":"C","octave":4}},{"id":"n2","pitch":{"step":"E","octave":4}}]})";
    const std::string rest3 = R"({"duration":{"base":"half","dots":1},"rest":{}})";
    open(chord + "," + rest3,
         R"("measureRepeat":{"number":1},"arpeggios":[{"position":{"fraction":[0,1]},"span":{"start":"n1","end":"n2"}}],)");
    open(
        R"({"type":"tuplet","inner":{"duration":{"base":"eighth"},"multiple":3},"outer":{"duration":{"base":"quarter"},"multiple":1},"content":[)"
        R"({"duration":{"base":"eighth"},"rest":{}},{"type":"tuplet","inner":{"duration":{"base":"16th"},"multiple":3},"outer":{"duration":{"base":"eighth"},"multiple":1},)"
        R"("content":[{"type":"space","duration":[3,16]}]},{"duration":{"base":"eighth"},"rest":{}}]},)" +
        rest3);
    open(
        R"({"type":"tremolo","marks":2,"outer":{"duration":{"base":"16th"},"multiple":3},"content":[)"
        R"({"duration":{"base":"eighth","dots":1},"notes":[{"pitch":{"step":"C","octave":4}}]},{"duration":{"base":"eighth","dots":1},"notes":[{"pitch":{"step":"D","octave":4}}]},)"
        R"({"duration":{"base":"eighth","dots":1},"notes":[{"pitch":{"step":"E","octave":4}}]}]},{"type":"space","duration":[13,16]})");
    open(R"({"type":"space","duration":[5,8]},{"duration":{"base":"quarter","dots":1},"rest":{}})");
}

TEST(MnxImport, InvalidInputAndRecovery) {
    for (const std::string input :
         {"{", "{}", "{\"mnx\":{\"version\":27}}", "{\"mnx\":{\"version\":27},\"global\":{\"measures\":[]},\"parts\":[]}"}) {
        auto opened = engine->open(loia::as_bytes(loia::Span<const char>(input)), {.format = engrave::Format::MNX});
        EXPECT_FALSE(opened);
        if (!opened) EXPECT_EQ(opened.error().code, engrave::ErrorCode::INVALID_INPUT);
    }
    EXPECT_TRUE(engine->open(engrave::fs::join(data, "tupletSimple.mnx")));
}
} // namespace
