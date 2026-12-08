// SPDX-License-Identifier: GPL-3.0-only
// Dev tool: print the format-independent semantic dump of a score file (musical content).
#include <iostream>
#include <string>
#include <vector>

#include "engrave/src/runtime/engine_context.h"
#include "engrave/src/runtime/score_io.h"
#include "engrave/src/score/score_excerpts.h"
#include "engrave/src/score/score_semantic.h"
#include "engraving/dom/masterscore.h"
#include "engraving/engravingproject.h"
#include <engrave/fs.h>

int main(int argc, char **argv) {
    std::string format;
    bool generate = false;
    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--generate-excerpts")
            generate = true;
        else if (arg.rfind("--format=", 0) == 0)
            format = arg.substr(9);
        else
            args.push_back(arg);
    }
    if (args.size() != 2) {
        std::cerr << "semantic_dump: Usage: semantic_dump ASSETS INPUT [--format=EXT] [--generate-excerpts]\n";
        return 1;
    }
    const loia::StrView input(args[1].data(), args[1].size());
    if (format.empty()) {
        const loia::StrView ext = engrave::fs::extension(input);
        if (!ext.empty()) format = std::string(ext.data() + 1, ext.size() - 1);
    }
    const auto bytes = engrave::fs::read_file_string(input);
    if (!bytes) {
        std::cerr << "semantic_dump: Cannot read " << args[1] << '\n';
        return 1;
    }
    auto context_res = music::EngineContext::create(args[0]);
    if (!context_res) {
        std::cerr << "semantic_dump: " << context_res.error().message.c_str() << '\n';
        return 1;
    }
    auto project = music::load_native_score(**context_res, *bytes, format);
    if (!project) {
        std::cerr << "semantic_dump: " << project.error().message.c_str() << '\n';
        return 1;
    }
    auto *master = (*project)->master_score();
    if (generate) {
        if (auto res = music::generate_score_excerpts(master); !res.has_value()) {
            std::cerr << "semantic_dump: " << res.error().message.c_str() << '\n';
            return 1;
        }
    }
    std::cout << music::dump_json(music::semantic_dump(master), 1).c_str() << '\n';
    return 0;
}
