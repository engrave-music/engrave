// Focused export probe for the preserved independent 4.7.6 reader.
#include <cstdio>
#include <string>

#include "engrave/src/score/json.h"
#include <engrave/engrave.h>
#include <engrave/fs.h>

int main(int argc, char **argv) {
    if (argc != 6 && argc != 7) {
        std::fprintf(stderr,
                     "usage: write470_probe ASSETS INPUT OUTPUT mscx|mscz default|4.70|5.00 [paired|paired-sharp|one-end|excerpt]\n");
        return 1;
    }
    engrave::EngineOptions engine_options;
    engine_options.resources = argv[1];
    auto engine = engrave::Engine::create(engine_options);
    if (!engine) {
        std::fprintf(stderr, "%s\n", engine.error().message.c_str());
        return 2;
    }
    auto document = (*engine)->open(argv[2]);
    if (!document) {
        std::fprintf(stderr, "%s\n", document.error().message.c_str());
        return 2;
    }
    engrave::ScoreSel selection;
    if (argc == 7 && std::string(argv[6]) == "excerpt") {
        auto outline = (*document)->outline();
        if (!outline || outline->excerpts.empty()) return 4;
        selection = {outline->excerpts.front().id};
    } else if (argc == 7) {
        auto notes = (*document)->query({.types = base::Vec<base::String>::of("Note")});
        if (!notes || notes->elements.size() != 2) return 4;
        const std::string mode(argv[6]);
        const int pitch = mode == "paired-sharp" ? 73 : 62;
        const int tpc = mode == "paired-sharp" ? 21 : 16;
        engrave::Batch batch;
        batch.ops.push_back(engrave::SetPitch{notes->elements[0].id, pitch, tpc});
        if (mode == "paired" || mode == "paired-sharp")
            batch.ops.push_back(engrave::SetPitch{notes->elements[1].id, pitch, tpc});
        else if (mode != "one-end")
            return 1;
        if (!(*document)->edit(batch)) return 4;
    }
    engrave::ExportOptions options;
    options.score = selection;
    const std::string format(argv[4]);
    if (format == "mscx")
        options.format = engrave::Format::MSCX;
    else if (format == "mscz")
        options.format = engrave::Format::MSCZ;
    else
        return 1;
    if (std::string(argv[5]) != "default") options.native_version = argv[5];
    auto result = (*document)->export_score_with_warnings(options);
    const auto &warnings = result ? result->warnings : result.error().export_warnings;
    music::SortedJson json = music::make_array<music::SortedJson>();
    for (const auto &warning : warnings) {
        music::SortedJson value{{"code", std::string(warning.code.data(), warning.code.size())},
                                {"message", std::string(warning.message.data(), warning.message.size())}};
        if (warning.object)
            value["object"] = music::SortedJson{{"kind", std::string(warning.object->kind.data(), warning.object->kind.size())},
                                                {"id", std::string(warning.object->id.data(), warning.object->id.size())}};
        music::array_push(json, std::move(value));
    }
    std::fprintf(stdout, "%s\n", music::dump_json(json).c_str());
    if (!result) {
        const auto code_str = engrave::to_string(result.error().code);
        std::fprintf(stderr, "%.*s: %s\n", static_cast<int>(code_str.size()), code_str.data(), result.error().message.c_str());
        return 2;
    }
    return engrave::fs::write_file_bytes(argv[3], result->bytes.as_span()) ? 0 : 3;
}
