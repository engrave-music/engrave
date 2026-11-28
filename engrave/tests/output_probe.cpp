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
// an exception.

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "engrave/src/score/json.h"
#include <engrave/engrave.h>
#include <engrave/fs.h>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace {
namespace efs = engrave::fs;

std::string_view extension_of(engrave::AudioFormat format) {
    switch (format) {
        case engrave::AudioFormat::WAV: return "wav";
        case engrave::AudioFormat::FLAC: return "flac";
        case engrave::AudioFormat::OPUS: return "ogg";
        case engrave::AudioFormat::MP3: return "mp3";
    }
    return "bin";
}

void write(std::string_view path, const std::vector<std::byte> &data) {
    if (auto ok = efs::write_file_bytes(path, data); !ok) {
        throw std::runtime_error("cannot write '" + std::string(path) + "': " + ok.error().message);
    }
}

void write_audio(std::string_view path, const std::vector<std::byte> &data) { write(path, data); }

std::vector<std::string> notes(engrave::Document &doc) {
    auto outline = doc.outline();
    if (!outline) throw std::runtime_error("outline failed");
    std::vector<std::string> result;
    for (int first = 0; first < outline->measure_count; first += 128) {
        engrave::Query q;
        q.types = {"Note"};
        q.props = {"pitch"};
        q.first_measure = first;
        q.measure_count = std::min(128, outline->measure_count - first);
        auto found = doc.query(q);
        if (!found || found->next_cursor) throw std::runtime_error("note query incomplete");
        for (const auto &n : found->elements) {
            std::string row = std::to_string(n.staff) + ":" + std::to_string(n.voice) + ":" + std::to_string(n.tick.num) + "/" +
                              std::to_string(n.tick.den);
            for (const auto &p : n.props) {
                if (auto v = std::get_if<std::int64_t>(&p.value)) row += ":" + std::to_string(*v);
            }
            result.push_back(std::move(row));
        }
    }
    std::sort(result.begin(), result.end());
    return result;
}

int report_error(const engrave::Error &err) {
    std::fprintf(stderr, "error: %s: %s\n", std::string(engrave::to_string(err.code)).c_str(), err.message.c_str());
    return 2;
}

int usage() {
    std::fprintf(stderr, "usage: --assets=DIR [--soundfont=FILE]... --render=SCORE --out=DIR\n"
                         "       --assets=DIR --positions=SCORE --out=DIR\n"
                         "       --assets=DIR --export=SCORE --out=DIR\n"
                         "       --assets=DIR [--soundfont=FILE]... --audio=SCORE --format=NAME --out=FILE\n"
                         "       --assets=DIR (--soundfont=FILE... | --no-audio) --capture=SCORE --out=DIR\n");
    return 1;
}

int run_export(engrave::Engine &engine, std::string_view score, std::string_view out) {
    auto document = engine.open(score);
    if (!document) return report_error(document.error());
    if (auto ok = efs::create_directories(out); !ok) throw std::runtime_error(ok.error().message);
    const auto before = notes(**document);
    const std::pair<engrave::Format, const char *> formats[] = {{engrave::Format::MUSIC_XML, "score.musicxml"},
                                                                {engrave::Format::MSCZ, "score.mscz"},
                                                                {engrave::Format::MXL, "score.mxl"},
                                                                {engrave::Format::MIDI, "score.mid"}};
    for (auto [kind, name] : formats) {
        engrave::ExportOptions ex;
        ex.format = kind;
        auto bytes = (*document)->export_score(ex);
        if (!bytes) throw std::runtime_error(bytes.error().message);
        const std::string target = efs::join(out, name);
        write(target, *bytes);
        auto reopened = engine.open(target);
        if (!reopened) throw std::runtime_error(reopened.error().message);
        // Native serialization must preserve note placement and pitch exactly.
        // Interchange import normalizes voices/staves; the captured oracle owns it.
        if ((kind == engrave::Format::MSCZ || kind == engrave::Format::MSCX) && notes(**reopened) != before)
            throw std::runtime_error("native semantic reopen changed notes");
    }
    return 0;
}

int run_render(engrave::Engine &engine, std::string_view score, std::string_view out, std::size_t *out_pages, int png_dpi = 144) {
    auto document = engine.open(score);
    if (!document) return report_error(document.error());
    engrave::RenderOptions render;
    render.format = engrave::RenderFormat::SVG;
    const auto svg = (*document)->render(render);
    if (!svg) return report_error(svg.error());
    if (auto ok = efs::create_directories(out); !ok) throw std::runtime_error(ok.error().message);
    for (std::size_t page = 0; page < svg->pages.size(); ++page)
        write(efs::join(out, "page-" + std::to_string(page) + ".svg"), svg->pages[page]);

    render.format = engrave::RenderFormat::PNG;
    render.dpi = png_dpi;
    const auto png = (*document)->render(render);
    if (!png) return report_error(png.error());
    for (std::size_t page = 0; page < png->pages.size(); ++page)
        write(efs::join(out, "page-" + std::to_string(page) + ".png"), png->pages[page]);

    render.format = engrave::RenderFormat::PDF;
    render.dpi = 144;
    const auto pdf = (*document)->render(render);
    if (!pdf) return report_error(pdf.error());
    write(efs::join(out, "score.pdf"), pdf->document);
    if (out_pages) *out_pages = svg->pages.size();
    return 0;
}

int run_audio(engrave::Engine &engine, std::string_view score, std::string_view out_file, std::string_view format, bool repeats,
              int sample_rate, bool test_output_open_failure, bool print_summary) {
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

    std::vector<std::byte> bytes;
    const auto rendered = (*document)->render_audio(
        audio, [&bytes](std::span<const std::byte> chunk) { bytes.insert(bytes.end(), chunk.begin(), chunk.end()); });
    if (test_output_open_failure) {
        if (rendered || rendered.error().code != engrave::ErrorCode::IO || !bytes.empty())
            throw std::runtime_error("output open failure did not return Io without calling the sink");
        const auto recovered = (*document)->render_audio(
            audio, [&bytes](std::span<const std::byte> chunk) { bytes.insert(bytes.end(), chunk.begin(), chunk.end()); });
        if (!recovered || bytes.empty()) throw std::runtime_error("render after output failure did not recover");
        return 0;
    }
    if (!rendered) return report_error(rendered.error());
    write_audio(out_file, bytes);
    if (print_summary) {
        std::printf("{\"bytes\": %llu, \"frames\": %llu, \"seconds\": %.3f, \"extension\": \"%s\"}\n",
                    static_cast<unsigned long long>(rendered->bytes), static_cast<unsigned long long>(rendered->frames), rendered->seconds,
                    std::string(extension_of(audio.format)).c_str());
    }
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    std::string assets, out, score, test_startup_font;
    std::vector<std::string> soundfonts;
    std::string mode, format = "wav";
    bool repeats = true;
    bool no_audio = false;
    bool test_output_open_failure = false;
    int sample_rate = 44100;
    int png_dpi = 144;
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument = argv[i];
        const auto value = [&argument](std::size_t prefix) { return std::string(argument.substr(prefix)); };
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
            sample_rate = std::atoi(value(14).c_str());
        else if (argument.starts_with("--png-dpi="))
            png_dpi = std::atoi(value(10).c_str());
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

    try {
        // This test-only mode runs in a fresh process, so the first render's
        // temporary path is predictable without exposing engine internals.
        struct CacheCleanup {
            std::string path;
            std::string blocked;

            ~CacheCleanup() {
                if (!blocked.empty()) (void) efs::remove(blocked);
                if (!path.empty()) (void) efs::remove(path);
            }
        } cache_cleanup;

        engrave::EngineOptions options;
        options.resources = assets;
        options.soundfonts = soundfonts;
        options.audio_sample_rate = sample_rate;
        if (!test_startup_font.empty()) options.fonts.push_back(test_startup_font);
        if (test_output_open_failure) {
            auto created = efs::create_directory(out);
            if (mode != "audio" || format != "wav" || !created || !*created)
                throw std::runtime_error("test needs a new cache directory and WAV audio");
            cache_cleanup.path = out;
            options.cache_dir = out;
#ifdef _WIN32
            const int process = _getpid();
#else
            const int process = getpid();
#endif
            const std::string blocked = efs::join(out, "engrave-audio-" + std::to_string(process) + "-1.wav");
            auto blocked_ok = efs::create_directory(blocked);
            if (!blocked_ok || !*blocked_ok) throw std::runtime_error("cannot block test output path");
            cache_cleanup.blocked = blocked;
        }
        auto engine = engrave::Engine::create(options);
        if (!engine) return report_error(engine.error());
        if (!test_startup_font.empty()) {
            const auto fonts = (*engine)->runtime_fonts();
            if (fonts.size() != 1 || fonts[0].id <= 0 || fonts[0].family.empty() || fonts[0].content_fingerprint.empty() ||
                !efs::is_absolute(fonts[0].path) || fonts[0].path == test_startup_font)
                throw std::runtime_error("startup font metadata is incomplete");
            const auto retained = fonts[0].path;
            const auto retained_bytes = efs::read_file_string(retained);
            const auto source_bytes = efs::read_file_string(test_startup_font);
            if (!retained_bytes || !source_bytes || retained_bytes->empty() || *retained_bytes != *source_bytes)
                throw std::runtime_error("startup font metadata did not identify the retained copy");
            (*engine).reset();
            if (efs::exists(retained)) throw std::runtime_error("startup font survived Engine destruction");
            return 0;
        }

        if (mode == "positions") {
            auto document = (*engine)->open(score);
            if (!document) return report_error(document.error());
            if (auto ok = efs::create_directories(out); !ok) throw std::runtime_error(ok.error().message);
            for (const auto [kind, filename] : {std::pair{engrave::PositionKind::MEASURE, "measurePositions.json"},
                                                std::pair{engrave::PositionKind::SEGMENT, "segmentPositions.json"}}) {
                const auto positions = (*document)->positions(kind);
                if (!positions) throw std::runtime_error(positions.error().message);
                music::SortedJson result = music::make_object<music::SortedJson>();
                result["page_size"] = music::SortedJson{{"width", positions->page_width}, {"height", positions->page_height}};
                result["elements"] = music::make_array<music::SortedJson>();
                result["events"] = music::make_array<music::SortedJson>();
                for (const auto &element : positions->elements)
                    music::array_push(result["elements"], music::SortedJson{{"id", element.id},
                                                                            {"x", element.x},
                                                                            {"y", element.y},
                                                                            {"sx", element.sx},
                                                                            {"sy", element.sy},
                                                                            {"page", element.page}});
                for (const auto &event : positions->events)
                    music::array_push(result["events"], music::SortedJson{{"elid", event.elid}, {"position", event.position}});
                if (auto ok = efs::write_file_string(efs::join(out, filename), music::dump_json(result)); !ok)
                    throw std::runtime_error("cannot write positions");
            }
            return 0;
        }

        if (mode == "export") return run_export(**engine, score, out);

        if (mode == "render") {
            std::size_t pages = 0;
            const int rc = run_render(**engine, score, out, &pages, png_dpi);
            if (rc != 0) return rc;
            std::printf("{\"pages\": %zu}\n", pages);
            return 0;
        }

        if (mode == "capture") {
            if (const int rc = run_export(**engine, score, out); rc != 0) return rc;
            std::size_t pages = 0;
            if (const int rc = run_render(**engine, score, out, &pages); rc != 0) return rc;
            if (!no_audio) {
                if (const int rc = run_audio(**engine, score, efs::join(out, "score.wav"), "wav", repeats, sample_rate, false, false);
                    rc != 0)
                    return rc;
            }
            std::printf("{\"pages\": %zu}\n", pages);
            return 0;
        }

        return run_audio(**engine, score, out, format, repeats, sample_rate, test_output_open_failure, true);
    } catch (const std::exception &error) {
        std::fprintf(stderr, "exception: %s\n", error.what());
        return 3;
    }
}
