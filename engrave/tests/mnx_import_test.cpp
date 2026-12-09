// SPDX-License-Identifier: GPL-3.0-only
// Existing upstream project examples retain the repository GPL-3.0-only licence.

#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/test.h>
#include <loia/vec.h>

#include "core_test_env.h"
#include "engrave/src/api/state.h"
#include "engrave/src/score/score_semantic.h"
#include "engraving/dom/masterscore.h"
#include "importexport/mnx/internal/export/mnxexporter.h"
#include "model/document.h"
#include "test_json.h"
#include <engrave/engrave.h>
#include <engrave/fs.h>

namespace {
auto &engine = engrave::test::core_env().engine;
auto &mnx_out = engrave::test::core_env().mnx_out;
const loia::String data = engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "src/importexport/mnx/tests/data/project_examples");
using Json = music::Json;

Json events(engrave::Document &doc) { return music::json_at(music::semantic_dump(engrave::DocumentAccess::master_score(doc)), "events"); }

auto open_mnx(loia::StrView s) {
    return engine->open(loia::as_bytes(loia::Span<const char>(s.data(), s.size())), {.format = engrave::Format::MNX});
}

loia::Vec<loia::String> project_mnx_files() {
    loia::Vec<loia::String> out;
    const auto entries = engrave::fs::list_directory(data);
    CHECK(entries);
    if (!entries) return out;
    for (const auto &entry : *entries)
        if (engrave::fs::extension(entry.path) == ".mnx") out.push_back(entry.path);
    return out;
}

// The MSCX reader subdivides gap rests (including 1/3-tick rounding in tupletHiddenRest).
// Compare sounding events with full note, duration, tie, lyric, and articulation semantics.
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

TEST("MnxImport/UpstreamSemanticReferences") {
    const auto files = project_mnx_files();
    REQUIRE(files.size() == 37u);
    bool sniffed_once = false;
    for (const auto &path : files) {
        const loia::StrView fname = engrave::fs::filename(path);
        INFO("{}", loia::String(fname.data(), fname.size()));
        auto opened = engine->open(path);
        REQUIRE(opened, "{}", opened.error().message.c_str());
        const loia::StrView stem = engrave::fs::stem(path);
        auto reference = engine->open(engrave::fs::join(data, loia::String(stem) + "_ref.mscx"));
        REQUIRE(reference, "{}", reference.error().message.c_str());
        if (stem == "tupletHiddenRest") {
            // Retained MSCX reference loses A4 at tick 1280 when filling the leading tuplet gap.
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
            CHECK(music::json_equal(Json(loia::move(actual)), expected));
            CHECK((music::json_as<loia::String>(music::json_at(dump[0][0][0], "kind"))) == "rest");
            CHECK((music::json_as<int>(music::json_at(dump[0][0][0], "ticks"))) == 320);
            const auto voice1 = dump[0][1].elements();
            REQUIRE(!voice1.empty());
            CHECK((music::json_as<int>(music::json_at(voice1.back(), "ticks"))) == 960);
            CHECK(music::json_equal(music::json_at(music::json_at(dump[0][0][2], "notes")[0], "tieTo"), music::json_array_of(960, 0, 72)));
        } else {
            CHECK(music::json_equal(sounding_events(events(**opened)), sounding_events(events(**reference))));
        }
        if (!sniffed_once) {
            // Byte input without a filename exercises JSON content sniffing once.
            sniffed_once = true;
            const auto bytes = engrave::fs::read_file_bytes(path);
            REQUIRE(bytes);
            auto sniffed = engine->open(bytes->as_span());
            REQUIRE(sniffed, "{}", sniffed.error().message.c_str());
            CHECK(music::json_equal(events(**opened), events(**sniffed)));
        }
    }
}

Json core_content(engrave::Document &doc) {
    const auto dump = music::semantic_dump(engrave::DocumentAccess::master_score(doc));
    const auto &events_arr = music::json_at(dump, "events");
    loia::JsonArray notes, rests;
    for (loia::usize staff = 0; staff < events_arr.size(); ++staff)
        for (loia::usize voice = 0; voice < events_arr[staff].size(); ++voice)
            for (const auto &event : events_arr[staff][voice].elements()) {
                const auto kind = music::json_as<loia::StrView>(music::json_at(event, "kind"));
                if (kind == "rest") {
                    rests.push_back(music::json_array_of(staff, voice, music::json_at(event, "tick"), music::json_at(event, "ticks")));
                } else if (kind == "chord") {
                    loia::JsonArray pitches;
                    for (const auto &note : music::json_at(event, "notes").elements()) pitches.push_back(music::json_at(note, "pitch"));
                    notes.push_back(music::json_array_of(staff, voice, music::json_at(event, "tick"), music::json_at(event, "ticks"),
                                                         loia::move(pitches)));
                }
            }
    loia::JsonObject result;
    result.set("parts", music::json_at(dump, "parts").size());
    result.set("measures", music::json_at(dump, "measures").size());
    result.set("notes", loia::move(notes));
    result.set("rests", loia::move(rests));
    return Json(loia::move(result));
}

TEST("MnxExport/SchemaAndCoreRoundtrip") {
    const auto references = engrave::fs::join(engrave::fs::parent_path(data), "mscx_reference_examples");
    constexpr const char *fixtures[] = {
        "hello-world", "two-bar-c-major-scale", "three-note-chord-and-half-rest", "dotted-notes", "grand-staff", "parts", "multiple-voices",
        "tuplets",
    };
    for (const char *fixture : fixtures) {
        INFO("{}", fixture);
        auto opened = engine->open(engrave::fs::join(references, loia::String(fixture) + "_ref.mscx"));
        REQUIRE(opened, "{}", opened.error().message.c_str());
        const auto before = core_content(**opened);
        REQUIRE(!music::json_at(before, "notes").empty());
        mu::iex::mnxio::MnxExporter exporter(engrave::DocumentAccess::master_score(**opened));
        const auto result = exporter.export_mnx();
        REQUIRE(result, "{}", result.error().c_str());
        const loia::String bytes = mu::iex::mnxio::model::write_document(exporter.document());
        const auto reloaded = mu::iex::mnxio::model::load_document(bytes);
        REQUIRE(reloaded, "{}", reloaded.error().message.c_str());
        if (!mnx_out.empty()) REQUIRE(engrave::fs::write_file_string(engrave::fs::join(mnx_out, loia::String(fixture) + ".mnx"), bytes));
        auto imported = open_mnx({bytes.data(), bytes.size()});
        REQUIRE(imported, "{}", imported.error().message.c_str());
        CHECK(music::json_equal(core_content(**imported), before));
    }
}

TEST("MnxExport/ProjectExamplesExportLoadableDocuments") {
    auto inputs = project_mnx_files();
    inputs.push_back(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/named_noteheads_perc.musicxml"));
    CHECK(inputs.size() >= 30U);
    for (const auto &path : inputs) {
        const loia::StrView fname = engrave::fs::filename(path);
        INFO("{}", loia::String(fname.data(), fname.size()));
        auto opened = engine->open(path);
        REQUIRE(opened, "{}", opened.error().message.c_str());
        mu::iex::mnxio::MnxExporter exporter(engrave::DocumentAccess::master_score(**opened));
        REQUIRE(exporter.export_mnx());
        const auto reloaded = mu::iex::mnxio::model::load_document(mu::iex::mnxio::model::write_document(exporter.document()));
        CHECK(reloaded, "{}", (reloaded ? "" : reloaded.error().message.c_str()));
    }
}

TEST("MnxImport/UnrepresentableTuplet") {
    CHECK(open_mnx(
        R"({"mnx":{"version":1},"global":{"measures":[{"time":{"count":4,"unit":4}}]},"parts":[{"measures":[{"sequences":[)"
        R"({"content":[{"type":"tuplet","inner":{"multiple":2,"duration":{"base":"quarter"}},"outer":{"multiple":1,"duration":{"base":"quarter","dots":5}},)"
        R"("content":[{"duration":{"base":"quarter"},"notes":[{"pitch":{"step":"C","octave":5}}]},{"duration":{"base":"quarter"},"notes":[{"pitch":{"step":"D","octave":5}}]}]},)"
        R"({"duration":{"base":"half"},"rest":{}},{"duration":{"base":"128th"},"rest":{}}]}]}]}]})"));
}

TEST("MnxImport/UnrepresentableContentImports") {
    const auto open = [](const loia::String &content, const loia::String &measure_extra = "") {
        // Put the case in measure 2 so measureRepeat has a preceding measure to repeat.
        const loia::String input = R"({"mnx":{"version":1},"global":{"measures":[{"time":{"count":4,"unit":4}},{}]},"parts":[{"measures":[)"
                                   R"({"sequences":[]},{)" +
                                   measure_extra + R"("sequences":[{"content":[)" + content + R"(]}]}]}]})";
        auto opened = open_mnx(input);
        CHECK(opened, "{}\n{}", (opened ? "" : opened.error().message.c_str()), input);
    };
    const loia::String chord =
        R"({"id":"e1","duration":{"base":"quarter"},"notes":[{"id":"n1","pitch":{"step":"C","octave":4}},{"id":"n2","pitch":{"step":"E","octave":4}}]})";
    const loia::String rest3 = R"({"duration":{"base":"half","dots":1},"rest":{}})";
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

TEST("MnxImport/InvalidInputAndRecovery") {
    constexpr loia::StrView invalid_inputs[] = {
        "{",
        "{}",
        "{\"mnx\":{\"version\":27}}",
        "{\"mnx\":{\"version\":27},\"global\":{\"measures\":[]},\"parts\":[]}",
    };
    for (const loia::StrView input : invalid_inputs) {
        auto opened = open_mnx(input);
        CHECK(!opened);
        if (!opened) CHECK(opened.error().code == engrave::ErrorCode::INVALID_INPUT);
    }
    CHECK(engine->open(engrave::fs::join(data, "tupletSimple.mnx")));
}
} // namespace
