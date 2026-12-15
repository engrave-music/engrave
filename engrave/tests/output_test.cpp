// The render half of the output API: page_count(), render(), and score_positions().
//
//   engrave_output_test --assets=<resources> --corpus=<file or dir>... --soundfont=<file>... [--native-fonts=<dir>]
//
// The audio tests are in audio_test.cpp and audio_internal_test.cpp; the Engine is shared.

module;

#include <loia/macros/test.h>
#ifdef _WIN32
#include <process.h>
#else
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

module engrave.test_output;

import loia;
import loia.test;
import engrave;
import engrave.score.dom;
import engrave.api.internal;
import engrave.test_json;
import engrave.test_score;
import engrave.test_source;

namespace engrave::runtime::test {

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
// empty means the engine checkout's own environment.
loia::String g_native_fonts;

ManagedTestEngine::ManagedTestEngine(loia::Vec<loia::String> startup) {
    set_engine(loia::nullopt);
    auto managed = engrave::Engine::create({.resources = g_assets, .soundfonts = loia::move(startup), .manage_soundfonts = true});
    if (!managed) loia::panic(managed.error().message);
    set_engine(loia::move(*managed));
}

ManagedTestEngine::~ManagedTestEngine() {
    set_engine(loia::nullopt);
    auto restored = engrave::Engine::create({.resources = g_assets, .soundfonts = g_soundfonts});
    if (!restored) loia::panic(restored.error().message);
    set_engine(loia::move(*restored));
}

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

loia::String as_text(const loia::Vec<loia::u8> &data) { return loia::String(reinterpret_cast<const char *>(data.data()), data.size()); }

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
    REQUIRE(!result, "{}: expected {}, got a value", what, engrave::to_string(code));
    CHECK(result.error().code == code, "{}: {}", what, result.error().message.c_str());
}

} // namespace
} // namespace engrave::runtime::test

namespace {

using engrave::runtime::test::g_engine;
loia::Vec<loia::String> g_initial_soundfonts;

void collect(loia::StrView path) {
    if (engrave::fs::is_directory(path)) {
        auto entries = engrave::fs::list_directory(path);
        if (!entries) return;
        loia::Vec<loia::String> files;
        for (const auto &entry : *entries) files.push_back(entry.path);
        loia::sort(files.begin(), files.end());
        for (const auto &file : files) collect(file);
        return;
    }
    if (engrave::fs::is_regular_file(path)) engrave::runtime::test::g_corpus.emplace_back(path);
}

TEST("Output/CapabilitiesListTheRenderAndAudioFormats") {
    const engrave::Capabilities capabilities = g_engine->capabilities();
    CHECK(capabilities.render_formats ==
          loia::Vec<engrave::RenderFormat>::of(engrave::RenderFormat::PDF, engrave::RenderFormat::PNG, engrave::RenderFormat::SVG));
    CHECK(capabilities.audio_formats == loia::Vec<engrave::AudioFormat>::of(engrave::AudioFormat::WAV, engrave::AudioFormat::FLAC,
                                                                            engrave::AudioFormat::OPUS, engrave::AudioFormat::MP3));
    // Audio suites sharing this process's Engine call set_soundfonts(g_soundfonts),
    // which replaces startup paths with retained staging copies; check startup paths
    // recorded before the tests run and active SoundFont count regardless of suite order.
    CHECK(g_initial_soundfonts == engrave::runtime::test::g_soundfonts);
    CHECK(capabilities.soundfonts.size() == engrave::runtime::test::g_soundfonts.size());
    const auto selection = g_engine->soundfont_selection();
    REQUIRE(selection.size() == engrave::runtime::test::g_soundfonts.size());
    for (loia::usize i = 0; i < selection.size(); ++i) {
        CHECK(selection[i].source_path == engrave::runtime::test::g_soundfonts[i]);
        CHECK(selection[i].retained_path == capabilities.soundfonts[i]);
    }
    CHECK(capabilities.audio_sample_rate == 44100);
}

// The page range and the renderer's limits, on a two-page score and on a page
// that is too large at the top dpi.
TEST("Output/PageRangesAndLimits") {
    auto opened = engrave::runtime::test::open("slurs.mscz");
    REQUIRE(opened);
    engrave::Document &document = **opened;
    REQUIRE(*document.page_count() == 2);

    engrave::RenderOptions all;
    all.format = engrave::RenderFormat::SVG;
    const auto everything = document.render(all);
    REQUIRE(everything);
    REQUIRE(everything->pages.size() == 2u);

    all.first_page = 1;
    const auto second = document.render(all);
    REQUIRE(second);
    REQUIRE(second->pages.size() == 1u);
    CHECK(second->pages.front() == everything->pages.back(), "the ranged render is not page 1");

    all.first_page = 0;
    all.last_page = 0;
    const auto first = document.render(all);
    REQUIRE(first);
    REQUIRE(first->pages.size() == 1u);
    CHECK(first->pages.front() == everything->pages.front());

    engrave::RenderOptions pdf;
    pdf.format = engrave::RenderFormat::PDF;
    const auto full = document.render(pdf);
    REQUIRE(full);
    pdf.first_page = 1;
    pdf.last_page = 1;
    const auto one = document.render(pdf);
    REQUIRE(one);
    CHECK(engrave::runtime::test::as_text(one->document).substr(0, 5) == "%PDF-");
    CHECK(one->document.size() < full->document.size(), "a one-page PDF is not smaller than the two-page one");

    engrave::RenderOptions bad = all;
    bad.first_page = -1;
    engrave::runtime::test::expect_code(document.render(bad), engrave::ErrorCode::INVALID_ARGUMENT, "a negative first page");
    bad = all;
    bad.first_page = 1;
    bad.last_page = 0;
    engrave::runtime::test::expect_code(document.render(bad), engrave::ErrorCode::INVALID_ARGUMENT, "a reversed range");
    bad = all;
    bad.last_page = 5;
    engrave::runtime::test::expect_code(document.render(bad), engrave::ErrorCode::INVALID_ARGUMENT, "a range past the end");
    bad = all;
    bad.format = engrave::RenderFormat::PNG;
    bad.dpi = engrave::min_render_dpi - 1;
    engrave::runtime::test::expect_code(document.render(bad), engrave::ErrorCode::INVALID_ARGUMENT, "a dpi below the minimum");
    bad.dpi = engrave::max_render_dpi + 1;
    engrave::runtime::test::expect_code(document.render(bad), engrave::ErrorCode::INVALID_ARGUMENT, "a dpi above the maximum");
    bad = all;
    bad.dpi = 96;
    engrave::runtime::test::expect_code(document.render(bad), engrave::ErrorCode::INVALID_ARGUMENT, "a dpi on a format that takes none");

    // 8.27 x 11.69 inch at 1200 dpi is 139e6 pixels, over the renderer's 64e6.
    auto page = engrave::runtime::test::open("ghost_note.mscx");
    REQUIRE(page);
    engrave::RenderOptions huge;
    huge.format = engrave::RenderFormat::PNG;
    huge.dpi = engrave::max_render_dpi;
    engrave::runtime::test::expect_code((*page)->render(huge), engrave::ErrorCode::RESOURCE_LIMIT, "an oversized page");
}

TEST("Output/ScorePositionsPreserveRepeatsCollapseMmRestAndRejectNull") {
    const auto open_mxml = [](loia::StrView xml) {
        return g_engine->open(loia::as_bytes(loia::Span<const char>(xml.data(), xml.size())), {.format = engrave::Format::MUSIC_XML});
    };
    const auto check_on_page = [](const engrave::runtime::Json &data) {
        const auto &page_size = engrave::runtime::json_at(data, "pageSize");
        const double width = engrave::runtime::json_as<double>(engrave::runtime::json_at(page_size, "width"));
        const double height = engrave::runtime::json_as<double>(engrave::runtime::json_at(page_size, "height"));
        for (const auto &element : engrave::runtime::json_at(data, "elements").elements()) {
            const double x = engrave::runtime::json_as<double>(engrave::runtime::json_at(element, "x"));
            const double y = engrave::runtime::json_as<double>(engrave::runtime::json_at(element, "y"));
            CHECK((engrave::runtime::json_as<double>(engrave::runtime::json_at(element, "sx"))) > 0.0);
            CHECK((engrave::runtime::json_as<double>(engrave::runtime::json_at(element, "sy"))) > 0.0);
            CHECK(x >= 0.0);
            CHECK(x < width);
            CHECK(y >= 0.0);
            CHECK(y < height);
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
    REQUIRE(repeated);
    REQUIRE((*repeated)->page_count());
    auto *score = engrave::DocAccess::master_score(**repeated);
    constexpr bool bool_cases[] = {false, true};
    for (const bool expanded : bool_cases) {
        for (const bool segments : bool_cases) {
            score->set_expand_repeats(expanded);
            const auto data_res = engrave::runtime::score_positions(score, segments);
            REQUIRE(data_res, "{}", data_res.error().message.c_str());
            const auto &data = *data_res;
            CHECK(score->expand_repeats() == expanded);
            CHECK(engrave::runtime::json_at(data, "elements").size() == 1u);
            CHECK(engrave::runtime::json_at(data, "events").size() == 2u);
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
    REQUIRE(mmrest);
    REQUIRE((*mmrest)->page_count());
    auto *mm_score = engrave::DocAccess::master_score(**mmrest);
    auto *mm_first = mm_score->first_measure_mm();
    REQUIRE((mm_first && mm_first->is_mm_rest() && mm_first->mm_rest_count() == 4));
    auto *mm_next = mm_first->next_measure_mm();
    REQUIRE((mm_next && !mm_next->is_mm_rest() && !mm_next->next_measure_mm()));
    for (const bool segments : bool_cases) {
        const auto pos_res = engrave::runtime::score_positions(mm_score, segments);
        REQUIRE(pos_res, "{}", pos_res.error().message.c_str());
        const auto &pos = *pos_res;
        CHECK(engrave::runtime::json_at(pos, "elements").size() == 2u);
        CHECK(engrave::runtime::json_at(pos, "events").size() == 2u);
        CHECK((engrave::runtime::json_as<int>(engrave::runtime::json_at(engrave::runtime::json_at(pos, "events")[0], "position"))) == 0);
        CHECK((engrave::runtime::json_as<int>(engrave::runtime::json_at(engrave::runtime::json_at(pos, "events")[1], "position"))) == 8000);
        check_on_page(pos);
    }

    const auto null_pos = engrave::runtime::score_positions(nullptr, false);
    REQUIRE(!null_pos);
    CHECK(null_pos.error().code == engrave::ErrorCode::INVALID_ARGUMENT);
}

// Sets the worker threads a render reads from EngineOptions::audio_threads, for one scope.
struct RenderThreads {
    RenderThreads(engrave::Document &document, loia::i32 threads)
        : engine(*engrave::DocAccess::impl(document).engine), saved(engine.audio_threads) {
        engine.audio_threads = threads;
    }

    ~RenderThreads() { engine.audio_threads = saved; }

    engrave::EngineState &engine;
    loia::i32 saved;
};

namespace {
// One part of dense sixteenths, long enough to fill several pages.
loia::Optional<loia::Box<engrave::Document>> open_multi_page_score() {
    loia::String xml =
        R"(<?xml version="1.0"?><score-partwise version="4.0"><part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list><part id="P1">)";
    const loia::StrView steps = "CDEFGAB";
    for (int m = 1; m <= 160; ++m) {
        xml += loia::format("<measure number=\"{}\">", m);
        if (m == 1)
            xml += "<attributes><divisions>4</divisions><time><beats>4</beats><beat-type>4</beat-type></time>"
                   "<clef><sign>G</sign><line>2</line></clef></attributes>";
        for (int s = 0; s < 16; ++s)
            xml += loia::String("<note><pitch><step>") + steps[(m + s) % 7] + "</step><octave>" + loia::format("{}", 4 + (s / 7) % 2) +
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
TEST("Output/ParallelPngEncodeMatchesSerialPages") {
    if (loia::env::has("ENGRAVE_AUDIO_THREADS")) SKIP("ENGRAVE_AUDIO_THREADS overrides the thread counts under test");
    auto opened = open_multi_page_score();
    REQUIRE(opened);
    engrave::Document &document = **opened;
    const loia::i32 pages = *document.page_count();
    REQUIRE(pages >= 4);
    const auto owner = loia::this_thread::id();
    int polls = 0;
    const auto check_owner_and_count = [&] {
        CHECK(loia::this_thread::id() == owner);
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
        REQUIRE(rendered, "{}", rendered.error().message.c_str());
        serial = rendered->pages;
        CHECK(polls == 3 * pages);
    }
    REQUIRE(serial.size() == static_cast<loia::usize>(pages));
    constexpr loia::i32 parallel_threads[] = {2, 4};
    for (const loia::i32 threads : parallel_threads) {
        const RenderThreads parallel(document, threads);
        polls = 0;
        const auto rendered = document.render(options);
        REQUIRE(rendered, "{}", rendered.error().message.c_str());
        CHECK(rendered->pages == serial, "threads={}", threads);
        CHECK(polls >= 2 * pages + 1, "threads={}", threads);
    }
    const RenderThreads parallel(document, 4);
    options.first_page = 1;
    options.last_page = 3;
    const auto ranged = document.render(options);
    REQUIRE(ranged);
    CHECK(ranged->pages == loia::Vec<loia::Vec<loia::u8>>(serial.begin() + 1, serial.begin() + 4));
}

TEST("Output/CancellationAndCallbackExceptionsStopRenderAndRecover") {
    if (loia::env::has("ENGRAVE_AUDIO_THREADS")) SKIP("ENGRAVE_AUDIO_THREADS overrides the thread counts under test");
    // Serial: poll boundaries for PDF (5) and SVG/PNG (6) on a two-page score.
    {
        auto opened = engrave::runtime::test::open("slurs.mscz");
        REQUIRE(opened);
        auto &document = **opened;
        const RenderThreads serial(document, 1);
        REQUIRE(*document.page_count() == 2);
        constexpr engrave::RenderFormat formats[] = {engrave::RenderFormat::PDF, engrave::RenderFormat::SVG, engrave::RenderFormat::PNG};
        for (const auto format : formats) {
            engrave::RenderOptions options;
            options.format = format;
            const int total = format == engrave::RenderFormat::PDF ? 5 : 6;
            for (int stop = 1; stop <= total; ++stop) {
                int polls = 0;
                const auto cancel = [&] { return ++polls == stop; };
                options.cancelled = engrave::FnRef<bool()>(cancel);
                const auto result = document.render(options);
                REQUIRE(!result, "{}", stop);
                CHECK(result.error().code == engrave::ErrorCode::CANCELLED);
                CHECK(polls == stop);
            }
            int polls = 0;
            const auto count_polls = [&] { return (++polls, false); };
            options.cancelled = engrave::FnRef<bool()>(count_polls);
            REQUIRE(document.render(options));
            CHECK(polls == total);
        }
    }

    // Parallel PNG: every boundary stops cleanly and next render recovers.
    auto opened = open_multi_page_score();
    REQUIRE(opened);
    auto &document = **opened;
    const loia::i32 pages = *document.page_count();
    REQUIRE(pages >= 4);
    const RenderThreads parallel(document, 4);
    engrave::RenderOptions options;
    options.format = engrave::RenderFormat::PNG;
    options.dpi = 72;
    const auto baseline = document.render(options);
    REQUIRE(baseline);
    const int stops[] = {1, 2, pages, 2 * pages + 1};
    for (const int stop : stops) {
        int polls = 0;
        const auto cancel = [&] { return ++polls == stop; };
        options.cancelled = engrave::FnRef<bool()>(cancel);
        const auto result = document.render(options);
        REQUIRE(!result, "{}", stop);
        CHECK(result.error().code == engrave::ErrorCode::CANCELLED, "{}", stop);
        CHECK(polls == stop);
    }
    options.cancelled.reset();
    const auto recovered = document.render(options);
    REQUIRE(recovered);
    CHECK(recovered->pages == baseline->pages);
}

TEST("Output/RenderMaxBytesStopsExcessPagesAndPreservesCancellationPrecedence") {
    if (loia::env::has("ENGRAVE_AUDIO_THREADS")) SKIP("ENGRAVE_AUDIO_THREADS overrides the thread counts under test");
    auto opened = open_multi_page_score();
    REQUIRE(opened);
    engrave::Document &document = **opened;
    const loia::i32 pages = *document.page_count();
    REQUIRE(pages >= 4);

    engrave::RenderOptions options;
    options.format = engrave::RenderFormat::PNG;
    options.dpi = 72;
    const auto full = document.render(options);
    REQUIRE(full);
    loia::u64 total_bytes = 0;
    for (const auto &page : full->pages) total_bytes += page.size();

    constexpr loia::i32 thread_modes[] = {1, 4};
    for (const loia::i32 threads : thread_modes) {
        INFO("{}", threads);
        const RenderThreads mode(document, threads);
        options.cancelled.reset();
        options.max_bytes = total_bytes;
        const auto exact = document.render(options);
        REQUIRE(exact, "{}", exact.error().message.c_str());
        CHECK(exact->pages == full->pages);

        options.max_bytes = total_bytes - 1;
        engrave::runtime::test::expect_code(document.render(options), engrave::ErrorCode::RESOURCE_LIMIT, "under total bytes");

        int polls = 0;
        const auto count_polls = [&] { return (++polls, false); };
        options.max_bytes = 1;
        options.cancelled = engrave::FnRef<bool()>(count_polls);
        engrave::runtime::test::expect_code(document.render(options), engrave::ErrorCode::RESOURCE_LIMIT, "1-byte PNG cap");
        if (threads == 1) CHECK(polls == 3);

        if (threads == 1) {
            int stop_polls = 0;
            const auto stop_at_3 = [&] { return ++stop_polls == 3; };
            options.cancelled = engrave::FnRef<bool()>(stop_at_3);
            engrave::runtime::test::expect_code(document.render(options), engrave::ErrorCode::CANCELLED, "serial cancel precedence");
            CHECK(stop_polls == 3);
        } else {
            bool cancel_after_join = false, joined = false;

            struct ClearHook {
                ~ClearHook() { engrave::api::on_png_encoders_joined_for_test() = {}; }
            } clear_hook;

            engrave::api::on_png_encoders_joined_for_test() = [&] { joined = cancel_after_join = true; };
            const auto poll_after_join = [&] { return cancel_after_join; };
            options.cancelled = engrave::FnRef<bool()>(poll_after_join);
            engrave::runtime::test::expect_code(document.render(options), engrave::ErrorCode::CANCELLED, "parallel cancel precedence");
            CHECK(joined);
        }
    }

    // PDF enforces max_bytes inside the Cairo stream callback with post-limit cancellation precedence.
    engrave::RenderOptions pdf;
    pdf.format = engrave::RenderFormat::PDF;
    pdf.max_bytes = 1;
    int pdf_polls = 0;
    const auto count_pdf_polls = [&] { return (++pdf_polls, false); };
    pdf.cancelled = engrave::FnRef<bool()>(count_pdf_polls);
    engrave::runtime::test::expect_code(document.render(pdf), engrave::ErrorCode::RESOURCE_LIMIT, "1-byte PDF cap");
    CHECK(pdf_polls == 3);

    int pdf_stop = 0;
    const auto stop_pdf_at_3 = [&] { return ++pdf_stop == 3; };
    pdf.cancelled = engrave::FnRef<bool()>(stop_pdf_at_3);
    engrave::runtime::test::expect_code(document.render(pdf), engrave::ErrorCode::CANCELLED, "PDF cancel precedence");
    CHECK(pdf_stop == 3);
}

TEST("Output/SelectionsNameTheScoreOrOneOfItsExcerpts") {
    auto opened = engrave::runtime::test::open("linked_parts.mscx");
    REQUIRE(opened);
    engrave::Document &document = **opened;
    const auto outline = document.outline();
    REQUIRE(outline);
    REQUIRE(!outline->excerpts.empty(), "the fixture has no linked part");

    const engrave::ScoreSel excerpt{outline->excerpts.front().id};
    // An excerpt is not laid out until something asks for its pages, so the
    // outline that has never done so reports none; page_count lays it out.
    const auto excerpt_pages = document.page_count(excerpt);
    REQUIRE(excerpt_pages, "{}", excerpt_pages.error().message.c_str());
    CHECK(*excerpt_pages >= 1);
    const auto laid_out = document.outline();
    REQUIRE(laid_out);
    CHECK(laid_out->excerpts.front().pages == *excerpt_pages, "page_count did not lay the excerpt out");

    engrave::RenderOptions options;
    options.format = engrave::RenderFormat::SVG;
    options.score = excerpt;
    const auto rendered = document.render(options);
    REQUIRE(rendered, "{}", rendered.error().message.c_str());
    CHECK(rendered->pages.size() == static_cast<loia::usize>(*excerpt_pages));

    const auto master = document.render({});
    REQUIRE(master);
    if (!master->pages.empty() && !rendered->pages.empty()) {
        CHECK(rendered->pages.front() != master->pages.front(), "the excerpt rendered as the full score");
    }

    engrave::ElementId absent;
    absent.hi = 1;
    absent.lo = 2;
    engrave::runtime::test::expect_code(document.render(engrave::RenderOptions{.score = engrave::ScoreSel{absent}}),
                                        engrave::ErrorCode::NOT_FOUND, "an id no element has");

    const auto score = document.page_count(engrave::ScoreSel{outline->excerpts.front().id});
    REQUIRE(score);

    const auto note = document.query(engrave::Query{.types = loia::Vec<loia::String>::of(loia::String("Note")), .limit = 1});
    REQUIRE(note);
    REQUIRE(!note->elements.empty());
    engrave::runtime::test::expect_code(document.render(engrave::RenderOptions{.score = engrave::ScoreSel{note->elements.front().id}}),
                                        engrave::ErrorCode::INVALID_ARGUMENT, "a selection that names a note");
}

} // namespace

TEST("RuntimeAssets/FontRegistrationRelayoutsExistingScoresWithoutAnEdit") {
    using namespace engrave::runtime::test;
    const auto loaded_xml = engrave::fs::read_file_string(corpus_file("linked_parts.mscx"));
    REQUIRE(loaded_xml);
    loia::String xml(loaded_xml->data(), loaded_xml->size());
    const auto frame = xml.find("<height>10</height>");
    REQUIRE(frame);
    xml = xml.substr(0, *frame) + "<Text><style>title</style><text><font face=\"Petaluma Script\"/>MMMWWWiii012345</text></Text>" +
          xml.substr(*frame);
    constexpr loia::StrView flute_text = "<text>Flute</text>";
    const auto excerpt_text = xml.find(flute_text);
    REQUIRE(excerpt_text);
    xml = xml.substr(0, *excerpt_text) + "<text><font face=\"Petaluma Script\"/>MMMWWWiii012345</text>" +
          xml.substr(*excerpt_text + flute_text.size());
    auto opened = g_engine->open(loia::as_bytes(loia::Span<const char>(xml.data(), xml.size())), {.format = engrave::Format::MSCX});
    REQUIRE(opened);
    auto &document = **opened;
    const auto outline = document.outline();
    REQUIRE(outline);
    REQUIRE(!outline->excerpts.empty());
    const engrave::ScoreSel excerpt{outline->excerpts.front().id};
    REQUIRE(document.page_count(excerpt));
    const auto text_width = [&](engrave::ScoreSel score) {
        const auto result =
            document.query({.score = score, .types = loia::Vec<loia::String>::of(loia::String("Text")), .layout_boxes = true});
        if (!result || result->elements.empty() || !result->elements.front().box) return 0.0;
        return result->elements.front().box->width;
    };
    const double master_before = text_width({});
    const double excerpt_before = text_width(excerpt);
    REQUIRE(master_before > 0.0);
    REQUIRE(excerpt_before > 0.0);
    engrave::RenderOptions pdf;
    pdf.format = engrave::RenderFormat::PDF;
    const auto before_render = document.render(pdf);
    REQUIRE(before_render);
    CHECK(!as_text(before_render->document).contains("PetalumaScript"));
    const auto revision = document.revision();
    const auto missing = g_engine->add_font(engrave::fs::join(g_assets, "missing-font.ttf"));
    REQUIRE(!missing);
    CHECK(missing.error().code == engrave::ErrorCode::NOT_FOUND);
    const auto invalid = g_engine->add_font(engrave::fs::join(g_assets, "engraving/instruments/instruments.xml"));
    REQUIRE(!invalid);
    CHECK(invalid.error().code == engrave::ErrorCode::INVALID_INPUT);

    const loia::String source = engrave::fs::join(g_assets, "fonts/petaluma/PetalumaScript.otf");
    const loia::String copy = engrave::fs::join(engrave::fs::temp_directory_path().value(), "engrave-runtime-test-petaluma.otf");
    REQUIRE(engrave::fs::copy_file(source, copy, true));
    REQUIRE(g_engine->add_font(copy));
    loia::ignore = engrave::fs::remove(copy);
    // The first layout-dependent call refreshes master and excerpt together.
    REQUIRE(document.page_count());
    CHECK(text_width({}) != master_before);
    CHECK(text_width(excerpt) != excerpt_before);
    CHECK(document.revision() == revision);
    const auto after_render = document.render(pdf);
    REQUIRE(after_render);
    // Cairo embeds the selected face's PostScript name in the PDF. Checking
    // that name tests drawing independently of layout metrics and PDF bytes.
    CHECK(as_text(after_render->document).contains("PetalumaScript"));
}

TEST("RuntimeAssets/RuntimeFamilyDrawingMatchesLayoutAcrossReplacements") {
    using namespace engrave::runtime::test;
    // Ubuntu is pinned via font-ttf-ubuntu in pixi.toml / pixi.lock.
    const loia::String fonts =
        g_native_fonts.empty() ? engrave::fs::join(engrave::test::source_root(), ".pixi/envs/default/fonts") : g_native_fonts;
    REQUIRE(engrave::fs::is_regular_file(engrave::fs::join(fonts, "Ubuntu-M.ttf")), "pass --native-fonts=<pixi env>/fonts");
    const auto loaded_xml = engrave::fs::read_file_string(corpus_file("linked_parts.mscx"));
    REQUIRE(loaded_xml);
    loia::String xml(loaded_xml->data(), loaded_xml->size());
    const auto frame = xml.find("<height>10</height>");
    REQUIRE(frame);
    xml =
        xml.substr(0, *frame) + "<Text><style>title</style><text><font face=\"Ubuntu\"/>MMMWWWiii012345</text></Text>" + xml.substr(*frame);
    auto opened = g_engine->open(loia::as_bytes(loia::Span<const char>(xml.data(), xml.size())), {.format = engrave::Format::MSCX});
    REQUIRE(opened);
    auto &document = **opened;
    const auto text_width = [&] {
        const auto result = document.query({.types = loia::Vec<loia::String>::of(loia::String("Text")), .layout_boxes = true});
        if (!result || result->elements.empty() || !result->elements.front().box) return 0.0;
        return result->elements.front().box->width;
    };
    const double before_width = text_width();
    REQUIRE(before_width > 0.0);
    engrave::RenderOptions pdf;
    pdf.format = engrave::RenderFormat::PDF;
    const auto before = document.render(pdf);
    REQUIRE(before);
    CHECK(!as_text(before->document).contains("Ubuntu-Medium"));
    REQUIRE(g_engine->add_font(engrave::fs::join(fonts, "Ubuntu-M.ttf")));
    const auto registered = g_engine->runtime_fonts();
    const auto medium = loia::find_if(registered.begin(), registered.end(), [](const auto &font) { return font.family == "Ubuntu"; });
    REQUIRE(medium != registered.end());
    REQUIRE(medium->bold);
    REQUIRE(!medium->italic);
    CHECK(text_width() != before_width);
    const auto after = document.render(pdf);
    REQUIRE(after);
    // Ordinary score text has UNKNOWN type; drawing must use the same
    // registered Medium face as layout's regular-family fallback.
    CHECK(as_text(after->document).contains("Ubuntu-Medium"));

    // Regular and Light share the same family/bold/italic key but have distinct
    // bytes and PostScript names. A request-only invalidation cannot fix this:
    // the resolved-face cache also has to distinguish their retained identity.
    int regular_id = 0;
    double regular_width = 0;
    constexpr bool light_steps[] = {false, true, false};
    for (const bool light : light_steps) {
        INFO("{}", light ? "Ubuntu Light" : "Ubuntu Regular");
        REQUIRE(g_engine->add_font(engrave::fs::join(fonts, light ? "Ubuntu-L.ttf" : "Ubuntu-R.ttf")));
        const auto snapshot = g_engine->runtime_fonts();
        const auto selected = loia::find_if(snapshot.begin(), snapshot.end(),
                                            [](const auto &font) { return font.family == "Ubuntu" && !font.bold && !font.italic; });
        REQUIRE(selected != snapshot.end());
        const double width = text_width();
        if (light) {
            CHECK(selected->id != regular_id);
            CHECK(width != regular_width);
        } else if (regular_id == 0) {
            regular_id = selected->id;
            regular_width = width;
        } else {
            CHECK(selected->id == regular_id);
            CHECK(width == regular_width);
        }
        const auto rendered = document.render(pdf);
        REQUIRE(rendered);
        const auto text = as_text(rendered->document);
        CHECK(text.contains("Ubuntu"));
        CHECK(!text.contains("Ubuntu-Medium"));
        if (light) {
            CHECK(text.contains("Ubuntu-Light"));
        } else {
            CHECK(!text.contains("Ubuntu-Light"));
        }
    }
}

TEST("RuntimeAssets/InitialEngineFontIsListedInMetadata") {
    const loia::String font = engrave::fs::join(engrave::runtime::test::g_assets, "fonts/edwin/Edwin-Roman.otf");
    const loia::String score = engrave::runtime::test::corpus_file("ghost_note.mscx");
    REQUIRE(!score.empty());
    const auto arguments =
        loia::Vec<loia::String>::of("--assets=" + engrave::runtime::test::g_assets, "--render=" + score,
                                    "--out=" + engrave::fs::temp_directory_path().value(), "--test-startup-font=" + font);
    CHECK(engrave::runtime::test::run_probe(arguments) == 0);
}

extern "C++" int main(int argc, char **argv) {
    // The tests share one Engine, so they run serially unless a later `-j` among the forwarded flags overrides this default.
    static char jobs_flag[] = "-j";
    static char jobs_value[] = "1";
    loia::Vec<char *> runner_args;
    runner_args.push_back(argv[0]);
    runner_args.push_back(jobs_flag);
    runner_args.push_back(jobs_value);
    loia::String assets;
    for (int i = 1; i < argc; ++i) {
        const loia::StrView argument = argv[i];
        if (argument.starts_with("--assets=")) {
            assets = loia::String(argument.substr(9));
        } else if (argument.starts_with("--corpus=")) {
            collect(argument.substr(9));
        } else if (argument.starts_with("--soundfont=")) {
            engrave::runtime::test::g_soundfonts.push_back(
                engrave::fs::absolute(argument.substr(12)).value_or(loia::String(argument.substr(12))));
        } else if (argument.starts_with("--native-fonts=")) {
            engrave::runtime::test::g_native_fonts = loia::String(argument.substr(15));
        } else {
            runner_args.push_back(argv[i]);
        }
    }
    if (engrave::runtime::test::g_soundfonts.empty()) {
        if (auto env = loia::env::get("MUSIC_MCP_SOUNDFONT"))
            engrave::runtime::test::g_soundfonts.push_back(engrave::fs::absolute(*env).value_or(loia::move(*env)));
    }
    engrave::runtime::test::g_self = engrave::fs::absolute(argv[0]).value_or(loia::String(argv[0]));
    engrave::runtime::test::g_assets = assets;
    if (engrave::runtime::test::g_corpus.empty()) {
        constexpr const char *candidates[] = {"fixtures/golden", "../fixtures/golden", "../../fixtures/golden"};
        for (const char *candidate : candidates) {
            if (engrave::fs::is_directory(candidate)) {
                collect(candidate);
                break;
            }
        }
    }
    engrave::EngineOptions options;
    options.resources = assets;
    options.soundfonts = engrave::runtime::test::g_soundfonts;
    auto engine = engrave::Engine::create(options);
    if (!engine) {
        loia::eprintln("Engine::create: {} (pass --assets=<resources>)", engine.error().message);
        return 1;
    }
    engrave::runtime::test::set_engine(loia::move(*engine));
    g_initial_soundfonts = engrave::runtime::test::g_engine->capabilities().soundfonts;
    int result = loia::test::run_all(static_cast<int>(runner_args.size()), runner_args.data());
    engrave::runtime::test::set_engine(loia::nullopt);
    for (const auto &path : engrave::runtime::test::g_retained_for_cleanup) {
        if (engrave::fs::exists(path)) {
            loia::eprintln("retained SoundFont survived Engine teardown: {}", path);
            result = 1;
        }
    }
    return result;
}
