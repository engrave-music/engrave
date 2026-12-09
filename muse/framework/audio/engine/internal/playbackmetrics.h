// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#ifdef ENGRAVE_PLAYBACK_HARNESS

#include <loia/atomic.h>
#include <loia/io.h>
#include <loia/types.h>

namespace muse::audio::test {
struct AllocationMetrics {
    enum Operation { OP_NEW, OP_DELETE, OP_MALLOC, OP_REALLOC, OP_FREE, OP_CALLOC, OP_ALIGNED_NEW, OP_COUNT };

    static constexpr unsigned phase_count = 12;
    inline static constexpr const char *names[phase_count] = {"other",  "synth", "render", "encode", "setup",  "teardown",
                                                              "create", "fonts", "flush",  "model",  "tracks", "aux"};
    inline static loia::Atomic<unsigned> phase{0};
    inline static loia::Atomic<bool> enabled{false};
    inline static loia::Atomic<loia::u64> counts[phase_count][OP_COUNT]{};

    static void count(Operation op) noexcept {
        if (enabled.load(loia::MemoryOrder::Relaxed)) {
            const unsigned index = phase.load(loia::MemoryOrder::Relaxed);
            if (index >= phase_count) loia::panic("AllocationMetrics phase out of range");
            counts[index][op].fetch_add(1, loia::MemoryOrder::Relaxed);
        }
    }
};
} // namespace muse::audio::test
#endif
