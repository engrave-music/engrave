// SPDX-License-Identifier: GPL-3.0-only
module engrave.test_env;

import loia;
import engrave.fs;
#if defined(TEST_HAS_ENGRAVING)
import engrave.engraving.dom;
import engrave.internal;
import engrave.engraving.test_utils;
#endif

namespace engrave::runtime::test {

namespace {
#if defined(TEST_HAS_ENGRAVING)
loia::Optional<loia::Box<engrave::runtime::EngineContext>> s_context;
#endif

bool is_valid_assets_dir(loia::StrView p) {
    return engrave::fs::is_regular_file(engrave::fs::join(p, "engraving", "instruments/instruments.xml"));
}

bool is_valid_engraving_data_dir(loia::StrView p) {
    return engrave::fs::is_directory(engrave::fs::join(p, "playback", "playbackeventsrenderer_data")) ||
           engrave::fs::is_directory(engrave::fs::join(p, "playback", "playbackmodel_data"));
}

loia::String normalize_path(loia::StrView p) {
    if (auto canonical = engrave::fs::canonical(p)) {
        return loia::move(*canonical);
    }
    if (auto absolute = engrave::fs::absolute(p)) {
        return loia::move(*absolute);
    }
    return loia::String(engrave::fs::to_generic(p));
}

} // namespace

loia::String find_assets_dir(loia::StrView hint) {
    // 1. Explicit hint from command line (--assets=...)
    if (!hint.empty()) {
        if (is_valid_assets_dir(hint)) {
            return normalize_path(hint);
        }
    }

    // 2. Standard project environment variable
    if (const auto env = loia::env::get("MUSIC_MCP_RESOURCES")) {
        if (is_valid_assets_dir(*env)) {
            return normalize_path(*env);
        }
    }

    // 3. Relative paths from current working directory
    constexpr loia::Array<loia::StrView, 3> asset_candidates = {
        loia::StrView(".runtime/assets"),
        loia::StrView("../.runtime/assets"),
        loia::StrView("../../.runtime/assets"),
    };
    for (const loia::StrView candidate : asset_candidates) {
        if (is_valid_assets_dir(candidate)) {
            return normalize_path(candidate);
        }
    }

    return {};
}

loia::String find_engraving_data_dir(loia::StrView hint) {
    // 1. Explicit hint from command line (--engraving-data=... or --data-root=...)
    if (!hint.empty()) {
        if (is_valid_engraving_data_dir(hint)) {
            return normalize_path(hint);
        }
    }

    // 2. Environment variables
    if (const auto env = loia::env::get("ENGRAVING_TESTS_DATA_ROOT")) {
        if (is_valid_engraving_data_dir(*env)) {
            return normalize_path(*env);
        }
    }
    if (const auto env = loia::env::get("MUSE_TEST_DATA_ROOT")) {
        if (is_valid_engraving_data_dir(*env)) {
            return normalize_path(*env);
        }
    }

    // 3. Upward from the executable: a binary staged inside an engine or host checkout (build/<dir>/).
    //    No checkout path is compiled in, so binaries stay relocatable and cacheable across worktrees.
    constexpr loia::Array<loia::StrView, 2> checkout_data_dirs = {
        loia::StrView("engrave/tests/score"),
        loia::StrView("vendor/engrave/engrave/tests/score"),
    };
    if (auto exe = loia::env::exe_path()) {
        loia::String dir = engrave::fs::lexically_normal(engrave::fs::parent(*exe));
        while (!dir.empty()) {
            for (const loia::StrView rel : checkout_data_dirs) {
                const loia::String candidate = engrave::fs::join(dir, rel);
                if (is_valid_engraving_data_dir(candidate)) {
                    return normalize_path(candidate);
                }
            }
            const loia::StrView up = engrave::fs::parent(dir);
            if (up.size() >= dir.size()) {
                break;
            }
            dir = loia::String(up);
        }
    }

    // 4. Relative paths from current working directory
    constexpr loia::Array<loia::StrView, 5> data_candidates = {
        loia::StrView("engrave/tests/score"),
        loia::StrView("../engrave/tests/score"),
        loia::StrView("vendor/engrave/engrave/tests/score"),
        loia::StrView("../vendor/engrave/engrave/tests/score"),
        loia::StrView("../../vendor/engrave/engrave/tests/score"),
    };
    for (const loia::StrView candidate : data_candidates) {
        if (is_valid_engraving_data_dir(candidate)) {
            return normalize_path(candidate);
        }
    }

    return {};
}

loia::Expected<void, loia::String> setup_test_environment(int *argc, char **argv) {
    loia::String assets_hint;
    loia::String engraving_hint;

    // Static buffer to hold modified strings (e.g. unquoted filter arguments)
    static loia::Vec<loia::String> s_retained_strings;

    if (argc && argv && *argc > 0) {
        loia::Vec<char *> remaining;
        remaining.reserve(static_cast<loia::usize>(*argc) + 1);
        // Reserved up front so retained strings never move once their c_str() is handed out.
        s_retained_strings.reserve(s_retained_strings.size() + static_cast<loia::usize>(*argc));
        remaining.push_back(argv[0]);

        for (int i = 1; i < *argc; ++i) {
            const loia::StrView arg = argv[i] ? loia::StrView(argv[i]) : loia::StrView();
            if (const auto assets = arg.strip_prefix("--assets=")) {
                assets_hint = loia::String(*assets);
            } else if (const auto data = arg.strip_prefix("--engraving-data=")) {
                engraving_hint = loia::String(*data);
            } else if (const auto root = arg.strip_prefix("--data-root=")) {
                engraving_hint = loia::String(*root);
            } else {
                if (const auto filter = arg.strip_prefix("--gtest_filter=")) {
                    if (filter->size() >= 2 && filter->front() == '"' && filter->back() == '"') {
                        s_retained_strings.push_back(loia::String("--gtest_filter=") + filter->substr(1, filter->size() - 2));
                        remaining.push_back(const_cast<char *>(s_retained_strings.back().c_str()));
                        continue;
                    }
                }
                remaining.push_back(argv[i]);
            }
        }
        remaining.push_back(nullptr);

        *argc = static_cast<int>(remaining.size() - 1);
        for (int i = 0; i < *argc; ++i) {
            argv[i] = remaining[static_cast<loia::usize>(i)];
        }
        argv[*argc] = nullptr;
    }
    TestEnvironmentConfig config;
    config.assets_dir = find_assets_dir(assets_hint);
    config.engraving_data_dir = find_engraving_data_dir(engraving_hint);

    return setup_test_environment(config);
}

loia::Expected<void, loia::String> setup_test_environment([[maybe_unused]] const TestEnvironmentConfig &config) {
#if defined(TEST_HAS_ENGRAVING)
    if (config.assets_dir.empty()) {
        return loia::Unexpected(loia::String("Engraving test environment requires assets (.runtime/assets not found). "
                                             "Pass --assets=<path> or set MUSIC_MCP_RESOURCES."));
    }
    if (config.engraving_data_dir.empty()) {
        return loia::Unexpected(loia::String("Engraving test environment requires data root (engrave/tests/score not found). "
                                             "Pass --engraving-data=<path> or set ENGRAVING_TESTS_DATA_ROOT."));
    }

    // 1. The engine context (file system, fonts, engraving services, MusicXML
    //    configuration, instrument templates), torn down by teardown_test_environment().
    auto created = engrave::runtime::EngineContext::create(config.assets_dir);
    if (!created) {
        return loia::Unexpected(loia::move(created.error().message));
    }
    s_context = loia::move(*created);

    // 2. Set MScore test flags
    engrave::score::MScore::test_mode = true;
    engrave::score::MScore::deterministic_ids = true;

    // 3. Configure ScoreRW root path for resolving relative test score paths (e.g. playback/...)
    engrave::score::ScoreRW::set_root_path(config.engraving_data_dir);

    // Configure the context-owned service directly; no mock or leaked service.
    (*s_context)->engraving().configuration->read_external_images = true;

    engrave::score::ScoreRW::set_services(&(*s_context)->engraving());
#endif
    return {};
}

void teardown_test_environment() {
#if defined(TEST_HAS_ENGRAVING)
    engrave::score::ScoreRW::clear_scratch();
    engrave::score::ScoreRW::set_services(nullptr);
    s_context.reset();
#endif
}

} // namespace engrave::runtime::test
