// SPDX-License-Identifier: GPL-3.0-only
#pragma once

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

// As with PlaybackScore release, finish cleanup before reporting a latched cancellation.
// Returns false if checkpoint returned true during drain; true otherwise.
template <class Release>
bool release_playback_polled(loia::Optional<loia::FnRef<bool()>> checkpoint, Release release) {
    bool cancelled = false;
    const auto poll = [&] {
        if (checkpoint && !cancelled && (*checkpoint)()) {
            cancelled = true;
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
    return !cancelled;
}
} // namespace mu::engraving
