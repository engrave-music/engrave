// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <loia/fn.h>
#include <loia/optional.h>
#include <loia/traits.h>
#include <loia/utility.h>

namespace muse::audio {
// Owner-thread only. The driver catches callback exceptions before entering C
// codecs; inner polls return failure, never unwind through a C callback.
struct OfflineCancellation {
private:
    inline static thread_local loia::Optional<loia::FnRef<bool() const>> s_poll = loia::nullopt;
    loia::Optional<loia::FnRef<bool() const>> previous_;
public:
    enum class Phase { OTHER, PLAYBACK_MODEL, SEQUENCER, SYNTHESIS, ENCODING, EVENT_RELEASE };
    inline static thread_local Phase phase = Phase::OTHER;

    struct EventReleaseScope {
    private:
        Phase previous = loia::exchange(phase, Phase::EVENT_RELEASE);
    public:
        inline ~EventReleaseScope() { phase = previous; }
    };

    struct SequencerScope {
    private:
        Phase previous = loia::exchange(phase, Phase::SEQUENCER);
    public:
        inline ~SequencerScope() { phase = previous; }
    };

    struct EncodingScope {
    private:
        Phase previous = loia::exchange(phase, Phase::ENCODING);
    public:
        inline ~EncodingScope() { phase = previous; }
    };

    struct ModelScope {
    private:
        Phase previous = loia::exchange(phase, Phase::PLAYBACK_MODEL);
    public:
        inline ~ModelScope() { phase = previous; }
    };

    struct SynthesisScope {
    private:
        Phase previous = loia::exchange(phase, Phase::SYNTHESIS);
    public:
        inline ~SynthesisScope() { phase = previous; }
    };

    inline explicit OfflineCancellation(loia::FnRef<bool() const> poll) : previous_(loia::exchange(s_poll, poll)) {}

    template <class F>
        requires(!loia::is_lvalue_reference_v<F> && !loia::SameAs<loia::remove_cvref_t<F>, loia::FnRef<bool() const>>)
    explicit OfflineCancellation(F &&) = delete;

    inline ~OfflineCancellation() { s_poll = previous_; }

    OfflineCancellation(const OfflineCancellation &) = delete;
    OfflineCancellation &operator=(const OfflineCancellation &) = delete;

    static inline bool requested() { return s_poll && (*s_poll)(); }
};
} // namespace muse::audio
