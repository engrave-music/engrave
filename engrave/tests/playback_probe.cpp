// SPDX-License-Identifier: GPL-3.0-only
#include <algorithm>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <loia/box.h>
#include <loia/fmt.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/time.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "audio/engine/internal/offlinecancellation.h"
#include "audio/engine/internal/offlinetiming.h"
#include "audio/engine/internal/playbackcapture.h"
#include "engrave/src/api/state.h"
#include "engrave/src/audio/engine_audio.h"
#include "engrave/src/audio/flat_playback_capture.h"
#include "engrave/src/runtime/engine_context.h"
#include "engrave/src/score/score_excerpts.h"
#include "playback_dump.h"
#include "playback_projection_flat.h"
#include <engrave/engine.h>
#include <engrave/fs.h>

#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#endif
#ifdef ENGRAVE_PLAYBACK_COUNTING
void install_allocation_hooks();
#endif

namespace {
using Clock = loia::SteadyClock;

double milliseconds(loia::TimePoint a, loia::TimePoint b) { return (b - a).as_s_f64() * 1000.0; }
} // namespace

int export_probe(int argc, char **argv, loia::Optional<loia::Box<engrave::Engine>> &engine) {
    try {
        if (argc < 5)
            throw std::invalid_argument("playback_probe ASSETS FONT SCORE OUTDIR [--rate N] [--no-repeats] [--no-reverb] [--mute-part N] "
                                        "[--excerpt N] [--measure] [--cancel-phase 1..5] [--cancel-poll N]");
        using namespace muse::audio;
        const loia::String dir(argv[4]);
        if (!engrave::fs::create_directories(dir).is_ok()) throw std::runtime_error("cannot create output directory");
        music::AudioRenderRequest request;
        request.output_path = engrave::fs::join(dir, "audio.wav");
        int rate = 44100, cancel_phase = 0, cancel_poll = 1, mute_part = -1;
        bool measure = false;
        for (int i = 5; i < argc; ++i) {
            std::string arg = argv[i];
            const auto number = [&] {
                if (++i >= argc) throw std::invalid_argument("missing option value");
                return std::stoi(argv[i]);
            };
            if (arg == "--rate")
                rate = number();
            else if (arg == "--no-repeats")
                request.use_repeats = false;
            else if (arg == "--no-reverb")
                request.reverb = false;
            else if (arg == "--measure")
                measure = true;
            else if (arg == "--cancel-phase")
                cancel_phase = number();
            else if (arg == "--cancel-poll")
                cancel_poll = number();
            else if (arg == "--mute-part")
                mute_part = number();
            else if (arg == "--excerpt")
                request.excerpt_id = number();
            else
                throw std::invalid_argument("unknown option: " + arg);
        }
        if ((rate != 44100 && rate != 48000) || cancel_phase < 0 || cancel_phase > 5 || cancel_poll < 1)
            throw std::invalid_argument("invalid rate/cancellation option");
        engrave::EngineOptions engine_options;
        engine_options.resources = argv[1];
        engine_options.audio_sample_rate = rate;
        engine_options.deterministic_ids = true;
        if (!engine) {
            auto created = engrave::Engine::create(engine_options);
            if (!created) throw std::runtime_error(created.error().message.c_str());
            engine = loia::move(*created);
        }
        auto document = (*engine)->open(argv[3]);
        if (!document) throw std::runtime_error(document.error().message.c_str());
        auto &context = engrave::DocumentAccess::context(**document);
        auto *master = engrave::DocumentAccess::master_score(**document);
        loia::String error;
        if (!music::initialize_engine_audio(context.audio(),
                                            music::EngineAudioSetup{loia::Vec<loia::String>::of(loia::String(argv[2])), rate}, &error))
            throw std::runtime_error(error.c_str());
        if (request.excerpt_id >= 0) {
            if (auto res = music::generate_score_excerpts(master); !res.has_value()) {
                throw std::runtime_error(res.error().message.c_str());
            }
        }
        auto tracks = music::engine_audio_tracks(master, request.excerpt_id);
        request.tracks.resize(tracks.size());
        for (std::size_t i = 0; i < tracks.size(); ++i)
            if (static_cast<int>(tracks[i].part_index) == mute_part) request.tracks[i].muted = true;
        test::PlaybackCapture::ids.clear();
        std::ofstream a, b, c;
        if (!measure) {
            a.open(engrave::fs::join(dir, "A.txt").c_str(), std::ios::binary);
            b.open(engrave::fs::join(dir, "B.txt").c_str(), std::ios::binary);
            c.open(engrave::fs::join(dir, "C.txt").c_str(), std::ios::binary);
            a << "legacy-mpe-v1\n";
            c << "synth-input-v2\n";
            music::FlatPlaybackCapture::dump_note = [](const muse::mpe::TrackEvents &track, const muse::mpe::NoteRecord &note,
                                                       const muse::mpe::ArticulationMap &articulations) {
                loia::StrBuf text;
                music::test::LegacyDump{text}.note(track, note, articulations);
                return text.take();
            };
            test::PlaybackCapture::track = [&](auto id, const auto &instrument, const auto &events) {
                loia::StrBuf text;
                music::test::FlatDump{text}.track(id, instrument, events);
                a.write(text.view().data(), static_cast<std::streamsize>(text.view().size()));
            };
            test::PlaybackCapture::synth = [&](loia::StrView text) { c.write(text.data(), static_cast<std::streamsize>(text.size())); };
            music::FlatPlaybackCapture::projection = [&](const mu::engraving::PlaybackScore &flat) {
                music::test::FlatProjection projection;
                projection.score(flat);
                const loia::StrView text = projection.view();
                b.write(text.data(), static_cast<std::streamsize>(text.size()));
            };
        }

        loia::TimePoint requested{}, observed{};
        loia::TimePoint release_poll{};
        std::vector<double> release_batches;
        release_batches.reserve(1024);
        int polls = 0;
        request.cancelled = [&] {
            if (measure && OfflineCancellation::phase == OfflineCancellation::Phase::EVENT_RELEASE) {
                const auto now = Clock::now();
                if (release_poll != loia::TimePoint{}) release_batches.push_back(milliseconds(release_poll, now));
                release_poll = now;
            } else {
                release_poll = {};
            }
            if (requested != loia::TimePoint{}) {
                if (observed == loia::TimePoint{}) observed = Clock::now();
                return true;
            }
            if (static_cast<int>(OfflineCancellation::phase) == cancel_phase && cancel_phase && ++polls == cancel_poll) {
                requested = Clock::now();
                // The following poll observes the request, including engine work between polls.
            }
            return false;
        };
#ifdef ENGRAVE_PLAYBACK_COUNTING
        install_allocation_hooks();
        // Allocation data cover only export, including teardown, excluding import/bootstrap/capture.
        if (!measure) throw std::invalid_argument("counting probe requires --measure");
        test::AllocationMetrics::enabled = true;
#endif
        const auto start = Clock::now();
        const auto result = music::export_score_audio(context.audio(), master, request);
        const auto returned = Clock::now();
        test::AllocationMetrics::enabled = false;
        test::PlaybackCapture::track = {};
        test::PlaybackCapture::synth = {};
        music::FlatPlaybackCapture::projection = {};
        music::FlatPlaybackCapture::dump_note = {};
        if (!measure) {
            a.flush();
            b.flush();
            c.flush();
            if (!a || !b || !c) throw std::runtime_error("dump write failed");
            if (b.tellp() == 0) throw std::runtime_error("dump B was not captured");
        }
        std::ofstream stats(engrave::fs::join(dir, "metrics.txt").c_str(), std::ios::binary);
        stats.precision(12);
        stats << "export_ms " << milliseconds(start, returned) << '\n';
        if (!release_batches.empty()) {
            std::sort(release_batches.begin(), release_batches.end());
            stats << "release_batch_count " << release_batches.size() << "\nrelease_batch_p95_ms "
                  << release_batches[(release_batches.size() * 95 - 1) / 100] << "\nrelease_batch_max_ms " << release_batches.back()
                  << '\n';
        }
        if (cancel_phase) {
            if (result.failure != music::AudioRenderResult::Failure::CANCELLED || observed == loia::TimePoint{} ||
                engrave::fs::exists(engrave::fs::join(dir, "audio.wav")))
                throw std::runtime_error("cancellation did not complete at requested phase");
            stats << "request_to_observed_ms " << milliseconds(requested, observed) << "\nobserved_to_return_ms "
                  << milliseconds(observed, returned) << "\nrequest_to_return_ms " << milliseconds(requested, returned) << '\n';
        } else if (!result.ok)
            throw std::runtime_error(result.error.c_str());
#ifdef _WIN32
        PROCESS_MEMORY_COUNTERS counters{};
        if (!GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)))
            throw std::runtime_error("GetProcessMemoryInfo failed");
        stats << "peak_working_set_bytes " << counters.PeakWorkingSetSize << '\n';
#endif
        const auto &t = OfflineTiming::current();
        const double values[] = {0, t.synth, t.render, t.encode, t.setup, t.teardown, t.create, t.fonts, t.flush, t.model, t.tracks, t.aux};
        for (unsigned i = 0; i < test::AllocationMetrics::phase_count; ++i) {
            stats << "seconds " << test::AllocationMetrics::names[i] << ' ' << values[i] << '\n';
            stats << "allocations " << test::AllocationMetrics::names[i];
            for (auto &n : test::AllocationMetrics::counts[i]) stats << ' ' << n.load();
            stats << '\n';
        }
        stats << "allocations total";
        for (unsigned op = 0; op < test::AllocationMetrics::OP_COUNT; ++op) {
            std::uint64_t total = 0;
            for (auto &phase : test::AllocationMetrics::counts) total += phase[op].load();
            stats << ' ' << total;
        }
        stats << '\n';
        std::ofstream meta(engrave::fs::join(dir, "build.txt").c_str(), std::ios::binary);
        meta << "cxx " << __cplusplus << "\nmode " << ENGRAVE_PLAYBACK_BUILD_MODE << '\n';
#ifdef NDEBUG
        meta << "NDEBUG 1\n";
#else
        meta << "NDEBUG 0\n";
#endif
#ifdef _WIN32
        meta << "runtime MD\nexceptions cxx\ncompiler_switch -std:c++23preview\n";
#endif
#ifdef _MSC_FULL_VER
        meta << "msvc " << _MSC_FULL_VER << '\n';
#endif
        meta << "rate " << rate << "\nframes " << result.frames << "\nchannels 2\nsample_format FLOAT32\n";
        if (!stats || !meta) throw std::runtime_error("report write failed");
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}

// Each invocation owns fresh requests, streams and capture callbacks; the Engine survives the sequence.
int main(int argc, char **argv) {
    loia::Optional<loia::Box<engrave::Engine>> engine;
    loia::Vec<char *> args(argv, argv + argc);
    loia::Vec<loia::Pair<char *, char *>> next;
    for (loia::usize i = 5; i < args.size();) {
        if (std::string_view(args[i]) == "--next") {
            if (i + 2 >= args.size()) return 2;
            next.emplace_back(args[i + 1], args[i + 2]);
            args.erase(args.begin() + i, args.begin() + i + 3);
        } else
            ++i;
    }
    int result = export_probe(static_cast<int>(args.size()), args.data(), engine);
    for (const auto &[score, output] : next) {
        if (result) break;
        args[3] = score;
        args[4] = output;
        result = export_probe(static_cast<int>(args.size()), args.data(), engine);
    }
    return result;
}
