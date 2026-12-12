import loia;
import engrave;
import engrave.fs;
import engrave.engraving.dom;
import engrave.internal;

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
    auto xml = music::export_native_score(context, *project, engrave::Format::MUSIC_XML);
    if (!xml) {
        loia::eprintln("{}", xml.error().message);
        return 1;
    }
    auto midi = music::export_native_score(context, *project, engrave::Format::MIDI);
    if (!midi) {
        loia::eprintln("{}", midi.error().message);
        return 1;
    }
    if (!engrave::fs::write_file_bytes(argv[3], *xml) || !engrave::fs::write_file_bytes(loia::String(argv[3]) + ".mid", *midi)) {
        loia::eprintln("Cannot write export output");
        return 1;
    }
    auto *score = (*project)->master_score();
    loia::println("Import/layout/export: parts={} pages={} bytes={}", score->parts().size(), score->npages(), xml->size());
    return 0;
}
