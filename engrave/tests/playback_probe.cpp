// SPDX-License-Identifier: GPL-3.0-only

#ifdef _WIN32
#include "win32_probe.h"
#endif

import loia;
import engrave.audio;
import engrave.mpe;
import engrave;
import engrave.fs;
import engrave.score.playback;
import engrave.api.internal.audio;
import engrave.api.internal;
import engrave.test_playback;
import engrave.test_score;

#ifdef ENGRAVE_PLAYBACK_COUNTING
void install_allocation_hooks();
#endif

namespace {
using Clock = loia::SteadyClock;

double milliseconds(loia::TimePoint a, loia::TimePoint b) { return (b - a).as_s_f64() * 1000.0; }

// Unbuffered output file; an unopened or failed file stays in the failed state.
struct Dump {
    loia::fs::File file;
    loia::usize bytes = 0;
    bool ok = true;

    void open(loia::StrView path) {
        auto opened = loia::fs::File::open(path, loia::fs::OpenMode::WriteTruncate);
        if (opened)
            file = loia::move(*opened);
        else
            ok = false;
    }

    void write(loia::StrView text) {
        bytes += text.size();
        if (!file.is_open() || !file.write_all(text.as_bytes()).is_ok()) ok = false;
    }

    template <class... Args>
    void print(loia::FormatString<loia::type_identity_t<Args>...> fmt, const Args &...args) {
        loia::StrBuf buf;
        loia::format_to(buf, fmt, args...);
        write(buf.view());
    }

    void close() {
        if (file.is_open() && !file.close().is_ok()) ok = false;
    }
};
} // namespace

int export_probe(int argc, char **argv, loia::Optional<loia::Box<engrave::Engine>> &engine) {
    auto fail = [](const char *msg) -> int {
        loia::eprintln("{}", msg);
        return 1;
    };
    if (argc < 5)
        return fail("playback_probe ASSETS FONT SCORE OUTDIR [--rate N] [--no-repeats] [--no-reverb] [--mute-part N] "
                    "[--excerpt N] [--measure] [--cancel-phase 1..5] [--cancel-poll N]");
    using namespace engrave::base::audio;
    const loia::String dir(argv[4]);
    if (!engrave::fs::create_directories(dir).is_ok()) return fail("cannot create output directory");
    const loia::String output_path = engrave::fs::join(dir, "audio.wav");
    engrave::AudioOptions options;
    int excerpt_id = -1;
    int rate = 44100, cancel_phase = 0, cancel_poll = 1, mute_part = -1;
    bool measure = false;
    for (int i = 5; i < argc; ++i) {
        const loia::StrView arg(argv[i]);
        const auto parse_int = [&](int &dst) -> bool {
            if (++i >= argc) {
                loia::eprintln("missing option value");
                return false;
            }
            const auto parsed = loia::from_chars<int>(argv[i]);
            if (!parsed) {
                loia::eprintln("invalid integer option value");
                return false;
            }
            dst = *parsed;
            return true;
        };
        if (arg == "--rate") {
            if (!parse_int(rate)) return 1;
        } else if (arg == "--no-repeats")
            options.use_repeats = false;
        else if (arg == "--no-reverb")
            options.reverb = false;
        else if (arg == "--measure")
            measure = true;
        else if (arg == "--cancel-phase") {
            if (!parse_int(cancel_phase)) return 1;
        } else if (arg == "--cancel-poll") {
            if (!parse_int(cancel_poll)) return 1;
        } else if (arg == "--mute-part") {
            if (!parse_int(mute_part)) return 1;
        } else if (arg == "--excerpt") {
            if (!parse_int(excerpt_id)) return 1;
        } else {
            loia::eprintln("unknown option: {}", arg);
            return 1;
        }
    }
    if ((rate != 44100 && rate != 48000) || cancel_phase < 0 || cancel_phase > 5 || cancel_poll < 1)
        return fail("invalid rate/cancellation option");
    engrave::EngineOptions engine_options;
    engine_options.resources = argv[1];
    engine_options.audio_sample_rate = rate;
    engine_options.deterministic_ids = true;
    if (!engine) {
        auto created = engrave::Engine::create(engine_options);
        if (!created) return fail(created.error().message.c_str());
        engine = loia::move(*created);
    }
    auto document = (*engine)->open(argv[3]);
    if (!document) return fail(document.error().message.c_str());
    auto &context = engrave::DocAccess::context(**document);
    auto *master = engrave::DocAccess::master_score(**document);
    const auto initialized = engrave::runtime::initialize_engine_audio(
        context.audio(), engrave::runtime::EngineAudioSetup{loia::Vec<loia::String>::of(loia::String(argv[2])), rate});
    if (!initialized) return fail(initialized.error().message.c_str());
    // Keep diagnostic projections complete, including muted tracks. Measurements exercise normal export.
    engrave::runtime::AudioRenderDebugHooks hooks;
    hooks.full_playback = !measure;
    hooks.remove_on_encoder_failure = false;
    if (excerpt_id >= 0) {
        if (auto res = engrave::runtime::generate_score_excerpts(master); !res.has_value()) {
            return fail(res.error().message.c_str());
        }
    }
    auto tracks_res = engrave::runtime::engine_audio_tracks(master, excerpt_id);
    if (!tracks_res) return fail(tracks_res.error().message.c_str());
    const auto &tracks = *tracks_res;
    loia::Vec<engrave::runtime::ResolvedTrackMix> track_mixes(tracks.size());
    for (loia::usize i = 0; i < tracks.size(); ++i)
        if (static_cast<int>(tracks[i].part_index) == mute_part) track_mixes[i].mix.mute = true;
    test::PlaybackCapture::ids.clear();
    Dump a, b, c;
    if (!measure) {
        a.open(engrave::fs::join(dir, "A.txt"));
        b.open(engrave::fs::join(dir, "B.txt"));
        c.open(engrave::fs::join(dir, "C.txt"));
        a.write("legacy-mpe-v1\n");
        c.write("synth-input-v2\n");
        engrave::runtime::FlatPlaybackCapture::dump_note = [](const engrave::base::mpe::TrackEvents &track,
                                                              const engrave::base::mpe::NoteRecord &note,
                                                              const engrave::base::mpe::ArticulationMap &articulations) {
            loia::StrBuf text;
            engrave::runtime::test::LegacyDump{text}.note(track, note, articulations);
            return text.take();
        };
        test::PlaybackCapture::track = [&](auto id, const auto &instrument, const auto &events) {
            loia::StrBuf text;
            engrave::runtime::test::FlatDump{text}.track(id, instrument, events);
            a.write(text.view());
        };
        test::PlaybackCapture::synth = [&](loia::StrView text) { c.write(text); };
        engrave::runtime::FlatPlaybackCapture::projection = [&](const engrave::score::PlaybackScore &flat) {
            engrave::runtime::test::FlatProjection projection;
            projection.score(flat);
            const loia::StrView text = projection.view();
            b.write(text);
        };
    }

    loia::TimePoint requested{}, observed{};
    loia::TimePoint release_poll{};
    loia::Vec<double> release_batches;
    release_batches.reserve(1024);
    int polls = 0;
    const auto cancel = [&] {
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
    options.cancelled = engrave::FnRef<bool()>(cancel);
#ifdef ENGRAVE_PLAYBACK_COUNTING
    install_allocation_hooks();
    // Allocation data cover only export, including teardown, excluding import/bootstrap/capture.
    if (!measure) return fail("counting probe requires --measure");
    test::AllocationMetrics::enabled = true;
#endif
    const auto start = Clock::now();
    const auto result =
        engrave::runtime::export_score_audio(context.audio(), master, output_path, options, track_mixes.as_span(), excerpt_id, {}, hooks);
    const auto returned = Clock::now();
    test::AllocationMetrics::enabled = false;
    test::PlaybackCapture::track = {};
    test::PlaybackCapture::synth = {};
    engrave::runtime::FlatPlaybackCapture::projection = {};
    engrave::runtime::FlatPlaybackCapture::dump_note = {};
    if (!measure) {
        a.close();
        b.close();
        c.close();
        if (!a.ok || !b.ok || !c.ok) return fail("dump write failed");
        if (b.bytes == 0) return fail("dump B was not captured");
    }
    // Doubles keep 12 significant digits, as the former stream precision did.
    Dump stats;
    stats.open(engrave::fs::join(dir, "metrics.txt"));
    stats.print("export_ms {:.12g}\n", milliseconds(start, returned));
    if (!release_batches.empty()) {
        loia::sort(release_batches.begin(), release_batches.end());
        stats.print("release_batch_count {}\nrelease_batch_p95_ms {:.12g}\nrelease_batch_max_ms {:.12g}\n", release_batches.size(),
                    release_batches[(release_batches.size() * 95 - 1) / 100], release_batches.back());
    }
    if (cancel_phase) {
        if (result || result.error().code != engrave::ErrorCode::CANCELLED || observed == loia::TimePoint{} ||
            engrave::fs::exists(engrave::fs::join(dir, "audio.wav")))
            return fail("cancellation did not complete at requested phase");
        stats.print("request_to_observed_ms {:.12g}\nobserved_to_return_ms {:.12g}\nrequest_to_return_ms {:.12g}\n",
                    milliseconds(requested, observed), milliseconds(observed, returned), milliseconds(requested, returned));
    } else if (!result)
        return fail(result.error().message.c_str());
#ifdef _WIN32
    const auto peak = win32_probe::peak_working_set_bytes();
    if (!peak) return fail("GetProcessMemoryInfo failed");
    stats.print("peak_working_set_bytes {}\n", peak);
#endif
    const auto &t = OfflineTiming::current();
    const double values[] = {0, t.synth, t.render, t.encode, t.setup, t.teardown, t.create, t.fonts, t.flush, t.model, t.tracks, t.aux};
    for (unsigned i = 0; i < test::AllocationMetrics::phase_count; ++i) {
        stats.print("seconds {} {:.12g}\n", test::AllocationMetrics::names[i], values[i]);
        stats.print("allocations {}", test::AllocationMetrics::names[i]);
        for (auto &n : test::AllocationMetrics::counts[i]) stats.print(" {}", static_cast<loia::u64>(n.load()));
        stats.write("\n");
    }
    stats.write("allocations total");
    for (unsigned op = 0; op < test::AllocationMetrics::OP_COUNT; ++op) {
        loia::u64 total = 0;
        for (auto &phase : test::AllocationMetrics::counts) total += phase[op].load();
        stats.print(" {}", total);
    }
    stats.write("\n");
    Dump meta;
    meta.open(engrave::fs::join(dir, "build.txt"));
    meta.print("cxx {}\nmode {}\n", static_cast<long long>(__cplusplus), loia::StrView(ENGRAVE_PLAYBACK_BUILD_MODE));
#ifdef NDEBUG
    meta.write("NDEBUG 1\n");
#else
    meta.write("NDEBUG 0\n");
#endif
#ifdef _WIN32
    meta.write("runtime MD\nexceptions none\ncompiler_switch -std=c++23\n");
#endif
#ifdef _MSC_FULL_VER
    meta.print("msvc {}\n", static_cast<long long>(_MSC_FULL_VER));
#endif
    meta.print("rate {}\nframes {}\nchannels 2\nsample_format FLOAT32\n", rate, result ? result->frames : 0);
    stats.close();
    meta.close();
    if (!stats.ok || !meta.ok) return fail("report write failed");
    return 0;
}

// Each invocation owns fresh requests, streams and capture callbacks; the Engine survives the sequence.
int main(int argc, char **argv) {
    loia::Optional<loia::Box<engrave::Engine>> engine;
    loia::Vec<char *> args(argv, argv + argc);
    loia::Vec<loia::Pair<char *, char *>> next;
    for (loia::usize i = 5; i < args.size();) {
        if (loia::StrView(args[i]) == "--next") {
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
