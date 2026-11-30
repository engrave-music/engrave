#pragma once

#include <cstdlib>

#include <base/algo.h>
#include <base/thread.h>
#include <base/traits.h>

namespace music {
inline constexpr base::usize k_max_worker_threads = 64;

// Threads for one render's parallel work (audio synthesis and encoding, PNG
// deflate), from EngineOptions::audio_threads: 0 picks one thread per spare
// core, at most 8. ENGRAVE_AUDIO_THREADS, when a positive integer, overrides
// the configured value.
inline base::usize render_worker_threads(int configured) {
    if (const char *text = std::getenv("ENGRAVE_AUDIO_THREADS")) {
        char *end = nullptr;
        const long value = std::strtol(text, &end, 10);
        if (end != text && *end == '\0' && value > 0)
            configured = static_cast<int>(base::min<long>(value, static_cast<long>(k_max_worker_threads)));
    }
    if (configured > 0) return base::min<base::usize>(static_cast<base::usize>(configured), k_max_worker_threads);
    const base::u32 cores = base::Thread::hardware_concurrency();
    return base::clamp<base::usize>(cores > 1 ? cores - 1 : 1, 1, 8);
}
} // namespace music
