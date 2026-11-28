// Shared fixtures of the output tests (render and audio): the Engine, the corpus
// and the SoundFonts, all created once in each binary's main() because a process
// has one Engine.

#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <engrave/engrave.h>
#include <engrave/fs.h>

namespace music::test {

extern std::unique_ptr<engrave::Engine> g_engine;
extern std::vector<std::string> g_corpus;
extern std::vector<std::string> g_soundfonts;
extern std::vector<std::string> g_retained_for_cleanup;
extern std::string g_assets;
extern std::string g_self;

// The corpus file with this name, or an empty path when the corpus has none.
std::string corpus_file(std::string_view name);
// The probe binary beside this test binary.
std::string probe_binary();
// Runs the probe beside this binary with these arguments and returns its exit code.
int run_probe(const std::vector<std::string> &arguments);

} // namespace music::test
