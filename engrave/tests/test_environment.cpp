#include "test_environment.h"

#include <loia/box.h>
#include <loia/env.h>
#include <loia/initializer_list.h>
#include <loia/optional.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

#include <engrave/fs.h>

#if defined(TEST_HAS_ENGRAVING)
#include "engrave/src/runtime/engine_context.h"
#include "engraving/dom/mscore.h"
#include "engraving/engravingservices.h"
#include "engraving/internal/engravingconfiguration.h"
#include "utils/scorerw.h"
#endif

namespace music::test {

namespace {
#if defined(TEST_HAS_ENGRAVING)
loia::Optional<loia::Box<music::EngineContext>> s_context;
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
    for (const loia::StrView candidate :
         {loia::StrView(".runtime/assets"), loia::StrView("../.runtime/assets"), loia::StrView("../../.runtime/assets")}) {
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

    // 3. Compile-time definition if specified by the build system
#ifdef ENGRAVING_TESTS_DATA_ROOT
    {
        const loia::StrView p(ENGRAVING_TESTS_DATA_ROOT);
        if (is_valid_engraving_data_dir(p)) {
            return normalize_path(p);
        }
    }
#endif

    // 4. Relative paths from current working directory
    for (const loia::StrView candidate :
         {loia::StrView("src/engraving/tests"), loia::StrView("../src/engraving/tests"),
          loia::StrView("vendor/engrave/src/engraving/tests"), loia::StrView("../vendor/engrave/src/engraving/tests"),
          loia::StrView("../../vendor/engrave/src/engraving/tests")}) {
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
        return loia::Unexpected(loia::String("Engraving test environment requires data root (src/engraving/tests not found). "
                                             "Pass --engraving-data=<path> or set ENGRAVING_TESTS_DATA_ROOT."));
    }

    // 1. The engine context (file system, fonts, engraving services, MusicXML
    //    configuration, instrument templates), torn down by teardown_test_environment().
    auto created = music::EngineContext::create(config.assets_dir);
    if (!created) {
        return loia::Unexpected(loia::move(created.error().message));
    }
    s_context = loia::move(*created);

    // 2. Set MScore test flags
    mu::engraving::MScore::test_mode = true;

    // 3. Configure ScoreRW root path for resolving relative test score paths (e.g. playback/...)
    mu::engraving::ScoreRW::set_root_path(config.engraving_data_dir);

    // Configure the context-owned service directly; no mock or leaked service.
    (*s_context)->engraving().configuration->read_external_images = true;

    mu::engraving::ScoreRW::set_services(&(*s_context)->engraving());
#endif
    return {};
}

void teardown_test_environment() {
#if defined(TEST_HAS_ENGRAVING)
    mu::engraving::ScoreRW::clear_scratch();
    mu::engraving::ScoreRW::set_services(nullptr);
    s_context.reset();
#endif
}

} // namespace music::test
