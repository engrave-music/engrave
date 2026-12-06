// The render half of the output API: page_count(), render(), and score_positions().
//
//   engrave_output_test --assets=<resources> --corpus=<file or dir>... --soundfont=<file>... [--native-fonts=<dir>]
//
// The audio tests are in audio_test.cpp and audio_internal_test.cpp; the Engine is shared.

#include <algorithm>
#include <stdexcept>
#include <string>
#include <string_view>

#include <gtest/gtest.h>
#include <loia/box.h>
#include <loia/env.h>
#include <loia/io.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/thread.h>
#include <loia/traits.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "engrave/src/api/state.h"
#include "engrave/src/score/json.h"
#include "engrave/src/score/score_positions.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "output_fixture.h"
#include <engrave/engrave.h>

#ifdef _WIN32
#include <process.h>
#else
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace music::test {

loia::Optional<loia::Box<engrave::Engine>> g_engine_storage;
engrave::Engine *g_engine = nullptr;

void set_engine(loia::Optional<loia::Box<engrave::Engine>> replacement) {
    g_engine = nullptr;
    g_engine_storage.reset();
    g_engine_storage = loia::move(replacement);
    if (g_engine_storage) g_engine = g_engine_storage->get();
}

loia::Vec<loia::String> g_corpus;
loia::Vec<loia::String> g_soundfonts;
loia::Vec<loia::String> g_retained_for_cleanup;
loia::String g_assets;
loia::String g_self;
// The fonts directory of the Pixi environment providing Ubuntu test fonts (--native-fonts=);
// by default the engine checkout's own environment.
loia::String g_native_fonts = engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, ".pixi/envs/default/fonts");

loia::String corpus_file(loia::StrView name) {
    for (const auto &path : g_corpus) {
        if (engrave::fs::filename(path) == name) return path;
    }
    return {};
}

loia::String probe_binary() {
    const loia::StrView directory = engrave::fs::parent_path(g_self);
    loia::String candidate = engrave::fs::join(directory, "engrave_output_probe");
#ifdef _WIN32
    candidate += ".exe";
#endif
    return candidate;
}

int run_probe(const loia::Vec<loia::String> &arguments) {
    loia::Vec<loia::String> command;
    command.push_back(probe_binary());
    command.append_range(arguments.as_span());
#ifdef _WIN32
    loia::Vec<engrave::fs::WideString> wide;
    wide.reserve(command.size());
    for (const loia::String &argument : command) wide.push_back(engrave::fs::to_wide(argument).value());
    loia::Vec<const wchar_t *> pointers;
    for (const engrave::fs::WideString &argument : wide) pointers.push_back(argument.c_str());
    pointers.push_back(nullptr);
    return _wspawnv(_P_WAIT, wide.front().c_str(), pointers.data());
#else
    loia::Vec<char *> pointers;
    for (loia::String &argument : command) pointers.push_back(argument.data());
    pointers.push_back(nullptr);
    pid_t pid = 0;
    if (posix_spawn(&pid, command.front().c_str(), nullptr, nullptr, pointers.data(), ::environ) != 0) return -1;
    int status = 0;
    if (waitpid(pid, &status, 0) < 0) return -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
}

namespace {

std::string as_text(const loia::Vec<loia::u8> &data) { return std::string(reinterpret_cast<const char *>(data.data()), data.size()); }

loia::Optional<loia::Box<engrave::Document>> open(loia::StrView name) {
    const loia::String path = corpus_file(name);
    if (path.empty()) return loia::nullopt;
    auto result = g_engine->open(path);
    if (!result) {
        loia::eprintln("cannot open {}: {}", path, result.error().message);
        return loia::nullopt;
    }
    return loia::move(*result);
}

void expect_code(const engrave::Result<engrave::RenderOutput> &result, engrave::ErrorCode code, loia::StrView what) {
    const std::string_view what_sv(what.data(), what.size());
    const loia::StrView code_sv = engrave::to_string(code);
    ASSERT_FALSE(result) << what_sv << ": expected " << std::string_view(code_sv.data(), code_sv.size()) << ", got a value";
    EXPECT_EQ(result.error().code, code) << what_sv << ": " << result.error().message.c_str();
}

} // namespace
} // namespace music::test

namespace {

using music::test::g_engine;
loia::Vec<loia::String> g_initial_soundfonts;

void collect(loia::StrView path) {
    if (engrave::fs::is_directory(path)) {
        auto entries = engrave::fs::list_directory(path);
        if (!entries) return;
        loia::Vec<loia::String> files;
        for (const auto &entry : *entries) files.push_back(entry.path);
        std::sort(files.begin(), files.end());
        for (const auto &file : files) collect(file);
        return;
    }
    if (engrave::fs::is_regular_file(path)) music::test::g_corpus.emplace_back(path);
}

TEST(Output, CapabilitiesListTheRenderAndAudioFormats) {
    const engrave::Capabilities capabilities = g_engine->capabilities();
    EXPECT_EQ(capabilities.render_formats,
              loia::Vec<engrave::RenderFormat>::of(engrave::RenderFormat::PDF, engrave::RenderFormat::PNG, engrave::RenderFormat::SVG));
    EXPECT_EQ(capabilities.audio_formats, loia::Vec<engrave::AudioFormat>::of(engrave::AudioFormat::WAV, engrave::AudioFormat::FLAC,
                                                                              engrave::AudioFormat::OPUS, engrave::AudioFormat::MP3));
    // Audio suites sharing this process's Engine call set_soundfonts(g_soundfonts),
    // which replaces startup paths with retained staging copies; check startup paths
    // recorded before RUN_ALL_TESTS() and active SoundFont count regardless of suite order.
    EXPECT_EQ(g_initial_soundfonts, music::test::g_soundfonts);
    EXPECT_EQ(capabilities.soundfonts.size(), music::test::g_soundfonts.size());
    EXPECT_EQ(capabilities.audio_sample_rate, 44100);
}

// The page range and the renderer's limits, on a two-page score and on a page
// that is too large at the top dpi.
TEST(Output, PageRangesAndLimits) {
    auto opened = music::test::open("slurs.mscz");
    ASSERT_TRUE(opened);
    engrave::Document &document = **opened;
    ASSERT_EQ(*document.page_count(), 2);

    engrave::RenderOptions all;
    all.format = engrave::RenderFormat::SVG;
    const auto everything = document.render(all);
    ASSERT_TRUE(everything);
    ASSERT_EQ(everything->pages.size(), 2u);

    all.first_page = 1;
    const auto second = document.render(all);
    ASSERT_TRUE(second);
    ASSERT_EQ(second->pages.size(), 1u);
    EXPECT_EQ(second->pages.front(), everything->pages.back()) << "the ranged render is not page 1";

    all.first_page = 0;
    all.last_page = 0;
    const auto first = document.render(all);
    ASSERT_TRUE(first);
    ASSERT_EQ(first->pages.size(), 1u);
    EXPECT_EQ(first->pages.front(), everything->pages.front());

    engrave::RenderOptions pdf;
    pdf.format = engrave::RenderFormat::PDF;
    const auto full = document.render(pdf);
    ASSERT_TRUE(full);
    pdf.first_page = 1;
    pdf.last_page = 1;
    const auto one = document.render(pdf);
    ASSERT_TRUE(one);
    EXPECT_EQ(music::test::as_text(one->document).substr(0, 5), "%PDF-");
    EXPECT_LT(one->document.size(), full->document.size()) << "a one-page PDF is not smaller than the two-page one";

    engrave::RenderOptions bad = all;
    bad.first_page = -1;
    music::test::expect_code(document.render(bad), engrave::ErrorCode::INVALID_ARGUMENT, "a negative first page");
    bad = all;
    bad.first_page = 1;
    bad.last_page = 0;
    music::test::expect_code(document.render(bad), engrave::ErrorCode::INVALID_ARGUMENT, "a reversed range");
    bad = all;
    bad.last_page = 5;
    music::test::expect_code(document.render(bad), engrave::ErrorCode::INVALID_ARGUMENT, "a range past the end");
    bad = all;
    bad.format = engrave::RenderFormat::PNG;
    bad.dpi = engrave::min_render_dpi - 1;
    music::test::expect_code(document.render(bad), engrave::ErrorCode::INVALID_ARGUMENT, "a dpi below the minimum");
    bad.dpi = engrave::max_render_dpi + 1;
    music::test::expect_code(document.render(bad), engrave::ErrorCode::INVALID_ARGUMENT, "a dpi above the maximum");
    bad = all;
    bad.dpi = 96;
    music::test::expect_code(document.render(bad), engrave::ErrorCode::INVALID_ARGUMENT, "a dpi on a format that takes none");

    // 8.27 x 11.69 inch at 1200 dpi is 139e6 pixels, over the renderer's 64e6.
    auto page = music::test::open("ghost_note.mscx");
    ASSERT_TRUE(page);
    engrave::RenderOptions huge;
    huge.format = engrave::RenderFormat::PNG;
    huge.dpi = engrave::max_render_dpi;
    music::test::expect_code((*page)->render(huge), engrave::ErrorCode::RESOURCE_LIMIT, "an oversized page");
}

TEST(Output, ScorePositionsPreserveRepeatsCollapseMmRestAndRejectNull) {
    const auto open_mxml = [](loia::StrView xml) {
        return g_engine->open(loia::as_bytes(loia::Span<const char>(xml.data(), xml.size())), {.format = engrave::Format::MUSIC_XML});
    };
    const auto check_on_page = [](const music::Json &data) {
        const auto &page_size = music::json_at(data, "pageSize");
        const double width = music::json_as<double>(music::json_at(page_size, "width"));
        const double height = music::json_as<double>(music::json_at(page_size, "height"));
        for (const auto &element : music::json_at(data, "elements").elements()) {
            const double x = music::json_as<double>(music::json_at(element, "x"));
            const double y = music::json_as<double>(music::json_at(element, "y"));
            EXPECT_GT(music::json_as<double>(music::json_at(element, "sx")), 0.0);
            EXPECT_GT(music::json_as<double>(music::json_at(element, "sy")), 0.0);
            EXPECT_GE(x, 0.0);
            EXPECT_LT(x, width);
            EXPECT_GE(y, 0.0);
            EXPECT_LT(y, height);
        }
    };

    // Repeat-expansion non-mutation across both initial settings and query modes.
    auto repeated = open_mxml(R"(<score-partwise version="4.0">
<part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list>
<part id="P1"><measure number="1"><attributes><divisions>1</divisions>
<time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef>
</attributes><barline location="left"><repeat direction="forward"/></barline>
<note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note>
<barline location="right"><repeat direction="backward"/></barline></measure></part>
</score-partwise>)");
    ASSERT_TRUE(repeated);
    ASSERT_TRUE((*repeated)->page_count());
    auto *score = engrave::DocumentAccess::master_score(**repeated);
    for (const bool expanded : {false, true}) {
        for (const bool segments : {false, true}) {
            score->set_expand_repeats(expanded);
            const auto data = music::score_positions(score, segments);
            EXPECT_EQ(score->expand_repeats(), expanded);
            EXPECT_EQ(music::json_at(data, "elements").size(), 1u);
            EXPECT_EQ(music::json_at(data, "events").size(), 2u);
        }
    }

    // MusicXML <multiple-rest> collapses 4 measures into one MMRest spanning 8000 ms.
    auto mmrest = open_mxml(R"(<score-partwise version="4.0">
<part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list>
<part id="P1">
<measure number="1"><attributes><divisions>1</divisions>
<time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef>
<measure-style><multiple-rest>4</multiple-rest></measure-style>
</attributes><note><rest/><duration>4</duration><voice>1</voice></note></measure>
<measure number="2"><note><rest/><duration>4</duration><voice>1</voice></note></measure>
<measure number="3"><note><rest/><duration>4</duration><voice>1</voice></note></measure>
<measure number="4"><note><rest/><duration>4</duration><voice>1</voice></note></measure>
<measure number="5"><note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note></measure>
</part></score-partwise>)");
    ASSERT_TRUE(mmrest);
    ASSERT_TRUE((*mmrest)->page_count());
    auto *mm_score = engrave::DocumentAccess::master_score(**mmrest);
    auto *mm_first = mm_score->first_measure_mm();
    ASSERT_TRUE(mm_first && mm_first->is_mm_rest() && mm_first->mm_rest_count() == 4);
    auto *mm_next = mm_first->next_measure_mm();
    ASSERT_TRUE(mm_next && !mm_next->is_mm_rest() && !mm_next->next_measure_mm());
    for (const bool segments : {false, true}) {
        const auto pos = music::score_positions(mm_score, segments);
        EXPECT_EQ(music::json_at(pos, "elements").size(), 2u);
        EXPECT_EQ(music::json_at(pos, "events").size(), 2u);
        EXPECT_EQ(music::json_as<int>(music::json_at(music::json_at(pos, "events")[0], "position")), 0);
        EXPECT_EQ(music::json_as<int>(music::json_at(music::json_at(pos, "events")[1], "position")), 8000);
        check_on_page(pos);
    }

    EXPECT_THROW(loia::ignore = music::score_positions(nullptr, false), std::invalid_argument);
}

// Sets the worker threads a render reads from EngineOptions::audio_threads, for one scope.
struct RenderThreads {
    RenderThreads(engrave::Document &document, std::int32_t threads)
        : engine(*engrave::DocumentAccess::impl(document).engine), saved(engine.audio_threads) {
        engine.audio_threads = threads;
    }

    ~RenderThreads() { engine.audio_threads = saved; }

    engrave::EngineState &engine;
    std::int32_t saved;
};

namespace {
// One part of dense sixteenths, long enough to fill several pages.
loia::Optional<loia::Box<engrave::Document>> open_multi_page_score() {
    std::string xml =
        R"(<?xml version="1.0"?><score-partwise version="4.0"><part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list><part id="P1">)";
    const std::string steps = "CDEFGAB";
    for (int m = 1; m <= 160; ++m) {
        xml += "<measure number=\"" + std::to_string(m) + "\">";
        if (m == 1)
            xml += "<attributes><divisions>4</divisions><time><beats>4</beats><beat-type>4</beat-type></time>"
                   "<clef><sign>G</sign><line>2</line></clef></attributes>";
        for (int s = 0; s < 16; ++s)
            xml += std::string("<note><pitch><step>") + steps[(m + s) % 7] + "</step><octave>" + std::to_string(4 + (s / 7) % 2) +
                   "</octave></pitch><duration>1</duration><type>16th</type></note>";
        xml += "</measure>";
    }
    xml += "</part></score-partwise>";
    auto opened = g_engine->open(loia::as_bytes(loia::Span<const char>(xml.data(), xml.size())), {.format = engrave::Format::MUSIC_XML});
    return opened ? loia::Optional<loia::Box<engrave::Document>>(loia::move(*opened)) : loia::nullopt;
}
} // namespace

// Pages drawn on the caller and deflated on worker threads equal the serial render, and only
// the caller polls.
TEST(Output, ParallelPngEncodeMatchesSerialPages) {
    if (loia::env::has("ENGRAVE_AUDIO_THREADS")) GTEST_SKIP() << "ENGRAVE_AUDIO_THREADS overrides the thread counts under test";
    auto opened = open_multi_page_score();
    ASSERT_TRUE(opened);
    engrave::Document &document = **opened;
    const loia::i32 pages = *document.page_count();
    ASSERT_GE(pages, 4);
    const auto owner = loia::this_thread::id();
    int polls = 0;
    const auto check_owner_and_count = [&] {
        EXPECT_EQ(loia::this_thread::id(), owner);
        ++polls;
        return false;
    };
    engrave::RenderOptions options;
    options.format = engrave::RenderFormat::PNG;
    options.dpi = 72;
    options.cancelled = engrave::FnRef<bool()>(check_owner_and_count);
    loia::Vec<loia::Vec<loia::u8>> serial;
    {
        const RenderThreads one(document, 1);
        const auto rendered = document.render(options);
        ASSERT_TRUE(rendered) << rendered.error().message.c_str();
        serial = rendered->pages;
        EXPECT_EQ(polls, 3 * pages);
    }
    ASSERT_EQ(serial.size(), static_cast<loia::usize>(pages));
    for (const loia::i32 threads : {2, 4}) {
        const RenderThreads parallel(document, threads);
        polls = 0;
        const auto rendered = document.render(options);
        ASSERT_TRUE(rendered) << rendered.error().message.c_str();
        EXPECT_TRUE(rendered->pages == serial) << "threads=" << threads;
        EXPECT_GE(polls, 2 * pages + 1) << "threads=" << threads;
    }
    const RenderThreads parallel(document, 4);
    options.first_page = 1;
    options.last_page = 3;
    const auto ranged = document.render(options);
    ASSERT_TRUE(ranged);
    EXPECT_TRUE(ranged->pages == loia::Vec<loia::Vec<loia::u8>>(serial.begin() + 1, serial.begin() + 4));
}

TEST(Output, CancellationAndCallbackExceptionsStopRenderAndRecover) {
    if (loia::env::has("ENGRAVE_AUDIO_THREADS")) GTEST_SKIP() << "ENGRAVE_AUDIO_THREADS overrides the thread counts under test";
    // Serial: poll boundaries for PDF (5) and SVG/PNG (6) on a two-page score, plus PDF exception propagation.
    {
        auto opened = music::test::open("slurs.mscz");
        ASSERT_TRUE(opened);
        auto &document = **opened;
        const RenderThreads serial(document, 1);
        ASSERT_EQ(*document.page_count(), 2);
        for (const auto format : {engrave::RenderFormat::PDF, engrave::RenderFormat::SVG, engrave::RenderFormat::PNG}) {
            engrave::RenderOptions options;
            options.format = format;
            const int total = format == engrave::RenderFormat::PDF ? 5 : 6;
            for (int stop = 1; stop <= total; ++stop) {
                int polls = 0;
                const auto cancel = [&] { return ++polls == stop; };
                options.cancelled = engrave::FnRef<bool()>(cancel);
                const auto result = document.render(options);
                ASSERT_FALSE(result) << stop;
                EXPECT_EQ(result.error().code, engrave::ErrorCode::CANCELLED);
                EXPECT_EQ(polls, stop);
            }
            if (format == engrave::RenderFormat::PDF) {
                int polls = 0;
                const auto fail_at_2 = [&]() -> bool {
                    if (++polls == 2) throw std::invalid_argument("callback failed");
                    return false;
                };
                options.cancelled = engrave::FnRef<bool()>(fail_at_2);
                EXPECT_THROW(loia::ignore = document.render(options), std::invalid_argument);
                EXPECT_EQ(polls, 2);
            }
            int polls = 0;
            const auto count_polls = [&] { return (++polls, false); };
            options.cancelled = engrave::FnRef<bool()>(count_polls);
            ASSERT_TRUE(document.render(options));
            EXPECT_EQ(polls, total);
        }
    }

    // Parallel PNG: every boundary stops, callback exceptions propagate, and next render recovers.
    auto opened = open_multi_page_score();
    ASSERT_TRUE(opened);
    auto &document = **opened;
    const loia::i32 pages = *document.page_count();
    ASSERT_GE(pages, 4);
    const RenderThreads parallel(document, 4);
    engrave::RenderOptions options;
    options.format = engrave::RenderFormat::PNG;
    options.dpi = 72;
    const auto baseline = document.render(options);
    ASSERT_TRUE(baseline);
    for (const int stop : {1, 2, pages, 2 * pages + 1}) {
        int polls = 0;
        const auto cancel = [&] { return ++polls == stop; };
        options.cancelled = engrave::FnRef<bool()>(cancel);
        const auto result = document.render(options);
        ASSERT_FALSE(result) << stop;
        EXPECT_EQ(result.error().code, engrave::ErrorCode::CANCELLED) << stop;
        EXPECT_EQ(polls, stop);

        polls = 0;
        const auto fail_callback = [&]() -> bool {
            if (++polls == stop) throw std::invalid_argument("callback failed");
            return false;
        };
        options.cancelled = engrave::FnRef<bool()>(fail_callback);
        EXPECT_THROW(loia::ignore = document.render(options), std::invalid_argument) << stop;
        EXPECT_EQ(polls, stop);
    }
    options.cancelled.reset();
    const auto recovered = document.render(options);
    ASSERT_TRUE(recovered);
    EXPECT_TRUE(recovered->pages == baseline->pages);
}

TEST(Output, RenderMaxBytesStopsExcessPagesAndPreservesCancellationPrecedence) {
    if (loia::env::has("ENGRAVE_AUDIO_THREADS")) GTEST_SKIP() << "ENGRAVE_AUDIO_THREADS overrides the thread counts under test";
    auto opened = open_multi_page_score();
    ASSERT_TRUE(opened);
    engrave::Document &document = **opened;
    const loia::i32 pages = *document.page_count();
    ASSERT_GE(pages, 4);

    engrave::RenderOptions options;
    options.format = engrave::RenderFormat::PNG;
    options.dpi = 72;
    const auto full = document.render(options);
    ASSERT_TRUE(full);
    loia::u64 total_bytes = 0;
    for (const auto &page : full->pages) total_bytes += page.size();

    for (const loia::i32 threads : {1, 4}) {
        SCOPED_TRACE(threads);
        const RenderThreads mode(document, threads);
        options.cancelled.reset();
        options.max_bytes = total_bytes;
        const auto exact = document.render(options);
        ASSERT_TRUE(exact) << exact.error().message.c_str();
        EXPECT_TRUE(exact->pages == full->pages);

        options.max_bytes = total_bytes - 1;
        music::test::expect_code(document.render(options), engrave::ErrorCode::RESOURCE_LIMIT, "under total bytes");

        int polls = 0;
        const auto count_polls = [&] { return (++polls, false); };
        options.max_bytes = 1;
        options.cancelled = engrave::FnRef<bool()>(count_polls);
        music::test::expect_code(document.render(options), engrave::ErrorCode::RESOURCE_LIMIT, "1-byte PNG cap");
        if (threads == 1) EXPECT_EQ(polls, 3);

        if (threads == 1) {
            int stop_polls = 0;
            const auto stop_at_3 = [&] { return ++stop_polls == 3; };
            options.cancelled = engrave::FnRef<bool()>(stop_at_3);
            music::test::expect_code(document.render(options), engrave::ErrorCode::CANCELLED, "serial cancel precedence");
            EXPECT_EQ(stop_polls, 3);
        } else {
            bool cancel_after_join = false, joined = false;

            struct ClearHook {
                ~ClearHook() { engrave::api::on_png_encoders_joined_for_test() = {}; }
            } clear_hook;

            engrave::api::on_png_encoders_joined_for_test() = [&] { joined = cancel_after_join = true; };
            const auto poll_after_join = [&] { return cancel_after_join; };
            options.cancelled = engrave::FnRef<bool()>(poll_after_join);
            music::test::expect_code(document.render(options), engrave::ErrorCode::CANCELLED, "parallel cancel precedence");
            EXPECT_TRUE(joined);
        }
    }

    // PDF enforces max_bytes inside the Cairo stream callback with post-limit cancellation precedence.
    engrave::RenderOptions pdf;
    pdf.format = engrave::RenderFormat::PDF;
    pdf.max_bytes = 1;
    int pdf_polls = 0;
    const auto count_pdf_polls = [&] { return (++pdf_polls, false); };
    pdf.cancelled = engrave::FnRef<bool()>(count_pdf_polls);
    music::test::expect_code(document.render(pdf), engrave::ErrorCode::RESOURCE_LIMIT, "1-byte PDF cap");
    EXPECT_EQ(pdf_polls, 3);

    int pdf_stop = 0;
    const auto stop_pdf_at_3 = [&] { return ++pdf_stop == 3; };
    pdf.cancelled = engrave::FnRef<bool()>(stop_pdf_at_3);
    music::test::expect_code(document.render(pdf), engrave::ErrorCode::CANCELLED, "PDF cancel precedence");
    EXPECT_EQ(pdf_stop, 3);
}

TEST(Output, SelectionsNameTheScoreOrOneOfItsExcerpts) {
    auto opened = music::test::open("linked_parts.mscx");
    ASSERT_TRUE(opened);
    engrave::Document &document = **opened;
    const auto outline = document.outline();
    ASSERT_TRUE(outline);
    ASSERT_FALSE(outline->excerpts.empty()) << "the fixture has no linked part";

    const engrave::ScoreSel excerpt{outline->excerpts.front().id};
    // An excerpt is not laid out until something asks for its pages, so the
    // outline that has never done so reports none; page_count lays it out.
    const auto excerpt_pages = document.page_count(excerpt);
    ASSERT_TRUE(excerpt_pages) << excerpt_pages.error().message.c_str();
    EXPECT_GE(*excerpt_pages, 1);
    const auto laid_out = document.outline();
    ASSERT_TRUE(laid_out);
    EXPECT_EQ(laid_out->excerpts.front().pages, *excerpt_pages) << "page_count did not lay the excerpt out";

    engrave::RenderOptions options;
    options.format = engrave::RenderFormat::SVG;
    options.score = excerpt;
    const auto rendered = document.render(options);
    ASSERT_TRUE(rendered) << rendered.error().message.c_str();
    EXPECT_EQ(rendered->pages.size(), static_cast<loia::usize>(*excerpt_pages));

    const auto master = document.render({});
    ASSERT_TRUE(master);
    if (!master->pages.empty() && !rendered->pages.empty()) {
        EXPECT_NE(rendered->pages.front(), master->pages.front()) << "the excerpt rendered as the full score";
    }

    engrave::ElementId absent;
    absent.hi = 1;
    absent.lo = 2;
    music::test::expect_code(document.render(engrave::RenderOptions{.score = engrave::ScoreSel{absent}}), engrave::ErrorCode::NOT_FOUND,
                             "an id no element has");

    const auto score = document.page_count(engrave::ScoreSel{outline->excerpts.front().id});
    ASSERT_TRUE(score);

    const auto note = document.query(engrave::Query{.types = loia::Vec<loia::String>::of(loia::String("Note")), .limit = 1});
    ASSERT_TRUE(note);
    ASSERT_FALSE(note->elements.empty());
    music::test::expect_code(document.render(engrave::RenderOptions{.score = engrave::ScoreSel{note->elements.front().id}}),
                             engrave::ErrorCode::INVALID_ARGUMENT, "a selection that names a note");
}

} // namespace

TEST(RuntimeAssets, FontRegistrationRelayoutsExistingScoresWithoutAnEdit) {
    using namespace music::test;
    const auto loaded_xml = engrave::fs::read_file_string(corpus_file("linked_parts.mscx"));
    ASSERT_TRUE(loaded_xml);
    std::string xml(loaded_xml->data(), loaded_xml->size());
    const auto frame = xml.find("<height>10</height>");
    ASSERT_NE(frame, std::string::npos);
    xml.insert(frame, "<Text><style>title</style><text><font face=\"Petaluma Script\"/>MMMWWWiii012345</text></Text>");
    const auto excerpt_text = xml.find("<text>Flute</text>");
    ASSERT_NE(excerpt_text, std::string::npos);
    xml.replace(excerpt_text, std::string("<text>Flute</text>").size(), "<text><font face=\"Petaluma Script\"/>MMMWWWiii012345</text>");
    auto opened = g_engine->open(loia::as_bytes(loia::Span<const char>(xml.data(), xml.size())), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    const auto outline = document.outline();
    ASSERT_TRUE(outline);
    ASSERT_FALSE(outline->excerpts.empty());
    const engrave::ScoreSel excerpt{outline->excerpts.front().id};
    ASSERT_TRUE(document.page_count(excerpt));
    const auto text_width = [&](engrave::ScoreSel score) {
        const auto result =
            document.query({.score = score, .types = loia::Vec<loia::String>::of(loia::String("Text")), .layout_boxes = true});
        if (!result || result->elements.empty() || !result->elements.front().box) return 0.0;
        return result->elements.front().box->width;
    };
    const double master_before = text_width({});
    const double excerpt_before = text_width(excerpt);
    ASSERT_GT(master_before, 0.0);
    ASSERT_GT(excerpt_before, 0.0);
    engrave::RenderOptions pdf;
    pdf.format = engrave::RenderFormat::PDF;
    const auto before_render = document.render(pdf);
    ASSERT_TRUE(before_render);
    EXPECT_EQ(as_text(before_render->document).find("PetalumaScript"), std::string::npos);
    const auto revision = document.revision();
    const auto missing = g_engine->add_font(engrave::fs::join(g_assets, "missing-font.ttf"));
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code, engrave::ErrorCode::NOT_FOUND);
    const auto invalid = g_engine->add_font(engrave::fs::join(g_assets, "engraving/instruments/instruments.xml"));
    ASSERT_FALSE(invalid);
    EXPECT_EQ(invalid.error().code, engrave::ErrorCode::INVALID_INPUT);

    const loia::String source = engrave::fs::join(g_assets, "fonts/petaluma/PetalumaScript.otf");
    const loia::String copy = engrave::fs::join(engrave::fs::temp_directory_path().value(), "engrave-runtime-test-petaluma.otf");
    ASSERT_TRUE(engrave::fs::copy_file(source, copy, true));
    ASSERT_TRUE(g_engine->add_font(copy));
    loia::ignore = engrave::fs::remove(copy);
    // The first layout-dependent call refreshes master and excerpt together.
    ASSERT_TRUE(document.page_count());
    EXPECT_NE(text_width({}), master_before);
    EXPECT_NE(text_width(excerpt), excerpt_before);
    EXPECT_EQ(document.revision(), revision);
    const auto after_render = document.render(pdf);
    ASSERT_TRUE(after_render);
    // Cairo embeds the selected face's PostScript name in the PDF. Checking
    // that name tests drawing independently of layout metrics and PDF bytes.
    EXPECT_NE(as_text(after_render->document).find("PetalumaScript"), std::string::npos);
}

TEST(RuntimeAssets, RuntimeFamilyDrawingMatchesLayoutAcrossReplacements) {
    using namespace music::test;
    // Ubuntu is pinned via font-ttf-ubuntu in pixi.toml / pixi.lock.
    const auto &fonts = g_native_fonts;
    ASSERT_TRUE(engrave::fs::is_regular_file(engrave::fs::join(fonts, "Ubuntu-M.ttf"))) << "pass --native-fonts=<pixi env>/fonts";
    const auto loaded_xml = engrave::fs::read_file_string(corpus_file("linked_parts.mscx"));
    ASSERT_TRUE(loaded_xml);
    std::string xml(loaded_xml->data(), loaded_xml->size());
    const auto frame = xml.find("<height>10</height>");
    ASSERT_NE(frame, std::string::npos);
    xml.insert(frame, "<Text><style>title</style><text><font face=\"Ubuntu\"/>MMMWWWiii012345</text></Text>");
    auto opened = g_engine->open(loia::as_bytes(loia::Span<const char>(xml.data(), xml.size())), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    const auto text_width = [&] {
        const auto result = document.query({.types = loia::Vec<loia::String>::of(loia::String("Text")), .layout_boxes = true});
        if (!result || result->elements.empty() || !result->elements.front().box) return 0.0;
        return result->elements.front().box->width;
    };
    const double before_width = text_width();
    ASSERT_GT(before_width, 0.0);
    engrave::RenderOptions pdf;
    pdf.format = engrave::RenderFormat::PDF;
    const auto before = document.render(pdf);
    ASSERT_TRUE(before);
    EXPECT_EQ(as_text(before->document).find("Ubuntu-Medium"), std::string::npos);
    ASSERT_TRUE(g_engine->add_font(engrave::fs::join(fonts, "Ubuntu-M.ttf")));
    const auto registered = g_engine->runtime_fonts();
    const auto medium = std::find_if(registered.begin(), registered.end(), [](const auto &font) { return font.family == "Ubuntu"; });
    ASSERT_NE(medium, registered.end());
    ASSERT_TRUE(medium->bold);
    ASSERT_FALSE(medium->italic);
    EXPECT_NE(text_width(), before_width);
    const auto after = document.render(pdf);
    ASSERT_TRUE(after);
    // Ordinary score text has UNKNOWN type; drawing must use the same
    // registered Medium face as layout's regular-family fallback.
    EXPECT_NE(as_text(after->document).find("Ubuntu-Medium"), std::string::npos);

    // Regular and Light share the same family/bold/italic key but have distinct
    // bytes and PostScript names. A request-only invalidation cannot fix this:
    // the resolved-face cache also has to distinguish their retained identity.
    int regular_id = 0;
    double regular_width = 0;
    for (const bool light : {false, true, false}) {
        SCOPED_TRACE(light ? "Ubuntu Light" : "Ubuntu Regular");
        ASSERT_TRUE(g_engine->add_font(engrave::fs::join(fonts, light ? "Ubuntu-L.ttf" : "Ubuntu-R.ttf")));
        const auto snapshot = g_engine->runtime_fonts();
        const auto selected = std::find_if(snapshot.begin(), snapshot.end(),
                                           [](const auto &font) { return font.family == "Ubuntu" && !font.bold && !font.italic; });
        ASSERT_NE(selected, snapshot.end());
        const double width = text_width();
        if (light) {
            EXPECT_NE(selected->id, regular_id);
            EXPECT_NE(width, regular_width);
        } else if (regular_id == 0) {
            regular_id = selected->id;
            regular_width = width;
        } else {
            EXPECT_EQ(selected->id, regular_id);
            EXPECT_EQ(width, regular_width);
        }
        const auto rendered = document.render(pdf);
        ASSERT_TRUE(rendered);
        const auto text = as_text(rendered->document);
        EXPECT_NE(text.find("Ubuntu"), std::string::npos);
        EXPECT_EQ(text.find("Ubuntu-Medium"), std::string::npos);
        if (light) {
            EXPECT_NE(text.find("Ubuntu-Light"), std::string::npos);
        } else {
            EXPECT_EQ(text.find("Ubuntu-Light"), std::string::npos);
        }
    }
}

TEST(RuntimeAssets, InitialEngineFontIsListedInMetadata) {
    const loia::String font = engrave::fs::join(music::test::g_assets, "fonts/edwin/Edwin-Roman.otf");
    const loia::String score = music::test::corpus_file("ghost_note.mscx");
    ASSERT_FALSE(score.empty());
    const auto arguments =
        loia::Vec<loia::String>::of("--assets=" + music::test::g_assets, "--render=" + score,
                                    "--out=" + engrave::fs::temp_directory_path().value(), "--test-startup-font=" + font);
    EXPECT_EQ(music::test::run_probe(arguments), 0);
}

int main(int argc, char **argv) {
    testing::InitGoogleTest(&argc, argv);
    loia::String assets;
    for (int i = 1; i < argc; ++i) {
        const loia::StrView argument = argv[i];
        if (argument.starts_with("--assets=")) {
            assets = loia::String(argument.substr(9));
        } else if (argument.starts_with("--corpus=")) {
            collect(argument.substr(9));
        } else if (argument.starts_with("--soundfont=")) {
            music::test::g_soundfonts.push_back(engrave::fs::absolute(argument.substr(12)).value_or(loia::String(argument.substr(12))));
        } else if (argument.starts_with("--native-fonts=")) {
            music::test::g_native_fonts = loia::String(argument.substr(15));
        }
    }
    if (music::test::g_soundfonts.empty()) {
        if (auto env = loia::env::get("MUSIC_MCP_SOUNDFONT"))
            music::test::g_soundfonts.push_back(engrave::fs::absolute(*env).value_or(loia::move(*env)));
    }
    music::test::g_self = engrave::fs::absolute(argv[0]).value_or(loia::String(argv[0]));
    music::test::g_assets = assets;
    if (music::test::g_corpus.empty()) {
        for (const char *candidate : {"fixtures/golden", "../fixtures/golden", "../../fixtures/golden"}) {
            if (engrave::fs::is_directory(candidate)) {
                collect(candidate);
                break;
            }
        }
    }
    engrave::EngineOptions options;
    options.resources = assets;
    options.soundfonts = music::test::g_soundfonts;
    auto engine = engrave::Engine::create(options);
    if (!engine) {
        loia::eprintln("Engine::create: {} (pass --assets=<resources>)", engine.error().message);
        return 1;
    }
    music::test::set_engine(loia::move(*engine));
    g_initial_soundfonts = music::test::g_engine->capabilities().soundfonts;
    int result = RUN_ALL_TESTS();
    music::test::set_engine(loia::nullopt);
    for (const auto &path : music::test::g_retained_for_cleanup) {
        if (engrave::fs::exists(path)) {
            loia::eprintln("retained SoundFont survived Engine teardown: {}", path);
            result = 1;
        }
    }
    return result;
}
