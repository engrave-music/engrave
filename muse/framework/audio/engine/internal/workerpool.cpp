// SPDX-License-Identifier: GPL-3.0-only
#include "workerpool.h"

#include <stdexcept>

#include <loia/algo.h>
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

std::size_t WorkerPool::started_threads() const { return state_.lock()->threads.size(); }

void WorkerPool::grow_locked(State &state, std::size_t target) {
    target = loia::min(target, k_max_workers);
    while (state.threads.size() < target) {
        auto thread = loia::Thread::try_spawn([this, index = state.threads.size()] { loop(index); });
        if (!thread) break; // Run on the threads the system granted.
        state.threads.push_back(loia::move(*thread));
    }
}

std::size_t WorkerPool::ensure_workers(const std::size_t requested) {
    auto state = state_.lock();
    grow_locked(*state, requested);
    return state->threads.size();
}

void WorkerPool::loop(const std::size_t index) {
    std::uint64_t seen = 0;
    auto state = state_.lock();
    for (;;) {
        work_cv_.wait(state, [&](const State &s) { return s.shutdown || (s.generation != seen && index < s.participants); });
        if (state->shutdown) return;
        seen = state->generation;
        const auto task_fn = *state->task;
        while (state->next < state->count && !stop_.load(loia::MemoryOrder::Relaxed)) {
            const std::size_t task = state->next++;
            state.unlock();
            std::exception_ptr error;
            try {
                task_fn(task);
            } catch (...) {
                error = std::current_exception();
            }
            state = state_.lock();
            if (error) {
                if (!state->error) state->error = loia::move(error);
                stop_.store(true, loia::MemoryOrder::Relaxed);
            }
        }
        if (--state->running == 0) drained_.signal();
    }
}

bool WorkerPool::start(std::size_t workers, const std::size_t count, const loia::FnRef<void(std::size_t) const> task) {
    auto state = state_.lock();
    if (in_flight_) throw std::logic_error("WorkerPool::start called while a block is already in flight");
    stop_.store(false, loia::MemoryOrder::Relaxed);
    if (count > 0) {
        workers = loia::clamp<std::size_t>(loia::min(workers, count), 1, k_max_workers);
        grow_locked(*state, workers);
        if (state->threads.empty()) return false;
        state->task = task;
        state->participants = loia::min(workers, state->threads.size());
    }
    state->count = count;
    state->next = 0;
    state->running = state->participants;
    state->error = nullptr;
    ++state->generation;
    in_flight_ = true;
    state.unlock();
    if (count > 0) work_cv_.notify_all();
    return true;
}

std::exception_ptr WorkerPool::end_block_locked(State &state) {
    state.task.reset();
    state.participants = 0;
    in_flight_ = false;
    return loia::exchange(state.error, nullptr);
}

bool WorkerPool::finish(const loia::FnRef<bool() const> poll) {
    bool stopped = false;
    std::exception_ptr poll_error;
    auto state = state_.lock();
    while (state->running != 0) {
        drained_.wait(state_, state, [](const State &s) { return s.running == 0; });
        if (state->running == 0 || stopped) continue;
        state.unlock();
        try {
            stopped = poll();
        } catch (...) {
            poll_error = std::current_exception();
            stopped = true;
        }
        if (stopped) stop_.store(true, loia::MemoryOrder::Relaxed);
        state = state_.lock();
    }
    std::exception_ptr error = end_block_locked(*state);
    state.unlock();
    // Prioritize cancellation and poll exceptions over concurrent worker errors,
    // including when a worker failed before the first poll tick elapsed.
    if (!stopped && error) {
        try {
            stopped = poll();
        } catch (...) {
            poll_error = std::current_exception();
            stopped = true;
        }
    }
    if (poll_error) std::rethrow_exception(poll_error);
    if (stopped) return false;
    if (error) std::rethrow_exception(error);
    return true;
}

void WorkerPool::abandon() noexcept {
    if (!in_flight_) return;
    stop_.store(true, loia::MemoryOrder::Relaxed);
    auto state = state_.lock();
    while (state->running != 0) {
        drained_.wait(state_, state, [](const State &s) { return s.running == 0; });
    }
    end_block_locked(*state);
}

bool WorkerPool::run(std::size_t workers, const std::size_t count, const loia::FnRef<void(std::size_t) const> task,
                     const loia::FnRef<bool() const> poll) {
    if (start(workers, count, task)) return finish(poll);
    for (std::size_t i = 0; i < count; ++i) {
        if (poll()) {
            stop_.store(true, loia::MemoryOrder::Relaxed);
            return false;
        }
        task(i);
    }
    return true;
}
