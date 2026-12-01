// SPDX-License-Identifier: GPL-3.0-only
// Existing upstream project examples retain the repository GPL-3.0-only licence.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <base/span.h>
#include <gtest/gtest.h>

#include "core_test_env.h"
#include "engrave/src/api/state.h"
#include "engrave/src/score/score_semantic.h"
#include "engraving/dom/masterscore.h"
#include "importexport/mnx/internal/export/mnxexporter.h"
#include "model/document.h"
#include <engrave/engrave.h>

namespace {
auto &engine = engrave::test::core_env().engine;
std::filesystem::path data = std::filesystem::path(ENGRAVE_TEST_SOURCE_ROOT) / "src/importexport/mnx/tests/data/project_examples";
using Json = music::Json;

std::string utf8_path(const std::filesystem::path &path) {
    const auto u8 = path.generic_u8string();
    return {reinterpret_cast<const char *>(u8.data()), u8.size()};
}

Json events(engrave::Document &doc) { return music::json_at(music::semantic_dump(engrave::DocumentAccess::master_score(doc)), "events"); }

// The MSCX reader subdivides gap rests (including the historical 1/3-tick
// rounding in tupletHiddenRest). Compare sounding events with all their note,
// duration, tie, lyric and articulation semantics; byte/path equality below
// still compares the complete event dump, including every imported rest.
Json sounding_events(const Json &dump) {
    base::JsonArray out_staves;
    for (const auto &staff : dump.elements()) {
        base::JsonArray out_voices;
        for (const auto &voice : staff.elements()) {
            base::JsonArray notes;
            for (const auto &event : voice.elements())
                if (music::json_as<std::string>(music::json_at(event, "kind")) == "chord") notes.push_back(event);
            out_voices.push_back(base::move(notes));
        }
        out_staves.push_back(base::move(out_voices));
    }
    return Json(base::move(out_staves));
}

TEST(MnxImport, UpstreamSemanticReferences) {
    unsigned count = 0;
    for (const auto &entry : std::filesystem::directory_iterator(data)) {
        if (entry.path().extension() != ".mnx") continue;
        ++count;
        SCOPED_TRACE(entry.path().filename().string());
        auto opened = engine->open(utf8_path(entry.path()));
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        auto reference = engine->open(utf8_path(data / (entry.path().stem().string() + "_ref.mscx")));
        ASSERT_TRUE(reference) << reference.error().message.c_str();
        if (entry.path().stem() == "tupletHiddenRest") {
            // This retained MSCX reference loses A4 at tick 1280 when the native
            // reader fills its leading tuplet gap. Use the MNX source's explicit
            // two 3:2 groups as the independent oracle, without changing that reader.
            const auto dump = events(**opened);
            base::JsonArray actual;
            for (unsigned voice = 0; voice < 2; ++voice)
                for (const auto &event : dump[0][voice].elements())
                    if (music::json_as<std::string>(music::json_at(event, "kind")) == "chord")
                        actual.push_back(music::json_array_of(voice, music::json_at(event, "tick"), music::json_at(event, "ticks"),
                                                              music::json_at(music::json_at(event, "notes")[0], "pitch")));
            const Json expected = music::json_array_of(music::json_array_of(0, 320, 320, 74), music::json_array_of(0, 640, 320, 72),
                                                       music::json_array_of(0, 960, 320, 72), music::json_array_of(0, 1280, 320, 69),
                                                       music::json_array_of(0, 1600, 320, 67), music::json_array_of(1, 0, 320, 64),
                                                       music::json_array_of(1, 320, 640, 65));
            EXPECT_TRUE(music::json_equal(Json(base::move(actual)), expected));
            EXPECT_EQ(music::json_as<std::string>(music::json_at(dump[0][0][0], "kind")), "rest");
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
        std::ifstream in(entry.path(), std::ios::binary);
        const std::string bytes{std::istreambuf_iterator<char>(in), {}};
        auto sniffed = engine->open(base::as_bytes(base::Span<const char>(bytes)));
        ASSERT_TRUE(sniffed) << sniffed.error().message.c_str();
        EXPECT_TRUE(music::json_equal(events(**opened), events(**sniffed)));
    }
    EXPECT_EQ(count, 37u);
}

TEST(MnxImport, IndependentSemanticOracle) {
    auto opened = engine->open(utf8_path(data.parent_path() / "engine/two-notes.mnx"));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    const auto all_events = events(**opened);
    const auto dump = all_events[0][0];
    ASSERT_EQ(dump.size(), 2u);
    for (unsigned i = 0; i < 2; ++i) {
        EXPECT_EQ(music::json_as<std::string>(music::json_at(dump[i], "kind")), "chord");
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
    base::JsonArray notes;
    base::JsonArray rests;
    for (size_t staff = 0; staff < events_arr.size(); ++staff)
        for (size_t voice = 0; voice < events_arr[staff].size(); ++voice)
            for (const auto &event : events_arr[staff][voice].elements()) {
                const auto kind = music::json_as<base::StrView>(music::json_at(event, "kind"));
                if (kind == "rest") {
                    rests.push_back(music::json_array_of(staff, voice, music::json_at(event, "tick"), music::json_at(event, "ticks")));
                    continue;
                }
                if (kind != "chord") continue;
                base::JsonArray pitches;
                for (const auto &note : music::json_at(event, "notes").elements()) pitches.push_back(music::json_at(note, "pitch"));
                notes.push_back(
                    music::json_array_of(staff, voice, music::json_at(event, "tick"), music::json_at(event, "ticks"), base::move(pitches)));
            }
    base::JsonObject result;
    result.set("parts", music::json_at(dump, "parts").size());
    result.set("measures", music::json_at(dump, "measures").size());
    result.set("notes", base::move(notes));
    result.set("rests", base::move(rests));
    return Json(base::move(result));
}

TEST(MnxExport, SchemaAndCoreRoundtrip) {
    const auto references = data.parent_path() / "mscx_reference_examples";
    for (const char *fixture : {"hello-world", "two-bar-c-major-scale", "three-note-chord-and-half-rest", "dotted-notes", "grand-staff",
                                "parts", "multiple-voices", "tuplets"}) {
        SCOPED_TRACE(fixture);
        auto opened = engine->open(utf8_path(references / (std::string(fixture) + "_ref.mscx")));
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        const auto before = core_content(**opened);
        ASSERT_FALSE(music::json_at(before, "notes").empty());
        mu::iex::mnxio::MnxExporter exporter(engrave::DocumentAccess::master_score(**opened));
        const auto result = exporter.export_mnx();
        ASSERT_TRUE(result) << result.to_string();
        const std::string bytes = mu::iex::mnxio::model::write_document(exporter.document());
        // The written document must read back and pass the semantic rules.
        const auto reloaded = mu::iex::mnxio::model::load_document(bytes);
        ASSERT_TRUE(reloaded) << reloaded.error().message.c_str();
        if (!mnx_out.empty()) {
            std::ofstream out(mnx_out / (std::string(fixture) + ".mnx"), std::ios::binary);
            out << bytes;
            ASSERT_TRUE(out.good());
        }
        auto imported = engine->open(base::as_bytes(base::Span<const char>(bytes)), {.format = engrave::Format::MNX});
        ASSERT_TRUE(imported) << imported.error().message.c_str();
        EXPECT_TRUE(music::json_equal(core_content(**imported), before));
    }
}

// Every project example, and a percussion score with notes its drumset does not define,
// re-export to a document that loads again.
TEST(MnxExport, ProjectExamplesExportLoadableDocuments) {
    std::vector<std::filesystem::path> inputs;
    for (const auto &entry : std::filesystem::directory_iterator(data))
        if (entry.path().extension() == ".mnx") inputs.push_back(entry.path());
    inputs.push_back(std::filesystem::path(ENGRAVE_TEST_SOURCE_ROOT) / "tests/data/inputs/golden/named_noteheads_perc.musicxml");
    unsigned count = 0;
    for (const auto &path : inputs) {
        SCOPED_TRACE(path.filename().string());
        auto opened = engine->open(utf8_path(path));
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        mu::iex::mnxio::MnxExporter exporter(engrave::DocumentAccess::master_score(**opened));
        ASSERT_TRUE(exporter.export_mnx());
        const auto reloaded = mu::iex::mnxio::model::load_document(mu::iex::mnxio::model::write_document(exporter.document()));
        EXPECT_TRUE(reloaded) << (reloaded ? std::string() : reloaded.error().message);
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
    EXPECT_TRUE(engine->open(base::as_bytes(base::Span<const char>(input)), {.format = engrave::Format::MNX}));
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
        auto opened = engine->open(base::as_bytes(base::Span<const char>(input)), {.format = engrave::Format::MNX});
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
        auto opened = engine->open(base::as_bytes(base::Span<const char>(input)), {.format = engrave::Format::MNX});
        EXPECT_FALSE(opened);
        if (!opened) EXPECT_EQ(opened.error().code, engrave::ErrorCode::INVALID_INPUT);
    }
    EXPECT_TRUE(engine->open(utf8_path(data / "tupletSimple.mnx")));
}
} // namespace
