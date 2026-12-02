// SPDX-License-Identifier: GPL-3.0-only
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string_view>

#include <gtest/gtest.h>
#include <loia/span.h>
#include <loia/string.h>
#include <loia/utility.h>

#include "core_test_env.h"
#include "global/hashmap.h"
#include "handles_test_fixture.h"
#include "read_test_fixture.h"
#include <engrave/fs.h>

namespace engrave::test {

namespace {

bool looks_like_score(loia::StrView path) {
    static const muse::HashSet<loia::StrView> extensions = {".mscx", ".mscz", ".musicxml", ".mxl", ".mid", ".midi",
                                                            ".gp",   ".gp3",  ".gp4",      ".gp5", ".gpx", ".ptb"};
    return extensions.contains(engrave::fs::extension(path));
}

void collect_corpus(loia::StrView path, std::vector<loia::String> &out) {
    if (engrave::fs::is_directory(path)) {
        auto listed = engrave::fs::list_directory(path);
        if (!listed) return;
        std::vector<loia::String> entries;
        entries.reserve(listed->size());
        for (auto &entry : *listed) entries.push_back(loia::move(entry.path));
        std::sort(entries.begin(), entries.end());
        for (const auto &entry : entries) collect_corpus(entry, out);
        return;
    }
    if (engrave::fs::is_regular_file(path) && looks_like_score(path)) out.emplace_back(path);
}

void clear_gtest_shard_env() {
#ifdef _WIN32
    _putenv("GTEST_TOTAL_SHARDS=");
    _putenv("GTEST_SHARD_INDEX=");
#else
    unsetenv("GTEST_TOTAL_SHARDS");
    unsetenv("GTEST_SHARD_INDEX");
#endif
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
        const std::string anchor =
            R"(<score-partwise version="4.0"><part-list><score-part id="P1"><part-name>P</part-name></score-part></part-list>
<part id="P1"><measure number="1"><note><rest/><duration>4</duration></note></measure></part></score-partwise>)";
        auto opened = engine->open(loia::as_bytes(loia::Span<const char>(anchor.data(), anchor.size())));
        if (!opened) {
            std::fprintf(stderr, "Engine::open (describe anchor): %s\n", opened.error().message.c_str());
            std::exit(1);
        }
        describe_anchor = loia::move(*opened);
    }
    return **describe_anchor;
}

} // namespace engrave::test

int main(int argc, char **argv) {
    // Handles.H13IdsWithDeterministicEngine spawns this binary with --deterministic;
    // clear inherited shard env vars so the single-test child always executes.
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--deterministic") {
            engrave::test::clear_gtest_shard_env();
            break;
        }
    }

    testing::InitGoogleTest(&argc, argv);
    GTEST_FLAG_SET(death_test_style, "threadsafe");

    auto &env = engrave::test::core_env();
    env.program = argv[0];

    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg.starts_with("--assets=")) {
            const auto value = arg.substr(9);
            env.assets = loia::String(value.data(), value.size());
            env.engine_args.emplace_back(arg);
        } else if (arg.starts_with("--golden-corpus=")) {
            const auto value = arg.substr(16);
            engrave::test::collect_corpus(loia::StrView(value.data(), value.size()), env.golden_corpus);
            env.engine_args.emplace_back(arg);
        } else if (arg.starts_with("--inputs-corpus=")) {
            const auto value = arg.substr(16);
            engrave::test::collect_corpus(loia::StrView(value.data(), value.size()), env.inputs_corpus);
        } else if (arg.starts_with("--corpus=")) {
            const auto value = arg.substr(9);
            const loia::StrView path(value.data(), value.size());
            engrave::test::collect_corpus(path, env.golden_corpus);
            engrave::test::collect_corpus(path, env.inputs_corpus);
            env.engine_args.emplace_back(arg);
        } else if (arg.starts_with("--python=")) {
            const auto value = arg.substr(9);
            env.python = loia::String(value.data(), value.size());
        } else if (arg.starts_with("--mnx-out=")) {
            const auto value = arg.substr(10);
            env.mnx_out = loia::String(value.data(), value.size());
        } else if (arg == "--deterministic") {
            env.deterministic = true;
        } else if (arg == "--update-inventory") {
            env.update_inventory = true;
        }
    }

    if (!env.mnx_out.empty()) loia::ignore = engrave::fs::create_directories(env.mnx_out);

    if (!env.assets.empty()) {
        // Failure before binding services must leave startup retryable.
        if (!env.deterministic) {
            auto missing = engrave::Engine::create({.resources = engrave::fs::join(env.assets, "c5-missing-resources")});
            if (missing || missing.error().code != engrave::ErrorCode::NOT_FOUND) {
                std::fprintf(stderr, "C5 startup failure did not leave services unbound\n");
                return 1;
            }
        }
        auto created = engrave::Engine::create({.resources = env.assets, .deterministic_ids = env.deterministic});
        if (!created) {
            std::fprintf(stderr, "Engine::create: %s (pass --assets=<resources>)\n", created.error().message.c_str());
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

    const int result = RUN_ALL_TESTS();

    env.set_engine(loia::nullopt);
    return result;
}
