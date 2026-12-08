// SPDX-License-Identifier: GPL-3.0-only
//
// CLI probe for the headless MuseScore audio engine driver (roadmap step 5).
//
//   engine_audio_probe ASSETS SOUNDFONT SCORE OUT.EXT [--no-repeats] [--mute-part N] [--excerpt N]
//
// ASSETS is the native runtime asset root (.runtime/assets), SOUNDFONT an
// .sf2/.sf3 file, SCORE a MusicXML/MSCZ/MSCX/MIDI/GuitarPro file and OUT.EXT
// the target audio file. --mute-part N mutes every track of the zero-based
// part index N (repeatable; mix check); --excerpt N selects the zero-based
// excerpt to render (one excerpt per visible part is generated first when the
// score has none). --midi-events records the events FluidSynth handles together
// with their render-frame (sample) offset; at most the first 1,000,000 are
// printed and midiEventsTruncated marks a longer stream. The probe prints one
// JSON object on stdout; engine and engraving logs go to stderr.

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#ifndef _WIN32
#include <fstream>
#endif
#include <iostream>
#include <string>
#include <vector>

#include <loia/charconv.h>
#include <loia/expected.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/time.h>
#include <loia/vec.h>

#include "audio/common/soundfonttypes.h"
#include "engrave/src/audio/engine_audio.h"
#include "engrave/src/runtime/engine_context.h"
#include "engrave/src/runtime/score_io.h"
#include "engrave/src/score/json.h"
#include "engrave/src/score/score_excerpts.h"
#include "engraving/dom/masterscore.h"
#include "engraving/engravingproject.h"
#include "test_json.h"
#include <engrave/fs.h>

#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#endif

namespace {
using Json = music::Json;

constexpr std::size_t k_max_score_bytes = 8 * 1024 * 1024;

std::string lowercase(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

loia::Expected<std::string, std::string> score_format_from_path(loia::StrView path) {
    const loia::StrView raw_ext = engrave::fs::extension(path);
    const std::string ext = lowercase(std::string(raw_ext.data(), raw_ext.size()));
    if (ext == ".musicxml" || ext == ".xml") {
        return std::string("musicxml");
    }
    if (ext == ".mxl") {
        return std::string("mxl");
    }
    if (ext == ".mscx") {
        return std::string("mscx");
    }
    if (ext == ".mscz") {
        return std::string("mscz");
    }
    if (ext == ".mid" || ext == ".midi" || ext == ".kar") {
        return std::string("mid");
    }
    if (ext == ".gp" || ext == ".gp3" || ext == ".gp4" || ext == ".gp5" || ext == ".gp6" || ext == ".gp7" || ext == ".gpx" ||
        ext == ".gtp" || ext == ".ptb") {
        return ext.substr(1);
    }
    return loia::Unexpected(std::string("unsupported score extension: ") + ext);
}

loia::Expected<std::string, std::string> audio_format_from_path(loia::StrView path) {
    const loia::StrView raw_ext = engrave::fs::extension(path);
    const std::string ext = lowercase(std::string(raw_ext.data(), raw_ext.size()));
    if (ext == ".wav") {
        return std::string("wav");
    }
    if (ext == ".flac") {
        return std::string("flac");
    }
    if (ext == ".ogg") {
        return std::string("ogg");
    }
    if (ext == ".mp3") {
        return std::string("mp3");
    }
    return loia::Unexpected(std::string("unsupported audio extension: ") + ext);
}

loia::Expected<music::EngineAudioFormat, std::string> parse_audio_format(const std::string &name) {
    if (name == "wav") {
        return music::EngineAudioFormat::WAV;
    }
    if (name == "flac") {
        return music::EngineAudioFormat::FLAC;
    }
    if (name == "ogg") {
        return music::EngineAudioFormat::OGG;
    }
    if (name == "mp3") {
        return music::EngineAudioFormat::MP3;
    }
    return loia::Unexpected(std::string("unsupported audio format: ") + name);
}

loia::Expected<std::string, std::string> read_file(loia::StrView path) {
    const auto size = engrave::fs::file_size(path);
    if (!size) {
        return loia::Unexpected("cannot stat score file: " + std::string(path.data(), path.size()));
    }
    if (*size == 0 || *size > ::k_max_score_bytes) {
        return loia::Unexpected(std::string("score file must contain 1..8388608 bytes"));
    }
    const auto data = engrave::fs::read_file_string(path, ::k_max_score_bytes);
    if (!data) {
        return loia::Unexpected("cannot open score file: " + std::string(path.data(), path.size()));
    }
    return std::string(data->data(), data->size());
}

std::uint64_t peak_working_set_bytes() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX counters{};
    if (!GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&counters), sizeof(counters))) {
        return 0;
    }
    return static_cast<std::uint64_t>(counters.PeakWorkingSetSize);
#else
    // VmHWM is the peak resident set size in KiB on Linux.
    std::ifstream status("/proc/self/status");
    std::string line;
    while (std::getline(status, line)) {
        if (line.rfind("VmHWM:", 0) == 0) {
            return std::strtoull(line.c_str() + 6, nullptr, 10) * 1024ULL;
        }
    }
    return 0;
#endif
}

double seconds_since(loia::TimePoint start) { return (loia::SteadyClock::now() - start).as_s_f64(); }

std::string to_std(loia::StrView value) { return std::string(value.data(), value.size()); }

Json track_json(const music::EngineAudioTrackInfo &track) {
    return music::sorted_json_obj({
        {"partId", to_std(track.part_id)},
        {"instrumentId", to_std(track.instrument_id)},
        {"partName", to_std(track.part_name)},
        {"instrumentName", to_std(track.instrument_name)},
        {"chordSymbols", track.chord_symbols},
        {"partIndex", track.part_index},
    });
}

loia::JsonObject midi_event_json(const muse::midi::Event &event) {
    loia::JsonObject json = loia::JsonObject::sorted();
    json.set("opcode", event.opcode_string());
    if (!event.is_channel_voice()) {
        return json;
    }

    json.set("channel", static_cast<int>(event.channel()));
    switch (event.opcode()) {
        case muse::midi::Event::Opcode::NOTE_ON:
        case muse::midi::Event::Opcode::NOTE_OFF:
            json.set("note", static_cast<int>(event.note()));
            json.set("velocity", static_cast<int>(event.velocity7()));
            break;
        case muse::midi::Event::Opcode::CONTROL_CHANGE:
            json.set("index", static_cast<int>(event.index()));
            json.set("data", static_cast<int>(event.data7()));
            break;
        case muse::midi::Event::Opcode::PITCH_BEND: json.set("pitchBend", static_cast<int>(event.pitch_bend14())); break;
        case muse::midi::Event::Opcode::PROGRAM_CHANGE: json.set("program", static_cast<int>(event.program())); break;
        default: break;
    }

    return json;
}
} // namespace

int main(int argc, char **argv) {
    loia::JsonObject out = loia::JsonObject::sorted();
    out.set("ok", false);

    if (argc < 5) {
        std::cerr << "Usage: engine_audio_probe ASSETS SOUNDFONT SCORE OUT.EXT"
                     " [--no-repeats] [--mute-part N]\n";
        return 2;
    }

    const std::string assets = argv[1];
    const std::string soundfont = argv[2];
    const loia::String score_path(argv[3]);
    const loia::String output_path_value(argv[4]);

    bool use_repeats_value = true;
    bool capture_midi = false;
    std::vector<int> mute_parts;
    int excerpt_id_value = -1;
    for (int i = 5; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--no-repeats") {
            use_repeats_value = false;
        } else if (arg == "--midi-events") {
            capture_midi = true;
        } else if (arg == "--mute-part" && i + 1 < argc) {
            const auto parsed = loia::from_chars<int>(argv[++i]);
            if (!parsed) {
                std::cerr << "Invalid argument: --mute-part expects integer\n";
                return 2;
            }
            mute_parts.push_back(*parsed);
        } else if (arg == "--excerpt" && i + 1 < argc) {
            const auto parsed = loia::from_chars<int>(argv[++i]);
            if (!parsed) {
                std::cerr << "Invalid argument: --excerpt expects integer\n";
                return 2;
            }
            excerpt_id_value = *parsed;
        } else {
            std::cerr << "Unknown argument: " << arg << '\n';
            return 2;
        }
    }

    const auto report_failure = [&](const std::string &message) {
        out.set("ok", false);
        out.set("error", message);
        out.set("peakWorkingSetBytes", peak_working_set_bytes());
        out.set("peakWorkingSetMiB", peak_working_set_bytes() / (1024.0 * 1024.0));
        std::cout << music::dump_json(Json(loia::move(out)), 2).c_str() << '\n';
        return 1;
    };

    out.set("assets", assets);
    out.set("score", to_std(score_path));
    out.set("output", to_std(output_path_value));
    out.set("repeats", use_repeats_value);
    out.set("excerptId", excerpt_id_value);
    loia::JsonArray mute_parts_json;
    for (const int mute_part : mute_parts) mute_parts_json.push_back(mute_part);
    out.set("muteParts", loia::move(mute_parts_json));
    const auto audio_format_res = audio_format_from_path(output_path_value);
    if (!audio_format_res) return report_failure(audio_format_res.error());
    const std::string &audio_format = *audio_format_res;
    out.set("format", audio_format);

    const auto score_format_res = score_format_from_path(score_path);
    if (!score_format_res) return report_failure(score_format_res.error());
    const std::string &score_format = *score_format_res;
    const auto score_bytes_res = read_file(score_path);
    if (!score_bytes_res) return report_failure(score_bytes_res.error());
    const std::string &score_bytes = *score_bytes_res;
    out.set("scoreFormat", score_format);

    auto runtime_start = loia::SteadyClock::now();
    auto context_res = music::EngineContext::create(assets);
    if (!context_res) return report_failure(to_std(context_res.error().message));
    music::EngineContext &context = **context_res;
    auto score = music::load_native_score(context, score_bytes, score_format);
    if (!score) return report_failure(to_std(score.error().message));
    mu::engraving::MasterScore *master = (*score)->master_score();
    out.set("loadSeconds", seconds_since(runtime_start));

    auto engine_start = loia::SteadyClock::now();
    loia::String bootstrap_error;
    const bool engine_ready = music::initialize_engine_audio(context.audio(), soundfont, &bootstrap_error);
    out.set("engineSeconds", seconds_since(engine_start));
    loia::JsonObject soundfont_json = loia::JsonObject::sorted();
    soundfont_json.set("path", soundfont);
    soundfont_json.set("resourceId", to_std(music::engine_soundfont_resource_id(context.audio())));
    soundfont_json.set("uri", to_std(music::engine_soundfont_uri(context.audio())));
    soundfont_json.set("uriRoundTrip", false);
    if (!engine_ready) {
        out.set("soundfont", loia::move(soundfont_json));
        return report_failure(bootstrap_error.empty() ? "engine initialisation failed" : bootstrap_error.c_str());
    }

    {
        // Windows drive letters and non-ASCII names must survive
        // soundfont_uri_from_local_file()/soundfont_uri_to_local_file().
        const loia::String round_tripped = muse::audio::synth::soundfont_uri_to_local_file(music::engine_soundfont_uri(context.audio()));
        const auto expected = engrave::fs::absolute(loia::StrView(soundfont.data(), soundfont.size()));
        soundfont_json.set("uriRoundTrip", expected.has_value() && engrave::fs::path_equal(engrave::fs::lexically_normal(loia::StrView(
                                                                                               round_tripped.data(), round_tripped.size())),
                                                                                           engrave::fs::lexically_normal(*expected)));
    }
    out.set("soundfont", loia::move(soundfont_json));

    if (excerpt_id_value >= 0) {
        // One excerpt per visible part when the file has none; existing
        // excerpts are left untouched.
        if (auto res = music::generate_score_excerpts(master); !res.has_value()) {
            return report_failure(to_std(res.error().message));
        }
    }
    out.set("excerptCount", master->excerpts().size());
    const auto tracks_res = music::engine_audio_tracks(master, excerpt_id_value);
    if (!tracks_res) return report_failure(to_std(tracks_res.error().message));
    const loia::Vec<music::EngineAudioTrackInfo> &tracks = *tracks_res;
    out.set("trackCount", tracks.size());

    const auto parsed_audio_format = parse_audio_format(audio_format);
    if (!parsed_audio_format) return report_failure(parsed_audio_format.error());
    music::AudioRenderRequest request;
    request.format = *parsed_audio_format;
    request.output_path = output_path_value;
    request.excerpt_id = excerpt_id_value;
    request.use_repeats = use_repeats_value;
    request.tracks.resize(tracks.size());
    for (const int mute_part : mute_parts) {
        if (mute_part < 0 || static_cast<std::size_t>(mute_part) >= master->parts().size()) {
            return report_failure("--mute-part index is out of range");
        }
        for (std::size_t index = 0; index < tracks.size(); ++index) {
            if (tracks[index].part_index == static_cast<std::size_t>(mute_part)) {
                request.tracks[index].muted = true;
            }
        }
    }

    auto export_start = loia::SteadyClock::now();
    std::size_t midi_event_count = 0;
    loia::JsonArray midi_events;
    if (capture_midi) {
        constexpr std::size_t k_max_midi_events = 1000000;
        midi_events.reserve(4096);
        music::set_engine_audio_midi_event_hook(context.audio(),
                                                [&midi_event_count, &midi_events](const muse::midi::Event &event, std::uint64_t frame) {
                                                    ++midi_event_count;
                                                    if (midi_events.size() < k_max_midi_events) {
                                                        loia::JsonObject json = midi_event_json(event);
                                                        json.set("frame", frame);
                                                        midi_events.push_back(loia::move(json));
                                                    }
                                                });
    }
    const music::AudioRenderResult result = music::export_score_audio(context.audio(), master, request);
    if (capture_midi) {
        music::set_engine_audio_midi_event_hook(context.audio(), nullptr);
    }
    out.set("exportSeconds", seconds_since(export_start));

    out.set("playTime", result.play_time_secs);
    out.set("duration", result.duration_secs);
    out.set("frames", result.frames);
    out.set("bytes", result.bytes);
    out.set("ok", result.ok);
    out.set("error", to_std(result.error));
    loia::JsonArray tracks_json;
    for (const music::EngineAudioTrackInfo &track : tracks) {
        tracks_json.push_back(track_json(track));
    }
    out.set("tracks", loia::move(tracks_json));
    out.set("midiEventTotal", midi_event_count);
    out.set("midiEventsTruncated", midi_event_count > midi_events.size());
    if (capture_midi) {
        out.set("midiEvents", loia::move(midi_events));
    }
    out.set("peakWorkingSetBytes", peak_working_set_bytes());
    out.set("peakWorkingSetMiB", peak_working_set_bytes() / (1024.0 * 1024.0));

    const Json out_json(loia::move(out));
    std::cout << music::dump_json(out_json, 2).c_str() << '\n';
    return music::json_as<bool>(out_json["ok"]) ? 0 : 1;
}
