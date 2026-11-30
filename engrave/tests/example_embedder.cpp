// An engrave client that knows nothing but the public API: it is compiled
// with engrave/include as its only include path (BUILD.bazel).
//
//   example_embedder <resources> <score file>...
//
// Opens every score file, creates a score from every template, and exports
// each of them to MSCZ, MusicXML, MXL and MIDI; every export is opened again.
// Exits non-zero on the first failure.

#include <cstdio>

#include <base/str_view.h>
#include <base/string.h>

#include <engrave/engine.h>
#include <engrave/engrave.h>
#include <engrave/fs.h>

namespace {

bool report(const engrave::Error &error, base::StrView what) {
    std::fprintf(stderr, "FAIL %.*s: %.*s: %s\n", static_cast<int>(what.size()), what.data(),
                 static_cast<int>(to_string(error.code).size()), to_string(error.code).data(), error.message.c_str());
    return false;
}

bool exercise(engrave::Engine &engine, engrave::Document &document, base::StrView name) {
    for (const auto format : {engrave::Format::MSCZ, engrave::Format::MUSIC_XML, engrave::Format::MXL, engrave::Format::MIDI}) {
        const base::String what = base::String(name) + " -> " + to_string(format);
        const auto bytes = document.export_score({.format = format});
        if (!bytes) return report(bytes.error(), what.view());
        const auto reopened = engine.open(bytes->as_span());
        if (!reopened) return report(reopened.error(), (what + " -> open").view());
        std::printf("ok %s (%zu bytes, reopened)\n", what.c_str(), bytes->size());
    }
    if (document.revision() != 1) {
        std::fprintf(stderr, "FAIL %.*s: revision %llu after export\n", static_cast<int>(name.size()), name.data(),
                     static_cast<unsigned long long>(document.revision()));
        return false;
    }
    return true;
}

} // namespace

int main(int argc, char **argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: example_embedder <resources> <score file>...\n");
        return 2;
    }
    auto engine = engrave::Engine::create({.resources = argv[1]});
    if (!engine) {
        report(engine.error(), "Engine::create");
        return 1;
    }

    const auto capabilities = (*engine)->capabilities();
    std::printf("engrave %.*s, engine %s, %zu import and %zu export formats\n", static_cast<int>(engrave::version_string.size()),
                engrave::version_string.data(), capabilities.engine_version.c_str(), capabilities.import_formats.size(),
                capabilities.export_formats.size());
    std::printf("%zu runtime text fonts\n", (*engine)->runtime_fonts().size());

    int failures = 0;
    for (int i = 2; i < argc; ++i) {
        const base::String file = argv[i];
        const auto document = (*engine)->open(file.view());
        if (!document) {
            failures += !report(document.error(), file.view());
            continue;
        }
        for (const auto &diagnostic : (*document)->diagnostics()) std::printf("note %s: %s\n", file.c_str(), diagnostic.message.c_str());
        failures += !exercise(**engine, **document, engrave::fs::filename(file.view()));
    }

    const auto templates = (*engine)->templates();
    if (templates.empty()) {
        std::fprintf(stderr, "FAIL no templates in %s\n", argv[1]);
        ++failures;
    }
    for (const auto &info : templates) {
        const auto document = (*engine)->create_document({.template_id = info.id, .title = info.title, .composer = "engrave"});
        if (!document) {
            failures += !report(document.error(), ("template " + info.id).view());
            continue;
        }
        failures += !exercise(**engine, **document, (info.category + "/" + info.id).view());
    }

    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
