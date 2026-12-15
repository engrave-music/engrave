// SPDX-License-Identifier: GPL-3.0-only
export module engrave.test_output;

import loia;
import engrave;
import engrave.fs;

// Shared fixtures of the output tests (render and audio): the Engine, the corpus
// and the SoundFonts, all created once in each binary's main() because a process
// has one Engine.

export namespace engrave::runtime::test {

extern loia::Optional<loia::Box<engrave::Engine>> g_engine_storage;
extern engrave::Engine *g_engine;
void set_engine(loia::Optional<loia::Box<engrave::Engine>> replacement);

// Replaces the suite's singleton, restoring the default policy on exit.
struct ManagedTestEngine {
    explicit ManagedTestEngine(loia::Vec<loia::String> startup);
    ~ManagedTestEngine();
};

extern loia::Vec<loia::String> g_corpus;
extern loia::Vec<loia::String> g_soundfonts;
extern loia::Vec<loia::String> g_retained_for_cleanup;
extern loia::String g_assets;
extern loia::String g_self;

// The corpus file with this name, or an empty path when the corpus has none.
loia::String corpus_file(loia::StrView name);
// The probe binary beside this test binary.
loia::String probe_binary();
// Runs the probe beside this binary with these arguments and returns its exit code.
int run_probe(const loia::Vec<loia::String> &arguments);

} // namespace engrave::runtime::test
