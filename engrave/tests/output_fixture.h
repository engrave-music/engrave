// Shared fixtures of the output tests (render and audio): the Engine, the corpus
// and the SoundFonts, all created once in each binary's main() because a process
// has one Engine.

#pragma once

#include <base/box.h>
#include <base/optional.h>
#include <base/str_view.h>
#include <base/string.h>
#include <base/vec.h>

#include <engrave/engrave.h>
#include <engrave/fs.h>

namespace music::test {

extern base::Optional<base::Box<engrave::Engine>> g_engine_storage;
extern engrave::Engine *g_engine;
void set_engine(base::Optional<base::Box<engrave::Engine>> replacement);
extern base::Vec<base::String> g_corpus;
extern base::Vec<base::String> g_soundfonts;
extern base::Vec<base::String> g_retained_for_cleanup;
extern base::String g_assets;
extern base::String g_self;

// The corpus file with this name, or an empty path when the corpus has none.
base::String corpus_file(base::StrView name);
// The probe binary beside this test binary.
base::String probe_binary();
// Runs the probe beside this binary with these arguments and returns its exit code.
int run_probe(const base::Vec<base::String> &arguments);

} // namespace music::test
