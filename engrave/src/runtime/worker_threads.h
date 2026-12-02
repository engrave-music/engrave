#pragma once

#include <cstdlib>

#include <loia/algo.h>
#include <loia/env.h>
#include <loia/thread.h>
#include <loia/traits.h>

namespace music {
inline constexpr loia::usize k_max_worker_threads = 64;

// Threads for one render's parallel work (audio synthesis and encoding, PNG
// deflate), from EngineOptions::audio_threads: 0 picks one thread per spare
// core, at most 8. ENGRAVE_AUDIO_THREADS, when a positive integer, overrides
// the configured value.
inline loia::usize render_worker_threads(int configured) {
    if (const auto text = loia::env::get("ENGRAVE_AUDIO_THREADS")) {
        char *end = nullptr;
        const long value = std::strtol(text->c_str(), &end, 10);
        if (end != text->c_str() && *end == '\0' && value > 0)
            configured = static_cast<int>(loia::min<long>(value, static_cast<long>(k_max_worker_threads)));
    }
    if (configured > 0) return loia::min<loia::usize>(static_cast<loia::usize>(configured), k_max_worker_threads);
    const loia::u32 cores = loia::Thread::hardware_concurrency();
    return loia::clamp<loia::usize>(cores > 1 ? cores - 1 : 1, 1, 8);
}
} // namespace music
