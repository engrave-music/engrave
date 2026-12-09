// SPDX-License-Identifier: GPL-3.0-only
#include <loia/algo.h>
#include <loia/env.h>
#include <loia/hash_map.h>
#include <loia/io.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/test.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "core_test_env.h"
#include "handles_test_fixture.h"
#include "read_test_fixture.h"
#include <engrave/fs.h>

namespace engrave::test {

namespace {

bool looks_like_score(loia::StrView path) {
    static constexpr loia::StrView entries[] = {".mscx", ".mscz", ".musicxml", ".mxl", ".mid", ".midi",
                                                ".gp",   ".gp3",  ".gp4",      ".gp5", ".gpx", ".ptb"};
    static const auto extensions = loia::HashSet<loia::StrView>::from_span(entries);
    return extensions.contains(engrave::fs::extension(path));
}

void collect_corpus(loia::StrView path, loia::Vec<loia::String> &out) {
    if (engrave::fs::is_directory(path)) {
        auto listed = engrave::fs::list_directory(path);
        if (!listed) return;
        loia::Vec<loia::String> entries;
        entries.reserve(listed->size());
        for (auto &entry : *listed) entries.push_back(loia::move(entry.path));
        loia::sort(entries.begin(), entries.end(),
                   [](const loia::String &a, const loia::String &b) noexcept { return a.view() < b.view(); });
        for (const auto &entry : entries) collect_corpus(entry, out);
        return;
    }
    if (engrave::fs::is_regular_file(path) && looks_like_score(path)) out.emplace_back(path);
}

// The runner shards through Bazel's TEST_* variables; the legacy GTEST_* names are cleared too in case a wrapper still exports them.
void clear_shard_env() {
    loia::ignore = loia::env::unset("TEST_TOTAL_SHARDS");
    loia::ignore = loia::env::unset("TEST_SHARD_INDEX");
    loia::ignore = loia::env::unset("GTEST_TOTAL_SHARDS");
    loia::ignore = loia::env::unset("GTEST_SHARD_INDEX");
}

} // namespace

CoreTestEnv &core_env() {
    static CoreTestEnv env;
    return env;
}

void CoreTestEnv::set_engine(loia::Optional<loia::Box<engrave::Engine>> replacement) {
    describe_anchor.reset();
    engine_storage = loia::move(replacement);
    engine = engine_storage ? engine_storage->get() : nullptr;
    handles_test::g_engine = engine;
    read_test::g_engine = engine;
}

engrave::Document &CoreTestEnv::ensure_describe_anchor() {
    if (!describe_anchor) {
        constexpr loia::StrView anchor =
            R"(<score-partwise version="4.0"><part-list><score-part id="P1"><part-name>P</part-name></score-part></part-list>
<part id="P1"><measure number="1"><note><rest/><duration>4</duration></note></measure></part></score-partwise>)";
        auto opened = engine->open(loia::as_bytes(loia::Span<const char>(anchor.data(), anchor.size())));
        if (!opened) {
            loia::eprintln("Engine::open (describe anchor): {}", opened.error().message);
            loia::panic("describe anchor failed to open");
        }
        describe_anchor = loia::move(*opened);
    }
    return **describe_anchor;
}

} // namespace engrave::test

int main(int argc, char **argv) {
    // Handles/H13IdsWithDeterministicEngine spawns this binary with --deterministic;
    // clear inherited shard env vars so the single-test child always executes.
    for (int i = 1; i < argc; ++i) {
        if (loia::StrView(argv[i]) == "--deterministic") {
            engrave::test::clear_shard_env();
            break;
        }
    }

    auto &env = engrave::test::core_env();
    env.program = loia::String(loia::StrView(argv[0]));

    // Shared engine state requires sequential execution by default; an explicit later -j/--jobs overrides it.
    static char jobs_flag[] = "-j";
    static char jobs_value[] = "1";
    loia::Vec<char *> runner_args;
    runner_args.push_back(argv[0]);
    runner_args.push_back(jobs_flag);
    runner_args.push_back(jobs_value);

    for (int i = 1; i < argc; ++i) {
        const loia::StrView arg = argv[i];
        if (arg.starts_with("--assets=")) {
            env.assets = loia::String(arg.substr(9));
            env.engine_args.emplace_back(arg);
        } else if (arg.starts_with("--golden-corpus=")) {
            engrave::test::collect_corpus(arg.substr(16), env.golden_corpus);
            env.engine_args.emplace_back(arg);
        } else if (arg.starts_with("--inputs-corpus=")) {
            engrave::test::collect_corpus(arg.substr(16), env.inputs_corpus);
        } else if (arg.starts_with("--corpus=")) {
            const loia::StrView path = arg.substr(9);
            engrave::test::collect_corpus(path, env.golden_corpus);
            engrave::test::collect_corpus(path, env.inputs_corpus);
            env.engine_args.emplace_back(arg);
        } else if (arg.starts_with("--python=")) {
            env.python = loia::String(arg.substr(9));
        } else if (arg.starts_with("--mnx-out=")) {
            env.mnx_out = loia::String(arg.substr(10));
        } else if (arg == "--deterministic") {
            env.deterministic = true;
        } else if (arg == "--update-inventory") {
            env.update_inventory = true;
        } else {
            runner_args.push_back(argv[i]);
        }
    }

    if (!env.mnx_out.empty()) loia::ignore = engrave::fs::create_directories(env.mnx_out);

    if (!env.assets.empty()) {
        // Failure before binding services must leave startup retryable.
        if (!env.deterministic) {
            auto missing = engrave::Engine::create({.resources = engrave::fs::join(env.assets, "c5-missing-resources")});
            if (missing || missing.error().code != engrave::ErrorCode::NOT_FOUND) {
                loia::eprintln("C5 startup failure did not leave services unbound");
                return 1;
            }
        }
        auto created = engrave::Engine::create({.resources = env.assets, .deterministic_ids = env.deterministic});
        if (!created) {
            loia::eprintln("Engine::create: {} (pass --assets=<resources>)", created.error().message);
            return 1;
        }
        env.set_engine(loia::move(*created));
    }

    handles_test::g_program = env.program;
    handles_test::g_assets = env.assets;
    handles_test::g_corpus = env.golden_corpus;
    handles_test::g_engine_args = env.engine_args;
    handles_test::g_deterministic = env.deterministic;
    handles_test::g_update_inventory = env.update_inventory;

    read_test::g_assets = env.assets;
    read_test::g_corpus = env.inputs_corpus;

    const int result = loia::test::run_all(static_cast<int>(runner_args.size()), runner_args.data());

    env.set_engine(loia::nullopt);
    return result;
}
