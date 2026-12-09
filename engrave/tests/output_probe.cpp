// Renders one score through the public API and writes the results, so the
// superproject's scripts/test_a4_output.py can compare them with the render goldens
// exactly as scripts/golden.py does.
//
//   engrave_output_probe --assets=DIR --soundfont=FILE... --render=SCORE --out=DIR
//   engrave_output_probe --assets=DIR --positions=SCORE --out=DIR
//   engrave_output_probe --assets=DIR --export=SCORE --out=DIR
//   engrave_output_probe --assets=DIR --soundfont=FILE... --audio=SCORE --format=wav|flac|ogg|mp3
//                        --out=FILE [--no-repeats] [--sample-rate=HZ]
//   engrave_output_probe --assets=DIR (--soundfont=FILE... | --no-audio) --capture=SCORE --out=DIR
//
// --render writes page-<n>.svg for every page, page-<n>.png for every page and
// score.pdf, all with the export defaults (144 dpi, transparent PNG, no page
// background); --png-dpi=N changes the PNG resolution. It prints one JSON object on stdout. The exit status is 0 on
// success, 2 for a returned error (printed as "error: Code: message") and 3 for
// an internal/I/O failure (printed as "exception: message").

#include <loia/algo.h>
#include <loia/charconv.h>
#include <loia/env.h>
#include <loia/expected.h>
#include <loia/fmt.h>
#include <loia/initializer_list.h>
#include <loia/io.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/traits.h>
#include <loia/utility.h>
#include <loia/variant.h>
#include <loia/vec.h>

#include "engrave/src/score/json.h"
#include <engrave/engrave.h>
#include <engrave/fs.h>

namespace {
namespace efs = engrave::fs;

const char *extension_of(engrave::AudioFormat format) {
    switch (format) {
        case engrave::AudioFormat::WAV: return "wav";
        case engrave::AudioFormat::FLAC: return "flac";
        case engrave::AudioFormat::OPUS: return "ogg";
        case engrave::AudioFormat::MP3: return "mp3";
    }
    return "bin";
}

int report_failure(loia::StrView message) {
    loia::eprintln("exception: {}", message);
    return 3;
}

loia::Expected<void, loia::String> write(loia::StrView path, loia::Span<const loia::u8> data) {
    if (auto ok = efs::write_file_bytes(path, data); !ok) {
        return loia::Unexpected(loia::format("cannot write '{}': {}", path, ok.error().message));
    }
    return {};
}

loia::Expected<void, loia::String> write_audio(loia::StrView path, loia::Span<const loia::u8> data) { return write(path, data); }

loia::Expected<loia::Vec<loia::String>, loia::String> notes(engrave::Document &doc) {
    auto outline = doc.outline();
    if (!outline) return loia::Unexpected(loia::String("outline failed"));
    loia::Vec<loia::String> result;
    for (int first = 0; first < outline->measure_count; first += 128) {
        engrave::Query q;
        q.types = loia::Vec<loia::String>::of(loia::String("Note"));
        q.props = loia::Vec<loia::String>::of(loia::String("pitch"));
        q.first_measure = first;
        q.measure_count = loia::min(128, outline->measure_count - first);
        auto found = doc.query(q);
        if (!found || found->next_cursor) return loia::Unexpected(loia::String("note query incomplete"));
        for (const auto &n : found->elements) {
            loia::String row = loia::format("{}:{}:{}/{}", n.staff, n.voice, n.tick.num, n.tick.den);
            for (const auto &p : n.props) {
                if (auto v = loia::get_if<loia::i64>(&p.value)) row += loia::format(":{}", *v);
            }
            result.push_back(loia::move(row));
        }
    }
    loia::sort(result.begin(), result.end());
    return result;
}

int report_error(const engrave::Error &err) {
    loia::eprintln("error: {}: {}", engrave::to_string(err.code), err.message);
    return 2;
}

int usage() {
    loia::eprintln("usage: --assets=DIR [--soundfont=FILE]... --render=SCORE --out=DIR\n"
                   "       --assets=DIR --positions=SCORE --out=DIR\n"
                   "       --assets=DIR --export=SCORE --out=DIR\n"
                   "       --assets=DIR [--soundfont=FILE]... --audio=SCORE --format=NAME --out=FILE\n"
                   "       --assets=DIR (--soundfont=FILE... | --no-audio) --capture=SCORE --out=DIR");
    return 1;
}

int run_export(engrave::Engine &engine, loia::StrView score, loia::StrView out) {
    auto document = engine.open(score);
    if (!document) return report_error(document.error());
    if (auto ok = efs::create_directories(out); !ok.is_ok()) return report_failure(ok.error().message);
    const auto before = notes(**document);
    if (!before) return report_failure(before.error());
    const loia::Pair<engrave::Format, const char *> formats[] = {{engrave::Format::MUSIC_XML, "score.musicxml"},
                                                                 {engrave::Format::MSCZ, "score.mscz"},
                                                                 {engrave::Format::MXL, "score.mxl"},
                                                                 {engrave::Format::MIDI, "score.mid"}};
    for (auto [kind, name] : formats) {
        engrave::ExportOptions ex;
        ex.format = kind;
        auto bytes = (*document)->export_score(ex);
        if (!bytes) return report_failure(bytes.error().message);
        const loia::String target = efs::join(out, name);
        if (auto ok = write(target, *bytes); !ok) return report_failure(ok.error());
        auto reopened = engine.open(target);
        if (!reopened) return report_failure(reopened.error().message);
        // Native serialization must preserve note placement and pitch exactly.
        // Interchange import normalizes voices/staves; the captured oracle owns it.
        if (kind == engrave::Format::MSCZ || kind == engrave::Format::MSCX) {
            const auto after = notes(**reopened);
            if (!after) return report_failure(after.error());
            if (*after != *before) return report_failure("native semantic reopen changed notes");
        }
    }
    return 0;
}

int run_render(engrave::Engine &engine, loia::StrView score, loia::StrView out, loia::usize *out_pages, int png_dpi = 144) {
    auto document = engine.open(score);
    if (!document) return report_error(document.error());
    engrave::RenderOptions render;
    render.format = engrave::RenderFormat::SVG;
    const auto svg = (*document)->render(render);
    if (!svg) return report_error(svg.error());
    if (auto ok = efs::create_directories(out); !ok.is_ok()) return report_failure(ok.error().message);
    for (loia::usize page = 0; page < svg->pages.size(); ++page) {
        if (auto ok = write(efs::join(out, loia::format("page-{}.svg", page)), svg->pages[page]); !ok) return report_failure(ok.error());
    }

    render.format = engrave::RenderFormat::PNG;
    render.dpi = png_dpi;
    const auto png = (*document)->render(render);
    if (!png) return report_error(png.error());
    for (loia::usize page = 0; page < png->pages.size(); ++page) {
        if (auto ok = write(efs::join(out, loia::format("page-{}.png", page)), png->pages[page]); !ok) return report_failure(ok.error());
    }

    render.format = engrave::RenderFormat::PDF;
    render.dpi = 144;
    const auto pdf = (*document)->render(render);
    if (!pdf) return report_error(pdf.error());
    if (auto ok = write(efs::join(out, "score.pdf"), pdf->document); !ok) return report_failure(ok.error());
    if (out_pages) *out_pages = svg->pages.size();
    return 0;
}

int run_audio(engrave::Engine &engine, loia::StrView score, loia::StrView out_file, loia::StrView format, bool repeats, int sample_rate,
              bool test_output_open_failure, bool print_summary) {
    engrave::AudioOptions audio;
    audio.use_repeats = repeats;
    if (format == "wav")
        audio.format = engrave::AudioFormat::WAV;
    else if (format == "flac")
        audio.format = engrave::AudioFormat::FLAC;
    else if (format == "ogg" || format == "opus")
        audio.format = engrave::AudioFormat::OPUS;
    else if (format == "mp3")
        audio.format = engrave::AudioFormat::MP3;
    else
        return usage();
    audio.sample_rate = sample_rate;

    auto document = engine.open(score);
    if (!document) return report_error(document.error());

    loia::Vec<loia::u8> bytes;
    const auto rendered = (*document)->render_audio(audio, [&bytes](loia::Span<const loia::u8> chunk) { bytes.append_range(chunk); });
    if (test_output_open_failure) {
        if (rendered || rendered.error().code != engrave::ErrorCode::IO || !bytes.empty())
            return report_failure("output open failure did not return Io without calling the sink");
        const auto recovered = (*document)->render_audio(audio, [&bytes](loia::Span<const loia::u8> chunk) { bytes.append_range(chunk); });
        if (!recovered || bytes.empty()) return report_failure("render after output failure did not recover");
        return 0;
    }
    if (!rendered) return report_error(rendered.error());
    if (auto ok = write_audio(out_file, bytes); !ok) return report_failure(ok.error());
    if (print_summary) {
        loia::println("{{\"bytes\": {}, \"frames\": {}, \"seconds\": {:.3f}, \"extension\": \"{}\"}}", rendered->bytes, rendered->frames,
                      rendered->seconds, extension_of(audio.format));
    }
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    loia::String assets, out, score, test_startup_font;
    loia::Vec<loia::String> soundfonts;
    loia::String mode, format = "wav";
    bool repeats = true;
    bool no_audio = false;
    bool test_output_open_failure = false;
    int sample_rate = 44100;
    int png_dpi = 144;
    for (int i = 1; i < argc; ++i) {
        const loia::StrView argument = argv[i];
        const auto value = [&argument](loia::usize prefix) { return loia::String(argument.substr(prefix)); };
        if (argument.starts_with("--assets="))
            assets = value(9);
        else if (argument.starts_with("--soundfont="))
            soundfonts.push_back(value(12));
        else if (argument.starts_with("--out="))
            out = value(6);
        else if (argument.starts_with("--render=")) {
            mode = "render";
            score = value(9);
        } else if (argument.starts_with("--positions=")) {
            mode = "positions";
            score = value(12);
        } else if (argument.starts_with("--export=")) {
            mode = "export";
            score = value(9);
        } else if (argument.starts_with("--audio=")) {
            mode = "audio";
            score = value(8);
        } else if (argument.starts_with("--capture=")) {
            mode = "capture";
            score = value(10);
        } else if (argument.starts_with("--format="))
            format = value(9);
        else if (argument.starts_with("--sample-rate="))
            sample_rate = loia::from_chars<int>(argument.substr(14)).value_or(0);
        else if (argument.starts_with("--png-dpi="))
            png_dpi = loia::from_chars<int>(argument.substr(10)).value_or(0);
        else if (argument == "--no-repeats")
            repeats = false;
        else if (argument == "--no-audio")
            no_audio = true;
        else if (argument == "--test-output-open-failure")
            test_output_open_failure = true;
        else if (argument.starts_with("--test-startup-font="))
            test_startup_font = value(20);
        else
            return usage();
    }
    if (assets.empty() || score.empty() || out.empty() || mode.empty()) return usage();
    if (no_audio && (mode != "capture" || !soundfonts.empty())) return usage();

    // This test-only mode runs in a fresh process, so the first render's
    // temporary path is predictable without exposing engine internals.
    struct CacheCleanup {
        loia::String path;
        loia::String blocked;

        ~CacheCleanup() {
            if (!blocked.empty()) loia::ignore = efs::remove(blocked);
            if (!path.empty()) loia::ignore = efs::remove(path);
        }
    } cache_cleanup;

    engrave::EngineOptions options;
    options.resources = assets;
    options.soundfonts = soundfonts;
    options.audio_sample_rate = sample_rate;
    if (!test_startup_font.empty()) options.fonts.push_back(test_startup_font);
    if (test_output_open_failure) {
        auto created = efs::create_directory(out);
        if (mode != "audio" || format != "wav" || !created.is_ok() || !*created)
            return report_failure("test needs a new cache directory and WAV audio");
        cache_cleanup.path = out;
        options.cache_dir = out;
        const loia::u64 process = loia::env::current_pid();
        const loia::String blocked = efs::join(out, loia::format("engrave-audio-{}-1.wav", process));
        auto blocked_ok = efs::create_directory(blocked);
        if (!blocked_ok.is_ok() || !*blocked_ok) return report_failure("cannot block test output path");
        cache_cleanup.blocked = blocked;
    }
    auto engine = engrave::Engine::create(options);
    if (!engine) return report_error(engine.error());
    if (!test_startup_font.empty()) {
        const auto fonts = (*engine)->runtime_fonts();
        if (fonts.size() != 1 || fonts[0].id <= 0 || fonts[0].family.empty() || fonts[0].content_fingerprint.empty() ||
            !efs::is_absolute(fonts[0].path) || fonts[0].path == test_startup_font)
            return report_failure("startup font metadata is incomplete");
        const auto retained = fonts[0].path;
        const auto retained_bytes = efs::read_file_string(retained);
        const auto source_bytes = efs::read_file_string(test_startup_font);
        if (!retained_bytes || !source_bytes || retained_bytes->empty() || *retained_bytes != *source_bytes)
            return report_failure("startup font metadata did not identify the retained copy");
        { auto doomed = loia::move(*engine); }
        if (efs::exists(retained)) return report_failure("startup font survived Engine destruction");
        return 0;
    }

    if (mode == "positions") {
        auto document = (*engine)->open(score);
        if (!document) return report_error(document.error());
        if (auto ok = efs::create_directories(out); !ok.is_ok()) return report_failure(ok.error().message);
        for (const auto [kind, filename] : {loia::Pair{engrave::PositionKind::MEASURE, "measurePositions.json"},
                                            loia::Pair{engrave::PositionKind::SEGMENT, "segmentPositions.json"}}) {
            const auto positions = (*document)->positions(kind);
            if (!positions) return report_failure(positions.error().message);
            loia::JsonObject result = loia::JsonObject::sorted();
            result.set("page_size", music::sorted_json_obj({{"width", positions->page_width}, {"height", positions->page_height}}));
            loia::JsonArray elements;
            for (const auto &element : positions->elements)
                elements.push_back(music::sorted_json_obj({{"id", element.id},
                                                           {"x", element.x},
                                                           {"y", element.y},
                                                           {"sx", element.sx},
                                                           {"sy", element.sy},
                                                           {"page", element.page}}));
            loia::JsonArray events;
            for (const auto &event : positions->events)
                events.push_back(music::sorted_json_obj({{"elid", event.elid}, {"position", event.position}}));
            result.set("elements", loia::move(elements));
            result.set("events", loia::move(events));
            if (auto ok = efs::write_file_string(efs::join(out, filename), music::dump_json(music::Json(loia::move(result)))); !ok)
                return report_failure("cannot write positions");
        }
        return 0;
    }

    if (mode == "export") return run_export(**engine, score, out);

    if (mode == "render") {
        loia::usize pages = 0;
        const int rc = run_render(**engine, score, out, &pages, png_dpi);
        if (rc != 0) return rc;
        loia::println("{{\"pages\": {}}}", pages);
        return 0;
    }

    if (mode == "capture") {
        if (const int rc = run_export(**engine, score, out); rc != 0) return rc;
        loia::usize pages = 0;
        if (const int rc = run_render(**engine, score, out, &pages); rc != 0) return rc;
        if (!no_audio) {
            if (const int rc = run_audio(**engine, score, efs::join(out, "score.wav"), "wav", repeats, sample_rate, false, false); rc != 0)
                return rc;
        }
        loia::println("{{\"pages\": {}}}", pages);
        return 0;
    }

    return run_audio(**engine, score, out, format, repeats, sample_rate, test_output_open_failure, true);
}
