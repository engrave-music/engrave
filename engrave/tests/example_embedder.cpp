// An engrave client that knows nothing but the public API: it is compiled
// with engrave/include as its only include path (BUILD.bazel).
//
//   example_embedder <resources> <score file>...
//
// Opens every score file, creates a score from every template, and exports
// each of them to MSCZ, MusicXML, MXL and MIDI; every export is opened again.
// Exits non-zero on the first failure.

#include <loia/array.h>
#include <loia/io.h>
#include <loia/str_view.h>
#include <loia/string.h>

#include <engrave/engine.h>
#include <engrave/engrave.h>
#include <engrave/fs.h>

namespace {

bool report(const engrave::Error &error, loia::StrView what) {
    loia::eprintln("FAIL {}: {}: {}", what, to_string(error.code), error.message);
    return false;
}

bool exercise(engrave::Engine &engine, engrave::Document &document, loia::StrView name) {
    const loia::Array<engrave::Format, 4> formats = {engrave::Format::MSCZ, engrave::Format::MUSIC_XML, engrave::Format::MXL,
                                                     engrave::Format::MIDI};
    for (const auto format : formats) {
        const loia::String what = loia::String(name) + " -> " + to_string(format);
        const auto bytes = document.export_score({.format = format});
        if (!bytes) return report(bytes.error(), what.view());
        const auto reopened = engine.open(bytes->as_span());
        if (!reopened) return report(reopened.error(), (what + " -> open").view());
        loia::println("ok {} ({} bytes, reopened)", what, bytes->size());
    }
    if (document.revision() != 1) {
        loia::eprintln("FAIL {}: revision {} after export", name, document.revision());
        return false;
    }
    return true;
}

} // namespace

int main(int argc, char **argv) {
    if (argc < 2) {
        loia::eprintln("usage: example_embedder <resources> <score file>...");
        return 2;
    }
    auto engine = engrave::Engine::create({.resources = argv[1]});
    if (!engine) {
        report(engine.error(), "Engine::create");
        return 1;
    }

    const auto capabilities = (*engine)->capabilities();
    loia::println("engrave {}, engine {}, {} import and {} export formats", engrave::version_string, capabilities.engine_version,
                  capabilities.import_formats.size(), capabilities.export_formats.size());
    loia::println("{} runtime text fonts", (*engine)->runtime_fonts().size());

    int failures = 0;
    for (int i = 2; i < argc; ++i) {
        const loia::String file = argv[i];
        auto document = (*engine)->open(file.view());
        if (!document) {
            failures += !report(document.error(), file.view());
            continue;
        }
        for (const auto &diagnostic : (*document)->diagnostics()) loia::println("note {}: {}", file, diagnostic.message);
        failures += !exercise(**engine, **document, engrave::fs::filename(file.view()));
    }

    const auto templates = (*engine)->templates();
    if (templates.empty()) {
        loia::eprintln("FAIL no templates in {}", argv[1]);
        ++failures;
    }
    for (const auto &info : templates) {
        auto document = (*engine)->create_document({.template_id = info.id, .title = info.title, .composer = "engrave"});
        if (!document) {
            failures += !report(document.error(), ("template " + info.id).view());
            continue;
        }
        failures += !exercise(**engine, **document, (info.category + "/" + info.id).view());
    }

    loia::println("{} failure(s)", failures);
    return failures == 0 ? 0 : 1;
}
