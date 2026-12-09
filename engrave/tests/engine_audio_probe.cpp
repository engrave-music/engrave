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

#include <loia/ascii.h>
#include <loia/charconv.h>
#include <loia/expected.h>
#ifndef _WIN32
#include <loia/fs.h>
#endif
#include <loia/io.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/time.h>
#include <loia/types.h>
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

constexpr loia::usize k_max_score_bytes = 8 * 1024 * 1024;

loia::String lowercase(loia::StrView value) {
    loia::String result;
    result.reserve(value.size());
    for (char c : value) result.push_back(loia::to_ascii_lower(c));
    return result;
}

loia::Expected<loia::String, loia::String> score_format_from_path(loia::StrView path) {
    const loia::String ext = lowercase(engrave::fs::extension(path));
    if (ext == ".musicxml" || ext == ".xml") {
        return loia::String("musicxml");
    }
    if (ext == ".mxl") {
        return loia::String("mxl");
    }
    if (ext == ".mscx") {
        return loia::String("mscx");
    }
    if (ext == ".mscz") {
        return loia::String("mscz");
    }
    if (ext == ".mid" || ext == ".midi" || ext == ".kar") {
        return loia::String("mid");
    }
    if (ext == ".gp" || ext == ".gp3" || ext == ".gp4" || ext == ".gp5" || ext == ".gp6" || ext == ".gp7" || ext == ".gpx" ||
        ext == ".gtp" || ext == ".ptb") {
        return ext.substr(1);
    }
    return loia::Unexpected(loia::String("unsupported score extension: ") + ext);
}

loia::Expected<loia::String, loia::String> audio_format_from_path(loia::StrView path) {
    const loia::String ext = lowercase(engrave::fs::extension(path));
    if (ext == ".wav") {
        return loia::String("wav");
    }
    if (ext == ".flac") {
        return loia::String("flac");
    }
    if (ext == ".ogg") {
        return loia::String("ogg");
    }
    if (ext == ".mp3") {
        return loia::String("mp3");
    }
    return loia::Unexpected(loia::String("unsupported audio extension: ") + ext);
}

loia::Expected<music::EngineAudioFormat, loia::String> parse_audio_format(loia::StrView name) {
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
    return loia::Unexpected(loia::String("unsupported audio format: ") + name);
}

loia::Expected<loia::String, loia::String> read_file(loia::StrView path) {
    const auto size = engrave::fs::file_size(path);
    if (!size) {
        return loia::Unexpected(loia::String("cannot stat score file: ") + path);
    }
    if (*size == 0 || *size > ::k_max_score_bytes) {
        return loia::Unexpected(loia::String("score file must contain 1..8388608 bytes"));
    }
    auto data = engrave::fs::read_file_string(path, ::k_max_score_bytes);
    if (!data) {
        return loia::Unexpected(loia::String("cannot open score file: ") + path);
    }
    return loia::move(*data);
}

loia::u64 peak_working_set_bytes() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX counters{};
    if (!GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&counters), sizeof(counters))) {
        return 0;
    }
    return static_cast<loia::u64>(counters.PeakWorkingSetSize);
#else
    // VmHWM is the peak resident set size in KiB on Linux.
    const auto status = loia::fs::read_file_string("/proc/self/status");
    if (!status) {
        return 0;
    }
    loia::StrView rest = status->view();
    while (!rest.empty()) {
        const auto nl = rest.find('\n');
        const loia::StrView line = nl ? rest.substr(0, *nl) : rest;
        if (const auto tail = line.strip_prefix("VmHWM:")) {
            const loia::StrView trimmed = tail->trim_start();
            loia::usize digits = 0;
            while (digits < trimmed.size() && loia::is_ascii_digit(trimmed[digits])) ++digits;
            if (const auto kib = loia::from_chars<loia::u64>(trimmed.substr(0, digits))) {
                return *kib * 1024ULL;
            }
            return 0;
        }
        if (!nl) break;
        rest = rest.substr(*nl + 1);
    }
    return 0;
#endif
}

double seconds_since(loia::TimePoint start) { return (loia::SteadyClock::now() - start).as_s_f64(); }

Json track_json(const music::EngineAudioTrackInfo &track) {
    return music::sorted_json_obj({
        {"partId", track.part_id},
        {"instrumentId", track.instrument_id},
        {"partName", track.part_name},
        {"instrumentName", track.instrument_name},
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
        loia::eprintln("Usage: engine_audio_probe ASSETS SOUNDFONT SCORE OUT.EXT"
                       " [--no-repeats] [--mute-part N]");
        return 2;
    }

    const loia::String assets = argv[1];
    const loia::String soundfont = argv[2];
    const loia::String score_path(argv[3]);
    const loia::String output_path_value(argv[4]);

    bool use_repeats_value = true;
    bool capture_midi = false;
    loia::Vec<int> mute_parts;
    int excerpt_id_value = -1;
    for (int i = 5; i < argc; ++i) {
        const loia::StrView arg = argv[i];
        if (arg == "--no-repeats") {
            use_repeats_value = false;
        } else if (arg == "--midi-events") {
            capture_midi = true;
        } else if (arg == "--mute-part" && i + 1 < argc) {
            const auto parsed = loia::from_chars<int>(argv[++i]);
            if (!parsed) {
                loia::eprintln("Invalid argument: --mute-part expects integer");
                return 2;
            }
            mute_parts.push_back(*parsed);
        } else if (arg == "--excerpt" && i + 1 < argc) {
            const auto parsed = loia::from_chars<int>(argv[++i]);
            if (!parsed) {
                loia::eprintln("Invalid argument: --excerpt expects integer");
                return 2;
            }
            excerpt_id_value = *parsed;
        } else {
            loia::eprintln("Unknown argument: {}", arg);
            return 2;
        }
    }

    const auto report_failure = [&](loia::StrView message) {
        out.set("ok", false);
        out.set("error", message);
        out.set("peakWorkingSetBytes", peak_working_set_bytes());
        out.set("peakWorkingSetMiB", peak_working_set_bytes() / (1024.0 * 1024.0));
        loia::println("{}", music::dump_json(Json(loia::move(out)), 2));
        return 1;
    };

    out.set("assets", assets);
    out.set("score", score_path);
    out.set("output", output_path_value);
    out.set("repeats", use_repeats_value);
    out.set("excerptId", excerpt_id_value);
    loia::JsonArray mute_parts_json;
    for (const int mute_part : mute_parts) mute_parts_json.push_back(mute_part);
    out.set("muteParts", loia::move(mute_parts_json));
    const auto audio_format_res = audio_format_from_path(output_path_value);
    if (!audio_format_res) return report_failure(audio_format_res.error());
    const loia::String &audio_format = *audio_format_res;
    out.set("format", audio_format);

    const auto score_format_res = score_format_from_path(score_path);
    if (!score_format_res) return report_failure(score_format_res.error());
    const loia::String &score_format = *score_format_res;
    const auto score_bytes_res = read_file(score_path);
    if (!score_bytes_res) return report_failure(score_bytes_res.error());
    const loia::String &score_bytes = *score_bytes_res;
    out.set("scoreFormat", score_format);

    auto runtime_start = loia::SteadyClock::now();
    auto context_res = music::EngineContext::create(assets);
    if (!context_res) return report_failure(context_res.error().message);
    music::EngineContext &context = **context_res;
    auto score = music::load_native_score(context, score_bytes, score_format);
    if (!score) return report_failure(score.error().message);
    mu::engraving::MasterScore *master = (*score)->master_score();
    out.set("loadSeconds", seconds_since(runtime_start));

    auto engine_start = loia::SteadyClock::now();
    loia::String bootstrap_error;
    const bool engine_ready = music::initialize_engine_audio(context.audio(), soundfont, &bootstrap_error);
    out.set("engineSeconds", seconds_since(engine_start));
    loia::JsonObject soundfont_json = loia::JsonObject::sorted();
    soundfont_json.set("path", soundfont);
    soundfont_json.set("resourceId", music::engine_soundfont_resource_id(context.audio()));
    soundfont_json.set("uri", music::engine_soundfont_uri(context.audio()));
    soundfont_json.set("uriRoundTrip", false);
    if (!engine_ready) {
        out.set("soundfont", loia::move(soundfont_json));
        return report_failure(bootstrap_error.empty() ? loia::StrView("engine initialisation failed") : bootstrap_error.view());
    }

    {
        // Windows drive letters and non-ASCII names must survive
        // soundfont_uri_from_local_file()/soundfont_uri_to_local_file().
        const loia::String round_tripped = muse::audio::synth::soundfont_uri_to_local_file(music::engine_soundfont_uri(context.audio()));
        const auto expected = engrave::fs::absolute(soundfont);
        soundfont_json.set("uriRoundTrip", expected.has_value() && engrave::fs::path_equal(engrave::fs::lexically_normal(round_tripped),
                                                                                           engrave::fs::lexically_normal(*expected)));
    }
    out.set("soundfont", loia::move(soundfont_json));

    if (excerpt_id_value >= 0) {
        // One excerpt per visible part when the file has none; existing
        // excerpts are left untouched.
        if (auto res = music::generate_score_excerpts(master); !res.has_value()) {
            return report_failure(res.error().message);
        }
    }
    out.set("excerptCount", master->excerpts().size());
    const auto tracks_res = music::engine_audio_tracks(master, excerpt_id_value);
    if (!tracks_res) return report_failure(tracks_res.error().message);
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
        if (mute_part < 0 || static_cast<loia::usize>(mute_part) >= master->parts().size()) {
            return report_failure("--mute-part index is out of range");
        }
        for (loia::usize index = 0; index < tracks.size(); ++index) {
            if (tracks[index].part_index == static_cast<loia::usize>(mute_part)) {
                request.tracks[index].muted = true;
            }
        }
    }

    auto export_start = loia::SteadyClock::now();
    loia::usize midi_event_count = 0;
    loia::JsonArray midi_events;
    if (capture_midi) {
        constexpr loia::usize k_max_midi_events = 1000000;
        midi_events.reserve(4096);
        music::set_engine_audio_midi_event_hook(context.audio(),
                                                [&midi_event_count, &midi_events](const muse::midi::Event &event, loia::u64 frame) {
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
    out.set("error", result.error);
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
    loia::println("{}", music::dump_json(out_json, 2));
    return music::json_as<bool>(out_json["ok"]) ? 0 : 1;
}
