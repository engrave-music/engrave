// SPDX-License-Identifier: GPL-3.0-only
// The engine checkout engine tests read their fixtures from, resolved at run time so no checkout
// path is compiled into a test binary: the same binary (and action cache entry) serves every
// worktree and checkout location.
export module engrave.test_source;

import loia;
import engrave.fs;

namespace engrave::test {

namespace {

bool is_engine_root(loia::StrView dir) {
    return engrave::fs::is_directory(engrave::fs::join(dir, "engrave/tests")) &&
           engrave::fs::is_directory(engrave::fs::join(dir, "src/engraving"));
}

loia::String normalized(loia::StrView dir) {
    if (auto canonical = engrave::fs::canonical(dir)) return engrave::fs::to_generic(*canonical);
    return engrave::fs::to_generic(dir);
}

// `dir` itself, or the engine submodule of a host checkout at `dir`.
loia::Optional<loia::String> engine_root_at(loia::StrView dir) {
    if (is_engine_root(dir)) return normalized(dir);
    const loia::String vendored = engrave::fs::join(dir, "vendor/engrave");
    if (is_engine_root(vendored)) return normalized(vendored);
    return loia::nullopt;
}

loia::Optional<loia::String> search_upward(loia::StrView start) {
    auto absolute = engrave::fs::absolute(start);
    if (!absolute) return loia::nullopt;
    loia::String dir = engrave::fs::lexically_normal(*absolute);
    while (!dir.empty()) {
        if (auto found = engine_root_at(dir)) return found;
        const loia::StrView up = engrave::fs::parent(dir);
        if (up.size() >= dir.size()) break;
        dir = loia::String(up);
    }
    return loia::nullopt;
}

loia::String resolve_source_root() {
    // 1. Explicit: tests/gate.py and CI export it. A wrong value fails instead of falling through.
    if (const auto env = loia::env::get("ENGRAVE_TEST_SOURCE_ROOT")) {
        if (auto found = engine_root_at(*env)) return loia::move(*found);
        loia::eprintln("ENGRAVE_TEST_SOURCE_ROOT={} is not an engine checkout (no engrave/tests and src/engraving)", *env);
        loia::panic("invalid ENGRAVE_TEST_SOURCE_ROOT");
    }
    // 2. `bazel run` names the workspace it ran in.
    if (const auto workspace = loia::env::get("BUILD_WORKSPACE_DIRECTORY")) {
        if (auto found = engine_root_at(*workspace)) return loia::move(*found);
    }
    // 3. A binary staged inside the checkout (build/<dir>/), then the working directory.
    if (auto exe = loia::env::exe_path()) {
        if (auto found = search_upward(engrave::fs::parent(*exe))) return loia::move(*found);
    }
    if (auto cwd = engrave::fs::current_path()) {
        if (auto found = search_upward(*cwd)) return loia::move(*found);
    }
    loia::eprintln("cannot locate the engine checkout from the executable or working directory; "
                   "set ENGRAVE_TEST_SOURCE_ROOT to the engine source root");
    loia::panic("engine test source root not found");
}

} // namespace

export const loia::String &source_root() {
    static const loia::String root = resolve_source_root();
    return root;
}

} // namespace engrave::test
