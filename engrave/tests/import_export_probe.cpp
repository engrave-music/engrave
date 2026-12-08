#include <iostream>

#include "engrave/src/runtime/engine_context.h"
#include "engrave/src/runtime/score_io.h"
#include "engraving/dom/masterscore.h"
#include "engraving/engravingproject.h"
#include <engrave/fs.h>

// Imports a MusicXML file, lays it out and exports MusicXML and MIDI through the
// engine context.
int main(int argc, char **argv) {
    if (argc != 4) {
        std::cerr << "Usage: import_export_probe ASSETS INPUT.musicxml OUTPUT.musicxml\n";
        return 2;
    }
    auto context_res = music::EngineContext::create(argv[1]);
    if (!context_res) {
        std::cerr << context_res.error().message.c_str() << '\n';
        return 1;
    }
    music::EngineContext &context = **context_res;
    const auto input = engrave::fs::read_file_string(argv[2]);
    if (!input) {
        std::cerr << "Cannot read input\n";
        return 1;
    }
    auto project = music::load_native_score(context, *input, "musicxml");
    if (!project) {
        std::cerr << project.error().message.c_str() << '\n';
        return 1;
    }
    auto xml = music::export_native_score(context, *project, "musicxml", 0);
    if (!xml) {
        std::cerr << xml.error().message.c_str() << '\n';
        return 1;
    }
    auto midi = music::export_native_score(context, *project, "midi", 0);
    if (!midi) {
        std::cerr << midi.error().message.c_str() << '\n';
        return 1;
    }
    if (!engrave::fs::write_file_string(argv[3], *xml) || !engrave::fs::write_file_string(loia::String(argv[3]) + ".mid", *midi)) {
        std::cerr << "Cannot write export output\n";
        return 1;
    }
    auto *score = (*project)->master_score();
    std::cout << "Import/layout/export: parts=" << score->parts().size() << " pages=" << score->npages() << " bytes=" << xml->size()
              << '\n';
    return 0;
}
