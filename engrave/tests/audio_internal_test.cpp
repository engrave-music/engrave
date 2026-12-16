// SPDX-License-Identifier: GPL-3.0-only
// Failure injection for the offline writer, with recovery through the public API.

#include <fenv.h>
#include <stdlib.h>

#include <loia/macros/test.h>
#if defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64)
#include <xmmintrin.h>
#endif

import loia;
import loia.initializer_list;
import engrave;
import loia.test;
import engrave.base;
import engrave.mpe;
import engrave.audio;
import engrave.fs;
import engrave.score.dom;
import engrave.score.playback;
import engrave.test_source;
import engrave.api.internal.audio;
import engrave.api.internal;
import engrave.test_output;
import engrave.test_score;

namespace {

TEST("AudioInternal/InvalidSamplesAreCountedSilencedAndNeverProduceInvalidDbfs") {
    engrave::base::audio::engine::OfflineRenderSession::Levels levels;
    float samples[] = {1.f, -1.f, 1.5f, -2.f, loia::infinity<float>(), -loia::infinity<float>(), loia::bit_cast<float>(0x7fc00000u)};
    levels.observe(samples);
    CHECK(levels.clipped_samples == 5u);
    CHECK(levels.nonfinite_samples == 3u);
    CHECK(levels.peak_sample == 2.f);
    for (int i = 4; i < 7; ++i) CHECK(samples[i] == 0.f);
    engrave::AudioRenderResult result{
        .peak_sample = levels.peak_sample, .clipped_samples = levels.clipped_samples, .nonfinite_samples = levels.nonfinite_samples};
    const auto invalid = result.clipping_warning();
    REQUIRE(invalid);
    CHECK(!invalid->peak_dbfs);
    CHECK(invalid->message.contains("3 non-finite"));
    result.nonfinite_samples = 0;
    const auto finite = result.clipping_warning();
    REQUIRE((finite && finite->peak_dbfs));
    CHECK_NEAR(*finite->peak_dbfs, 6.0206, 0.0001);
}

// Sets the thread count the way render_audio passes EngineOptions::audio_threads.
void set_audio_threads(engrave::Document &document, int threads) {
    auto &engine = *engrave::DocAccess::impl(document).engine;
    engine.audio_threads = threads;
    engrave::runtime::EngineAudioSetup setup;
    setup.sample_rate = engine.audio_sample_rate;
    setup.soundfonts = engine.soundfont_paths();
    setup.audio_threads = threads;
    REQUIRE(engrave::runtime::initialize_engine_audio(engrave::DocAccess::context(document).audio(), setup));
}

struct AutomaticAudioThreads {
    engrave::Document &document;

    ~AutomaticAudioThreads() { set_audio_threads(document, 0); }
};
#if defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64)
struct TestFpState {
    static constexpr loia::u32 k_denormal_mask = (1U << 15) | (1U << 6);
    static constexpr loia::u32 k_rounding_bit = 1U << 13;

    static loia::u32 read() { return _mm_getcsr(); }

    static void write(loia::u32 state) { _mm_setcsr(state); }
};
#elif defined(__aarch64__)
struct TestFpState {
    static constexpr loia::u64 k_denormal_mask = 1ULL << 24;
    static constexpr loia::u64 k_rounding_bit = 1ULL << 22;

    static loia::u64 read() {
        loia::u64 fpcr;
        asm volatile("mrs %0, fpcr" : "=r"(fpcr));
        return fpcr;
    }

    static void write(loia::u64 fpcr) { asm volatile("msr fpcr, %0" : : "r"(fpcr)); }
};
#endif

#if defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64) || defined(__aarch64__)
TEST("AudioInternal/RenderAudioRestoresCallerDenormalState") {
    using Fp = TestFpState;

    struct RestoreFpState {
        const decltype(Fp::read()) state = Fp::read();

        ~RestoreFpState() { Fp::write(state); }
    } restore;

    auto opened = engrave::runtime::test::g_engine->open(engrave::runtime::test::corpus_file("ghost_note.mscx"));
    REQUIRE(opened);
    auto &document = **opened;
    REQUIRE(document.render_audio({}, [](loia::Span<const loia::u8>) {}));
    auto &audio = engrave::DocAccess::context(document).audio();
    auto *master = engrave::DocAccess::master_score(document);
    const auto output = engrave::fs::join(engrave::fs::temp_directory_path().value_or("."),
                                          loia::format("engrave-denormal-{}.wav", loia::env::current_pid()));
    for (const auto entry_mode : {decltype(Fp::read()){0}, Fp::k_denormal_mask}) {
        INFO("{}", entry_mode);
        engrave::AudioOptions options;
        const auto entry = (restore.state & ~Fp::k_denormal_mask) | entry_mode;
        const auto callback_rounding = (entry ^ Fp::k_rounding_bit) & Fp::k_rounding_bit;
        Fp::write(entry);
        int polls = 0;
        const auto cancel = [&] {
            const auto current = Fp::read();
            if (polls < 2) {
                CHECK((current & Fp::k_denormal_mask) == entry_mode);
                CHECK((current & Fp::k_rounding_bit) == (polls == 0 ? entry & Fp::k_rounding_bit : callback_rounding));
            }
            ++polls;
            Fp::write((current & ~(Fp::k_denormal_mask | Fp::k_rounding_bit)) | callback_rounding);
            return false;
        };
        options.cancelled = engrave::FnRef<bool()>(cancel);
        int observed_events = 0;
        engrave::runtime::set_engine_audio_midi_event_hook(audio, [&](const auto &, loia::u64) {
            CHECK(polls > 0);
            const auto current = Fp::read();
            CHECK((current & Fp::k_denormal_mask) == Fp::k_denormal_mask);
            CHECK((current & Fp::k_rounding_bit) == callback_rounding);
            ++observed_events;
        });
        const auto rendered = engrave::runtime::export_score_audio(audio, master, output, options);
        const auto current = Fp::read();
        Fp::write(restore.state);
        engrave::runtime::set_engine_audio_midi_event_hook(audio, {});
        loia::ignore = engrave::fs::remove(output);
        CHECK(rendered, "{}", rendered.error().message.c_str());
        CHECK(polls > 1);
        CHECK(observed_events > 0);
        CHECK((current & Fp::k_denormal_mask) == entry_mode);
        CHECK((current & Fp::k_rounding_bit) == callback_rounding);
    }
}
#endif

// Sets cancellation inside encode/end, then attempts two distinct device writes.
// The second write must be rejected immediately, before control returns to writer.
struct CancellingEncoder final {
    CancellingEncoder(const engrave::base::audio::SoundTrackFormat &, engrave::base::io::IODevice &device, bool &cancelled, bool final,
                      int &encoded, int &writes)
        : device_(device), cancelled_(cancelled), final_(final), encoded_(encoded), writes_(writes) {}

    bool begin(engrave::base::audio::samples_t) { return true; }

    loia::usize encode(engrave::base::audio::samples_t samples, const float *) {
        ++encoded_;
        if (!final_ && encoded_ == 2) inject();
        return samples;
    }

    loia::Expected<void, loia::String> end() {
        if (final_) inject();
        return {};
    }
private:
    void inject() {
        const loia::u8 marker = 42;
        CHECK(device_.write(&marker, 1) == 1u);
        ++writes_;
        cancelled_ = true;
        CHECK(device_.write(&marker, 1) == 0u);
    }

    engrave::base::io::IODevice &device_;
    bool &cancelled_;
    bool final_;
    int &encoded_;
    int &writes_;
};

} // namespace

#ifdef ENGRAVE_PLAYBACK_HARNESS
TEST("AudioInternal/FlatPlanConstructionFailureDestroysTracksAndRecovers") {
    using engrave::base::audio::engine::OfflineRenderSession;
    using engrave::base::audio::synth::FluidTrack;
    constexpr loia::StrView two_parts = R"(<?xml version="1.0"?>
<score-partwise version="4.0">
  <part-list>
    <score-part id="P1"><part-name>Piano</part-name></score-part>
    <score-part id="P2"><part-name>Violin</part-name></score-part>
  </part-list>
  <part id="P1"><measure number="1">
    <attributes><divisions>1</divisions><time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef></attributes>
    <note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note>
  </measure></part>
  <part id="P2"><measure number="1">
    <attributes><divisions>1</divisions><time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef></attributes>
    <note><pitch><step>G</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note>
  </measure></part>
</score-partwise>)";
    engrave::OpenOptions open_options;
    open_options.format = engrave::Format::MUSIC_XML;
    auto opened =
        engrave::runtime::test::g_engine->open(loia::as_bytes(loia::Span<const char>(two_parts.data(), two_parts.size())), open_options);
    REQUIRE(opened);
    auto &document = **opened;
    auto render = [&] {
        loia::Vec<loia::u8> bytes;
        auto result = document.render_audio({}, [&](loia::Span<const loia::u8> chunk) { bytes.append_range(chunk); });
        CHECK(result);
        return bytes;
    };
    const auto baseline = render();
    REQUIRE(!baseline.empty());
    REQUIRE(FluidTrack::live_instances() == 0);
    auto &audio = engrave::DocAccess::context(document).audio();
    auto *master = engrave::DocAccess::master_score(document);
    const auto output = engrave::fs::join(engrave::fs::temp_directory_path().value_or("."), "engrave-plan-fault.wav");
    for (int count : {0, 1}) {
        struct Reset {
            ~Reset() { OfflineRenderSession::fail_after_tracks = -1; }
        } reset;

        OfflineRenderSession::fail_after_tracks = count;
        const auto failed = engrave::runtime::export_score_audio(audio, master, output);
        REQUIRE(!failed);
        CHECK(failed.error().code == engrave::ErrorCode::ENGINE_FAILURE);
        CHECK(FluidTrack::live_instances() == 0);
        OfflineRenderSession::fail_after_tracks = -1;
        CHECK(render() == baseline);
        CHECK(FluidTrack::live_instances() == 0);
    }
}
#endif

TEST("AudioInternal/FailedEventSourceDisarmsBorrow", loia::test::Tag::Serial) {
    using namespace engrave::base;
    using namespace engrave::base::audio;
    using namespace engrave::base::audio::engine;

    // Tear down the shared Engine on the parent thread before CHECK_DEATH forks
    // so EngineAudio's persistent WorkerPool threads are joined cleanly (POSIX
    // fork() after thread creation leaves vanished pthread handles that crash
    // or deadlock if ~Engine() runs in the child), and restore it on exit.
    struct ReleaseEngine {
        ReleaseEngine() { engrave::runtime::test::set_engine(loia::nullopt); }

        ~ReleaseEngine() {
            auto created = engrave::Engine::create(
                {.resources = engrave::runtime::test::g_assets, .soundfonts = engrave::runtime::test::g_soundfonts});
            if (!created) {
                loia::panic(
                    loia::format("AudioInternal/FailedEventSourceDisarmsBorrow: failed to restore Engine: {}", created.error().message));
            }
            engrave::runtime::test::set_engine(loia::move(*created));
        }
    };

    const ReleaseEngine release_engine;

    // AudioResources installs engine-lifetime C bridges. Isolate this deliberately
    // failing lower-level owner from the suite's live engine and cached fonts by
    // running it in the death-test child. The child exits non-zero (after printing
    // the marker) exactly when every step passed; a failed step makes it exit 0, which
    // CHECK_DEATH reports as "did not die".
    CHECK_DEATH(
        {
            const auto check = [] {
                AudioResources resources;
                AudioEngineConfiguration config;
                const auto events = loia::make_box<mpe::TrackEvents>();
                FluidTrackSource node(resources, config.render_settings(), {44100, 4096, 2}, {}, *events);
                node.set_output_spec({44100, 4096, 2});
                // No resource resolves: the first apply fails after consuming the borrow.
                loia::ignore = node.apply_input_params({});
                if (node.initialized()) return 1;
                // Make the default resolvable while the events stay alive. A borrow still
                // armed after the failure would now initialize; a disarmed one cannot reload.
                const auto default_id = config.default_audio_input_params().resource_meta.id;
                AudioResources::SoundFontResource font;
                font.path = engrave::runtime::test::g_soundfonts.front();
                resources.resources.insert_or_assign(default_id, loia::move(font));
                loia::ignore = node.apply_input_params({});
                if (node.initialized()) return 2;
                // Positive control: a fresh borrow with the same resources does initialize.
                FluidTrackSource fresh(resources, config.render_settings(), {44100, 4096, 2}, {}, *events);
                fresh.set_output_spec({44100, 4096, 2});
                loia::ignore = fresh.apply_input_params({});
                return fresh.initialized() ? 0 : 3;
            };
            const int code = check();
            if (code == 0) {
                loia::eprintln("failed event source disarmed its borrow");
                ::_Exit(1);
            }
            loia::eprintln("failed event source step {} did not hold", code);
        },
        "failed event source disarmed its borrow");
}

TEST("AudioInternal/MeasurelessScorePreservesThreeSecondSilentTail") {
    auto opened = engrave::runtime::test::g_engine->open(engrave::runtime::test::corpus_file("ghost_note.mscx"));
    REQUIRE(opened);
    auto &document = **opened;
    auto *master = engrave::DocAccess::master_score(document);
    master->delete_measures(master->first_measure(), master->last_measure());
    REQUIRE(master->first_measure() == nullptr);
    engrave::AudioOptions options;
    options.sample_rate = 44100;
    loia::Vec<loia::u8> bytes;
    const auto result = document.render_audio(options, [&](loia::Span<const loia::u8> chunk) { bytes.append_range(chunk); });
    REQUIRE(result);
    // RIFF chunks may include metadata; inspect the data chunk, not the header size.
    loia::usize offset = 12;
    const auto u32 = [&](loia::usize at) {
        loia::u32 value = 0;
        for (int i = 0; i < 4; ++i) value |= static_cast<loia::u32>(bytes[at + i]) << (8 * i);
        return value;
    };
    while (offset + 8 <= bytes.size()) {
        const auto size = u32(offset + 4);
        if (loia::mem_cmp(bytes.data() + offset, "data", 4) == 0) {
            REQUIRE(size == 132300u * 2 * sizeof(float));
            REQUIRE(offset + 8 + size <= bytes.size());
            CHECK(loia::all_of(bytes.begin() + offset + 8, bytes.begin() + offset + 8 + size, [](loia::u8 b) { return b == 0; }));
            return;
        }
        offset += 8 + size + (size & 1);
    }
    FAIL("missing PCM data");
}

TEST("AudioInternal/WorkerPoolRunsEachTaskOnceStopsAndReportsErrors") {
    engrave::base::audio::engine::WorkerPool pool;
    const auto owner = loia::this_thread::id();
    constexpr loia::usize k_runs = 200;
    loia::Atomic<int> runs[k_runs];
    loia::Mutex<loia::BTreeSet<loia::ThreadId>> threads;
    const auto count_task = [&](loia::usize index) -> loia::Expected<void, loia::String> {
        runs[index].fetch_add(1);
        threads.lock()->insert(loia::this_thread::id());
        return {};
    };
    const auto never = [] { return false; };
    const auto check_counts = [&] {
        for (loia::usize i = 0; i < k_runs; ++i) CHECK(runs[i].exchange(0) == 1, "{}", i);
    };
    CHECK(pool.run(4, k_runs, count_task, never).completed());
    check_counts();
    CHECK(!threads.get_mut().contains(owner));
    CHECK(threads.get_mut().size() <= 4u);
    CHECK(pool.started_threads() == 4u);

    // A task in flight runs to its own cancellation check; run() returns only after it does.
    loia::Atomic<int> started{0}, finished{0};
    loia::Mutex<bool> stop_gate{false};
    loia::CondVar stop_cv;
    const auto release_stop_gate = [&] {
        *stop_gate.lock() = true;
        stop_cv.notify_all();
    };
    const auto until_stopped = [&](loia::usize) -> loia::Expected<void, loia::String> {
        started.fetch_add(1);
        {
            auto guard = stop_gate.lock();
            stop_cv.wait(guard, [&](bool released) { return released || pool.stopping(); });
        }
        while (!pool.stopping()) loia::this_thread::yield();
        finished.fetch_add(1);
        return {};
    };
    loia::Vec<loia::TimePoint> polls;
    const auto stop_on_twentieth = [&] {
        CHECK(loia::this_thread::id() == owner);
        polls.push_back(loia::SteadyClock::now());
        if (polls.size() == 20) {
            release_stop_gate();
            return true;
        }
        return false;
    };
    const auto begin = loia::SteadyClock::now();
    CHECK(pool.run(4, 100, until_stopped, stop_on_twentieth).cancelled());
    const auto elapsed = loia::SteadyClock::now() - begin;
    CHECK(polls.size() == 20u);
    CHECK(started.load() == finished.load());
    CHECK(started.load() >= 1);
    CHECK(started.load() <= 4);
    // Report observed poll cadence without asserting a tight wall-clock threshold
    // that can flake under load or when Windows falls back to scheduler-tick waits.
    loia::Vec<loia::Duration> gaps;
    for (loia::usize i = 1; i < polls.size(); ++i) gaps.push_back(polls[i] - polls[i - 1]);
    loia::sort(gaps.begin(), gaps.end());
    loia::println("worker pool: 20 polls in {:.3f} ms, median gap {:.3f} ms, widest {:.3f} ms", elapsed.as_s_f64() * 1000.0,
                  gaps[gaps.size() / 2].as_s_f64() * 1000.0, gaps.back().as_s_f64() * 1000.0);

    const auto fail_fifth = [](loia::usize index) -> loia::Expected<void, loia::String> {
        if (index == 5) return loia::err(loia::String("task"));
        return {};
    };
    const auto failed = pool.run(3, 50, fail_fifth, never);
    CHECK(failed.failed());
    CHECK(failed.error == "task");
    CHECK(pool.stopping());

    threads.lock()->clear();
    CHECK(pool.run(4, k_runs, count_task, never).completed());
    check_counts();
    CHECK(!pool.stopping());
    CHECK(pool.started_threads() == 4u);

    // A started block runs while the coordinator is free; finish() completes it as run() would.
    REQUIRE(pool.start(4, k_runs, count_task));
    CHECK(pool.in_flight());
    CHECK(pool.finish(never).completed());
    CHECK(!pool.in_flight());
    check_counts();

    // Starting a second block while one is in flight panics.
    struct Countdown {
        explicit Countdown(int initial = 1) : remaining(initial) {}

        loia::Mutex<int> remaining;
        loia::CondVar cv;

        void count_down() {
            auto guard = remaining.lock();
            if (--*guard <= 0) cv.notify_all();
        }

        void wait() {
            auto guard = remaining.lock();
            cv.wait(guard, [](int count) { return count <= 0; });
        }
    };

    Countdown entered{1}, release{1};
    loia::Atomic<int> started_gated{0}, completed{0};
    const auto gated_task = [&](loia::usize) -> loia::Expected<void, loia::String> {
        if (started_gated.fetch_add(1) == 0) entered.count_down();
        release.wait();
        completed.fetch_add(1);
        return {};
    };
    REQUIRE(pool.start(2, 10, gated_task));
    entered.wait();
    CHECK(pool.in_flight());
    CHECK(!pool.stopping());
    release.count_down();
    CHECK(pool.finish(never).completed());
    CHECK(!pool.in_flight());
    CHECK(completed.load() == 10);

    // abandon() stops a started block, returns once its running tasks have, and drops task errors.
    started = 0;
    finished = 0;
    Countdown abandon_entered{1};
    const auto until_stopped_notified = [&](loia::usize) -> loia::Expected<void, loia::String> {
        if (started.fetch_add(1) == 0) abandon_entered.count_down();
        while (!pool.stopping()) loia::this_thread::yield();
        finished.fetch_add(1);
        return {};
    };
    REQUIRE(pool.start(4, 100, until_stopped_notified));
    abandon_entered.wait();
    pool.abandon();
    CHECK(!pool.in_flight());
    CHECK(started.load() == finished.load());
    CHECK(started.load() <= 4);
    REQUIRE(pool.start(2, 10, fail_fifth));
    pool.abandon();

    // Cancellation takes precedence over concurrent worker errors.
    // Wait until the worker error has set stopping() before calling finish() so the race is deterministic.
    const auto always_stop = [] { return true; };
    {
        Countdown errored{1};
        const auto fail_first = [&](loia::usize index) -> loia::Expected<void, loia::String> {
            if (index == 0) {
                errored.count_down();
                return loia::err(loia::String("worker race"));
            }
            return {};
        };
        REQUIRE(pool.start(2, 10, fail_first));
        errored.wait();
        while (!pool.stopping()) loia::this_thread::yield();
        CHECK(pool.finish(always_stop).cancelled());
    }

    CHECK(pool.run(4, k_runs, count_task, never).completed());
    check_counts();
    CHECK(pool.started_threads() == 4u);
}

namespace {
// `parts` (1..6) parts on distinct programs, `chord` notes on every eighth in 2/4 at 300 BPM
// (0.4 s/bar + 3.0 s tail = 37 blocks for 1 bar) and a new dynamic each part/bar, so tracks
// differ in cost and timbre.
loia::String write_parallel_score(loia::StrView stem, int chord, int measures, int parts = 4) {
    const auto path =
        engrave::fs::join(engrave::fs::temp_directory_path().value_or("."), loia::format("{}-{}.musicxml", stem, loia::env::current_pid()));
    loia::StrBuf out;
    const int programs[] = {1, 41, 74, 57, 34, 49};
    const char *dynamics[][2] = {{"pp", "36"}, {"mf", "80"}, {"ff", "112"}, {"mp", "64"}};
    const char steps[] = "CDEFGAB";
    out.append("<?xml version=\"1.0\"?><score-partwise version=\"4.0\"><part-list>");
    for (int p = 1; p <= parts; ++p)
        loia::format_to(out,
                        "<score-part id=\"P{}\"><part-name>Part {}</part-name><midi-instrument id=\"I{}\"><midi-channel>{}"
                        "</midi-channel><midi-program>{}</midi-program></midi-instrument></score-part>",
                        p, p, p, p, programs[p - 1]);
    out.append("</part-list>");
    for (int p = 1; p <= parts; ++p) {
        loia::format_to(out, "<part id=\"P{}\">", p);
        for (int m = 1; m <= measures; ++m) {
            loia::format_to(out, "<measure number=\"{}\">", m);
            if (m == 1)
                out.append("<attributes><divisions>480</divisions><time><beats>2</beats><beat-type>4</beat-type></time>"
                           "<clef><sign>G</sign><line>2</line></clef></attributes><direction><direction-type><metronome>"
                           "<beat-unit>quarter</beat-unit><per-minute>300</per-minute></metronome></direction-type>"
                           "<sound tempo=\"300\"/></direction>");
            const auto &dynamic = dynamics[(m + p) % 4];
            loia::format_to(out,
                            "<direction><direction-type><dynamics><{}/></dynamics></direction-type><sound dynamics=\"{}\"/></direction>",
                            dynamic[0], dynamic[1]);
            for (int s = 0; s < 4; ++s) {
                for (int c = 0; c < chord; ++c) {
                    const int degree = s + 2 * c;
                    loia::format_to(
                        out, "<note>{}<pitch><step>{}</step><octave>{}</octave></pitch><duration>240</duration><type>eighth</type></note>",
                        c ? "<chord/>" : "", steps[degree % 7], loia::min(3 + p % 3 + degree / 7, 7));
                }
            }
            out.append("</measure>");
        }
        out.append("</part>");
    }
    out.append("</score-partwise>");
    CHECK(engrave::fs::write_file_string(path, out.view()));
    return path;
}

loia::Vec<loia::u8> render_bytes(engrave::Document &document, engrave::AudioFormat format) {
    loia::Vec<loia::u8> bytes;
    engrave::AudioOptions options;
    options.format = format;
    CHECK(document.render_audio(options, [&](auto chunk) { bytes.append_range(chunk); }));
    return bytes;
}
} // namespace

TEST("AudioInternal/ParallelSynthesisIsBitIdenticalAcrossThreadCounts") {
    if (loia::env::has("ENGRAVE_AUDIO_THREADS")) SKIP("ENGRAVE_AUDIO_THREADS overrides the thread counts under test");
    const auto xml = write_parallel_score("engrave-parallel-identity", 2, 1, 5);
    auto opened = engrave::runtime::test::g_engine->open(xml);
    loia::ignore = engrave::fs::remove(xml);
    REQUIRE(opened);
    auto &document = **opened;
    const AutomaticAudioThreads restore{document};
    loia::Vec<loia::u8> wav_serial;
    for (const auto format : {engrave::AudioFormat::WAV, engrave::AudioFormat::OPUS}) {
        set_audio_threads(document, 1);
        auto serial = render_bytes(document, format);
        REQUIRE(!serial.empty());
        for (const int threads : {2, 3, 4}) {
            set_audio_threads(document, threads);
            CHECK(render_bytes(document, format) == serial, "threads={} format={}", threads, static_cast<int>(format));
        }
        if (format == engrave::AudioFormat::WAV) wav_serial = loia::move(serial);
    }
    // Four threads did start, so the comparisons above covered the fan-out.
    CHECK(engrave::runtime::engine_audio_worker_threads(engrave::DocAccess::context(document).audio()) >= 4u);
    set_audio_threads(document, 4);
    for (int repeat = 0; repeat < 2; ++repeat) REQUIRE(render_bytes(document, engrave::AudioFormat::WAV) == wav_serial, "{}", repeat);
}

TEST("AudioInternal/MidiHookKeepsSynthesisSerialAndOrdered") {
    if (loia::env::has("ENGRAVE_AUDIO_THREADS")) SKIP("ENGRAVE_AUDIO_THREADS overrides the thread counts under test");
    const auto owner = loia::this_thread::id();
    const auto xml = write_parallel_score("engrave-parallel-hook", 1, 1, 4);
    auto opened = engrave::runtime::test::g_engine->open(xml);
    loia::ignore = engrave::fs::remove(xml);
    REQUIRE(opened);
    auto &document = **opened;
    const AutomaticAudioThreads restore{document};
    auto &audio = engrave::DocAccess::context(document).audio();
    auto *master = engrave::DocAccess::master_score(document);
    const auto path = engrave::fs::join(engrave::fs::temp_directory_path().value_or("."), "engrave-parallel-hook.wav");
    using Captured = loia::Tuple<loia::u32, loia::u32, loia::u64>;
    const auto capture = [&](int threads) {
        set_audio_threads(document, threads);
        loia::Vec<Captured> events;
        engrave::runtime::set_engine_audio_midi_event_hook(audio, [&](const engrave::base::midi::Event &event, loia::u64 frame) {
            CHECK(loia::this_thread::id() == owner);
            const auto *words = event.midi20_words();
            events.emplace_back(words[0], words[1], frame);
        });
        const auto result = engrave::runtime::export_score_audio(audio, master, path);
        engrave::runtime::set_engine_audio_midi_event_hook(audio, {});
        CHECK(result, "{}", result.error().message.c_str());
        const auto bytes = engrave::fs::read_file_bytes(path).value_or(loia::Vec<loia::u8>{});
        loia::ignore = engrave::fs::remove(path);
        return loia::Pair{events, bytes};
    };
    const auto serial = capture(1);
    REQUIRE(!serial.first.empty());
    const auto configured = capture(4);
    CHECK(configured.first == serial.first);
    CHECK(configured.second == serial.second);
}

TEST("AudioInternal/ParallelSynthesisMatchesSerialAcrossRoundingModesAndSrandSeeds") {
    if (loia::env::has("ENGRAVE_AUDIO_THREADS")) SKIP("ENGRAVE_AUDIO_THREADS overrides the thread counts under test");

    struct RestoreRounding {
        int saved = ::fegetround();

        ~RestoreRounding() {
            if (saved >= 0) ::fesetround(saved);
        }
    } restore_rounding;

    const auto xml = write_parallel_score("engrave-parallel-fp-mode", 3, 1, 4);
    auto opened = engrave::runtime::test::g_engine->open(xml);
    loia::ignore = engrave::fs::remove(xml);
    REQUIRE(opened);
    auto &document = **opened;
    const AutomaticAudioThreads restore{document};

    // Prime the persistent worker pool under FE_TONEAREST, then verify both
    // FE_TOWARDZERO and returning to FE_TONEAREST match serial output bit-for-bit.
    REQUIRE(::fesetround(FE_TONEAREST) == 0);
    set_audio_threads(document, 4);
    REQUIRE(!render_bytes(document, engrave::AudioFormat::WAV).empty());
    REQUIRE(engrave::runtime::engine_audio_worker_threads(engrave::DocAccess::context(document).audio()) >= 4u);

    for (const int mode : {FE_TOWARDZERO, FE_TONEAREST}) {
        REQUIRE(::fesetround(mode) == 0);
        set_audio_threads(document, 1);
        const auto serial = render_bytes(document, engrave::AudioFormat::WAV);
        REQUIRE(!serial.empty());
        set_audio_threads(document, 4);
        CHECK(render_bytes(document, engrave::AudioFormat::WAV) == serial, "mode={}", mode);
    }

    // Mutating rounding mode inside the cancellation callback during synthesis
    // must keep serial and parallel output bit-identical while preserving the
    // callback's rounding change on return.
    auto &audio = engrave::DocAccess::context(document).audio();
    auto *master = engrave::DocAccess::master_score(document);
    const auto path = engrave::fs::join(engrave::fs::temp_directory_path().value_or("."), "engrave-parallel-mid-round.wav");
    const auto render_with_mid_synthesis_flip = [&](int threads) {
        CHECK(::fesetround(FE_TONEAREST) == 0);
        set_audio_threads(document, threads);
        bool flipped = false;
        engrave::AudioOptions options;
        const auto cancel = [&]() -> bool {
            if (!flipped &&
                engrave::base::audio::OfflineCancellation::phase == engrave::base::audio::OfflineCancellation::Phase::SYNTHESIS) {
                flipped = true;
                CHECK(::fesetround(FE_TOWARDZERO) == 0);
            } else if (flipped) {
                CHECK(::fegetround() == FE_TOWARDZERO);
            }
            return false;
        };
        options.cancelled = engrave::FnRef<bool()>(cancel);
        const auto res = engrave::runtime::export_score_audio(audio, master, path, options);
        CHECK(res, "{}", res.error().message.c_str());
        CHECK(flipped, "threads={}", threads);
        CHECK(::fegetround() == FE_TOWARDZERO, "threads={}", threads);
        const auto bytes = engrave::fs::read_file_bytes(path).value_or(loia::Vec<loia::u8>{});
        loia::ignore = engrave::fs::remove(path);
        return bytes;
    };
    const auto mid_serial = render_with_mid_synthesis_flip(1);
    REQUIRE(!mid_serial.empty());
    const auto mid_parallel = render_with_mid_synthesis_flip(4);
    CHECK(mid_serial == mid_parallel);
    REQUIRE(::fesetround(FE_TONEAREST) == 0);

    // Removing std::srand(0) must leave Opus encoding independent of process rand() state.
    set_audio_threads(document, 4);
    ::srand(1u);
    const auto opus_a = render_bytes(document, engrave::AudioFormat::OPUS);
    REQUIRE(!opus_a.empty());
    ::srand(0x1234567u);
    const auto opus_b = render_bytes(document, engrave::AudioFormat::OPUS);
    CHECK(opus_a == opus_b);
}

namespace {
// Records which threads drive one encoder and injects a failure at its third block.
struct EncoderRecord {
    enum struct Mode { OK, BEGIN_FAILS, ENCODE_FAILS, END_FAILS };
    Mode mode = Mode::OK;
    bool end_also_fails = false;
    // Encoder-thread writes are read only after export_score_audio has joined that thread.
    loia::BTreeSet<loia::ThreadId> threads;
    int begun = 0, encoded = 0, ended = 0;
    // Read by the caller's cancellation callback while the encoder runs.
    loia::Atomic<int> blocks{0};
    bool hold_encode = false;
    loia::Mutex<bool> gate{false};
    loia::CondVar gate_cv;

    void wait_if_held() {
        if (!hold_encode) return;
        auto guard = gate.lock();
        gate_cv.wait(guard, [](bool released) { return released; });
    }

    void release() {
        *gate.lock() = true;
        gate_cv.notify_all();
    }
};

struct RecordingEncoder final {
    RecordingEncoder(const engrave::base::audio::SoundTrackFormat &, engrave::base::io::IODevice &device, EncoderRecord &record)
        : device_(device), record_(record) {
        note();
    }

    bool begin(engrave::base::audio::samples_t) {
        note();
        ++record_.begun;
        return record_.mode != EncoderRecord::Mode::BEGIN_FAILS;
    }

    loia::usize encode(engrave::base::audio::samples_t samples, const float *input) {
        note();
        ++record_.encoded;
        record_.wait_if_held();
        if (record_.encoded == 3 && record_.mode == EncoderRecord::Mode::ENCODE_FAILS) return 0;
        const auto bytes = static_cast<loia::usize>(samples) * 2 * sizeof(float);
        if (device_.write(reinterpret_cast<const loia::u8 *>(input), bytes) != bytes) {
            return 0;
        }
        record_.blocks.fetch_add(1);
        return samples;
    }

    loia::Expected<void, loia::String> end() {
        note();
        ++record_.ended;
        if (record_.end_also_fails || record_.mode == EncoderRecord::Mode::END_FAILS)
            return loia::Unexpected(loia::String("injected end failure"));
        return {};
    }
private:
    void note() { record_.threads.insert(loia::this_thread::id()); }

    engrave::base::io::IODevice &device_;
    EncoderRecord &record_;
};

loia::String temp_output(loia::StrView stem, const char *extension) {
    return engrave::fs::join(engrave::fs::temp_directory_path().value_or("."),
                             loia::format("{}-{}{}", stem, loia::env::current_pid(), extension));
}

loia::Vec<char> read_file(loia::StrView path) {
    const auto data = engrave::fs::read_file_string(path).value_or(loia::String{});
    return loia::Vec<char>(data.begin(), data.end());
}

loia::Vec<loia::u8> render_bytes(engrave::Document &document, engrave::AudioFormat format, int bit_depth) {
    loia::Vec<loia::u8> bytes;
    engrave::AudioOptions options;
    options.format = format;
    options.bit_depth = bit_depth;
    CHECK(document.render_audio(options, [&](auto chunk) { bytes.append_range(chunk); }));
    return bytes;
}
} // namespace

// The encoder thread and the overlapped mix must not change a byte of any container.
TEST("AudioInternal/AsyncEncodeAndOverlapMatchSerialForEveryFormat") {
    if (loia::env::has("ENGRAVE_AUDIO_THREADS")) SKIP("ENGRAVE_AUDIO_THREADS overrides the thread counts under test");
    const auto xml = write_parallel_score("engrave-async-formats", 2, 1, 4);
    auto opened = engrave::runtime::test::g_engine->open(xml);
    loia::ignore = engrave::fs::remove(xml);
    REQUIRE(opened);
    auto &document = **opened;
    const AutomaticAudioThreads restore{document};

    const struct {
        engrave::AudioFormat format;
        int bit_depth;
    } cases[] = {{engrave::AudioFormat::WAV, 16},  {engrave::AudioFormat::WAV, 24},  {engrave::AudioFormat::WAV, 32},
                 {engrave::AudioFormat::FLAC, 16}, {engrave::AudioFormat::FLAC, 24}, {engrave::AudioFormat::OPUS, 0},
                 {engrave::AudioFormat::MP3, 0}};

    for (const auto &c : cases) {
        set_audio_threads(document, 1);
        const auto serial = render_bytes(document, c.format, c.bit_depth);
        REQUIRE(!serial.empty());
        set_audio_threads(document, 4);
        CHECK(render_bytes(document, c.format, c.bit_depth) == serial, "format={} bit_depth={}", static_cast<int>(c.format), c.bit_depth);
    }
    CHECK(engrave::runtime::engine_audio_worker_threads(engrave::DocAccess::context(document).audio()) >= 4u);
}

// Integer WAV samples are the float render converted by the PCM rule
// round(clamp(x, -1, 1) * (2^(bits-1) - 1)), little-endian, after a 46-byte header.
TEST("AudioInternal/IntegerWavSamplesAreTheConvertedFloatRender") {
    auto opened = engrave::runtime::test::g_engine->open(engrave::runtime::test::corpus_file("ghost_note.mscx"));
    REQUIRE(opened);
    auto &document = **opened;
    constexpr loia::usize header = 46;
    const auto float_wav = render_bytes(document, engrave::AudioFormat::WAV, 32);
    REQUIRE(float_wav.size() > header);
    const loia::usize samples = (float_wav.size() - header) / 4;
    for (const int bits : {16, 24}) {
        const auto pcm = render_bytes(document, engrave::AudioFormat::WAV, bits);
        const loia::usize width = static_cast<loia::usize>(bits / 8);
        REQUIRE(pcm.size() == header + samples * width, "{}", bits);
        const float scale = static_cast<float>((1 << (bits - 1)) - 1);
        loia::usize mismatches = 0;
        for (loia::usize i = 0; i < samples; ++i) {
            float value;
            loia::mem_copy(&value, float_wav.data() + header + i * 4, 4);
            const auto expected = static_cast<loia::i32>(loia::round(loia::clamp(value, -1.0f, 1.0f) * scale));
            loia::u32 actual = 0;
            for (loia::usize b = 0; b < width; ++b) actual |= static_cast<loia::u32>(pcm[header + i * width + b]) << (8 * b);
            const loia::u32 mask = (1u << bits) - 1;
            if (actual != (static_cast<loia::u32>(expected) & mask)) ++mismatches;
        }
        CHECK(mismatches == 0u, "{}-bit samples differ from the converted float render", bits);
    }
}

TEST("AudioInternal/AsyncEncoderStaysOnOneThreadAndReportsFailures") {
    if (loia::env::has("ENGRAVE_AUDIO_THREADS")) SKIP("ENGRAVE_AUDIO_THREADS overrides the thread counts under test");
    using Mode = EncoderRecord::Mode;
    const auto owner = loia::this_thread::id();
    const auto xml = write_parallel_score("engrave-async-failures", 1, 1, 4);
    auto opened = engrave::runtime::test::g_engine->open(xml);
    loia::ignore = engrave::fs::remove(xml);
    REQUIRE(opened);
    auto &document = **opened;
    const AutomaticAudioThreads restore{document};
    auto &audio = engrave::DocAccess::context(document).audio();
    auto *master = engrave::DocAccess::master_score(document);
    const auto path = temp_output("engrave-async-failures", ".wav");
    set_audio_threads(document, 4);
    const auto baseline = render_bytes(document, engrave::AudioFormat::WAV, 0);
    for (const int threads : {1, 4}) {
        set_audio_threads(document, threads);
        for (const Mode mode : {Mode::OK, Mode::BEGIN_FAILS, Mode::ENCODE_FAILS, Mode::END_FAILS}) {
            INFO("threads={} mode={}", threads, static_cast<int>(mode));
            EncoderRecord record;
            record.mode = mode;
            engrave::AudioOptions options;
            engrave::runtime::AudioRenderDebugHooks hooks;
            hooks.remove_on_encoder_failure = false;
            hooks.encoder_factory = [&record](const engrave::base::audio::SoundTrackFormat &format, engrave::base::io::IODevice &device) {
                return loia::make_box<RecordingEncoder>(format, device, record);
            };
            int polls = 0;
            const auto cancel = [&] {
                CHECK(loia::this_thread::id() == owner);
                ++polls;
                return false;
            };
            options.cancelled = engrave::FnRef<bool()>(cancel);
            const auto result = engrave::runtime::export_score_audio(audio, master, path, options, {}, -1, {}, hooks);
            CHECK(result.has_value() == (mode == Mode::OK));
            if (!result) {
                CHECK(result.error().code == engrave::ErrorCode::ENGINE_FAILURE);
                CHECK(result.error().message.contains("injected end failure") == (mode == Mode::END_FAILS), "{}",
                      result.error().message.c_str());
            }
            REQUIRE(record.threads.size() == 1u, "the encoder migrated between threads");
            CHECK((*record.threads.begin() == owner) == (threads == 1));
            CHECK(polls > 0);
            CHECK(record.begun == 1);
            if (mode == Mode::BEGIN_FAILS) CHECK(record.encoded == 0);
            if (mode == Mode::ENCODE_FAILS) CHECK(record.encoded == 3);
            CHECK(record.ended == (mode == Mode::BEGIN_FAILS ? 0 : 1));
            loia::ignore = engrave::fs::remove(path);
        }
        // A failing finalizer must not mask a prior encode failure.
        {
            INFO("failing end after encode fail threads={}", threads);
            EncoderRecord record;
            record.mode = Mode::ENCODE_FAILS;
            record.end_also_fails = true;
            engrave::runtime::AudioRenderDebugHooks hooks;
            hooks.remove_on_encoder_failure = false;
            hooks.encoder_factory = [&record](const engrave::base::audio::SoundTrackFormat &format, engrave::base::io::IODevice &device) {
                return loia::make_box<RecordingEncoder>(format, device, record);
            };
            const auto result = engrave::runtime::export_score_audio(audio, master, path, {}, {}, -1, {}, hooks);
            REQUIRE(!result);
            CHECK(result.error().code == engrave::ErrorCode::ENGINE_FAILURE);
            CHECK(record.ended == 1);
            loia::ignore = engrave::fs::remove(path);
        }
        // An over-budget short write reports RESOURCE_LIMIT and deletes the file.
        {
            EncoderRecord record;
            engrave::AudioOptions options;
            options.max_bytes = 1024;
            engrave::runtime::AudioRenderDebugHooks hooks;
            hooks.remove_on_encoder_failure = false;
            hooks.encoder_factory = [&record](const engrave::base::audio::SoundTrackFormat &format, engrave::base::io::IODevice &device) {
                return loia::make_box<RecordingEncoder>(format, device, record);
            };
            const auto result = engrave::runtime::export_score_audio(audio, master, path, options, {}, -1, {}, hooks);
            REQUIRE(!result);
            CHECK(result.error().code == engrave::ErrorCode::RESOURCE_LIMIT, "{}", result.error().message.c_str());
            CHECK(!engrave::fs::exists(path));
        }
        // A factory that returns no encoder fails cleanly.
        engrave::runtime::AudioRenderDebugHooks null_hooks;
        null_hooks.remove_on_encoder_failure = false;
        null_hooks.encoder_factory = [](const engrave::base::audio::SoundTrackFormat &, engrave::base::io::IODevice &) {
            return loia::Optional<loia::Box<RecordingEncoder>>{};
        };
        const auto result = engrave::runtime::export_score_audio(audio, master, path, {}, {}, -1, {}, null_hooks);
        REQUIRE(!result);
        CHECK(result.error().code == engrave::ErrorCode::ENGINE_FAILURE);
        loia::ignore = engrave::fs::remove(path);
    }
    // Factories must hand over sole ownership: raw and shared pointers do not convert.
    static_assert(loia::is_convertible_v<loia::Box<RecordingEncoder>, engrave::base::audio::encode::AudioEncoder>);
    static_assert(loia::is_convertible_v<loia::Optional<loia::Box<RecordingEncoder>>, engrave::base::audio::encode::AudioEncoder>);
    static_assert(!loia::is_convertible_v<RecordingEncoder *, engrave::base::audio::encode::AudioEncoder>);
    static_assert(!loia::is_convertible_v<loia::Arc<RecordingEncoder>, engrave::base::audio::encode::AudioEncoder>);
    set_audio_threads(document, 4);
    CHECK(render_bytes(document, engrave::AudioFormat::WAV, 0) == baseline);
}

TEST("AudioInternal/CancellationAcrossAllPhasesAndPublicationRecovers") {
    using Phase = engrave::base::audio::OfflineCancellation::Phase;
    const auto owner = loia::this_thread::id();
    const auto xml = write_parallel_score("engrave-cancel-phases", 1, 1, 4);
    auto opened = engrave::runtime::test::g_engine->open(xml);
    loia::ignore = engrave::fs::remove(xml);
    REQUIRE(opened);
    auto &document = **opened;
    const auto baseline = render_bytes(document, engrave::AudioFormat::WAV, 0);
    REQUIRE(baseline.size() > 1u << 20);
    auto &audio = engrave::DocAccess::context(document).audio();
    auto *master = engrave::DocAccess::master_score(document);
    const auto path = temp_output("engrave-cancel-phases", ".wav");

    // 1. Every internal pipeline phase polls on the owner thread, cleans up output, and recovers.
    for (const Phase target : {Phase::PLAYBACK_MODEL, Phase::SEQUENCER, Phase::EVENT_RELEASE, Phase::SYNTHESIS, Phase::ENCODING}) {
        INFO("{}", static_cast<int>(target));
        bool observed = false;
        engrave::AudioOptions options;
        const auto cancel = [&] {
            CHECK(loia::this_thread::id() == owner);
            if (engrave::base::audio::OfflineCancellation::phase == target) observed = true;
            return observed;
        };
        options.cancelled = engrave::FnRef<bool()>(cancel);
        const auto result = engrave::runtime::export_score_audio(audio, master, path, options);
        CHECK(observed);
        REQUIRE(!result);
        CHECK(result.error().code == engrave::ErrorCode::CANCELLED);
        CHECK(!engrave::fs::exists(path));
    }

    // 2. Owner-thread write granularity: second device write after cancel is rejected immediately.
    if (!loia::env::has("ENGRAVE_AUDIO_THREADS")) {
        const AutomaticAudioThreads restore{document};
        set_audio_threads(document, 1);
        for (const bool final_flush : {false, true}) {
            bool cancelled = false;
            int encoded = 0, writes = 0;
            engrave::AudioOptions options;
            const auto cancel = [&] { return cancelled; };
            options.cancelled = engrave::FnRef<bool()>(cancel);
            engrave::runtime::AudioRenderDebugHooks hooks;
            hooks.remove_on_encoder_failure = false;
            hooks.encoder_factory = [&](const engrave::base::audio::SoundTrackFormat &f, engrave::base::io::IODevice &d) {
                return loia::make_box<CancellingEncoder>(f, d, cancelled, final_flush, encoded, writes);
            };
            const auto result = engrave::runtime::export_score_audio(audio, master, path, options, {}, -1, {}, hooks);
            REQUIRE(!result);
            CHECK(result.error().code == engrave::ErrorCode::CANCELLED);
            CHECK(!engrave::fs::exists(path));
            CHECK(writes == 1);
            if (final_flush)
                CHECK(encoded > 2);
            else
                CHECK(encoded == 2);
        }
    }

    // 3. Public API: pre-publication cancel, mid-publication cancel, and cache cleanup.
    const auto &state = *engrave::DocAccess::impl(document).engine;
    const auto check_cache_removed = [&] {
        const auto intermediate =
            engrave::fs::join(state.cache_dir, loia::format("engrave-audio-{}-{}.wav", loia::env::current_pid(), state.audio_render_index));
        CHECK(!engrave::fs::exists(intermediate));
    };
    {
        engrave::AudioOptions options;
        int polls = 0, sinks = 0;
        const auto stop_setup = [&] { return ++polls == 100; };
        options.cancelled = engrave::FnRef<bool()>(stop_setup);
        const auto res = document.render_audio(options, [&](auto) { ++sinks; });
        REQUIRE(!res);
        CHECK(res.error().code == engrave::ErrorCode::CANCELLED);
        CHECK(sinks == 0);
        check_cache_removed();
    }
    {
        engrave::AudioOptions options;
        bool cancel = false;
        int sinks = 0;
        const auto poll_pub = [&] {
            CHECK(loia::this_thread::id() == owner);
            return cancel;
        };
        options.cancelled = engrave::FnRef<bool()>(poll_pub);
        const auto res = document.render_audio(options, [&](auto) {
            ++sinks;
            cancel = true;
        });
        REQUIRE(!res);
        CHECK(res.error().code == engrave::ErrorCode::CANCELLED);
        CHECK(sinks == 1);
        check_cache_removed();
    }
    CHECK(render_bytes(document, engrave::AudioFormat::WAV, 0) == baseline);
}

TEST("AudioInternal/ParallelAndAsyncEncodeCancellationDrainsAndReusesWorkers") {
    if (loia::env::has("ENGRAVE_AUDIO_THREADS")) SKIP("ENGRAVE_AUDIO_THREADS overrides the thread counts under test");
    using Phase = engrave::base::audio::OfflineCancellation::Phase;
    const auto owner = loia::this_thread::id();
    const auto xml = write_parallel_score("engrave-async-cancel", 2, 1, 4);
    auto opened = engrave::runtime::test::g_engine->open(xml);
    loia::ignore = engrave::fs::remove(xml);
    REQUIRE(opened);
    auto &document = **opened;
    const AutomaticAudioThreads restore{document};
    set_audio_threads(document, 4);
    const auto baseline = render_bytes(document, engrave::AudioFormat::WAV, 0);
    REQUIRE(!baseline.empty());
    auto &audio = engrave::DocAccess::context(document).audio();
    auto *master = engrave::DocAccess::master_score(document);
    const auto workers = engrave::runtime::engine_audio_worker_threads(audio);
    REQUIRE(workers >= 4u);
    const auto path = temp_output("engrave-async-cancel", ".wav");
    // 0: waiting on a held encoder; 1: prefetched synthesis after >=3 encoded blocks.
    for (int scenario = 0; scenario < 2; ++scenario) {
        INFO("{}", scenario);
        const bool hold = scenario == 0;
        EncoderRecord record;
        record.hold_encode = hold;

        struct ReleaseOnExit {
            EncoderRecord &r;

            ~ReleaseOnExit() { r.release(); }
        } release_guard{record};

        engrave::AudioOptions options;
        engrave::runtime::AudioRenderDebugHooks hooks;
        hooks.remove_on_encoder_failure = false;
        hooks.encoder_factory = [&record](const engrave::base::audio::SoundTrackFormat &f, engrave::base::io::IODevice &d) {
            return loia::make_box<RecordingEncoder>(f, d, record);
        };
        int phase_polls = 0;
        bool fired = false;
        const auto cancel = [&]() -> bool {
            CHECK(loia::this_thread::id() == owner);
            const auto phase = engrave::base::audio::OfflineCancellation::phase;
            const bool armed = hold ? phase == Phase::ENCODING : phase == Phase::SYNTHESIS && record.blocks.load() >= 3;
            if (fired || !armed || ++phase_polls < 3) return fired;
            fired = true;
            record.release();
            return true;
        };
        options.cancelled = engrave::FnRef<bool()>(cancel);
        const auto cancelled_render = engrave::runtime::export_score_audio(audio, master, path, options, {}, -1, {}, hooks);
        REQUIRE(!cancelled_render);
        CHECK(cancelled_render.error().code == engrave::ErrorCode::CANCELLED);
        CHECK(fired);
        CHECK(!engrave::fs::exists(path));
        REQUIRE(record.threads.size() == 1u);
        CHECK(*record.threads.begin() != owner);
        CHECK(record.ended == 0, "a cancelled stream was ended");
        CHECK(engrave::runtime::engine_audio_worker_threads(audio) == workers);
        CHECK(render_bytes(document, engrave::AudioFormat::WAV, 0) == baseline);
    }
}

namespace {

loia::Vec<char> render_chars(engrave::Document &document, const engrave::AudioOptions &options) {
    loia::Vec<char> bytes;
    const auto result = document.render_audio(options, [&](loia::Span<const loia::u8> chunk) {
        bytes.append_range(loia::Span<const char>(reinterpret_cast<const char *>(chunk.data()), chunk.size()));
    });
    CHECK(result, "{}", (result ? "" : result.error().message.c_str()));
    return bytes;
}

struct Signal {
    loia::Mutex<bool> ready{false};
    loia::CondVar cv;

    void set() {
        *ready.lock() = true;
        cv.notify_all();
    }

    bool is_set() { return *ready.lock(); }

    // False after a minute, so a broken background render fails the test instead of hanging it.
    bool wait() {
        auto guard = ready.lock();
        return cv.wait_for(guard, loia::Duration::s(60), [](bool r) { return r; });
    }
};

struct RemoveFile {
    loia::String path;

    ~RemoveFile() { loia::ignore = engrave::fs::remove(path); }
};

const char *extension_of(engrave::AudioFormat format) {
    switch (format) {
        case engrave::AudioFormat::WAV: return ".wav";
        case engrave::AudioFormat::FLAC: return ".flac";
        case engrave::AudioFormat::OPUS: return ".ogg";
        case engrave::AudioFormat::MP3: return ".mp3";
    }
    return ".audio";
}

using RunResult = loia::Optional<engrave::Result<engrave::AudioRenderResult>>;

loia::String run_error(const RunResult &result) {
    if (!result) return "the run did not return";
    return *result ? loia::String() : (*result).error().message;
}
} // namespace

TEST("AudioInternal/PreparedAudioRunOnAnotherThreadMatchesRenderAudio") {
    const auto xml = write_parallel_score("engrave-prepared-thread", 1, 1, 1);
    auto opened = engrave::runtime::test::g_engine->open(xml);
    loia::ignore = engrave::fs::remove(xml);
    REQUIRE(opened);
    auto &document = **opened;
    for (const auto format :
         {engrave::AudioFormat::WAV, engrave::AudioFormat::FLAC, engrave::AudioFormat::OPUS, engrave::AudioFormat::MP3}) {
        const auto fmt_sv = engrave::to_string(format);
        INFO("{}", fmt_sv);
        engrave::AudioOptions options;
        options.format = format;
        const auto baseline = render_chars(document, options);
        REQUIRE(!baseline.empty());
        const RemoveFile output{temp_output("engrave-prepared-thread", extension_of(format))};
        auto prepared = document.prepare_audio(options);
        REQUIRE(prepared, "{}", prepared.error().message.c_str());
        CHECK(prepared->source_revision() == document.revision());
        RunResult result;
        loia::Thread([&] { result = prepared->run(output.path); }).join();
        REQUIRE((result && *result), "{}", run_error(result).c_str());
        const auto written = read_file(output.path);
        CHECK(written == baseline);
        CHECK((*result)->bytes == written.size());
        CHECK((*result)->frames > 0u);
        CHECK((*result)->seconds > 3.0);
    }
}

// The owner queries, edits, draws, opens another score and finally destroys the
// document the render came from: first while the run thread synthesizes, then while
// that thread is held at a poll mid-render (the encoder thread keeps draining).
TEST("AudioInternal/PreparedAudioOutlivesEditsAndItsDocument") {
    loia::Optional<loia::Box<engrave::Document>> opened;
    {
        auto result = engrave::runtime::test::g_engine->open(engrave::runtime::test::corpus_file("repeat70.mscx"));
        REQUIRE(result);
        opened = loia::move(*result);
    }
    const auto baseline = render_chars(**opened, {});
    REQUIRE(baseline.size() > 1u << 20);
    const RemoveFile output{temp_output("engrave-prepared-edit", ".wav")};
    auto prepared = (*opened)->prepare_audio({});
    REQUIRE(prepared);
    const loia::u64 revision = (*opened)->revision();
    CHECK(prepared->source_revision() == revision);

    Signal started, paused, resume;
    loia::Atomic<bool> done{false};
    loia::Atomic<int> foreign_polls{0};
    RunResult result;
    loia::u64 source_revision = 0;
    loia::Thread runner([&, held = loia::move(*prepared)]() mutable {
        const auto self = loia::this_thread::id();
        int polls = 0;
        result = held.run(output.path, [&] {
            if (loia::this_thread::id() != self) ++foreign_polls;
            if (++polls == 1) started.set();
            if (polls == 40) {
                paused.set();
                resume.wait();
            }
            return false;
        });
        source_revision = held.source_revision();
        // Destroyed off the owner thread: the graph is gone before the engine is free again.
        { const auto finished = loia::move(held); }
        done.store(true, loia::MemoryOrder::Release);
    });

    const auto owner_work = [&] {
        REQUIRE(started.wait());
        const auto notes = (*opened)->query(engrave::Query{.types = loia::Vec<loia::String>::of(loia::String("Note")), .limit = 1});
        REQUIRE(notes);
        REQUIRE(!notes->elements.empty());
        const auto edited = (*opened)->edit(engrave::Batch{
            .ops = loia::Vec<engrave::Op>::of(engrave::Op{engrave::SetPitch{notes->elements.front().id, 85, loia::nullopt}})});
        REQUIRE(edited, "{}", edited.error().message.c_str());
        CHECK((*opened)->revision() > revision);
        CHECK(!done.load(), "the render finished before the owner's edits");
        REQUIRE(paused.wait());
        engrave::RenderOptions png;
        png.format = engrave::RenderFormat::PNG;
        png.last_page = 0;
        CHECK((*opened)->render(png));
        auto other = engrave::runtime::test::g_engine->open(engrave::runtime::test::corpus_file("ghost_note.mscx"));
        CHECK(other);
    };
    owner_work();
    opened.reset();
    resume.set();
    runner.join();

    REQUIRE((result && *result), "{}", run_error(result).c_str());
    CHECK(source_revision == revision);
    CHECK(foreign_polls.load() == 0);
    CHECK(read_file(output.path) == baseline);
    auto reopened = engrave::runtime::test::g_engine->open(engrave::runtime::test::corpus_file("repeat70.mscx"));
    REQUIRE(reopened);
    CHECK(render_chars(**reopened, {}) == baseline);
}

TEST("AudioInternal/ManagedRetirementWaitsForOwnerDrainAndReusesMetadata", loia::test::Tag::Serial) {
    using namespace engrave::runtime::test;
    using Parser = engrave::base::audio::synth::FluidSoundFontParser;
    if (g_soundfonts.size() < 2) SKIP("pass two different SoundFonts");
    const auto a = loia::Vec<loia::String>::of(g_soundfonts[0]);
    const auto b = loia::Vec<loia::String>::of(g_soundfonts[1]);
    const auto before = Parser::parse_count();
    const ManagedTestEngine managed(a);
    CHECK(Parser::parse_count() == before);
    auto opened = g_engine->open(corpus_file("repeat70.mscx"));
    REQUIRE(opened);
    auto &document = **opened;
    const auto original = g_engine->capabilities().soundfonts.front();
    const auto baseline = render_chars(document, {});
    REQUIRE(!baseline.empty());
    CHECK(Parser::parse_count() == before + 1);
    const RemoveFile output{temp_output("engrave-managed", ".wav")};
    auto prepared = document.prepare_audio({});
    REQUIRE(prepared);
    Signal paused, resume;
    RunResult result;
    loia::Thread runner([held = loia::move(*prepared), &output, &paused, &resume, &result]() mutable {
        int polls = 0;
        result = held.run(output.path, [&] {
            if (++polls == 40) {
                paused.set();
                resume.wait();
            }
            return false;
        });
    });
    loia::String other;
    const auto configure = [&] {
        REQUIRE(paused.wait());
        REQUIRE(g_engine->set_soundfonts(b));
        other = g_engine->capabilities().soundfonts.front();
        REQUIRE(g_engine->set_soundfonts(a));
        CHECK(g_engine->capabilities().soundfonts.front() == original);
        CHECK(Parser::parse_count() == before + 2);
        REQUIRE(g_engine->set_soundfonts({}));
        g_engine->drain_soundfonts();
        CHECK(g_engine->soundfont_selection().empty());
        CHECK(engrave::fs::exists(original));
        CHECK(engrave::fs::exists(other));
    };
    configure();
    resume.set();
    runner.join();
    REQUIRE((result && *result), "{}", run_error(result).c_str());
    CHECK(read_file(output.path) == baseline);
    CHECK(engrave::fs::exists(original));
    g_engine->drain_soundfonts();
    CHECK(engrave::fs::exists(original));
    CHECK(!engrave::fs::exists(other));
    CHECK(!engrave::runtime::engine_audio_initialized(engrave::DocAccess::context(document).audio()));
    const RemoveFile alias{temp_output("engrave-duplicate", ".sf2")};
    REQUIRE(engrave::fs::copy_file(b.front(), alias.path));
    REQUIRE(g_engine->set_soundfonts(loia::Vec<loia::String>::of(b.front(), alias.path)));
    CHECK(g_engine->capabilities().soundfonts.front() != other);
    CHECK(Parser::parse_count() == before + 3);
    const auto rendered = render_chars(document, {});
    CHECK(!rendered.empty());
    CHECK(rendered != baseline);
    CHECK(Parser::parse_count() == before + 3);
    g_retained_for_cleanup.append_range(g_engine->capabilities().soundfonts.as_span());
}

TEST("AudioInternal/SetSoundFontsDuringBackgroundRun") {
    using namespace engrave::runtime::test;
    auto opened = g_engine->open(corpus_file("repeat70.mscx"));
    REQUIRE(opened);
    auto &document = **opened;
    const auto baseline = render_chars(document, {});
    REQUIRE(!baseline.empty());
    const auto replacement = loia::Vec<loia::String>::of(g_soundfonts.size() >= 2 ? g_soundfonts[1] : g_soundfonts[0]);
    const RemoveFile output{temp_output("engrave-prepared-fonts", ".wav")};
    {
        auto prepared = document.prepare_audio({});
        REQUIRE(prepared);
        Signal started, paused, resume;
        loia::Atomic<bool> done{false};
        RunResult result;
        loia::Thread runner([held = loia::move(*prepared), &output, &started, &paused, &resume, &done, &result]() mutable {
            int polls = 0;
            result = held.run(output.path, [&] {
                if (++polls == 1) started.set();
                if (polls == 40) {
                    paused.set();
                    resume.wait();
                }
                return false;
            });
            // Destroy on the run thread so teardown overlaps owner-thread set_soundfonts.
            { const auto finished = loia::move(held); }
            done.store(true, loia::MemoryOrder::Release);
        });
        const auto owner_work = [&] {
            REQUIRE(started.wait());
            // Freeze and validate while the render synthesizes from the cached fonts,
            // then while it is held mid-render and during background teardown.
            int rounds = 0;
            while ((!paused.is_set() && !done.load(loia::MemoryOrder::Acquire)) || rounds < 2) {
                CHECK(g_engine->set_soundfonts(replacement));
                CHECK(g_engine->set_soundfonts(g_soundfonts));
                ++rounds;
            }
            CHECK(g_engine->set_soundfonts(replacement));
            CHECK(!done.load(), "the render ended before its 40th poll");
            const auto refused = document.prepare_audio({});
            REQUIRE(!refused);
            CHECK(refused.error().code == engrave::ErrorCode::RESOURCE_LIMIT);
            resume.set();
            while (!done.load(loia::MemoryOrder::Acquire)) CHECK(g_engine->set_soundfonts(replacement));
        };
        owner_work();
        runner.join();
        REQUIRE((result && *result), "{}", run_error(result).c_str());
        CHECK(read_file(output.path) == baseline);
    }
    {
        // The next render refreshes the engine's fonts to the new selection.
        auto next = document.prepare_audio({});
        REQUIRE(next, "{}", next.error().message.c_str());
        REQUIRE(next->run(output.path));
        if (g_soundfonts.size() >= 2) CHECK(!(read_file(output.path) == baseline));
    }
    REQUIRE(g_engine->set_soundfonts(g_soundfonts));
    CHECK(render_chars(document, {}) == baseline);
}

TEST("AudioInternal/PreparedAudioHoldsTheEngineUntilDestroyed") {
    auto opened = engrave::runtime::test::g_engine->open(engrave::runtime::test::corpus_file("ghost_note.mscx"));
    REQUIRE(opened);
    auto &document = **opened;
    const auto baseline = render_chars(document, {});
    REQUIRE(!baseline.empty());
    auto &audio = engrave::DocAccess::context(document).audio();
    const auto &engine = *engrave::DocAccess::impl(document).engine;
    const RemoveFile output{temp_output("engrave-prepared-lane", ".wav")};
    {
        auto first = document.prepare_audio({});
        REQUIRE(first);
        CHECK(engrave::runtime::engine_audio_render_active(audio));
        const auto second = document.prepare_audio({});
        REQUIRE(!second);
        CHECK(second.error().code == engrave::ErrorCode::RESOURCE_LIMIT);
        const auto rendered = document.render_audio({}, [](auto) { CHECK(false, "a refused render reached the sink"); });
        REQUIRE(!rendered);
        CHECK(rendered.error().code == engrave::ErrorCode::RESOURCE_LIMIT);
        // The driver refuses a second render and a setup change by itself.
        const auto driver = engrave::runtime::prepare_score_audio(audio, engrave::DocAccess::master_score(document), {});
        REQUIRE(!driver);
        CHECK(driver.error().code == engrave::ErrorCode::RESOURCE_LIMIT);
        engrave::runtime::EngineAudioSetup setup;
        setup.sample_rate = engine.audio_sample_rate;
        setup.audio_threads = engine.audio_threads;
        setup.soundfonts = engine.soundfont_paths();
        const auto initialized = engrave::runtime::initialize_engine_audio(audio, setup);
        REQUIRE(!initialized);
        CHECK(initialized.error().code == engrave::ErrorCode::INVALID_INPUT);
        CHECK(initialized.error().message.contains("active"), "{}", initialized.error().message.c_str());

        engrave::PreparedAudio moved = loia::move(*first);
        const auto from_moved = first->run(output.path);
        REQUIRE(!from_moved);
        CHECK(from_moved.error().code == engrave::ErrorCode::INVALID_ARGUMENT);
        CHECK(!engrave::fs::exists(output.path));
        const auto no_path = moved.run({});
        REQUIRE(!no_path);
        CHECK(no_path.error().code == engrave::ErrorCode::INVALID_ARGUMENT);
        CHECK(engrave::runtime::engine_audio_render_active(audio));
    }
    // Destroying a render that never ran frees the engine.
    CHECK(!engrave::runtime::engine_audio_render_active(audio));
    {
        auto prepared = document.prepare_audio({});
        REQUIRE(prepared);
        REQUIRE(prepared->run(output.path));
        CHECK(read_file(output.path) == baseline);
        const auto again = prepared->run(output.path);
        REQUIRE(!again);
        CHECK(again.error().code == engrave::ErrorCode::INVALID_ARGUMENT);
        CHECK(read_file(output.path) == baseline);
        const auto refused = document.prepare_audio({});
        REQUIRE(!refused);
        CHECK(refused.error().code == engrave::ErrorCode::RESOURCE_LIMIT);
    }
    {
        // A missing parent directory is an I/O failure, and the render is spent.
        auto prepared = document.prepare_audio({});
        REQUIRE(prepared);
        const auto missing = prepared->run(engrave::fs::join(temp_output("engrave-missing-dir", ""), "out.wav"));
        REQUIRE(!missing);
        CHECK(missing.error().code == engrave::ErrorCode::IO);
        const auto spent = prepared->run(output.path);
        REQUIRE(!spent);
        CHECK(spent.error().code == engrave::ErrorCode::INVALID_ARGUMENT);
    }
    CHECK(!engrave::runtime::engine_audio_render_active(audio));
    CHECK(render_chars(document, {}) == baseline);

    // Synchronous render_audio must preserve a value-captured mutable cancellation
    // counter across setup and run, and must release the lane before calling the sink.
    {
        loia::Vec<int> seen_counts;
        bool saw_setup_phase = false;
        bool saw_run_phase = false;
        engrave::AudioOptions stateful;
        auto count_phases = [count = 0, &seen_counts, &saw_setup_phase, &saw_run_phase]() mutable {
            const int current = ++count;
            seen_counts.push_back(current);
            const auto phase = engrave::base::audio::OfflineCancellation::phase;
            if (phase == engrave::base::audio::OfflineCancellation::Phase::PLAYBACK_MODEL ||
                phase == engrave::base::audio::OfflineCancellation::Phase::SEQUENCER ||
                phase == engrave::base::audio::OfflineCancellation::Phase::EVENT_RELEASE) {
                saw_setup_phase = true;
            } else if (phase == engrave::base::audio::OfflineCancellation::Phase::SYNTHESIS ||
                       phase == engrave::base::audio::OfflineCancellation::Phase::ENCODING) {
                saw_run_phase = true;
            }
            return false;
        };
        stateful.cancelled = engrave::FnRef<bool()>(count_phases);
        REQUIRE(document.render_audio(stateful, [](auto) {}));
        REQUIRE(saw_setup_phase);
        REQUIRE(saw_run_phase);
        REQUIRE(seen_counts.size() > 2u);
        for (loia::usize i = 0; i < seen_counts.size(); ++i) {
            CHECK(seen_counts[i] == static_cast<int>(i + 1), "counter reset at poll {}", i);
        }

        // Re-entering render_audio from the synchronous ByteSink must succeed because the lane is already released.
        bool nested_ran = false;
        const auto outer = document.render_audio({}, [&](loia::Span<const loia::u8>) {
            if (nested_ran) return;
            nested_ran = true;
            loia::usize nested_bytes = 0;
            const auto inner = document.render_audio({}, [&](loia::Span<const loia::u8> chunk) { nested_bytes += chunk.size(); });
            CHECK(inner, "{}", (inner ? "" : inner.error().message.c_str()));
            CHECK(nested_bytes == baseline.size());
        });
        REQUIRE(outer, "{}", outer.error().message.c_str());
        CHECK(nested_ran);
    }
}

TEST("AudioInternal/BackgroundRunCancellationStaysOnTheRunThread") {
    auto opened = engrave::runtime::test::g_engine->open(engrave::runtime::test::corpus_file("repeat70.mscx"));
    REQUIRE(opened);
    auto &document = **opened;
    const auto baseline = render_chars(document, {});
    REQUIRE(!baseline.empty());
    const RemoveFile output{temp_output("engrave-prepared-cancel", ".wav")};
    {
        auto prepared = document.prepare_audio({});
        REQUIRE(prepared);
        loia::Atomic<int> foreign_polls{0};
        RunResult result;
        loia::Thread([&] {
            const auto self = loia::this_thread::id();
            int polls = 0;
            const auto cancelled = [&]() -> bool {
                if (loia::this_thread::id() != self) ++foreign_polls;
                return ++polls >= 30;
            };
            result = prepared->run(output.path, cancelled);
        }).join();
        CHECK(foreign_polls.load() == 0);
        REQUIRE(result);
        REQUIRE(!(*result));
        CHECK((*result).error().code == engrave::ErrorCode::CANCELLED);
        CHECK(!engrave::fs::exists(output.path));
    }
    CHECK(render_chars(document, {}) == baseline);
}

namespace {

constexpr loia::StrView k_multi_part_with_chords_and_rest = R"(<?xml version="1.0"?>
<score-partwise version="4.0">
  <part-list>
    <score-part id="P1"><part-name>Piano</part-name><midi-instrument id="I1"><midi-channel>1</midi-channel><midi-program>1</midi-program></midi-instrument></score-part>
    <score-part id="P2"><part-name>Violin</part-name><midi-instrument id="I2"><midi-channel>2</midi-channel><midi-program>41</midi-program></midi-instrument></score-part>
    <score-part id="P3"><part-name>Cello</part-name><midi-instrument id="I3"><midi-channel>3</midi-channel><midi-program>43</midi-program></midi-instrument></score-part>
    <score-part id="P4"><part-name>Flute</part-name><midi-instrument id="I4"><midi-channel>4</midi-channel><midi-program>74</midi-program></midi-instrument></score-part>
  </part-list>
  <part id="P1"><measure number="1">
    <attributes><divisions>1</divisions><time><beats>1</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef></attributes>
    <harmony><root><root-step>C</root-step></root><kind>major</kind></harmony>
    <note><pitch><step>C</step><octave>4</octave></pitch><duration>1</duration><type>quarter</type></note>
  </measure></part>
  <part id="P2"><measure number="1">
    <attributes><divisions>1</divisions><time><beats>1</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef></attributes>
    <note><pitch><step>E</step><octave>4</octave></pitch><duration>1</duration><type>quarter</type><lyric><text>sing</text></lyric></note>
  </measure></part>
  <part id="P3"><measure number="1">
    <attributes><divisions>1</divisions><time><beats>1</beats><beat-type>4</beat-type></time><clef><sign>F</sign><line>4</line></clef></attributes>
    <note><pitch><step>G</step><octave>3</octave></pitch><duration>1</duration><type>quarter</type></note>
  </measure></part>
  <part id="P4"><measure number="1">
    <attributes><divisions>1</divisions><time><beats>1</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef></attributes>
    <note><rest/><duration>1</duration><type>quarter</type></note>
  </measure></part>
</score-partwise>)";

loia::Optional<loia::Pair<loia::usize, loia::usize>> find_wav_data_chunk(loia::Span<const char> bytes) {
    if (bytes.size() < 12) return loia::nullopt;
    const auto u32 = [&](loia::usize at) {
        loia::u32 value = 0;
        for (int i = 0; i < 4; ++i) value |= static_cast<loia::u32>(static_cast<unsigned char>(bytes[at + i])) << (8 * i);
        return value;
    };
    loia::usize offset = 12;
    while (offset + 8 <= bytes.size()) {
        const loia::u32 size = u32(offset + 4);
        if (offset + 8 + size > bytes.size()) return loia::nullopt;
        if (loia::mem_cmp(bytes.data() + offset, "data", 4) == 0) {
            return loia::Pair<loia::usize, loia::usize>{offset + 8, size};
        }
        offset += 8 + size + (size & 1u);
    }
    return loia::nullopt;
}

struct PlaybackWork {
    loia::usize tracks = 0;
    loia::usize calls = 0;
    loia::usize notes = 0;
    loia::usize cold = 0;
    loia::usize dynamics = 0;
};

struct PlaybackComparison {
    PlaybackWork full;
    PlaybackWork scoped;
    loia::Vec<loia::Pair<engrave::base::midi::Event, loia::u64>> midi;
    loia::Vec<char> wav;
    engrave::AudioRenderResult stats;
    double play_time_secs = 0.0;
};

// Run the identical mix through the full and scoped master-score walks. Capture the
// model before lowering, then compare every MIDI word, frame position and encoded byte.
PlaybackComparison compare_playback(engrave::Document &document, const engrave::AudioOptions &options,
                                    loia::Span<const engrave::runtime::ResolvedTrackMix> tracks, int excerpt_id,
                                    loia::usize expected_synths) {
    auto &audio = engrave::DocAccess::context(document).audio();
    auto *master = engrave::DocAccess::master_score(document);
    const RemoveFile out{temp_output("engrave-scoped-playback", ".wav")};
    PlaybackComparison result;
    const auto render = [&](bool full, PlaybackWork &work) {
        engrave::runtime::AudioRenderDebugHooks hooks;
        hooks.full_playback = full;
        hooks.inspect_playback = [&](const engrave::score::PlaybackScore &score) {
            work.calls = score.renderer_calls;
            const auto *metronome = score.find(engrave::score::playback_metronome_track_id());
            REQUIRE(metronome);
            CHECK(metronome->notes.empty());
            for (const auto &[id, events] : score.tracks) {
                if (id == engrave::score::playback_metronome_track_id()) continue;
                if (!full) CHECK(!engrave::score::is_playback_chord_symbols_track(id));
                ++work.tracks;
                work.notes += events.notes.size();
                work.cold += events.cold.size();
                work.dynamics += events.dynamic_points.size();
            }
        };
        decltype(result.midi) midi;
        engrave::runtime::set_engine_audio_midi_event_hook(
            audio, [&](const engrave::base::midi::Event &event, loia::u64 frame) { midi.emplace_back(event, frame); });
        const auto reset = loia::make_defer([&] { engrave::runtime::set_engine_audio_midi_event_hook(audio, {}); });
        auto prepared = engrave::runtime::prepare_score_audio(audio, master, options, tracks, excerpt_id, {}, hooks);
        REQUIRE(prepared, "{}", prepared.error().message.c_str());
        CHECK(prepared->synth_track_count() == expected_synths);
        const double play_time = prepared->play_time_secs();
        const auto run = engrave::runtime::run_prepared_audio(*prepared, out.path);
        REQUIRE(run, "{}", run.error().message.c_str());
        auto wav = read_file(out.path);
        REQUIRE(!wav.empty());
        CHECK(wav.size() == run->bytes);
        CHECK(midi.empty() == (expected_synths == 0));
        if (full) {
            result.stats = *run;
            result.play_time_secs = play_time;
            result.midi = loia::move(midi);
            result.wav = loia::move(wav);
        } else {
            CHECK(run->frames == result.stats.frames);
            CHECK(run->seconds == result.stats.seconds);
            CHECK(play_time == result.play_time_secs);
            CHECK(wav == result.wav);
            CHECK(midi == result.midi);
        }
    };
    render(true, result.full);
    render(false, result.scoped);
    return result;
}

} // namespace

TEST("AudioInternal/SkipsSynthInstantiationForMutedExcludedAndNoteFreeTracks") {
    engrave::OpenOptions open_options;
    open_options.format = engrave::Format::MUSIC_XML;
    auto opened = engrave::runtime::test::g_engine->open(
        loia::as_bytes(loia::Span<const char>(k_multi_part_with_chords_and_rest.data(), k_multi_part_with_chords_and_rest.size())),
        open_options);
    REQUIRE(opened, "{}", opened.error().message.c_str());
    auto &document = **opened;
    auto &audio = engrave::DocAccess::context(document).audio();
    // Ensure audio services and SoundFonts are initialized for direct prepare_score_audio calls.
    if (!engrave::runtime::engine_audio_initialized(audio)) {
        REQUIRE(document.render_audio({}, [](loia::Span<const loia::u8>) {}));
    }

    auto *master = engrave::DocAccess::master_score(document);
    REQUIRE(engrave::runtime::generate_score_excerpts(master).has_value());
    const auto tracks_res = engrave::runtime::engine_audio_tracks(master);
    REQUIRE(tracks_res, "{}", tracks_res.error().message.c_str());
    const auto &tracks = *tracks_res;

    loia::usize chord_tracks = 0;
    loia::Optional<loia::usize> part1_idx, part2_idx, part3_idx, part4_idx;
    for (loia::usize i = 0; i < tracks.size(); ++i) {
        if (tracks[i].chord_symbols) {
            ++chord_tracks;
        } else if (tracks[i].part_index == 0) {
            part1_idx = i;
        } else if (tracks[i].part_index == 1) {
            part2_idx = i;
        } else if (tracks[i].part_index == 2) {
            part3_idx = i;
        } else if (tracks[i].part_index == 3) {
            part4_idx = i;
        }
    }
    REQUIRE(chord_tracks >= 1u, "fixture must exercise ChordSymbols track skipping");
    REQUIRE((part1_idx && part2_idx && part3_idx && part4_idx));

    // Default mix: 3 playable parts instantiate synths; Metronome, ChordSymbols, and rest-only Part 4 are skipped.
    {
        loia::Vec<engrave::runtime::ResolvedTrackMix> mix(tracks.size());
        auto prepared = engrave::runtime::prepare_score_audio(audio, master, {}, mix.as_span());
        REQUIRE(prepared, "{}", prepared.error().message.c_str());
        CHECK(prepared->synth_track_count() == 3u);
#ifdef ENGRAVE_PLAYBACK_HARNESS
        CHECK(engrave::base::audio::synth::FluidTrack::live_instances() == 3);
#endif
    }
#ifdef ENGRAVE_PLAYBACK_HARNESS
    CHECK(engrave::base::audio::synth::FluidTrack::live_instances() == 0);
#endif

    // Explicitly muting Part 2 leaves 2 active synths.
    {
        loia::Vec<engrave::runtime::ResolvedTrackMix> mix(tracks.size());
        mix[*part2_idx].mix.mute = true;
        auto prepared = engrave::runtime::prepare_score_audio(audio, master, {}, mix.as_span());
        REQUIRE(prepared, "{}", prepared.error().message.c_str());
        CHECK(prepared->synth_track_count() == 2u);
    }

    // Soloing Part 1, muting Parts 2+3, and rendering Excerpt 0 (Part 1) must each instantiate 1 synth
    // and produce byte-identical WAV output.
    loia::Vec<engrave::runtime::ResolvedTrackMix> solo_p1(tracks.size());
    solo_p1[*part1_idx].mix.solo = true;

    loia::Vec<engrave::runtime::ResolvedTrackMix> mute_p2_p3(tracks.size());
    mute_p2_p3[*part2_idx].mix.mute = true;
    mute_p2_p3[*part3_idx].mix.mute = true;

    const auto solo = compare_playback(document, {}, solo_p1.as_span(), -1, 1);
    const auto muted = compare_playback(document, {}, mute_p2_p3.as_span(), -1, 1);
    const auto excerpt = compare_playback(document, {}, {}, 0, 1);
    CHECK(solo.wav == muted.wav);
    CHECK(solo.wav == excerpt.wav);
    CHECK(solo.midi == muted.midi);
    CHECK(solo.midi == excerpt.midi);
    for (const auto *capture : {&solo, &muted, &excerpt}) {
        CHECK(capture->full.tracks == 5u);
        CHECK(capture->full.calls == 4u);
        CHECK(capture->full.notes == 7u);
        CHECK(capture->full.cold == 1u);
        CHECK(capture->scoped.calls == 1u);
        CHECK(capture->scoped.notes == 1u);
        CHECK(capture->scoped.cold == 0u);
    }
    CHECK(solo.scoped.tracks == 1u);
    CHECK(muted.scoped.tracks == 2u); // Includes the unmuted rest-only track.
    CHECK(excerpt.scoped.tracks == 1u);

    // A solo on an always-muted chord track still force-mutes the instrument tracks.
    loia::Vec<engrave::runtime::ResolvedTrackMix> chord_solo(tracks.size());
    for (loia::usize i = 0; i < tracks.size(); ++i) chord_solo[i].mix.solo = tracks[i].chord_symbols;
    const auto chords = compare_playback(document, {}, chord_solo.as_span(), -1, 0);
    CHECK(chords.scoped.tracks == 0u);
    CHECK(chords.scoped.calls == 0u);

    // Note-free Part 4 unmuted vs explicitly muted produces identical WAV and MIDI.
    loia::Vec<engrave::runtime::ResolvedTrackMix> p4_muted(tracks.size());
    p4_muted[*part4_idx].mix.mute = true;
    const auto unmuted = compare_playback(document, {}, {}, -1, 3);
    const auto rest_muted = compare_playback(document, {}, p4_muted.as_span(), -1, 3);
    CHECK(unmuted.wav == rest_muted.wav);
    CHECK(unmuted.midi == rest_muted.midi);

    // The excerpt can hide a part without removing it from its public mix.
    auto *excerpt_part = master->excerpts().front()->excerpt_score()->parts().front();
    excerpt_part->set_show(false);
    loia::Vec<engrave::runtime::ResolvedTrackMix> hidden(1);
    hidden.front().mix.solo = true;
    const auto invisible = compare_playback(document, {}, hidden.as_span(), 0, 0);
    CHECK(invisible.scoped.tracks == 0u);
    CHECK(invisible.scoped.calls == 0u);
    excerpt_part->set_show(true);

    // Invalid SoundFont index on a muted track must still be rejected before skipping.
    {
        loia::Vec<engrave::runtime::ResolvedTrackMix> invalid_font(tracks.size());
        invalid_font[*part2_idx].mix.mute = true;
        invalid_font[*part2_idx].soundfont = 99;
        auto prepared = engrave::runtime::prepare_score_audio(audio, master, {}, invalid_font.as_span());
        REQUIRE(!prepared);
        CHECK(prepared.error().code == engrave::ErrorCode::ENGINE_FAILURE);
    }
}

TEST("AudioInternal/AllMutedAndRestOnlyScoresEmitExactSilentAudioWithZeroSynths") {
    engrave::OpenOptions open_options;
    open_options.format = engrave::Format::MUSIC_XML;
    auto opened = engrave::runtime::test::g_engine->open(
        loia::as_bytes(loia::Span<const char>(k_multi_part_with_chords_and_rest.data(), k_multi_part_with_chords_and_rest.size())),
        open_options);
    REQUIRE(opened, "{}", opened.error().message.c_str());
    auto &document = **opened;

    // Baseline unmuted render gives the authoritative duration and frame count.
    const auto unmuted_result = document.render_audio({}, [](loia::Span<const loia::u8>) {});
    REQUIRE(unmuted_result, "{}", unmuted_result.error().message.c_str());
    REQUIRE(unmuted_result->frames > 0u);

    auto &audio = engrave::DocAccess::context(document).audio();
    auto *master = engrave::DocAccess::master_score(document);
    const auto tracks_res = engrave::runtime::engine_audio_tracks(master);
    REQUIRE(tracks_res, "{}", tracks_res.error().message.c_str());
    const auto &tracks = *tracks_res;

    loia::Vec<engrave::runtime::ResolvedTrackMix> silent(tracks.size());
    for (auto &track : silent) track.mix.mute = true;
    const auto muted = compare_playback(document, {}, silent.as_span(), -1, 0);
    CHECK(muted.full.calls >= 3u);
    CHECK(muted.scoped.tracks == 0u);
    CHECK(muted.scoped.notes == 0u);
    CHECK(muted.scoped.cold == 0u);
    CHECK(muted.scoped.dynamics == 0u);
    CHECK(muted.scoped.calls == 0u);

    // Exercise both serial (1 thread) and async-encode (4 threads) paths when zero synths are instantiated.
    const AutomaticAudioThreads restore{document};
    for (const int thread_count : {1, 4}) {
        if (loia::env::has("ENGRAVE_AUDIO_THREADS") && thread_count == 1) continue;
        INFO("{}", thread_count);
        set_audio_threads(document, thread_count);

        loia::Vec<engrave::runtime::ResolvedTrackMix> all_muted(tracks.size());
        for (auto &t : all_muted) t.mix.mute = true;

        const RemoveFile out{temp_output("engrave-all-muted", ".wav")};
        auto prepared = engrave::runtime::prepare_score_audio(audio, master, {}, all_muted.as_span());
        REQUIRE(prepared, "{}", prepared.error().message.c_str());
        CHECK(prepared->synth_track_count() == 0u);
#ifdef ENGRAVE_PLAYBACK_HARNESS
        CHECK(engrave::base::audio::synth::FluidTrack::live_instances() == 0);
#endif
        const auto run = engrave::runtime::run_prepared_audio(*prepared, out.path);
        REQUIRE(run, "{}", run.error().message.c_str());
        CHECK(run->frames == unmuted_result->frames);
        CHECK_NEAR(run->seconds, unmuted_result->seconds, 1e-9);

        const auto bytes = read_file(out.path);
        const auto data = find_wav_data_chunk(bytes);
        REQUIRE(data);
        CHECK(data->second == run->frames * 2u * sizeof(float));
        CHECK(loia::all_of(bytes.begin() + static_cast<loia::isize>(data->first),
                           bytes.begin() + static_cast<loia::isize>(data->first + data->second), [](char b) { return b == 0; }));
    }

    // All-muted renders through the public API must succeed across every codec with matching frame count.
    for (const auto format :
         {engrave::AudioFormat::WAV, engrave::AudioFormat::FLAC, engrave::AudioFormat::OPUS, engrave::AudioFormat::MP3}) {
        const auto fmt_sv = engrave::to_string(format);
        INFO("{}", fmt_sv);
        engrave::AudioOptions options;
        options.format = format;
        for (loia::usize i = 0; i < tracks.size(); ++i) {
            options.tracks.push_back(engrave::TrackMixPatch{.track = document.audio_mix()->tracks[i].track, .mute = true});
        }
        loia::usize delivered = 0;
        const auto result = document.render_audio(options, [&](loia::Span<const loia::u8> chunk) { delivered += chunk.size(); });
        REQUIRE(result, "{}", result.error().message.c_str());
        CHECK(result->frames == unmuted_result->frames);
        CHECK(delivered > 0u);
    }

    // A rest-only score has zero playable notes, instantiates zero synths, and emits exact silent WAV duration.
    constexpr loia::StrView rest_only = R"(<?xml version="1.0"?>
<score-partwise version="4.0">
  <part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list>
  <part id="P1"><measure number="1">
    <attributes><divisions>1</divisions><time><beats>1</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef></attributes>
    <note><rest/><duration>1</duration><type>quarter</type></note>
  </measure></part>
</score-partwise>)";
    auto opened_rest =
        engrave::runtime::test::g_engine->open(loia::as_bytes(loia::Span<const char>(rest_only.data(), rest_only.size())), open_options);
    REQUIRE(opened_rest, "{}", opened_rest.error().message.c_str());
    auto &rest_doc = **opened_rest;
    const auto rest = compare_playback(rest_doc, {}, {}, -1, 0);
    CHECK(rest.scoped.calls == 0u);
    CHECK(rest.stats.frames == unmuted_result->frames);
    const auto &rest_bytes = rest.wav;
    const auto rest_data = find_wav_data_chunk(rest_bytes);
    REQUIRE(rest_data);
    CHECK(rest_data->second == rest.stats.frames * 2u * sizeof(float));
    CHECK(loia::all_of(rest_bytes.begin() + static_cast<loia::isize>(rest_data->first),
                       rest_bytes.begin() + static_cast<loia::isize>(rest_data->first + rest_data->second), [](char b) { return b == 0; }));
}

TEST("AudioInternal/ScopedInstrumentChangeAtMeasureRepeatUsesSourceInstrument") {
    const auto path = engrave::fs::join(engrave::test::source_root(),
                                        "engrave/tests/score/playback/playbackmodel_data/single_measure_repeat/single_measure_repeat.mscx");
    auto opened = engrave::runtime::test::g_engine->open(path);
    REQUIRE(opened, "{}", opened.error().message.c_str());
    auto &document = **opened;
    const AutomaticAudioThreads restore{document};
    set_audio_threads(document, 1);
    auto *master = engrave::DocAccess::master_score(document);
    auto *part = master->parts().front();
    // The second measure repeats the first four notes but changes instrument at
    // the placeholder. Later measures have 33 notes on the new instrument.
    const auto change_tick = master->first_measure()->next_measure()->tick();
    engrave::score::Instrument changed(*part->instrument());
    changed.set_id("viola");
    auto *owner = engrave::score::Factory::create_instrument_change(master->first_measure()->next_measure()->first(), changed);
    part->set_instrument_at(*owner, change_tick);
    const auto remove = loia::make_defer([&] {
        part->remove_instrument(owner->instrument(), change_tick);
        delete owner;
    });
    const auto tracks = engrave::runtime::engine_audio_tracks(master);
    REQUIRE(tracks);
    REQUIRE(tracks->size() == 2u);
    REQUIRE((*tracks)[0].part_id == (*tracks)[1].part_id);
    for (loia::usize selected = 0; selected < tracks->size(); ++selected) {
        loia::Vec<engrave::runtime::ResolvedTrackMix> mix(tracks->size());
        mix[selected].mix.solo = true;
        const auto capture = compare_playback(document, {}, mix.as_span(), -1, 1);
        CHECK(capture.full.notes == 41u);
        CHECK(capture.scoped.tracks == 1u);
        CHECK(capture.scoped.notes == ((*tracks)[selected].instrument_id == "viola" ? 33u : 8u));
        CHECK(capture.scoped.calls == capture.scoped.notes);
    }
}

TEST("AudioInternal/ScopedAutomationAndMeasurelessTailMatchFullModel") {
    auto opened = engrave::runtime::test::g_engine->open(engrave::runtime::test::corpus_file("hairpins_and_repeats.mscx"));
    REQUIRE(opened, "{}", opened.error().message.c_str());
    auto &document = **opened;
    const AutomaticAudioThreads restore{document};
    set_audio_threads(document, 1);
    const auto expanded = compare_playback(document, {}, {}, -1, 1);
    CHECK(expanded.scoped.dynamics > 1u);
    CHECK(expanded.scoped.dynamics == expanded.full.dynamics);
    loia::Vec<engrave::runtime::ResolvedTrackMix> muted(1);
    muted.front().mix.mute = true;
    const auto silent = compare_playback(document, {}, muted.as_span(), -1, 0);
    CHECK(silent.full.dynamics == expanded.full.dynamics);
    CHECK(silent.scoped.dynamics == 0u);
    CHECK(silent.scoped.calls == 0u);
    CHECK(silent.stats.frames == expanded.stats.frames);
    engrave::AudioOptions linear;
    linear.use_repeats = false;
    const auto once = compare_playback(document, linear, {}, -1, 1);
    CHECK(expanded.stats.frames > once.stats.frames);
    CHECK(expanded.scoped.notes > once.scoped.notes);
    auto *master = engrave::DocAccess::master_score(document);
    master->delete_measures(master->first_measure(), master->last_measure());
    REQUIRE(!master->first_measure());
    const auto empty = compare_playback(document, {}, {}, -1, 0);
    CHECK(empty.stats.frames == 132300u);
    CHECK(empty.scoped.tracks == 0u);
    CHECK(empty.scoped.calls == 0u);
}

static_assert(!loia::is_default_constructible_v<engrave::ByteSink>);
static_assert(!loia::is_constructible_v<engrave::ByteSink, loia::nullptr_t>);
