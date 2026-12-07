// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <exception>

#include <loia/fn.h>
#include <loia/optional.h>
#include <loia/types.h>

namespace mu::engraving {
// Remove from the back: no vector shifts, and unordered_dense erases without a bulk bucket clear.
template <class Container, class Step>
void drain_playback_back(Container &items, const Step &step) {
    while (!items.empty()) {
        if constexpr (requires { typename Container::mapped_type; }) {
            auto back_it = items.end();
            --back_it;
            auto &value = back_it->second;
            if constexpr (requires {
                              value.begin();
                              value.erase(value.begin());
                          }) {
                drain_playback_back(value, step);
            }
        }
        if constexpr (requires { items.pop_back(); }) {
            items.pop_back();
        } else {
            auto back_it = items.end();
            --back_it;
            items.erase(back_it);
        }
        step();
    }
}

// As with PlaybackScore release, finish cleanup before rethrowing a latched cancellation.
template <class Release>
void release_playback_polled(loia::Optional<loia::FnRef<void()>> checkpoint, Release release) {
    std::exception_ptr error;
    const auto poll = [&] {
        if (checkpoint && !error) {
            try {
                (*checkpoint)();
            } catch (...) {
                error = std::current_exception();
            }
        }
    };
    loia::usize remaining = 4096;
    poll();
    release([&] {
        if (--remaining == 0) {
            poll();
            remaining = 4096;
        }
    });
    poll();
    if (error) std::rethrow_exception(error);
}
} // namespace mu::engraving
