// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstddef>
#include <cstdio>
#include <cstdlib>

#include <base/time.h>

#include "playbackmetrics.h"

namespace muse::audio {
// Owner-thread totals. synth is the wall time of per-track synthesis, serial or
// fanned out; synth_total and synth_max_track sum each track's own time across
// blocks, whichever thread ran it. mix covers summing, the reverb and the master
// stages. A pipelined render overlaps stages: a prefetched block's synth runs
// from its start to its finish, and encode is the encoder thread's own time
// (added after it joins), so the stages can sum to more than the wall time;
// encode_wait is the time the owner spent blocked on the encoder.
struct OfflineTiming {
    double synth = 0, render = 0, encode = 0, setup = 0, teardown = 0, create = 0, fonts = 0, flush = 0, model = 0, tracks = 0, aux = 0;
    double mix = 0, encode_wait = 0;
    double synth_total = 0, synth_max_track = 0;
    std::size_t synth_threads = 0, synth_tracks = 0;

    static bool enabled() {
        static const bool value = std::getenv("ENGRAVE_AUDIO_TIMING") != nullptr;
        return value;
    }

    static OfflineTiming &current() {
        static thread_local OfflineTiming value;
        return value;
    }
};

struct OfflineTimer {
private:
    double &total_;
    base::TimePoint start_{};
#ifdef ENGRAVE_PLAYBACK_HARNESS
    unsigned previous_phase_ = 0;
#endif
public:
    explicit OfflineTimer(double &total) : total_(total) {
#ifdef ENGRAVE_PLAYBACK_HARNESS
        auto &t = OfflineTiming::current();
        const double *fields[] = {nullptr,   &t.synth, &t.render, &t.encode, &t.setup,  &t.teardown,
                                  &t.create, &t.fonts, &t.flush,  &t.model,  &t.tracks, &t.aux};
        unsigned phase = 0;
        for (unsigned i = 1; i < test::AllocationMetrics::phase_count; ++i)
            if (&total == fields[i]) phase = i;
        previous_phase_ = test::AllocationMetrics::phase.exchange(phase);
#endif
        if (OfflineTiming::enabled()) start_ = base::SteadyClock::now();
    }

    ~OfflineTimer() {
#ifdef ENGRAVE_PLAYBACK_HARNESS
        test::AllocationMetrics::phase.store(previous_phase_);
#endif
        if (OfflineTiming::enabled()) total_ += (base::SteadyClock::now() - start_).as_s_f64();
    }
};

struct OfflineTimingReport {
    OfflineTimingReport() { OfflineTiming::current() = {}; }

    ~OfflineTimingReport() {
        if (!OfflineTiming::enabled()) return;
        const auto &t = OfflineTiming::current();
        std::fprintf(stderr, "offline_audio_seconds synth=%.9f mix=%.9f encode=%.9f encode_wait=%.9f\n", t.synth, t.mix, t.encode,
                     t.encode_wait);
        std::fprintf(stderr, "offline_audio_seconds setup=%.9f teardown=%.9f create=%.9f fonts=%.9f flush=%.9f\n", t.setup, t.teardown,
                     t.create, t.fonts, t.flush);
        std::fprintf(stderr, "offline_audio_seconds model=%.9f tracks=%.9f aux=%.9f\n", t.model, t.tracks, t.aux);
        std::fprintf(stderr, "offline_audio_seconds synth_wall=%.9f synth_total=%.9f synth_max_track=%.9f\n", t.synth, t.synth_total,
                     t.synth_max_track);
        std::fprintf(stderr, "offline_audio_synth threads=%llu tracks=%llu\n", static_cast<unsigned long long>(t.synth_threads),
                     static_cast<unsigned long long>(t.synth_tracks));
    }
};
} // namespace muse::audio
