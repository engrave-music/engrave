// SPDX-License-Identifier: GPL-3.0-only
#include "workerpool.h"

#include <loia/algo.h>
#include <loia/io.h>
#include <loia/types.h>
#include <loia/utility.h>

using namespace muse::audio::engine;

WorkerPool::WorkerPool() = default;

WorkerPool::~WorkerPool() {
    abandon();
    loia::Vec<loia::Thread> threads;
    {
        auto state = state_.lock();
        state->shutdown = true;
        threads = loia::move(state->threads);
    }
    work_cv_.notify_all();
    // Explicit join before member destruction so workers exit before state_/work_cv_ are destroyed.
    for (auto &thread : threads) thread.join();
}

loia::usize WorkerPool::started_threads() const { return state_.lock()->threads.size(); }

void WorkerPool::grow_locked(State &state, loia::usize target) {
    target = loia::min(target, k_max_workers);
    while (state.threads.size() < target) {
        auto thread = loia::Thread::try_spawn([this, index = state.threads.size()] { loop(index); });
        if (!thread) break; // Run on the threads the system granted.
        state.threads.push_back(loia::move(*thread));
    }
}

loia::usize WorkerPool::ensure_workers(const loia::usize requested) {
    auto state = state_.lock();
    grow_locked(*state, requested);
    return state->threads.size();
}

void WorkerPool::loop(const loia::usize index) {
    loia::u64 seen = 0;
    auto state = state_.lock();
    for (;;) {
        work_cv_.wait(state, [&](const State &s) { return s.shutdown || (s.generation != seen && index < s.participants); });
        if (state->shutdown) return;
        seen = state->generation;
        const auto task_fn = *state->task;
        while (state->next < state->count && !stop_.load(loia::MemoryOrder::Relaxed)) {
            const loia::usize task = state->next++;
            state.unlock();
            loia::Expected<void, loia::String> res = task_fn(task);
            state = state_.lock();
            if (!res) {
                if (!state->error) state->error = loia::move(res.error());
                stop_.store(true, loia::MemoryOrder::Relaxed);
            }
        }
        if (--state->running == 0) drained_.signal();
    }
}

bool WorkerPool::start(loia::usize workers, const loia::usize count, const TaskFn task) {
    auto state = state_.lock();
    if (in_flight_) loia::panic("WorkerPool::start called while a block is already in flight");
    stop_.store(false, loia::MemoryOrder::Relaxed);
    if (count > 0) {
        workers = loia::clamp<loia::usize>(loia::min(workers, count), 1, k_max_workers);
        grow_locked(*state, workers);
        if (state->threads.empty()) return false;
        state->task = task;
        state->participants = loia::min(workers, state->threads.size());
    }
    state->count = count;
    state->next = 0;
    state->running = state->participants;
    state->error.reset();
    ++state->generation;
    in_flight_ = true;
    state.unlock();
    if (count > 0) work_cv_.notify_all();
    return true;
}

loia::Optional<loia::String> WorkerPool::end_block_locked(State &state) {
    state.task.reset();
    state.participants = 0;
    in_flight_ = false;
    return state.error.take();
}

WorkerPoolResult WorkerPool::finish(const loia::FnRef<bool() const> poll) {
    bool stopped = false;
    auto state = state_.lock();
    while (state->running != 0) {
        drained_.wait(state_, state, [](const State &s) { return s.running == 0; });
        if (state->running == 0 || stopped) continue;
        state.unlock();
        stopped = poll();
        if (stopped) stop_.store(true, loia::MemoryOrder::Relaxed);
        state = state_.lock();
    }
    loia::Optional<loia::String> error = end_block_locked(*state);
    state.unlock();
    // Prioritize cancellation over concurrent worker errors,
    // including when a worker failed before the first poll tick elapsed.
    if (!stopped && error) {
        stopped = poll();
    }
    if (stopped) return {WorkerPoolResult::Status::Cancelled, {}};
    if (error) return {WorkerPoolResult::Status::Error, loia::move(*error)};
    return {WorkerPoolResult::Status::Completed, {}};
}

void WorkerPool::abandon() noexcept {
    if (!in_flight_) return;
    stop_.store(true, loia::MemoryOrder::Relaxed);
    auto state = state_.lock();
    while (state->running != 0) {
        drained_.wait(state_, state, [](const State &s) { return s.running == 0; });
    }
    loia::ignore = end_block_locked(*state);
}

WorkerPoolResult WorkerPool::run(loia::usize workers, const loia::usize count, const TaskFn task, const loia::FnRef<bool() const> poll) {
    if (start(workers, count, task)) return finish(poll);
    for (loia::usize i = 0; i < count; ++i) {
        if (poll()) {
            stop_.store(true, loia::MemoryOrder::Relaxed);
            return {WorkerPoolResult::Status::Cancelled, {}};
        }
        if (auto res = task(i); !res) {
            stop_.store(true, loia::MemoryOrder::Relaxed);
            if (poll()) return {WorkerPoolResult::Status::Cancelled, {}};
            return {WorkerPoolResult::Status::Error, loia::move(res.error())};
        }
    }
    return {WorkerPoolResult::Status::Completed, {}};
}
