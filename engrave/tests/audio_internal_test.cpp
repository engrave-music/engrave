// SPDX-License-Identifier: GPL-3.0-only
// Failure injection for the offline writer, with recovery through the public API.

#include <algorithm>
#include <cfenv>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <latch>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include <loia/atomic.h>
#include <loia/box.h>
#include <loia/btree.h>
#include <loia/env.h>
#include <loia/expected.h>
#include <loia/fmt.h>
#include <loia/math.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/sync.h>
#include <loia/thread.h>
#include <loia/time.h>
#include <loia/traits.h>
#include <loia/tuple.h>
#include <loia/utility.h>
#include <loia/vec.h>

#if defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64)
#include <xmmintrin.h>
#endif

#include <gtest/gtest.h>

#include "audio/engine/internal/audioengineconfiguration.h"
#include "audio/engine/internal/export/audioencoder.h"
#include "audio/engine/internal/nodes/fluidtracksource.h"
#include "audio/engine/internal/offlinecancellation.h"
#include "audio/engine/internal/offlinerendersession.h"
#include "audio/engine/internal/workerpool.h"
#include "engrave/src/api/state.h"
#include "engrave/src/audio/engine_audio.h"
#include "engrave/src/score/score_excerpts.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "global/io/iodevice.h"
#include "output_fixture.h"
#include <engrave/fs.h>

namespace {

// Sets the thread count the way render_audio passes EngineOptions::audio_threads.
void set_audio_threads(engrave::Document &document, int threads) {
    auto &engine = *engrave::DocumentAccess::impl(document).engine;
    engine.audio_threads = threads;
    music::EngineAudioSetup setup;
    setup.sample_rate = engine.audio_sample_rate;
    setup.soundfonts = engine.soundfonts;
    setup.audio_threads = threads;
    ASSERT_TRUE(music::initialize_engine_audio(engrave::DocumentAccess::context(document).audio(), setup));
}

struct AutomaticAudioThreads {
    engrave::Document &document;

    ~AutomaticAudioThreads() { set_audio_threads(document, 0); }
};
#if defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64)
struct TestFpState {
    static constexpr std::uint32_t k_denormal_mask = (1U << 15) | (1U << 6);
    static constexpr std::uint32_t k_rounding_bit = 1U << 13;

    static std::uint32_t read() { return _mm_getcsr(); }

    static void write(std::uint32_t state) { _mm_setcsr(state); }
};
#elif defined(__aarch64__)
struct TestFpState {
    static constexpr std::uint64_t k_denormal_mask = 1ULL << 24;
    static constexpr std::uint64_t k_rounding_bit = 1ULL << 22;

    static std::uint64_t read() {
        std::uint64_t fpcr;
        asm volatile("mrs %0, fpcr" : "=r"(fpcr));
        return fpcr;
    }

    static void write(std::uint64_t fpcr) { asm volatile("msr fpcr, %0" : : "r"(fpcr)); }
};
#endif

#if defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64) || defined(__aarch64__)
TEST(AudioInternal, RenderAudioRestoresCallerDenormalState) {
    using Fp = TestFpState;

    struct RestoreFpState {
        const decltype(Fp::read()) state = Fp::read();

        ~RestoreFpState() { Fp::write(state); }
    } restore;

    auto opened = music::test::g_engine->open(music::test::corpus_file("ghost_note.mscx"));
    ASSERT_TRUE(opened);
    auto &document = **opened;
    ASSERT_TRUE(document.render_audio({}, [](loia::Span<const loia::u8>) {}));
    auto &audio = engrave::DocumentAccess::context(document).audio();
    auto *master = engrave::DocumentAccess::master_score(document);
    const auto output = engrave::fs::join(engrave::fs::temp_directory_path().value_or("."),
                                          loia::format("engrave-denormal-{}.wav", loia::env::current_pid()));
    for (const auto entry_mode : {decltype(Fp::read()){0}, Fp::k_denormal_mask}) {
        SCOPED_TRACE(entry_mode);
        music::AudioRenderRequest request;
        request.output_path = output;
        const auto entry = (restore.state & ~Fp::k_denormal_mask) | entry_mode;
        const auto callback_rounding = (entry ^ Fp::k_rounding_bit) & Fp::k_rounding_bit;
        Fp::write(entry);
        int polls = 0;
        request.cancelled = [&] {
            const auto current = Fp::read();
            if (polls < 2) {
                EXPECT_EQ(current & Fp::k_denormal_mask, entry_mode);
                EXPECT_EQ(current & Fp::k_rounding_bit, polls == 0 ? entry & Fp::k_rounding_bit : callback_rounding);
            }
            ++polls;
            Fp::write((current & ~(Fp::k_denormal_mask | Fp::k_rounding_bit)) | callback_rounding);
            return false;
        };
        int observed_events = 0;
        music::set_engine_audio_midi_event_hook(audio, [&](const auto &, loia::u64) {
            EXPECT_GT(polls, 0);
            const auto current = Fp::read();
            EXPECT_EQ(current & Fp::k_denormal_mask, Fp::k_denormal_mask);
            EXPECT_EQ(current & Fp::k_rounding_bit, callback_rounding);
            ++observed_events;
        });
        const auto rendered = music::export_score_audio(audio, master, request);
        const auto current = Fp::read();
        Fp::write(restore.state);
        music::set_engine_audio_midi_event_hook(audio, {});
        loia::ignore = engrave::fs::remove(output);
        EXPECT_TRUE(rendered.ok) << rendered.error.c_str();
        EXPECT_GT(polls, 1);
        EXPECT_GT(observed_events, 0);
        EXPECT_EQ(current & Fp::k_denormal_mask, entry_mode);
        EXPECT_EQ(current & Fp::k_rounding_bit, callback_rounding);
    }
}
#endif

// Sets cancellation inside encode/end, then attempts two distinct device writes.
// The second write must be rejected immediately, before control returns to writer.
struct CancellingEncoder final {
    CancellingEncoder(const muse::audio::SoundTrackFormat &, muse::io::IODevice &device, bool &cancelled, bool final, int &encoded,
                      int &writes)
        : device_(device), cancelled_(cancelled), final_(final), encoded_(encoded), writes_(writes) {}

    bool begin(muse::audio::samples_t) { return true; }

    size_t encode(muse::audio::samples_t samples, const float *) {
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
        const uint8_t marker = 42;
        EXPECT_EQ(device_.write(&marker, 1), 1u);
        ++writes_;
        cancelled_ = true;
        EXPECT_EQ(device_.write(&marker, 1), 0u);
    }

    muse::io::IODevice &device_;
    bool &cancelled_;
    bool final_;
    int &encoded_;
    int &writes_;
};

} // namespace

#ifdef ENGRAVE_PLAYBACK_HARNESS
TEST(AudioInternal, FlatPlanConstructionFailureDestroysTracksAndRecovers) {
    using muse::audio::engine::OfflineRenderSession;
    using muse::audio::synth::FluidTrack;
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
    auto opened = music::test::g_engine->open(loia::as_bytes(loia::Span<const char>(two_parts.data(), two_parts.size())), open_options);
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto render = [&] {
        loia::Vec<loia::u8> bytes;
        auto result = document.render_audio({}, [&](loia::Span<const loia::u8> chunk) { bytes.append_range(chunk); });
        EXPECT_TRUE(result);
        return bytes;
    };
    const auto baseline = render();
    ASSERT_FALSE(baseline.empty());
    ASSERT_EQ(FluidTrack::live_instances(), 0);
    auto &audio = engrave::DocumentAccess::context(document).audio();
    auto *master = engrave::DocumentAccess::master_score(document);
    music::AudioRenderRequest request;
    request.output_path = engrave::fs::join(engrave::fs::temp_directory_path().value_or("."), "engrave-plan-fault.wav");
    for (int count : {0, 1}) {
        struct Reset {
            ~Reset() { OfflineRenderSession::fail_after_tracks = -1; }
        } reset;

        OfflineRenderSession::fail_after_tracks = count;
        EXPECT_THROW(music::export_score_audio(audio, master, request), std::bad_alloc);
        EXPECT_EQ(FluidTrack::live_instances(), 0);
        OfflineRenderSession::fail_after_tracks = -1;
        EXPECT_EQ(render(), baseline);
        EXPECT_EQ(FluidTrack::live_instances(), 0);
    }
}
#endif

TEST(AudioInternal, FailedEventSourceDisarmsBorrow) {
    using namespace muse;
    using namespace muse::audio;
    using namespace muse::audio::engine;

    // AudioResources installs engine-lifetime C bridges. Isolate this deliberately
    // failing lower-level owner from the suite's live engine and cached fonts.
    GTEST_FLAG_SET(death_test_style, "threadsafe");
    ASSERT_EXIT(
        {
            music::test::set_engine(loia::nullopt);
            const auto check = [] {
                AudioResources resources;
                AudioEngineConfiguration config;
                const auto events = loia::make_box<mpe::TrackEvents>();
                FluidTrackSource node(resources, config.render_settings(), {44100, 4096, 2}, {}, *events);
                node.set_output_spec({44100, 4096, 2});
                // No resource resolves: the first apply fails after consuming the borrow.
                node.apply_input_params({});
                if (node.initialized()) return 1;
                // Make the default resolvable while the events stay alive. A borrow still
                // armed after the failure would now initialize; a disarmed one cannot reload.
                const auto default_id = config.default_audio_input_params().resource_meta.id;
                AudioResources::SoundFontResource font;
                font.path = music::test::g_soundfonts.front();
                resources.resources.insert_or_assign(default_id, std::move(font));
                node.apply_input_params({});
                if (node.initialized()) return 2;
                // Positive control: a fresh borrow with the same resources does initialize.
                FluidTrackSource fresh(resources, config.render_settings(), {44100, 4096, 2}, {}, *events);
                fresh.set_output_spec({44100, 4096, 2});
                fresh.apply_input_params({});
                return fresh.initialized() ? 0 : 3;
            };
            std::exit(check());
        },
        ::testing::ExitedWithCode(0), "");
}

TEST(AudioInternal, MeasurelessScorePreservesThreeSecondSilentTail) {
    auto opened = music::test::g_engine->open(music::test::corpus_file("ghost_note.mscx"));
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto *master = engrave::DocumentAccess::master_score(document);
    master->delete_measures(master->first_measure(), master->last_measure());
    ASSERT_EQ(master->first_measure(), nullptr);
    engrave::AudioOptions options;
    options.sample_rate = 44100;
    loia::Vec<loia::u8> bytes;
    const auto result = document.render_audio(options, [&](loia::Span<const loia::u8> chunk) { bytes.append_range(chunk); });
    ASSERT_TRUE(result);
    // RIFF chunks may include metadata; inspect the data chunk, not the header size.
    loia::usize offset = 12;
    const auto u32 = [&](loia::usize at) {
        loia::u32 value = 0;
        for (int i = 0; i < 4; ++i) value |= static_cast<loia::u32>(bytes[at + i]) << (8 * i);
        return value;
    };
    while (offset + 8 <= bytes.size()) {
        const auto size = u32(offset + 4);
        if (std::memcmp(bytes.data() + offset, "data", 4) == 0) {
            ASSERT_EQ(size, 132300u * 2 * sizeof(float));
            ASSERT_LE(offset + 8 + size, bytes.size());
            EXPECT_TRUE(std::all_of(bytes.begin() + offset + 8, bytes.begin() + offset + 8 + size, [](loia::u8 b) { return b == 0; }));
            return;
        }
        offset += 8 + size + (size & 1);
    }
    FAIL() << "missing PCM data";
}

TEST(AudioInternal, WorkerPoolRunsEachTaskOnceStopsAndRethrows) {
    muse::audio::engine::WorkerPool pool;
    const auto owner = loia::this_thread::id();
    std::vector<loia::Atomic<int>> runs(200);
    loia::Mutex<loia::BTreeSet<loia::ThreadId>> threads;
    const auto count_task = [&](std::size_t index) {
        runs[index].fetch_add(1);
        threads.lock()->insert(loia::this_thread::id());
    };
    const auto never = [] { return false; };
    const auto check_counts = [&] {
        for (std::size_t i = 0; i < runs.size(); ++i) EXPECT_EQ(runs[i].exchange(0), 1) << i;
    };
    EXPECT_TRUE(pool.run(4, runs.size(), count_task, never));
    check_counts();
    EXPECT_FALSE(threads.get_mut().contains(owner));
    EXPECT_LE(threads.get_mut().size(), 4u);
    EXPECT_EQ(pool.started_threads(), 4u);

    // A task in flight runs to its own cancellation check; run() returns only after it does.
    loia::Atomic<int> started{0}, finished{0};
    loia::Mutex<bool> stop_gate{false};
    loia::CondVar stop_cv;
    const auto reset_stop_gate = [&] { *stop_gate.lock() = false; };
    const auto release_stop_gate = [&] {
        *stop_gate.lock() = true;
        stop_cv.notify_all();
    };
    const auto until_stopped = [&](std::size_t) {
        started.fetch_add(1);
        {
            auto guard = stop_gate.lock();
            stop_cv.wait(guard, [&](bool released) { return released || pool.stopping(); });
        }
        while (!pool.stopping()) loia::this_thread::yield();
        finished.fetch_add(1);
    };
    loia::Vec<loia::TimePoint> polls;
    const auto stop_on_twentieth = [&] {
        EXPECT_EQ(loia::this_thread::id(), owner);
        polls.push_back(loia::SteadyClock::now());
        if (polls.size() == 20) {
            release_stop_gate();
            return true;
        }
        return false;
    };
    const auto begin = loia::SteadyClock::now();
    EXPECT_FALSE(pool.run(4, 100, until_stopped, stop_on_twentieth));
    const auto elapsed = loia::SteadyClock::now() - begin;
    EXPECT_EQ(polls.size(), 20u);
    EXPECT_EQ(started.load(), finished.load());
    EXPECT_GE(started.load(), 1);
    EXPECT_LE(started.load(), 4);
    // Report observed poll cadence without asserting a tight wall-clock threshold
    // that can flake under load or when Windows falls back to scheduler-tick waits.
    loia::Vec<loia::Duration> gaps;
    for (loia::usize i = 1; i < polls.size(); ++i) gaps.push_back(polls[i] - polls[i - 1]);
    std::sort(gaps.begin(), gaps.end());
    std::printf("worker pool: 20 polls in %.3f ms, median gap %.3f ms, widest %.3f ms\n", elapsed.as_s_f64() * 1000.0,
                gaps[gaps.size() / 2].as_s_f64() * 1000.0, gaps.back().as_s_f64() * 1000.0);

    const auto throw_fifth = [](std::size_t index) {
        if (index == 5) throw std::runtime_error("task");
    };
    EXPECT_THROW(pool.run(3, 50, throw_fifth, never), std::runtime_error);
    EXPECT_TRUE(pool.stopping());
    reset_stop_gate();
    const auto throwing_poll = [&]() -> bool {
        release_stop_gate();
        throw std::logic_error("poll");
    };
    EXPECT_THROW(pool.run(2, 10, until_stopped, throwing_poll), std::logic_error);
    EXPECT_EQ(started.load(), finished.load());

    threads.lock()->clear();
    EXPECT_TRUE(pool.run(4, runs.size(), count_task, never));
    check_counts();
    EXPECT_FALSE(pool.stopping());
    EXPECT_EQ(pool.started_threads(), 4u);

    // A started block runs while the coordinator is free; finish() completes it as run() would.
    ASSERT_TRUE(pool.start(4, runs.size(), count_task));
    EXPECT_TRUE(pool.in_flight());
    EXPECT_TRUE(pool.finish(never));
    EXPECT_FALSE(pool.in_flight());
    check_counts();
    // Starting a second block while one is in flight is rejected without disturbing the running block.
    std::latch entered{1}, release{1};
    loia::Atomic<int> started_gated{0}, completed{0};
    const auto gated_task = [&](std::size_t) {
        if (started_gated.fetch_add(1) == 0) entered.count_down();
        release.wait();
        completed.fetch_add(1);
    };
    ASSERT_TRUE(pool.start(2, 10, gated_task));
    entered.wait();
    EXPECT_THROW(pool.start(2, 10, count_task), std::logic_error);
    EXPECT_TRUE(pool.in_flight());
    EXPECT_FALSE(pool.stopping());
    release.count_down();
    EXPECT_TRUE(pool.finish(never));
    EXPECT_FALSE(pool.in_flight());
    EXPECT_EQ(completed.load(), 10);

    // abandon() stops a started block, returns once its running tasks have, and drops task errors.
    started = 0;
    finished = 0;
    std::latch abandon_entered{1};
    const auto until_stopped_notified = [&](std::size_t) {
        if (started.fetch_add(1) == 0) abandon_entered.count_down();
        while (!pool.stopping()) loia::this_thread::yield();
        finished.fetch_add(1);
    };
    ASSERT_TRUE(pool.start(4, 100, until_stopped_notified));
    abandon_entered.wait();
    pool.abandon();
    EXPECT_FALSE(pool.in_flight());
    EXPECT_EQ(started.load(), finished.load());
    EXPECT_LE(started.load(), 4);
    ASSERT_TRUE(pool.start(2, 10, throw_fifth));
    pool.abandon();

    // Cancellation and throwing poll callbacks take precedence over concurrent worker exceptions.
    // Wait until the worker error has set stopping() before calling finish() so the race is deterministic.
    const auto always_stop = [] { return true; };
    {
        std::latch threw{1};
        const auto throw_first = [&](std::size_t index) {
            if (index == 0) {
                threw.count_down();
                throw std::runtime_error("worker race");
            }
        };
        ASSERT_TRUE(pool.start(2, 10, throw_first));
        threw.wait();
        while (!pool.stopping()) loia::this_thread::yield();
        EXPECT_FALSE(pool.finish(always_stop));
    }
    {
        std::latch threw{1};
        const auto throw_first = [&](std::size_t index) {
            if (index == 0) {
                threw.count_down();
                throw std::runtime_error("worker race");
            }
        };
        ASSERT_TRUE(pool.start(2, 10, throw_first));
        threw.wait();
        while (!pool.stopping()) loia::this_thread::yield();
        EXPECT_THROW(pool.finish(throwing_poll), std::logic_error);
    }

    EXPECT_TRUE(pool.run(4, runs.size(), count_task, never));
    check_counts();
    EXPECT_EQ(pool.started_threads(), 4u);
}

namespace {
// `parts` (1..6) parts on distinct programs, `chord` notes on every eighth in 2/4 at 300 BPM
// (0.4 s/bar + 3.0 s tail = 37 blocks for 1 bar) and a new dynamic each part/bar, so tracks
// differ in cost and timbre.
loia::String write_parallel_score(const std::string &stem, int chord, int measures, int parts = 4) {
    const auto path = engrave::fs::join(engrave::fs::temp_directory_path().value_or("."),
                                        loia::format("{}-{}.musicxml", loia::StrView(stem.data(), stem.size()), loia::env::current_pid()));
    loia::StrBuf out;
    const int programs[] = {1, 41, 74, 57, 34, 49};
    const char *dynamics[][2] = {{"pp", "36"}, {"mf", "80"}, {"ff", "112"}, {"mp", "64"}};
    const std::string steps = "CDEFGAB";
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
                        c ? "<chord/>" : "", steps[degree % 7], std::min(3 + p % 3 + degree / 7, 7));
                }
            }
            out.append("</measure>");
        }
        out.append("</part>");
    }
    out.append("</score-partwise>");
    EXPECT_TRUE(engrave::fs::write_file_string(path, out.view()));
    return path;
}

loia::Vec<loia::u8> render_bytes(engrave::Document &document, engrave::AudioFormat format) {
    loia::Vec<loia::u8> bytes;
    engrave::AudioOptions options;
    options.format = format;
    EXPECT_TRUE(document.render_audio(options, [&](auto chunk) { bytes.append_range(chunk); }));
    return bytes;
}
} // namespace

TEST(AudioInternal, ParallelSynthesisIsBitIdenticalAcrossThreadCounts) {
    if (loia::env::has("ENGRAVE_AUDIO_THREADS")) GTEST_SKIP() << "ENGRAVE_AUDIO_THREADS overrides the thread counts under test";
    const auto xml = write_parallel_score("engrave-parallel-identity", 2, 1, 5);
    auto opened = music::test::g_engine->open(xml);
    loia::ignore = engrave::fs::remove(xml);
    ASSERT_TRUE(opened);
    auto &document = **opened;
    const AutomaticAudioThreads restore{document};
    loia::Vec<loia::u8> wav_serial;
    for (const auto format : {engrave::AudioFormat::WAV, engrave::AudioFormat::OPUS}) {
        set_audio_threads(document, 1);
        auto serial = render_bytes(document, format);
        ASSERT_FALSE(serial.empty());
        for (const int threads : {2, 3, 4}) {
            set_audio_threads(document, threads);
            EXPECT_TRUE(render_bytes(document, format) == serial) << "threads=" << threads << " format=" << static_cast<int>(format);
        }
        if (format == engrave::AudioFormat::WAV) wav_serial = loia::move(serial);
    }
    // Four threads did start, so the comparisons above covered the fan-out.
    EXPECT_GE(music::engine_audio_worker_threads(engrave::DocumentAccess::context(document).audio()), 4u);
    set_audio_threads(document, 4);
    for (int repeat = 0; repeat < 2; ++repeat) ASSERT_TRUE(render_bytes(document, engrave::AudioFormat::WAV) == wav_serial) << repeat;
}

TEST(AudioInternal, MidiHookKeepsSynthesisSerialAndOrdered) {
    if (loia::env::has("ENGRAVE_AUDIO_THREADS")) GTEST_SKIP() << "ENGRAVE_AUDIO_THREADS overrides the thread counts under test";
    const auto owner = loia::this_thread::id();
    const auto xml = write_parallel_score("engrave-parallel-hook", 1, 1, 4);
    auto opened = music::test::g_engine->open(xml);
    loia::ignore = engrave::fs::remove(xml);
    ASSERT_TRUE(opened);
    auto &document = **opened;
    const AutomaticAudioThreads restore{document};
    auto &audio = engrave::DocumentAccess::context(document).audio();
    auto *master = engrave::DocumentAccess::master_score(document);
    const auto path = engrave::fs::join(engrave::fs::temp_directory_path().value_or("."), "engrave-parallel-hook.wav");
    using Captured = loia::Tuple<loia::u32, loia::u32, loia::u64>;
    const auto capture = [&](int threads) {
        set_audio_threads(document, threads);
        loia::Vec<Captured> events;
        music::set_engine_audio_midi_event_hook(audio, [&](const muse::midi::Event &event, loia::u64 frame) {
            EXPECT_EQ(loia::this_thread::id(), owner);
            const auto *words = event.midi20_words();
            events.emplace_back(words[0], words[1], frame);
        });
        music::AudioRenderRequest request;
        request.output_path = path;
        const auto result = music::export_score_audio(audio, master, request);
        music::set_engine_audio_midi_event_hook(audio, {});
        EXPECT_TRUE(result.ok) << result.error.c_str();
        const auto bytes = engrave::fs::read_file_bytes(path).value_or(loia::Vec<loia::u8>{});
        loia::ignore = engrave::fs::remove(path);
        return loia::Pair{events, bytes};
    };
    const auto serial = capture(1);
    ASSERT_FALSE(serial.first.empty());
    const auto configured = capture(4);
    EXPECT_TRUE(configured.first == serial.first);
    EXPECT_TRUE(configured.second == serial.second);
}

TEST(AudioInternal, ParallelSynthesisMatchesSerialAcrossRoundingModesAndSrandSeeds) {
    if (loia::env::has("ENGRAVE_AUDIO_THREADS")) GTEST_SKIP() << "ENGRAVE_AUDIO_THREADS overrides the thread counts under test";

    struct RestoreRounding {
        int saved = std::fegetround();

        ~RestoreRounding() {
            if (saved >= 0) std::fesetround(saved);
        }
    } restore_rounding;

    const auto xml = write_parallel_score("engrave-parallel-fp-mode", 3, 1, 4);
    auto opened = music::test::g_engine->open(xml);
    loia::ignore = engrave::fs::remove(xml);
    ASSERT_TRUE(opened);
    auto &document = **opened;
    const AutomaticAudioThreads restore{document};

    // Prime the persistent worker pool under FE_TONEAREST, then verify both
    // FE_TOWARDZERO and returning to FE_TONEAREST match serial output bit-for-bit.
    ASSERT_EQ(std::fesetround(FE_TONEAREST), 0);
    set_audio_threads(document, 4);
    ASSERT_FALSE(render_bytes(document, engrave::AudioFormat::WAV).empty());
    ASSERT_GE(music::engine_audio_worker_threads(engrave::DocumentAccess::context(document).audio()), 4u);

    for (const int mode : {FE_TOWARDZERO, FE_TONEAREST}) {
        ASSERT_EQ(std::fesetround(mode), 0);
        set_audio_threads(document, 1);
        const auto serial = render_bytes(document, engrave::AudioFormat::WAV);
        ASSERT_FALSE(serial.empty());
        set_audio_threads(document, 4);
        EXPECT_TRUE(render_bytes(document, engrave::AudioFormat::WAV) == serial) << "mode=" << mode;
    }

    // Mutating rounding mode inside the cancellation callback during synthesis
    // must keep serial and parallel output bit-identical while preserving the
    // callback's rounding change on return.
    auto &audio = engrave::DocumentAccess::context(document).audio();
    auto *master = engrave::DocumentAccess::master_score(document);
    const auto path = engrave::fs::join(engrave::fs::temp_directory_path().value_or("."), "engrave-parallel-mid-round.wav");
    const auto render_with_mid_synthesis_flip = [&](int threads) {
        EXPECT_EQ(std::fesetround(FE_TONEAREST), 0);
        set_audio_threads(document, threads);
        bool flipped = false;
        music::AudioRenderRequest request;
        request.output_path = path;
        request.cancelled = [&]() -> bool {
            if (!flipped && muse::audio::OfflineCancellation::phase == muse::audio::OfflineCancellation::Phase::SYNTHESIS) {
                flipped = true;
                EXPECT_EQ(std::fesetround(FE_TOWARDZERO), 0);
            } else if (flipped) {
                EXPECT_EQ(std::fegetround(), FE_TOWARDZERO);
            }
            return false;
        };
        const auto res = music::export_score_audio(audio, master, request);
        EXPECT_TRUE(res.ok) << res.error.c_str();
        EXPECT_TRUE(flipped) << "threads=" << threads;
        EXPECT_EQ(std::fegetround(), FE_TOWARDZERO) << "threads=" << threads;
        const auto bytes = engrave::fs::read_file_bytes(path).value_or(loia::Vec<loia::u8>{});
        loia::ignore = engrave::fs::remove(path);
        return bytes;
    };
    const auto mid_serial = render_with_mid_synthesis_flip(1);
    ASSERT_FALSE(mid_serial.empty());
    const auto mid_parallel = render_with_mid_synthesis_flip(4);
    EXPECT_TRUE(mid_serial == mid_parallel);
    ASSERT_EQ(std::fesetround(FE_TONEAREST), 0);

    // Removing std::srand(0) must leave Opus encoding independent of process rand() state.
    set_audio_threads(document, 4);
    std::srand(1u);
    const auto opus_a = render_bytes(document, engrave::AudioFormat::OPUS);
    ASSERT_FALSE(opus_a.empty());
    std::srand(0x1234567u);
    const auto opus_b = render_bytes(document, engrave::AudioFormat::OPUS);
    EXPECT_TRUE(opus_a == opus_b);
}

namespace {
// Records which threads drive one encoder and injects a failure at its third block.
struct EncoderRecord {
    enum class Mode { OK, BEGIN_FAILS, ENCODE_FAILS, END_FAILS, ENCODE_THROWS };
    Mode mode = Mode::OK;
    bool end_throws = false;
    bool throw_on_short_write = false;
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
    RecordingEncoder(const muse::audio::SoundTrackFormat &, muse::io::IODevice &device, EncoderRecord &record)
        : device_(device), record_(record) {
        note();
    }

    bool begin(muse::audio::samples_t) {
        note();
        ++record_.begun;
        return record_.mode != EncoderRecord::Mode::BEGIN_FAILS;
    }

    size_t encode(muse::audio::samples_t samples, const float *input) {
        note();
        ++record_.encoded;
        record_.wait_if_held();
        if (record_.encoded == 3 && record_.mode == EncoderRecord::Mode::ENCODE_FAILS) return 0;
        if (record_.encoded == 3 && record_.mode == EncoderRecord::Mode::ENCODE_THROWS) throw std::runtime_error("encoder threw");
        const auto bytes = static_cast<size_t>(samples) * 2 * sizeof(float);
        if (device_.write(reinterpret_cast<const std::uint8_t *>(input), bytes) != bytes) {
            if (record_.throw_on_short_write) throw std::runtime_error("short write");
            return 0;
        }
        record_.blocks.fetch_add(1);
        return samples;
    }

    loia::Expected<void, loia::String> end() {
        note();
        ++record_.ended;
        if (record_.end_throws) throw std::logic_error("end threw");
        if (record_.mode == EncoderRecord::Mode::END_FAILS) return loia::Unexpected(loia::String("injected end failure"));
        return {};
    }
private:
    void note() { record_.threads.insert(loia::this_thread::id()); }

    muse::io::IODevice &device_;
    EncoderRecord &record_;
};

loia::String temp_output(loia::StrView stem, const char *extension) {
    return engrave::fs::join(engrave::fs::temp_directory_path().value_or("."),
                             loia::format("{}-{}{}", stem, loia::env::current_pid(), extension));
}

music::AudioRenderRequest request_for(loia::StrView path) {
    music::AudioRenderRequest request;
    request.output_path = loia::String(path);
    return request;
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
    EXPECT_TRUE(document.render_audio(options, [&](auto chunk) { bytes.append_range(chunk); }));
    return bytes;
}
} // namespace

// The encoder thread and the overlapped mix must not change a byte of any container.
TEST(AudioInternal, AsyncEncodeAndOverlapMatchSerialForEveryFormat) {
    if (loia::env::has("ENGRAVE_AUDIO_THREADS")) GTEST_SKIP() << "ENGRAVE_AUDIO_THREADS overrides the thread counts under test";
    const auto xml = write_parallel_score("engrave-async-formats", 2, 1, 4);
    auto opened = music::test::g_engine->open(xml);
    loia::ignore = engrave::fs::remove(xml);
    ASSERT_TRUE(opened);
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
        ASSERT_FALSE(serial.empty());
        set_audio_threads(document, 4);
        EXPECT_TRUE(render_bytes(document, c.format, c.bit_depth) == serial)
            << "format=" << static_cast<int>(c.format) << " bit_depth=" << c.bit_depth;
    }
    EXPECT_GE(music::engine_audio_worker_threads(engrave::DocumentAccess::context(document).audio()), 4u);
}

// Integer WAV samples are the float render converted by the PCM rule
// round(clamp(x, -1, 1) * (2^(bits-1) - 1)), little-endian, after a 46-byte header.
TEST(AudioInternal, IntegerWavSamplesAreTheConvertedFloatRender) {
    auto opened = music::test::g_engine->open(music::test::corpus_file("ghost_note.mscx"));
    ASSERT_TRUE(opened);
    auto &document = **opened;
    constexpr loia::usize header = 46;
    const auto float_wav = render_bytes(document, engrave::AudioFormat::WAV, 32);
    ASSERT_GT(float_wav.size(), header);
    const loia::usize samples = (float_wav.size() - header) / 4;
    for (const int bits : {16, 24}) {
        const auto pcm = render_bytes(document, engrave::AudioFormat::WAV, bits);
        const loia::usize width = static_cast<loia::usize>(bits / 8);
        ASSERT_EQ(pcm.size(), header + samples * width) << bits;
        const float scale = static_cast<float>((1 << (bits - 1)) - 1);
        loia::usize mismatches = 0;
        for (loia::usize i = 0; i < samples; ++i) {
            float value;
            std::memcpy(&value, float_wav.data() + header + i * 4, 4);
            const auto expected = static_cast<loia::i32>(loia::round(std::clamp(value, -1.0f, 1.0f) * scale));
            loia::u32 actual = 0;
            for (loia::usize b = 0; b < width; ++b) actual |= static_cast<loia::u32>(pcm[header + i * width + b]) << (8 * b);
            const loia::u32 mask = (1u << bits) - 1;
            if (actual != (static_cast<loia::u32>(expected) & mask)) ++mismatches;
        }
        EXPECT_EQ(mismatches, 0u) << bits << "-bit samples differ from the converted float render";
    }
}

TEST(AudioInternal, AsyncEncoderStaysOnOneThreadAndReportsFailures) {
    if (loia::env::has("ENGRAVE_AUDIO_THREADS")) GTEST_SKIP() << "ENGRAVE_AUDIO_THREADS overrides the thread counts under test";
    using Mode = EncoderRecord::Mode;
    const auto owner = loia::this_thread::id();
    const auto xml = write_parallel_score("engrave-async-failures", 1, 1, 4);
    auto opened = music::test::g_engine->open(xml);
    loia::ignore = engrave::fs::remove(xml);
    ASSERT_TRUE(opened);
    auto &document = **opened;
    const AutomaticAudioThreads restore{document};
    auto &audio = engrave::DocumentAccess::context(document).audio();
    auto *master = engrave::DocumentAccess::master_score(document);
    const auto path = temp_output("engrave-async-failures", ".wav");
    set_audio_threads(document, 4);
    const auto baseline = render_bytes(document, engrave::AudioFormat::WAV, 0);
    for (const int threads : {1, 4}) {
        set_audio_threads(document, threads);
        for (const Mode mode : {Mode::OK, Mode::BEGIN_FAILS, Mode::ENCODE_FAILS, Mode::END_FAILS, Mode::ENCODE_THROWS}) {
            SCOPED_TRACE(testing::Message() << "threads=" << threads << " mode=" << static_cast<int>(mode));
            EncoderRecord record;
            record.mode = mode;
            auto request = request_for(path);
            request.encoder_factory = [&record](const muse::audio::SoundTrackFormat &format, muse::io::IODevice &device) {
                return loia::make_box<RecordingEncoder>(format, device, record);
            };
            int polls = 0;
            request.cancelled = [&] {
                EXPECT_EQ(loia::this_thread::id(), owner);
                ++polls;
                return false;
            };
            if (mode == Mode::ENCODE_THROWS) {
                EXPECT_THROW(music::export_score_audio(audio, master, request), std::runtime_error);
            } else {
                const auto result = music::export_score_audio(audio, master, request);
                EXPECT_EQ(result.ok, mode == Mode::OK) << result.error.c_str();
                if (mode != Mode::OK) EXPECT_EQ(result.failure, music::AudioRenderResult::Failure::ENGINE_FAILURE);
                EXPECT_EQ(result.error.contains("injected end failure"), mode == Mode::END_FAILS) << result.error.c_str();
            }
            ASSERT_EQ(record.threads.size(), 1u) << "the encoder migrated between threads";
            EXPECT_EQ(*record.threads.begin() == owner, threads == 1);
            EXPECT_GT(polls, 0);
            EXPECT_EQ(record.begun, 1);
            if (mode == Mode::BEGIN_FAILS) EXPECT_EQ(record.encoded, 0);
            if (mode == Mode::ENCODE_FAILS || mode == Mode::ENCODE_THROWS) EXPECT_EQ(record.encoded, 3);
            EXPECT_EQ(record.ended, mode == Mode::BEGIN_FAILS ? 0 : 1);
            loia::ignore = engrave::fs::remove(path);
        }
        // A throwing finalizer must not terminate or mask a prior encode failure/exception.
        for (const Mode mode : {Mode::ENCODE_FAILS, Mode::ENCODE_THROWS}) {
            SCOPED_TRACE(testing::Message() << "throwing end threads=" << threads << " mode=" << static_cast<int>(mode));
            EncoderRecord record;
            record.mode = mode;
            record.end_throws = true;
            auto request = request_for(path);
            request.encoder_factory = [&record](const muse::audio::SoundTrackFormat &format, muse::io::IODevice &device) {
                return loia::make_box<RecordingEncoder>(format, device, record);
            };
            if (mode == Mode::ENCODE_THROWS) {
                EXPECT_THROW(music::export_score_audio(audio, master, request), std::runtime_error);
            } else {
                const auto result = music::export_score_audio(audio, master, request);
                EXPECT_FALSE(result.ok);
                EXPECT_EQ(result.failure, music::AudioRenderResult::Failure::ENGINE_FAILURE);
            }
            EXPECT_EQ(record.ended, 1);
            loia::ignore = engrave::fs::remove(path);
        }
        // An encoder exception after an over-budget write still reports RESOURCE_LIMIT and deletes the file.
        {
            EncoderRecord record;
            record.throw_on_short_write = true;
            auto request = request_for(path);
            request.max_bytes = 1024;
            request.encoder_factory = [&record](const muse::audio::SoundTrackFormat &format, muse::io::IODevice &device) {
                return loia::make_box<RecordingEncoder>(format, device, record);
            };
            const auto result = music::export_score_audio(audio, master, request);
            EXPECT_FALSE(result.ok);
            EXPECT_EQ(result.failure, music::AudioRenderResult::Failure::RESOURCE_LIMIT) << result.error.c_str();
            EXPECT_FALSE(engrave::fs::exists(path));
        }
        // A factory that returns no encoder fails cleanly.
        auto request = request_for(path);
        request.encoder_factory = [](const muse::audio::SoundTrackFormat &, muse::io::IODevice &) {
            return loia::Optional<loia::Box<RecordingEncoder>>{};
        };
        const auto result = music::export_score_audio(audio, master, request);
        EXPECT_FALSE(result.ok);
        EXPECT_EQ(result.failure, music::AudioRenderResult::Failure::ENGINE_FAILURE);
        loia::ignore = engrave::fs::remove(path);
    }
    // Factories must hand over sole ownership: raw and shared pointers do not convert.
    static_assert(loia::is_convertible_v<loia::Box<RecordingEncoder>, muse::audio::encode::AudioEncoder>);
    static_assert(loia::is_convertible_v<loia::Optional<loia::Box<RecordingEncoder>>, muse::audio::encode::AudioEncoder>);
    static_assert(!loia::is_convertible_v<RecordingEncoder *, muse::audio::encode::AudioEncoder>);
    static_assert(!loia::is_convertible_v<std::shared_ptr<RecordingEncoder>, muse::audio::encode::AudioEncoder>);
    set_audio_threads(document, 4);
    EXPECT_TRUE(render_bytes(document, engrave::AudioFormat::WAV, 0) == baseline);
}

TEST(AudioInternal, CancellationAcrossAllPhasesAndPublicationRecovers) {
    using Phase = muse::audio::OfflineCancellation::Phase;
    const auto owner = loia::this_thread::id();
    const auto xml = write_parallel_score("engrave-cancel-phases", 1, 1, 4);
    auto opened = music::test::g_engine->open(xml);
    loia::ignore = engrave::fs::remove(xml);
    ASSERT_TRUE(opened);
    auto &document = **opened;
    const auto baseline = render_bytes(document, engrave::AudioFormat::WAV, 0);
    ASSERT_GT(baseline.size(), 1u << 20);
    auto &audio = engrave::DocumentAccess::context(document).audio();
    auto *master = engrave::DocumentAccess::master_score(document);
    const auto path = temp_output("engrave-cancel-phases", ".wav");

    // 1. Every internal pipeline phase polls on the owner thread, cleans up output, and recovers.
    for (const Phase target : {Phase::PLAYBACK_MODEL, Phase::SEQUENCER, Phase::EVENT_RELEASE, Phase::SYNTHESIS, Phase::ENCODING}) {
        SCOPED_TRACE(static_cast<int>(target));
        bool observed = false;
        auto request = request_for(path);
        request.cancelled = [&] {
            EXPECT_EQ(loia::this_thread::id(), owner);
            if (muse::audio::OfflineCancellation::phase == target) observed = true;
            return observed;
        };
        const auto result = music::export_score_audio(audio, master, request);
        EXPECT_TRUE(observed);
        EXPECT_EQ(result.failure, music::AudioRenderResult::Failure::CANCELLED);
        EXPECT_FALSE(engrave::fs::exists(path));
    }

    // 2. Owner-thread write granularity: second device write after cancel is rejected immediately.
    if (!loia::env::has("ENGRAVE_AUDIO_THREADS")) {
        const AutomaticAudioThreads restore{document};
        set_audio_threads(document, 1);
        for (const bool final_flush : {false, true}) {
            bool cancelled = false;
            int encoded = 0, writes = 0;
            auto request = request_for(path);
            request.cancelled = [&] { return cancelled; };
            request.encoder_factory = [&](const muse::audio::SoundTrackFormat &f, muse::io::IODevice &d) {
                return loia::make_box<CancellingEncoder>(f, d, cancelled, final_flush, encoded, writes);
            };
            const auto result = music::export_score_audio(audio, master, request);
            EXPECT_EQ(result.failure, music::AudioRenderResult::Failure::CANCELLED);
            EXPECT_FALSE(engrave::fs::exists(path));
            EXPECT_EQ(writes, 1);
            if (final_flush)
                EXPECT_GT(encoded, 2);
            else
                EXPECT_EQ(encoded, 2);
        }
    }

    // 3. Public API: pre-publication cancel, mid-publication cancel, callback throw, and cache cleanup.
    const auto &state = *engrave::DocumentAccess::impl(document).engine;
    const auto check_cache_removed = [&] {
        const auto intermediate =
            engrave::fs::join(state.cache_dir, loia::format("engrave-audio-{}-{}.wav", loia::env::current_pid(), state.audio_render_index));
        EXPECT_FALSE(engrave::fs::exists(intermediate));
    };
    {
        engrave::AudioOptions options;
        int polls = 0, sinks = 0;
        const auto stop_setup = [&] { return ++polls == 100; };
        options.cancelled = engrave::FnRef<bool()>(stop_setup);
        const auto res = document.render_audio(options, [&](auto) { ++sinks; });
        ASSERT_FALSE(res);
        EXPECT_EQ(res.error().code, engrave::ErrorCode::CANCELLED);
        EXPECT_EQ(sinks, 0);
        check_cache_removed();
    }
    {
        engrave::AudioOptions options;
        bool cancel = false;
        int sinks = 0;
        const auto poll_pub = [&] {
            EXPECT_EQ(loia::this_thread::id(), owner);
            return cancel;
        };
        options.cancelled = engrave::FnRef<bool()>(poll_pub);
        const auto res = document.render_audio(options, [&](auto) {
            ++sinks;
            cancel = true;
        });
        ASSERT_FALSE(res);
        EXPECT_EQ(res.error().code, engrave::ErrorCode::CANCELLED);
        EXPECT_EQ(sinks, 1);
        check_cache_removed();
    }
    {
        engrave::AudioOptions options;
        int polls = 0;
        const auto throw_setup = [&]() -> bool {
            if (++polls == 100) throw std::runtime_error("cancel callback");
            return false;
        };
        options.cancelled = engrave::FnRef<bool()>(throw_setup);
        EXPECT_THROW(loia::ignore = document.render_audio(options, [](auto) {}), std::runtime_error);
        check_cache_removed();
    }
    EXPECT_TRUE(render_bytes(document, engrave::AudioFormat::WAV, 0) == baseline);
}

TEST(AudioInternal, ParallelAndAsyncEncodeCancellationDrainsAndReusesWorkers) {
    if (loia::env::has("ENGRAVE_AUDIO_THREADS")) GTEST_SKIP() << "ENGRAVE_AUDIO_THREADS overrides the thread counts under test";
    using Phase = muse::audio::OfflineCancellation::Phase;
    const auto owner = loia::this_thread::id();
    const auto xml = write_parallel_score("engrave-async-cancel", 2, 1, 4);
    auto opened = music::test::g_engine->open(xml);
    loia::ignore = engrave::fs::remove(xml);
    ASSERT_TRUE(opened);
    auto &document = **opened;
    const AutomaticAudioThreads restore{document};
    set_audio_threads(document, 4);
    const auto baseline = render_bytes(document, engrave::AudioFormat::WAV, 0);
    ASSERT_FALSE(baseline.empty());
    auto &audio = engrave::DocumentAccess::context(document).audio();
    auto *master = engrave::DocumentAccess::master_score(document);
    const auto workers = music::engine_audio_worker_threads(audio);
    ASSERT_GE(workers, 4u);
    const auto path = temp_output("engrave-async-cancel", ".wav");
    // 0/1: waiting on a held encoder (cancel / throw); 2/3: prefetched synthesis after >=3 encoded blocks (cancel / throw).
    for (int scenario = 0; scenario < 4; ++scenario) {
        SCOPED_TRACE(scenario);
        const bool hold = scenario < 2;
        const bool throws = (scenario & 1) != 0;
        EncoderRecord record;
        record.hold_encode = hold;

        struct ReleaseOnExit {
            EncoderRecord &r;

            ~ReleaseOnExit() { r.release(); }
        } release_guard{record};

        auto request = request_for(path);
        request.encoder_factory = [&record](const muse::audio::SoundTrackFormat &f, muse::io::IODevice &d) {
            return loia::make_box<RecordingEncoder>(f, d, record);
        };
        int phase_polls = 0;
        bool fired = false;
        request.cancelled = [&]() -> bool {
            EXPECT_EQ(loia::this_thread::id(), owner);
            const auto phase = muse::audio::OfflineCancellation::phase;
            const bool armed = hold ? phase == Phase::ENCODING : phase == Phase::SYNTHESIS && record.blocks.load() >= 3;
            if (fired || !armed || ++phase_polls < 3) return fired;
            fired = true;
            record.release();
            if (throws) throw std::runtime_error("async cancellation callback");
            return true;
        };
        if (throws)
            EXPECT_THROW(music::export_score_audio(audio, master, request), std::runtime_error);
        else
            EXPECT_EQ(music::export_score_audio(audio, master, request).failure, music::AudioRenderResult::Failure::CANCELLED);
        EXPECT_TRUE(fired);
        EXPECT_FALSE(engrave::fs::exists(path));
        ASSERT_EQ(record.threads.size(), 1u);
        EXPECT_NE(*record.threads.begin(), owner);
        EXPECT_EQ(record.ended, 0) << "a cancelled stream was ended";
        EXPECT_EQ(music::engine_audio_worker_threads(audio), workers);
        EXPECT_TRUE(render_bytes(document, engrave::AudioFormat::WAV, 0) == baseline);
    }
}

namespace {

loia::Vec<char> render_chars(engrave::Document &document, const engrave::AudioOptions &options) {
    loia::Vec<char> bytes;
    const auto result = document.render_audio(options, [&](loia::Span<const loia::u8> chunk) {
        bytes.append_range(loia::Span<const char>(reinterpret_cast<const char *>(chunk.data()), chunk.size()));
    });
    EXPECT_TRUE(result) << (result ? "" : result.error().message.c_str());
    return bytes;
}

struct Signal {
    mutable loia::Mutex<bool> ready{false};
    loia::CondVar cv;

    void set() {
        *ready.lock() = true;
        cv.notify_all();
    }

    bool is_set() const { return *ready.lock(); }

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

TEST(AudioInternal, PreparedAudioRunOnAnotherThreadMatchesRenderAudio) {
    const auto xml = write_parallel_score("engrave-prepared-thread", 1, 1, 1);
    auto opened = music::test::g_engine->open(xml);
    loia::ignore = engrave::fs::remove(xml);
    ASSERT_TRUE(opened);
    auto &document = **opened;
    for (const auto format :
         {engrave::AudioFormat::WAV, engrave::AudioFormat::FLAC, engrave::AudioFormat::OPUS, engrave::AudioFormat::MP3}) {
        const auto fmt_sv = engrave::to_string(format);
        SCOPED_TRACE(std::string_view(fmt_sv.data(), fmt_sv.size()));
        engrave::AudioOptions options;
        options.format = format;
        const auto baseline = render_chars(document, options);
        ASSERT_FALSE(baseline.empty());
        const RemoveFile output{temp_output("engrave-prepared-thread", extension_of(format))};
        auto prepared = document.prepare_audio(options);
        ASSERT_TRUE(prepared) << prepared.error().message.c_str();
        EXPECT_EQ(prepared->source_revision(), document.revision());
        RunResult result;
        loia::Thread([&] { result = prepared->run(output.path); }).join();
        ASSERT_TRUE(result && *result) << run_error(result).c_str();
        const auto written = read_file(output.path);
        EXPECT_TRUE(written == baseline);
        EXPECT_EQ((*result)->bytes, written.size());
        EXPECT_GT((*result)->frames, 0u);
        EXPECT_GT((*result)->seconds, 3.0);
    }
}

// The owner queries, edits, draws, opens another score and finally destroys the
// document the render came from: first while the run thread synthesizes, then while
// that thread is held at a poll mid-render (the encoder thread keeps draining).
TEST(AudioInternal, PreparedAudioOutlivesEditsAndItsDocument) {
    loia::Optional<loia::Box<engrave::Document>> opened;
    {
        auto result = music::test::g_engine->open(music::test::corpus_file("repeat70.mscx"));
        ASSERT_TRUE(result);
        opened = loia::move(*result);
    }
    const auto baseline = render_chars(**opened, {});
    ASSERT_GT(baseline.size(), 1u << 20);
    const RemoveFile output{temp_output("engrave-prepared-edit", ".wav")};
    auto prepared = (*opened)->prepare_audio({});
    ASSERT_TRUE(prepared);
    const loia::u64 revision = (*opened)->revision();
    EXPECT_EQ(prepared->source_revision(), revision);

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
        ASSERT_TRUE(started.wait());
        const auto notes = (*opened)->query(engrave::Query{.types = loia::Vec<loia::String>::of(loia::String("Note")), .limit = 1});
        ASSERT_TRUE(notes);
        ASSERT_FALSE(notes->elements.empty());
        const auto edited = (*opened)->edit(engrave::Batch{
            .ops = loia::Vec<engrave::Op>::of(engrave::Op{engrave::SetPitch{notes->elements.front().id, 85, loia::nullopt}})});
        ASSERT_TRUE(edited) << edited.error().message.c_str();
        EXPECT_GT((*opened)->revision(), revision);
        EXPECT_FALSE(done.load()) << "the render finished before the owner's edits";
        ASSERT_TRUE(paused.wait());
        engrave::RenderOptions png;
        png.format = engrave::RenderFormat::PNG;
        png.last_page = 0;
        EXPECT_TRUE((*opened)->render(png));
        auto other = music::test::g_engine->open(music::test::corpus_file("ghost_note.mscx"));
        EXPECT_TRUE(other);
    };
    owner_work();
    opened.reset();
    resume.set();
    runner.join();

    ASSERT_TRUE(result && *result) << run_error(result).c_str();
    EXPECT_EQ(source_revision, revision);
    EXPECT_EQ(foreign_polls.load(), 0);
    EXPECT_TRUE(read_file(output.path) == baseline);
    auto reopened = music::test::g_engine->open(music::test::corpus_file("repeat70.mscx"));
    ASSERT_TRUE(reopened);
    EXPECT_TRUE(render_chars(**reopened, {}) == baseline);
}

TEST(AudioInternal, SetSoundFontsDuringBackgroundRun) {
    using namespace music::test;
    auto opened = g_engine->open(corpus_file("repeat70.mscx"));
    ASSERT_TRUE(opened);
    auto &document = **opened;
    const auto baseline = render_chars(document, {});
    ASSERT_FALSE(baseline.empty());
    const auto replacement = loia::Vec<loia::String>::of(g_soundfonts.size() >= 2 ? g_soundfonts[1] : g_soundfonts[0]);
    const RemoveFile output{temp_output("engrave-prepared-fonts", ".wav")};
    {
        auto prepared = document.prepare_audio({});
        ASSERT_TRUE(prepared);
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
            ASSERT_TRUE(started.wait());
            // Each call freezes and fully parses its SoundFonts (fresh FluidSynth settings,
            // loader and font): first while the render synthesizes from the cached fonts,
            // then while it is held mid-render and during background teardown.
            int rounds = 0;
            while ((!paused.is_set() && !done.load(loia::MemoryOrder::Acquire)) || rounds < 2) {
                EXPECT_TRUE(g_engine->set_soundfonts(replacement));
                EXPECT_TRUE(g_engine->set_soundfonts(g_soundfonts));
                ++rounds;
            }
            EXPECT_TRUE(g_engine->set_soundfonts(replacement));
            EXPECT_FALSE(done.load()) << "the render ended before its 40th poll";
            const auto refused = document.prepare_audio({});
            ASSERT_FALSE(refused);
            EXPECT_EQ(refused.error().code, engrave::ErrorCode::RESOURCE_LIMIT);
            resume.set();
            while (!done.load(loia::MemoryOrder::Acquire)) EXPECT_TRUE(g_engine->set_soundfonts(replacement));
        };
        owner_work();
        runner.join();
        ASSERT_TRUE(result && *result) << run_error(result).c_str();
        EXPECT_TRUE(read_file(output.path) == baseline);
    }
    {
        // The next render refreshes the engine's fonts to the new selection.
        auto next = document.prepare_audio({});
        ASSERT_TRUE(next) << next.error().message.c_str();
        ASSERT_TRUE(next->run(output.path));
        if (g_soundfonts.size() >= 2) EXPECT_FALSE(read_file(output.path) == baseline);
    }
    ASSERT_TRUE(g_engine->set_soundfonts(g_soundfonts));
    EXPECT_TRUE(render_chars(document, {}) == baseline);
}

TEST(AudioInternal, PreparedAudioHoldsTheEngineUntilDestroyed) {
    auto opened = music::test::g_engine->open(music::test::corpus_file("ghost_note.mscx"));
    ASSERT_TRUE(opened);
    auto &document = **opened;
    const auto baseline = render_chars(document, {});
    ASSERT_FALSE(baseline.empty());
    auto &audio = engrave::DocumentAccess::context(document).audio();
    const auto &engine = *engrave::DocumentAccess::impl(document).engine;
    const RemoveFile output{temp_output("engrave-prepared-lane", ".wav")};
    {
        auto first = document.prepare_audio({});
        ASSERT_TRUE(first);
        EXPECT_TRUE(music::engine_audio_render_active(audio));
        const auto second = document.prepare_audio({});
        ASSERT_FALSE(second);
        EXPECT_EQ(second.error().code, engrave::ErrorCode::RESOURCE_LIMIT);
        const auto rendered = document.render_audio({}, [](auto) { ADD_FAILURE() << "a refused render reached the sink"; });
        ASSERT_FALSE(rendered);
        EXPECT_EQ(rendered.error().code, engrave::ErrorCode::RESOURCE_LIMIT);
        // The driver refuses a second render and a setup change by itself.
        const auto driver = music::prepare_score_audio(audio, engrave::DocumentAccess::master_score(document), {});
        ASSERT_FALSE(driver);
        EXPECT_EQ(driver.error().failure, music::AudioRenderResult::Failure::RESOURCE_LIMIT);
        music::EngineAudioSetup setup;
        setup.sample_rate = engine.audio_sample_rate;
        setup.audio_threads = engine.audio_threads;
        setup.soundfonts = engine.soundfonts;
        loia::String error;
        EXPECT_FALSE(music::initialize_engine_audio(audio, setup, &error));
        EXPECT_TRUE(error.contains("active")) << error.c_str();

        engrave::PreparedAudio moved = loia::move(*first);
        const auto from_moved = first->run(output.path);
        ASSERT_FALSE(from_moved);
        EXPECT_EQ(from_moved.error().code, engrave::ErrorCode::INVALID_ARGUMENT);
        EXPECT_FALSE(engrave::fs::exists(output.path));
        const auto no_path = moved.run({});
        ASSERT_FALSE(no_path);
        EXPECT_EQ(no_path.error().code, engrave::ErrorCode::INVALID_ARGUMENT);
        EXPECT_TRUE(music::engine_audio_render_active(audio));
    }
    // Destroying a render that never ran frees the engine.
    EXPECT_FALSE(music::engine_audio_render_active(audio));
    {
        auto prepared = document.prepare_audio({});
        ASSERT_TRUE(prepared);
        ASSERT_TRUE(prepared->run(output.path));
        EXPECT_TRUE(read_file(output.path) == baseline);
        const auto again = prepared->run(output.path);
        ASSERT_FALSE(again);
        EXPECT_EQ(again.error().code, engrave::ErrorCode::INVALID_ARGUMENT);
        EXPECT_TRUE(read_file(output.path) == baseline);
        const auto refused = document.prepare_audio({});
        ASSERT_FALSE(refused);
        EXPECT_EQ(refused.error().code, engrave::ErrorCode::RESOURCE_LIMIT);
    }
    {
        // A missing parent directory is an I/O failure, and the render is spent.
        auto prepared = document.prepare_audio({});
        ASSERT_TRUE(prepared);
        const auto missing = prepared->run(engrave::fs::join(temp_output("engrave-missing-dir", ""), "out.wav"));
        ASSERT_FALSE(missing);
        EXPECT_EQ(missing.error().code, engrave::ErrorCode::IO);
        const auto spent = prepared->run(output.path);
        ASSERT_FALSE(spent);
        EXPECT_EQ(spent.error().code, engrave::ErrorCode::INVALID_ARGUMENT);
    }
    EXPECT_FALSE(music::engine_audio_render_active(audio));
    EXPECT_TRUE(render_chars(document, {}) == baseline);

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
            const auto phase = muse::audio::OfflineCancellation::phase;
            if (phase == muse::audio::OfflineCancellation::Phase::PLAYBACK_MODEL ||
                phase == muse::audio::OfflineCancellation::Phase::SEQUENCER ||
                phase == muse::audio::OfflineCancellation::Phase::EVENT_RELEASE) {
                saw_setup_phase = true;
            } else if (phase == muse::audio::OfflineCancellation::Phase::SYNTHESIS ||
                       phase == muse::audio::OfflineCancellation::Phase::ENCODING) {
                saw_run_phase = true;
            }
            return false;
        };
        stateful.cancelled = engrave::FnRef<bool()>(count_phases);
        ASSERT_TRUE(document.render_audio(stateful, [](auto) {}));
        ASSERT_TRUE(saw_setup_phase);
        ASSERT_TRUE(saw_run_phase);
        ASSERT_GT(seen_counts.size(), 2u);
        for (loia::usize i = 0; i < seen_counts.size(); ++i) {
            EXPECT_EQ(seen_counts[i], static_cast<int>(i + 1)) << "counter reset at poll " << i;
        }

        // Re-entering render_audio from the synchronous ByteSink must succeed because the lane is already released.
        bool nested_ran = false;
        const auto outer = document.render_audio({}, [&](loia::Span<const loia::u8>) {
            if (nested_ran) return;
            nested_ran = true;
            loia::usize nested_bytes = 0;
            const auto inner = document.render_audio({}, [&](loia::Span<const loia::u8> chunk) { nested_bytes += chunk.size(); });
            EXPECT_TRUE(inner) << (inner ? "" : inner.error().message.c_str());
            EXPECT_EQ(nested_bytes, baseline.size());
        });
        ASSERT_TRUE(outer) << outer.error().message.c_str();
        EXPECT_TRUE(nested_ran);
    }
}

TEST(AudioInternal, BackgroundRunCancellationStaysOnTheRunThread) {
    auto opened = music::test::g_engine->open(music::test::corpus_file("repeat70.mscx"));
    ASSERT_TRUE(opened);
    auto &document = **opened;
    const auto baseline = render_chars(document, {});
    ASSERT_FALSE(baseline.empty());
    const RemoveFile output{temp_output("engrave-prepared-cancel", ".wav")};
    for (const bool throws : {false, true}) {
        SCOPED_TRACE(throws ? "throwing callback" : "cancelling callback");
        auto prepared = document.prepare_audio({});
        ASSERT_TRUE(prepared);
        loia::Atomic<int> foreign_polls{0};
        RunResult result;
        bool threw = false;
        loia::Thread([&] {
            const auto self = loia::this_thread::id();
            int polls = 0;
            const auto cancelled = [&]() -> bool {
                if (loia::this_thread::id() != self) ++foreign_polls;
                if (++polls < 30) return false;
                if (throws) throw std::runtime_error("run cancellation callback");
                return true;
            };
            try {
                result = prepared->run(output.path, cancelled);
            } catch (const std::runtime_error &) {
                threw = true;
            }
        }).join();
        EXPECT_EQ(foreign_polls.load(), 0);
        EXPECT_EQ(threw, throws);
        if (!throws) {
            ASSERT_TRUE(result);
            ASSERT_FALSE(*result);
            EXPECT_EQ((*result).error().code, engrave::ErrorCode::CANCELLED);
        }
        EXPECT_FALSE(engrave::fs::exists(output.path));
    }
    EXPECT_TRUE(render_chars(document, {}) == baseline);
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
    <note><pitch><step>E</step><octave>4</octave></pitch><duration>1</duration><type>quarter</type></note>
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
        if (std::memcmp(bytes.data() + offset, "data", 4) == 0) {
            return loia::Pair<loia::usize, loia::usize>{offset + 8, size};
        }
        offset += 8 + size + (size & 1u);
    }
    return loia::nullopt;
}

} // namespace

TEST(AudioInternal, SkipsSynthInstantiationForMutedExcludedAndNoteFreeTracks) {
    engrave::OpenOptions open_options;
    open_options.format = engrave::Format::MUSIC_XML;
    auto opened = music::test::g_engine->open(
        loia::as_bytes(loia::Span<const char>(k_multi_part_with_chords_and_rest.data(), k_multi_part_with_chords_and_rest.size())),
        open_options);
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &audio = engrave::DocumentAccess::context(document).audio();
    // Ensure audio services and SoundFonts are initialized for direct prepare_score_audio calls.
    if (!music::engine_audio_initialized(audio)) {
        ASSERT_TRUE(document.render_audio({}, [](loia::Span<const loia::u8>) {}));
    }

    auto *master = engrave::DocumentAccess::master_score(document);
    ASSERT_TRUE(music::generate_score_excerpts(master).has_value());
    const auto tracks = music::engine_audio_tracks(master);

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
    ASSERT_GE(chord_tracks, 1u) << "fixture must exercise ChordSymbols track skipping";
    ASSERT_TRUE(part1_idx && part2_idx && part3_idx && part4_idx);

    // Default mix: 3 playable parts instantiate synths; Metronome, ChordSymbols, and rest-only Part 4 are skipped.
    {
        music::AudioRenderRequest request;
        request.tracks.resize(tracks.size());
        auto prepared = music::prepare_score_audio(audio, master, request);
        ASSERT_TRUE(prepared) << prepared.error().error.c_str();
        EXPECT_EQ(prepared->synth_track_count(), 3u);
#ifdef ENGRAVE_PLAYBACK_HARNESS
        EXPECT_EQ(muse::audio::synth::FluidTrack::live_instances(), 3);
#endif
    }
#ifdef ENGRAVE_PLAYBACK_HARNESS
    EXPECT_EQ(muse::audio::synth::FluidTrack::live_instances(), 0);
#endif

    // Explicitly muting Part 2 leaves 2 active synths.
    {
        music::AudioRenderRequest request;
        request.tracks.resize(tracks.size());
        request.tracks[*part2_idx].muted = true;
        auto prepared = music::prepare_score_audio(audio, master, request);
        ASSERT_TRUE(prepared) << prepared.error().error.c_str();
        EXPECT_EQ(prepared->synth_track_count(), 2u);
    }

    const auto render_prepared = [&](const music::AudioRenderRequest &request, loia::usize expected_synths,
                                     loia::Vec<loia::u64> *midi_frames = nullptr) {
        const RemoveFile out{temp_output("engrave-skip-synth", ".wav")};
        if (midi_frames) {
            music::set_engine_audio_midi_event_hook(
                audio, [midi_frames](const muse::midi::Event &, loia::u64 frame) { midi_frames->push_back(frame); });
        }
        auto prepared = music::prepare_score_audio(audio, master, request);
        EXPECT_TRUE(prepared) << (prepared ? "" : prepared.error().error.c_str());
        loia::Vec<char> bytes;
        if (prepared) {
            EXPECT_EQ(prepared->synth_track_count(), expected_synths);
            const auto run = music::run_prepared_audio(*prepared, out.path, {});
            EXPECT_TRUE(run.ok) << run.error.c_str();
            if (run.ok) bytes = read_file(out.path);
        }
        if (midi_frames) music::set_engine_audio_midi_event_hook(audio, {});
        return bytes;
    };

    // Soloing Part 1, muting Parts 2+3, and rendering Excerpt 0 (Part 1) must each instantiate 1 synth
    // and produce byte-identical WAV output.
    music::AudioRenderRequest solo_p1;
    solo_p1.tracks.resize(tracks.size());
    solo_p1.tracks[*part1_idx].solo = true;

    music::AudioRenderRequest mute_p2_p3;
    mute_p2_p3.tracks.resize(tracks.size());
    mute_p2_p3.tracks[*part2_idx].muted = true;
    mute_p2_p3.tracks[*part3_idx].muted = true;

    music::AudioRenderRequest excerpt_p1;
    excerpt_p1.excerpt_id = 0;

    const auto wav_solo = render_prepared(solo_p1, 1u);
    const auto wav_muted = render_prepared(mute_p2_p3, 1u);
    const auto wav_excerpt = render_prepared(excerpt_p1, 1u);
    ASSERT_FALSE(wav_solo.empty());
    EXPECT_TRUE(wav_solo == wav_muted);
    EXPECT_TRUE(wav_solo == wav_excerpt);

    // Note-free Part 4 unmuted vs explicitly muted produces byte-identical WAV and MIDI observer streams.
    music::AudioRenderRequest p4_unmuted;
    p4_unmuted.tracks.resize(tracks.size());
    music::AudioRenderRequest p4_muted;
    p4_muted.tracks.resize(tracks.size());
    p4_muted.tracks[*part4_idx].muted = true;

    loia::Vec<loia::u64> midi_unmuted, midi_muted;
    const auto wav_p4_unmuted = render_prepared(p4_unmuted, 3u, &midi_unmuted);
    const auto wav_p4_muted = render_prepared(p4_muted, 3u, &midi_muted);
    ASSERT_FALSE(wav_p4_unmuted.empty());
    ASSERT_FALSE(midi_unmuted.empty());
    EXPECT_TRUE(wav_p4_unmuted == wav_p4_muted);
    EXPECT_EQ(midi_unmuted, midi_muted);

    // Invalid SoundFont index on a muted track must still be rejected before skipping.
    {
        music::AudioRenderRequest invalid_font;
        invalid_font.tracks.resize(tracks.size());
        invalid_font.tracks[*part2_idx].muted = true;
        invalid_font.tracks[*part2_idx].soundfont = 99;
        auto prepared = music::prepare_score_audio(audio, master, invalid_font);
        ASSERT_FALSE(prepared);
        EXPECT_EQ(prepared.error().failure, music::AudioRenderResult::Failure::ENGINE_FAILURE);
    }
}

TEST(AudioInternal, AllMutedAndRestOnlyScoresEmitExactSilentAudioWithZeroSynths) {
    engrave::OpenOptions open_options;
    open_options.format = engrave::Format::MUSIC_XML;
    auto opened = music::test::g_engine->open(
        loia::as_bytes(loia::Span<const char>(k_multi_part_with_chords_and_rest.data(), k_multi_part_with_chords_and_rest.size())),
        open_options);
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;

    // Baseline unmuted render gives the authoritative duration and frame count.
    const auto unmuted_result = document.render_audio({}, [](loia::Span<const loia::u8>) {});
    ASSERT_TRUE(unmuted_result) << unmuted_result.error().message.c_str();
    ASSERT_GT(unmuted_result->frames, 0u);

    auto &audio = engrave::DocumentAccess::context(document).audio();
    auto *master = engrave::DocumentAccess::master_score(document);
    const auto tracks = music::engine_audio_tracks(master);

    // Exercise both serial (1 thread) and async-encode (4 threads) paths when zero synths are instantiated.
    const AutomaticAudioThreads restore{document};
    for (const int thread_count : {1, 4}) {
        if (loia::env::has("ENGRAVE_AUDIO_THREADS") && thread_count == 1) continue;
        SCOPED_TRACE(thread_count);
        set_audio_threads(document, thread_count);

        music::AudioRenderRequest all_muted;
        all_muted.tracks.resize(tracks.size());
        for (auto &t : all_muted.tracks) t.muted = true;

        const RemoveFile out{temp_output("engrave-all-muted", ".wav")};
        auto prepared = music::prepare_score_audio(audio, master, all_muted);
        ASSERT_TRUE(prepared) << prepared.error().error.c_str();
        EXPECT_EQ(prepared->synth_track_count(), 0u);
#ifdef ENGRAVE_PLAYBACK_HARNESS
        EXPECT_EQ(muse::audio::synth::FluidTrack::live_instances(), 0);
#endif
        const auto run = music::run_prepared_audio(*prepared, out.path, {});
        ASSERT_TRUE(run.ok) << run.error.c_str();
        EXPECT_EQ(run.frames, unmuted_result->frames);
        EXPECT_DOUBLE_EQ(run.duration_secs, unmuted_result->seconds);

        const auto bytes = read_file(out.path);
        const auto data = find_wav_data_chunk(bytes);
        ASSERT_TRUE(data);
        EXPECT_EQ(data->second, run.frames * 2u * sizeof(float));
        EXPECT_TRUE(std::all_of(bytes.begin() + static_cast<std::ptrdiff_t>(data->first),
                                bytes.begin() + static_cast<std::ptrdiff_t>(data->first + data->second), [](char b) { return b == 0; }));
    }

    // All-muted renders through the public API must succeed across every codec with matching frame count.
    for (const auto format :
         {engrave::AudioFormat::WAV, engrave::AudioFormat::FLAC, engrave::AudioFormat::OPUS, engrave::AudioFormat::MP3}) {
        const auto fmt_sv = engrave::to_string(format);
        SCOPED_TRACE(std::string_view(fmt_sv.data(), fmt_sv.size()));
        engrave::AudioOptions options;
        options.format = format;
        for (loia::usize i = 0; i < tracks.size(); ++i) {
            options.tracks.push_back(engrave::AudioTrackOptions{.track = static_cast<loia::i32>(i), .mute = true});
        }
        loia::usize delivered = 0;
        const auto result = document.render_audio(options, [&](loia::Span<const loia::u8> chunk) { delivered += chunk.size(); });
        ASSERT_TRUE(result) << result.error().message.c_str();
        EXPECT_EQ(result->frames, unmuted_result->frames);
        EXPECT_GT(delivered, 0u);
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
        music::test::g_engine->open(loia::as_bytes(loia::Span<const char>(rest_only.data(), rest_only.size())), open_options);
    ASSERT_TRUE(opened_rest) << opened_rest.error().message.c_str();
    auto &rest_doc = **opened_rest;
    auto *rest_master = engrave::DocumentAccess::master_score(rest_doc);
    auto prepared_rest = music::prepare_score_audio(audio, rest_master, {});
    ASSERT_TRUE(prepared_rest) << prepared_rest.error().error.c_str();
    EXPECT_EQ(prepared_rest->synth_track_count(), 0u);
    const RemoveFile rest_out{temp_output("engrave-rest-only", ".wav")};
    const auto rest_run = music::run_prepared_audio(*prepared_rest, rest_out.path, {});
    ASSERT_TRUE(rest_run.ok) << rest_run.error.c_str();
    EXPECT_EQ(rest_run.frames, unmuted_result->frames);
    const auto rest_bytes = read_file(rest_out.path);
    const auto rest_data = find_wav_data_chunk(rest_bytes);
    ASSERT_TRUE(rest_data);
    EXPECT_EQ(rest_data->second, rest_run.frames * 2u * sizeof(float));
    EXPECT_TRUE(std::all_of(rest_bytes.begin() + static_cast<std::ptrdiff_t>(rest_data->first),
                            rest_bytes.begin() + static_cast<std::ptrdiff_t>(rest_data->first + rest_data->second),
                            [](char b) { return b == 0; }));
}

static_assert(!std::is_default_constructible_v<engrave::ByteSink>);
static_assert(!std::is_constructible_v<engrave::ByteSink, std::nullptr_t>);
