// SPDX-License-Identifier: GPL-3.0-only
// Existing upstream project examples retain the repository GPL-3.0-only licence.

#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave;
import engrave.fs;
import engrave.io.mnx.model;
import engrave.score.dom;
import engrave.io.mnx;
import engrave.api.internal;
import engrave.test_json;
import engrave.test_core;

namespace {
auto &engine = engrave::test::core_env().engine;
auto &mnx_out = engrave::test::core_env().mnx_out;
const loia::String data = engrave::fs::join(engrave::test::source_root(), "engrave/tests/io/mnx/data/project_examples");
using Json = engrave::runtime::Json;

Json events(engrave::Document &doc) {
    return engrave::runtime::json_at(engrave::runtime::semantic_dump(engrave::DocAccess::master_score(doc)), "events");
}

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
                if (engrave::runtime::json_as<loia::String>(engrave::runtime::json_at(event, "kind")) == "chord") notes.push_back(event);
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
                    if (engrave::runtime::json_as<loia::String>(engrave::runtime::json_at(event, "kind")) == "chord")
                        actual.push_back(engrave::runtime::json_array_of(
                            voice, engrave::runtime::json_at(event, "tick"), engrave::runtime::json_at(event, "ticks"),
                            engrave::runtime::json_at(engrave::runtime::json_at(event, "notes")[0], "pitch")));
            const Json expected = engrave::runtime::json_array_of(
                engrave::runtime::json_array_of(0, 320, 320, 74), engrave::runtime::json_array_of(0, 640, 320, 72),
                engrave::runtime::json_array_of(0, 960, 320, 72), engrave::runtime::json_array_of(0, 1280, 320, 69),
                engrave::runtime::json_array_of(0, 1600, 320, 67), engrave::runtime::json_array_of(1, 0, 320, 64),
                engrave::runtime::json_array_of(1, 320, 640, 65));
            CHECK(engrave::runtime::json_equal(Json(loia::move(actual)), expected));
            CHECK((engrave::runtime::json_as<loia::String>(engrave::runtime::json_at(dump[0][0][0], "kind"))) == "rest");
            CHECK((engrave::runtime::json_as<int>(engrave::runtime::json_at(dump[0][0][0], "ticks"))) == 320);
            const auto voice1 = dump[0][1].elements();
            REQUIRE(!voice1.empty());
            CHECK((engrave::runtime::json_as<int>(engrave::runtime::json_at(voice1.back(), "ticks"))) == 960);
            CHECK(engrave::runtime::json_equal(engrave::runtime::json_at(engrave::runtime::json_at(dump[0][0][2], "notes")[0], "tieTo"),
                                               engrave::runtime::json_array_of(960, 0, 72)));
        } else {
            CHECK(engrave::runtime::json_equal(sounding_events(events(**opened)), sounding_events(events(**reference))));
        }
        if (!sniffed_once) {
            // Byte input without a filename exercises JSON content sniffing once.
            sniffed_once = true;
            const auto bytes = engrave::fs::read_file_bytes(path);
            REQUIRE(bytes);
            auto sniffed = engine->open(bytes->as_span());
            REQUIRE(sniffed, "{}", sniffed.error().message.c_str());
            CHECK(engrave::runtime::json_equal(events(**opened), events(**sniffed)));
        }
    }
}

Json core_content(engrave::Document &doc) {
    const auto dump = engrave::runtime::semantic_dump(engrave::DocAccess::master_score(doc));
    const auto &events_arr = engrave::runtime::json_at(dump, "events");
    loia::JsonArray notes, rests;
    for (loia::usize staff = 0; staff < events_arr.size(); ++staff)
        for (loia::usize voice = 0; voice < events_arr[staff].size(); ++voice)
            for (const auto &event : events_arr[staff][voice].elements()) {
                const auto kind = engrave::runtime::json_as<loia::StrView>(engrave::runtime::json_at(event, "kind"));
                if (kind == "rest") {
                    rests.push_back(engrave::runtime::json_array_of(staff, voice, engrave::runtime::json_at(event, "tick"),
                                                                    engrave::runtime::json_at(event, "ticks")));
                } else if (kind == "chord") {
                    loia::JsonArray pitches;
                    for (const auto &note : engrave::runtime::json_at(event, "notes").elements())
                        pitches.push_back(engrave::runtime::json_at(note, "pitch"));
                    notes.push_back(engrave::runtime::json_array_of(staff, voice, engrave::runtime::json_at(event, "tick"),
                                                                    engrave::runtime::json_at(event, "ticks"), loia::move(pitches)));
                }
            }
    loia::JsonObject result;
    result.set("parts", engrave::runtime::json_at(dump, "parts").size());
    result.set("measures", engrave::runtime::json_at(dump, "measures").size());
    result.set("notes", loia::move(notes));
    result.set("rests", loia::move(rests));
    return Json(loia::move(result));
}

TEST("MnxExport/MissingIdsStayLocalToExport") {
    const auto references = engrave::fs::join(engrave::fs::parent_path(data), "mscx_reference_examples");
    auto opened = engine->open(engrave::fs::join(references, "hello-world_ref.mscx"));
    REQUIRE(opened);
    auto *score = engrave::DocAccess::master_score(**opened);
    auto *measure = score->first_measure();
    REQUIRE(measure);
    auto *registry = score->eid_register();
    registry->remove_item(measure);
    const auto revision = registry->revision();

    engrave::io::mnx::MnxExporter first(score);
    REQUIRE(first.export_mnx());
    engrave::io::mnx::MnxExporter second(score);
    REQUIRE(second.export_mnx());
    CHECK(engrave::io::mnx::model::write_document(first.document()) == engrave::io::mnx::model::write_document(second.document()));
    CHECK(!measure->eid().is_valid());
    CHECK(registry->revision() == revision);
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
        REQUIRE(!engrave::runtime::json_at(before, "notes").empty());
        engrave::io::mnx::MnxExporter exporter(engrave::DocAccess::master_score(**opened));
        const auto result = exporter.export_mnx();
        REQUIRE(result, "{}", result.error().c_str());
        const loia::String bytes = engrave::io::mnx::model::write_document(exporter.document());
        const auto reloaded = engrave::io::mnx::model::load_document(bytes);
        REQUIRE(reloaded, "{}", reloaded.error().message.c_str());
        if (!mnx_out.empty()) REQUIRE(engrave::fs::write_file_string(engrave::fs::join(mnx_out, loia::String(fixture) + ".mnx"), bytes));
        auto imported = open_mnx({bytes.data(), bytes.size()});
        REQUIRE(imported, "{}", imported.error().message.c_str());
        CHECK(engrave::runtime::json_equal(core_content(**imported), before));
    }
}

TEST("MnxExport/ProjectExamplesExportLoadableDocuments") {
    auto inputs = project_mnx_files();
    inputs.push_back(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/golden/named_noteheads_perc.musicxml"));
    CHECK(inputs.size() >= 30U);
    for (const auto &path : inputs) {
        const loia::StrView fname = engrave::fs::filename(path);
        INFO("{}", loia::String(fname.data(), fname.size()));
        auto opened = engine->open(path);
        REQUIRE(opened, "{}", opened.error().message.c_str());
        engrave::io::mnx::MnxExporter exporter(engrave::DocAccess::master_score(**opened));
        REQUIRE(exporter.export_mnx());
        const auto reloaded = engrave::io::mnx::model::load_document(engrave::io::mnx::model::write_document(exporter.document()));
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

// Wraps part measure JSON in a two-measure, single-part 4/4 document.
loia::String two_measure_doc(loia::StrView part_extra, loia::StrView measure1, loia::StrView measure2, loia::StrView global_extra = "") {
    return loia::format(R"({{"mnx":{{"version":1}},"global":{{"measures":[{{"id":"m1","time":{{"count":4,"unit":4}}{}}},{{"id":"m2"}}]}},)"
                        R"("parts":[{{{}"measures":[{{{}}},{{{}}}]}}]}})",
                        global_extra, part_extra, measure1, measure2);
}

TEST("MnxImport/RejectsUnresolvableDocumentsAsInvalidInput") {
    const loia::String rest = R"("sequences":[{"content":[{"duration":{"base":"whole"},"rest":{}}]}])";
    const loia::String inputs[] = {
        // Unmatched destination IDs.
        two_measure_doc("", R"("sequences":[{"content":[{"duration":{"base":"whole"},"rest":{},"slurs":[{"target":"nowhere"}]}]}])", rest),
        two_measure_doc(
            "",
            R"("ottavas":[{"value":1,"position":{"fraction":[0,1]},"end":{"measure":"nowhere","position":{"fraction":[1,2]}}}],)" + rest,
            rest),
        two_measure_doc("",
                        R"("dynamics":[{"type":"gradual","wedgeType":"increasing","position":{"fraction":[0,1]},)"
                        R"("end":{"measure":"nowhere","position":{"fraction":[1,2]}}}],)" +
                            rest,
                        rest),
        // Invalid staff endpoints.
        two_measure_doc(R"("staves":2,)",
                        R"("dynamics":[{"type":"gradual","wedgeType":"increasing","staff":1,"staffEnd":3,)"
                        R"("position":{"fraction":[0,1]},"end":{"measure":"m2","position":{"fraction":[1,2]}}}],)" +
                            rest,
                        rest),
        two_measure_doc("", R"("sequences":[{"staff":2,"content":[{"duration":{"base":"whole"},"rest":{}}]}])", rest),
        two_measure_doc("", R"("clefs":[{"staff":4,"clef":{"sign":"G","staffPosition":-2}}],)" + rest, rest),
        // A part with fewer measures than the global list.
        loia::String(R"({"mnx":{"version":1},"global":{"measures":[{},{}]},"parts":[{"measures":[{"sequences":[]}]}]})"),
        // Malformed nested content: a grace note inside a tuplet that overflows it.
        two_measure_doc("",
                        R"("sequences":[{"content":[{"type":"tuplet","inner":{"duration":{"base":"eighth"},"multiple":3},)"
                        R"("outer":{"duration":{"base":"quarter"},"multiple":1},"content":[{"type":"grace","content":[)"
                        R"({"duration":{"base":"16th"},"notes":[{"pitch":{"step":"C","octave":4}}]}]},)"
                        R"({"duration":{"base":"half"},"rest":{}}]},{"duration":{"base":"half","dots":1},"rest":{}}]}])",
                        rest),
    };
    for (const auto &input : inputs) {
        INFO("{}", input.c_str());
        auto opened = open_mnx(input);
        CHECK(!opened);
        if (!opened) CHECK(opened.error().code == engrave::ErrorCode::INVALID_INPUT);
    }
}

TEST("MnxImport/SkippedAndAbsentEventsDoNotAbort") {
    // Five sequences on one staff: MuseScore has four voices, so the fifth is skipped, and the
    // slur, tie, dynamic and beam aimed at its events find nothing to attach to.
    loia::String sequences;
    for (int voice = 1; voice <= 5; ++voice) {
        // Voice 1 slurs and ties into the skipped voice; the others tie within their own voice.
        const int target = voice == 1 ? 5 : voice;
        const loia::String slur = voice == 1 ? R"(,"slurs":[{"target":"q5"}])" : "";
        if (!sequences.empty()) sequences += ",";
        sequences +=
            loia::format(R"({{"voice":"v{}","content":[{{"id":"e{}","duration":{{"base":"half"}}{},)"
                         R"("notes":[{{"id":"n{}","pitch":{{"step":"C","octave":4}},"ties":[{{"target":"t{}"}}]}}]}},)"
                         R"({{"id":"q{}","duration":{{"base":"quarter"}},"notes":[{{"id":"t{}","pitch":{{"step":"C","octave":4}}}}]}},)"
                         R"({{"id":"b{}","duration":{{"base":"eighth"}},"notes":[{{"pitch":{{"step":"D","octave":4}}}}]}},)"
                         R"({{"id":"c{}","duration":{{"base":"eighth"}},"notes":[{{"pitch":{{"step":"E","octave":4}}}}]}}]}})",
                         voice, voice, slur, voice, target, voice, voice, voice, voice);
    }
    const loia::String measure1 =
        loia::format(R"("beams":[{{"events":["b5","c5"]}}],)"
                     R"("dynamics":[{{"type":"gradual","wedgeType":"decreasing","voice":"v5",)"
                     R"("position":{{"fraction":[0,1]}},"end":{{"measure":"m2","position":{{"fraction":[1,2]}}}}}}],)"
                     R"("sequences":[{}])",
                     sequences);
    const loia::String measure2 = R"("sequences":[{"content":[{"duration":{"base":"whole"},"rest":{}}]}])";
    auto opened = open_mnx(two_measure_doc("", measure1, measure2, R"(,"jump":{"type":"segno","location":{"fraction":[0,1]}})"));
    REQUIRE(opened, "{}", opened ? "" : opened.error().message.c_str());
    // Only the four voices MuseScore has room for carry chords: three each.
    const auto dump = events(**opened);
    loia::usize chords = 0;
    for (const auto &voice : dump[0].elements())
        for (const auto &event : voice.elements())
            if (engrave::runtime::json_as<loia::String>(engrave::runtime::json_at(event, "kind")) == "chord") ++chords;
    CHECK(chords == 16U);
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
