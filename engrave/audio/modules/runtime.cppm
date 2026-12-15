// SPDX-License-Identifier: GPL-3.0-only
export module engrave.audio:runtime;

import :types;
import loia;
import engrave.base;
import engrave.mpe;

export namespace engrave::base::audio {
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
} // namespace engrave::base::audio

#ifdef ENGRAVE_PLAYBACK_HARNESS

export namespace engrave::base::audio::test {
struct AllocationMetrics {
    enum Operation { OP_NEW, OP_DELETE, OP_MALLOC, OP_REALLOC, OP_FREE, OP_CALLOC, OP_ALIGNED_NEW, OP_COUNT };

    static constexpr unsigned phase_count = 12;
    inline static constexpr const char *names[phase_count] = {"other",  "synth", "render", "encode", "setup",  "teardown",
                                                              "create", "fonts", "flush",  "model",  "tracks", "aux"};
    inline static loia::Atomic<unsigned> phase{0};
    inline static loia::Atomic<bool> enabled{false};
    inline static loia::Atomic<loia::u64> counts[phase_count][OP_COUNT]{};

    static inline void count(Operation op) noexcept {
        if (enabled.load(loia::MemoryOrder::Relaxed)) {
            const unsigned index = phase.load(loia::MemoryOrder::Relaxed);
            if (index >= phase_count) loia::panic("AllocationMetrics phase out of range");
            counts[index][op].fetch_add(1, loia::MemoryOrder::Relaxed);
        }
    }
};
} // namespace engrave::base::audio::test
#endif

export namespace engrave::base::audio {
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
    loia::usize synth_threads = 0, synth_tracks = 0;

    static inline bool enabled() {
        static const bool value = loia::env::has("ENGRAVE_AUDIO_TIMING");
        return value;
    }

    static inline OfflineTiming &current() {
        static thread_local OfflineTiming value;
        return value;
    }
};

struct OfflineTimer {
private:
    double &total_;
    loia::TimePoint start_{};
#ifdef ENGRAVE_PLAYBACK_HARNESS
    unsigned previous_phase_ = 0;
#endif
public:
    inline explicit OfflineTimer(double &total) : total_(total) {
#ifdef ENGRAVE_PLAYBACK_HARNESS
        auto &t = OfflineTiming::current();
        const double *fields[] = {nullptr,   &t.synth, &t.render, &t.encode, &t.setup,  &t.teardown,
                                  &t.create, &t.fonts, &t.flush,  &t.model,  &t.tracks, &t.aux};
        unsigned phase = 0;
        for (unsigned i = 1; i < test::AllocationMetrics::phase_count; ++i)
            if (&total == fields[i]) phase = i;
        previous_phase_ = test::AllocationMetrics::phase.exchange(phase);
#endif
        if (OfflineTiming::enabled()) start_ = loia::SteadyClock::now();
    }

    inline ~OfflineTimer() {
#ifdef ENGRAVE_PLAYBACK_HARNESS
        test::AllocationMetrics::phase.store(previous_phase_);
#endif
        if (OfflineTiming::enabled()) total_ += (loia::SteadyClock::now() - start_).as_s_f64();
    }
};

struct OfflineTimingReport {
    inline OfflineTimingReport() { OfflineTiming::current() = {}; }

    ~OfflineTimingReport();
};
} // namespace engrave::base::audio

// This header and every call site are absent from ordinary production builds.
#ifdef ENGRAVE_PLAYBACK_HARNESS

export namespace engrave::base::audio::test {
struct PlaybackCapture {
    // Dump A of each export track, from the flat store (with its per-note dumps), in export order
    inline static loia::UniqueFn<void(loia::u64, const loia::String &, const mpe::TrackEvents &) const> track;
    inline static loia::UniqueFn<void(loia::StrView) const> synth;
    inline static loia::HashMap<const void *, unsigned> ids;

    static inline unsigned id(const void *source) {
        auto [it, inserted] = ids.emplace(source, static_cast<unsigned>(ids.size()));
        return it->second;
    }

    // Record the arguments passed to the actual call, never a parallel description.
    template <typename Function, typename Synth, typename... Args>
    static auto setup_call(const void *source, const char *name, Function function, Synth *fluid, Args... args) {
        if (synth) {
            loia::StrBuf out;
            loia::format_to(out, "setup {} {}", id(source), name);
            const auto argument = [&](auto value) {
                out.push_back(' ');
                using T = decltype(value);
                if constexpr (loia::is_same_v<T, loia::nullptr_t>) {
                    out.append("null");
                } else if constexpr (loia::is_convertible_v<T, const char *>) {
                    const char *str = value;
                    out.push_back('"');
                    if (str) {
                        for (; *str != '\0'; ++str) {
                            if (*str == '\\' || *str == '"') {
                                out.push_back('\\');
                            }
                            out.push_back(*str);
                        }
                    }
                    out.push_back('"');
                } else {
                    loia::format_to(out, "{}", +value);
                }
            };
            (argument(args), ...);
            out.push_back('\n');
            synth(out.view());
        }
        return function(fluid, args...);
    }
};
} // namespace engrave::base::audio::test
#endif

export namespace engrave::base::audio::engine {
struct WorkerPoolResult {
    enum class Status : loia::u8 {
        Completed,
        Cancelled,
        Error,
    };

    Status status = Status::Completed;
    loia::String error;

    inline bool completed() const noexcept { return status == Status::Completed; }

    inline bool cancelled() const noexcept { return status == Status::Cancelled; }

    inline bool failed() const noexcept { return status == Status::Error; }
};

namespace detail {
struct WorkerPoolState {
    loia::Vec<loia::Thread> threads;
    loia::Optional<loia::FnRef<loia::Expected<void, loia::String>(loia::usize) const>> task;
    loia::u64 generation = 0;
    loia::usize participants = 0;
    loia::usize count = 0;
    loia::usize next = 0;
    loia::usize running = 0;
    loia::Optional<loia::String> error;
    bool shutdown = false;
};
} // namespace detail

// Persistent threads for fork/join blocks issued by one coordinator thread at a
// time. Threads start on the first block that needs them and are joined by the
// destructor. A block is either run() synchronously, or start()ed and later
// finish()ed or abandon()ed by the same coordinator; at most one block is in
// flight.
struct WorkerPool {
    static constexpr loia::usize k_max_workers = 64;
    using TaskFn = loia::FnRef<loia::Expected<void, loia::String>(loia::usize) const>;

    WorkerPool();
    ~WorkerPool();
    WorkerPool(const WorkerPool &) = delete;
    WorkerPool &operator=(const WorkerPool &) = delete;

    // Runs task(i) for every i in [0, count) on at most `workers` pool threads
    // and returns once every started task has returned. The coordinator runs no
    // task: it waits in waits of at most 1 ms and calls poll() after each one
    // that the block outlasts. Once poll() returns true or a task returns an
    // error, stopping() turns true and unstarted tasks are skipped. Cancellation
    // takes precedence over concurrent worker errors.
    WorkerPoolResult run(loia::usize workers, loia::usize count, TaskFn task, loia::FnRef<bool() const> poll);

    // Starts the same block without waiting and returns true, or returns false
    // with nothing started when no pool thread is available. Panics if a block
    // is already in flight. The target of `task` must outlive the block.
    bool start(loia::usize workers, loia::usize count, TaskFn task);
    // Completes a started block exactly as run() does.
    WorkerPoolResult finish(loia::FnRef<bool() const> poll);
    // Stops a started block, waits for its running tasks and drops any error.
    void abandon() noexcept;

    inline bool in_flight() const noexcept { return in_flight_; }

    // Starts up to `requested` workers (clamped to k_max_workers) and returns
    // the total started count (0 if thread creation failed).
    loia::usize ensure_workers(loia::usize requested);

    // Readable from tasks: the only cross-thread cancellation signal.
    inline bool stopping() const noexcept { return stop_.load(loia::MemoryOrder::Relaxed); }

    loia::usize started_threads() const;
private:
    using State = detail::WorkerPoolState;

    void grow_locked(State &state, loia::usize target);
    void loop(loia::usize index);
    loia::Optional<loia::String> end_block_locked(State &state);

    mutable loia::Mutex<State> state_;
    engrave::base::PollWait drained_;
    loia::CondVar work_cv_;
    loia::Atomic<bool> stop_{false};
    // Coordinator-only.
    bool in_flight_ = false;
};
} // namespace engrave::base::audio::engine

export namespace engrave::base::audio {
// Recursive reverb tails otherwise incur subnormal arithmetic traps. Own only
// the denormal bits on the calling thread so callbacks can use and change the
// rest of the FP state. Worker tasks synchronize both denormal bits and the
// coordinator's active rounding mode per block and restore their own state on
// exit, so persistent workers never depend on pool history.
struct ScopedDenormalGuard {
#if defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64)
    using Register = loia::u32;
    static constexpr Register k_denormal_mask = (1U << 15) | (1U << 6); // FTZ and DAZ
    static constexpr Register k_round_mask = 3U << 13;                  // MXCSR RC
    static constexpr Register k_mode_mask = k_denormal_mask | k_round_mask;

    static Register read() noexcept;
    static void write(Register state) noexcept;
#elif defined(__aarch64__)
    using Register = loia::u64;
    static constexpr Register k_fpcr_fz = 1ULL << 24;
    static constexpr Register k_denormal_mask = k_fpcr_fz;
    static constexpr Register k_round_mask = 3ULL << 22; // FPCR RMode
    static constexpr Register k_mode_mask = k_denormal_mask | k_round_mask;

    static Register read() noexcept;
    static void write(Register fpcr) noexcept;
#endif

    struct Mode {
        int rounding = 0;
#if defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64) || defined(__aarch64__)
        Register hw_mode = k_denormal_mask;
#endif
    };

    static Mode capture_mode() noexcept;
    static void apply_mode(const Mode &target, bool force_denormals) noexcept;

    struct WorkerScope {
        inline explicit WorkerScope(const Mode &target) noexcept : entry_(capture_mode()) { apply_mode(target, true); }

        inline ~WorkerScope() { apply_mode(entry_, false); }

        WorkerScope(const WorkerScope &) = delete;
        WorkerScope &operator=(const WorkerScope &) = delete;

    private:
        Mode entry_;
    };

#if defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64) || defined(__aarch64__)
    static void enable() noexcept;
    void restore() const noexcept;
    ScopedDenormalGuard() noexcept;
    ~ScopedDenormalGuard();

    const Register entry_denormal_mode;
#else
    static inline void enable() noexcept {}

    static inline void restore() noexcept {}

    ScopedDenormalGuard() = default;
    ~ScopedDenormalGuard() = default;
#endif

    // Pins the active render FP mode (denormals + rounding) across synthesis and
    // encoding so mid-render callback rounding changes stay visible to callbacks
    // and survive return without altering serial vs. parallel audio output.
    struct RenderModePin {
        inline explicit RenderModePin(ScopedDenormalGuard &owner) noexcept : guard_(owner) {
            guard_.pinned_mode_ = capture_mode();
            guard_.caller_mode_ = guard_.pinned_mode_;
#if defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64) || defined(__aarch64__)
            guard_.caller_mode_.hw_mode = (guard_.caller_mode_.hw_mode & ~k_denormal_mask) | guard_.entry_denormal_mode;
#endif
            guard_.pinned_ = true;
        }

        inline ~RenderModePin() {
            guard_.pinned_ = false;
            apply_mode(guard_.caller_mode_, true);
        }

        RenderModePin(const RenderModePin &) = delete;
        RenderModePin &operator=(const RenderModePin &) = delete;

    private:
        ScopedDenormalGuard &guard_;
    };

    // Hands the caller's own mode back while a user callback runs.
    struct Suspend {
        inline explicit Suspend(ScopedDenormalGuard &owner) noexcept : guard_(owner) {
            if (guard_.pinned_)
                apply_mode(guard_.caller_mode_, false);
            else
                guard_.restore();
        }

        inline ~Suspend() {
            if (guard_.pinned_) {
                guard_.caller_mode_ = capture_mode();
#if defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64) || defined(__aarch64__)
                guard_.caller_mode_.hw_mode = (guard_.caller_mode_.hw_mode & ~k_denormal_mask) | guard_.entry_denormal_mode;
#endif
                apply_mode(guard_.pinned_mode_, true);
            } else {
                guard_.enable();
            }
        }

        Suspend(const Suspend &) = delete;
        Suspend &operator=(const Suspend &) = delete;

    private:
        ScopedDenormalGuard &guard_;
    };

    ScopedDenormalGuard(const ScopedDenormalGuard &) = delete;
    ScopedDenormalGuard &operator=(const ScopedDenormalGuard &) = delete;

private:
    bool pinned_ = false;
    Mode pinned_mode_;
    Mode caller_mode_;
};
} // namespace engrave::base::audio
