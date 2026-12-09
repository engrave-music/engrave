#include <loia/io.h>

#include "engrave/src/runtime/engine_context.h"
#include "engrave/src/runtime/score_io.h"
#include "engraving/dom/masterscore.h"
#include "engraving/engravingproject.h"
#include <engrave/fs.h>

// Imports a MusicXML file, lays it out and exports MusicXML and MIDI through the
// engine context.
int main(int argc, char **argv) {
    if (argc != 4) {
        loia::eprintln("Usage: import_export_probe ASSETS INPUT.musicxml OUTPUT.musicxml");
        return 2;
    }
    auto context_res = music::EngineContext::create(argv[1]);
    if (!context_res) {
        loia::eprintln("{}", context_res.error().message);
        return 1;
    }
    music::EngineContext &context = **context_res;
    const auto input = engrave::fs::read_file_string(argv[2]);
    if (!input) {
        loia::eprintln("Cannot read input");
        return 1;
    }
    auto project = music::load_native_score(context, *input, "musicxml");
    if (!project) {
        loia::eprintln("{}", project.error().message);
        return 1;
    }
    auto xml = music::export_native_score(context, *project, "musicxml", 0);
    if (!xml) {
        loia::eprintln("{}", xml.error().message);
        return 1;
    }
    auto midi = music::export_native_score(context, *project, "midi", 0);
    if (!midi) {
        loia::eprintln("{}", midi.error().message);
        return 1;
    }
    if (!engrave::fs::write_file_string(argv[3], *xml) || !engrave::fs::write_file_string(loia::String(argv[3]) + ".mid", *midi)) {
        loia::eprintln("Cannot write export output");
        return 1;
    }
    auto *score = (*project)->master_score();
    loia::println("Import/layout/export: parts={} pages={} bytes={}", score->parts().size(), score->npages(), xml->size());
    return 0;
}
