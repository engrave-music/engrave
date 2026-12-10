// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <loia/atomic.h>
#include <loia/expected.h>
#include <loia/fn.h>
#include <loia/optional.h>
#include <loia/string.h>
#include <loia/sync.h>
#include <loia/thread.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "global/pollwait.h"

namespace muse::audio::engine {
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
    muse::PollWait drained_;
    loia::CondVar work_cv_;
    loia::Atomic<bool> stop_{false};
    // Coordinator-only.
    bool in_flight_ = false;
};
} // namespace muse::audio::engine
