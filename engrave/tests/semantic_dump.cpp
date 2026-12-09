// SPDX-License-Identifier: GPL-3.0-only
// Dev tool: print the format-independent semantic dump of a score file (musical content).
#include <loia/io.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/vec.h>

#include "engrave/src/runtime/engine_context.h"
#include "engrave/src/runtime/score_io.h"
#include "engrave/src/score/score_excerpts.h"
#include "engrave/src/score/score_semantic.h"
#include "engraving/dom/masterscore.h"
#include "engraving/engravingproject.h"
#include <engrave/fs.h>

int main(int argc, char **argv) {
    loia::String format;
    bool generate = false;
    loia::Vec<loia::String> args;
    for (int i = 1; i < argc; ++i) {
        const loia::StrView arg(argv[i]);
        if (arg == "--generate-excerpts")
            generate = true;
        else if (const auto value = arg.strip_prefix("--format="))
            format = loia::String(*value);
        else
            args.push_back(loia::String(arg));
    }
    if (args.size() != 2) {
        loia::eprintln("semantic_dump: Usage: semantic_dump ASSETS INPUT [--format=EXT] [--generate-excerpts]");
        return 1;
    }
    const loia::StrView input = args[1];
    if (format.empty()) {
        const loia::StrView ext = engrave::fs::extension(input);
        if (!ext.empty()) format = loia::String(ext.data() + 1, ext.size() - 1);
    }
    const auto bytes = engrave::fs::read_file_string(input);
    if (!bytes) {
        loia::eprintln("semantic_dump: Cannot read {}", args[1]);
        return 1;
    }
    auto context_res = music::EngineContext::create(args[0]);
    if (!context_res) {
        loia::eprintln("semantic_dump: {}", context_res.error().message);
        return 1;
    }
    auto project = music::load_native_score(**context_res, *bytes, format);
    if (!project) {
        loia::eprintln("semantic_dump: {}", project.error().message);
        return 1;
    }
    auto *master = (*project)->master_score();
    if (generate) {
        if (auto res = music::generate_score_excerpts(master); !res.has_value()) {
            loia::eprintln("semantic_dump: {}", res.error().message);
            return 1;
        }
    }
    loia::println("{}", music::dump_json(music::semantic_dump(master), 1));
    return 0;
}
