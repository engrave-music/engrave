import loia;
import engrave;
import engrave.fs;
import engrave.score.dom;
import engrave.api.internal;

// Imports a MusicXML file, lays it out and exports MusicXML and MIDI through the
// engine context.
int main(int argc, char **argv) {
    if (argc != 4) {
        loia::eprintln("Usage: import_export_probe ASSETS INPUT.musicxml OUTPUT.musicxml");
        return 2;
    }
    auto context_res = engrave::runtime::EngineContext::create(argv[1]);
    if (!context_res) {
        loia::eprintln("{}", context_res.error().message);
        return 1;
    }
    engrave::runtime::EngineContext &context = **context_res;
    const auto input = engrave::fs::read_file_string(argv[2]);
    if (!input) {
        loia::eprintln("Cannot read input");
        return 1;
    }
    auto score = engrave::runtime::load_native_score(context, *input, "musicxml");
    if (!score) {
        loia::eprintln("{}", score.error().message);
        return 1;
    }
    auto xml = engrave::runtime::export_native_score(context, **score, engrave::Format::MUSIC_XML);
    if (!xml) {
        loia::eprintln("{}", xml.error().message);
        return 1;
    }
    auto midi = engrave::runtime::export_native_score(context, **score, engrave::Format::MIDI);
    if (!midi) {
        loia::eprintln("{}", midi.error().message);
        return 1;
    }
    if (!engrave::fs::write_file_bytes(argv[3], *xml) || !engrave::fs::write_file_bytes(loia::String(argv[3]) + ".mid", *midi)) {
        loia::eprintln("Cannot write export output");
        return 1;
    }
    loia::println("Import/layout/export: parts={} pages={} bytes={}", (*score)->parts().size(), (*score)->npages(), xml->size());
    return 0;
}
