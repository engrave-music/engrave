// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <loia/sync.h>
#include <loia/time.h>
#include <loia/traits.h>
#include <loia/utility.h>

namespace muse {
// A coordinator's bounded wait for state guarded by an external mutex: it
// returns after at most ~1 ms, or earlier once another thread calls signal().
// The waiter re-checks its predicate under the lock, so a signal sent between
// that check and the wait is never lost.
struct PollWait {
    PollWait();
    ~PollWait();
    PollWait(const PollWait &) = delete;
    PollWait &operator=(const PollWait &) = delete;

    // Call with the guarding mutex held, or after releasing it.
    void signal();

    // `guard` must hold `mutex`; it is released during the wait and re-locked before returning.
    template <class T, class Pred>
        requires((!loia::is_void_v<T> && loia::Invocable<Pred &, const T &>) || loia::Invocable<Pred &>)
    void wait([[maybe_unused]] loia::Mutex<T> &mutex, loia::MutexGuard<T> &guard, Pred &&pred) {
#ifdef _WIN32
        if (event_) {
            if (eval_pred(guard, pred)) return;
            guard.unlock();
            wait_win32_unlocked();
            guard = mutex.lock();
            return;
        }
#endif
        loia::ignore = cv_.wait_for(guard, loia::Duration::ms(1), loia::forward<Pred>(pred));
    }
private:
#ifdef _WIN32
    template <class T, class Pred>
    static bool eval_pred(const loia::MutexGuard<T> &guard, Pred &pred) {
        if constexpr (!loia::is_void_v<T>) {
            if constexpr (loia::Invocable<Pred &, const T &>) {
                return static_cast<bool>(loia::invoke(pred, *guard));
            } else {
                return static_cast<bool>(loia::invoke(pred));
            }
        } else {
            return static_cast<bool>(loia::invoke(pred));
        }
    }

    void wait_win32_unlocked();
    // Windows rounds condition-variable timeouts up to the scheduler tick (up to
    // ~15.6 ms); an auto-reset event plus a high-resolution waitable timer keep
    // the 1 ms interval. Null when unavailable, which falls back to the
    // condition variable.
    void *event_ = nullptr, *timer_ = nullptr;
#endif
    loia::CondVar cv_;
};
} // namespace muse
