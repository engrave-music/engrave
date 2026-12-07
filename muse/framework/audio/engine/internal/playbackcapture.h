// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// This header and every call site are absent from ordinary production builds.
#ifdef ENGRAVE_PLAYBACK_HARNESS
#include <loia/fmt.h>
#include <loia/hash_map.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/traits.h>
#include <loia/types.h>
#include <loia/unique_fn.h>

#include "mpe/events.h"
#include "mpe/flatevents.h"

namespace muse::audio::test {
struct PlaybackCapture {
    // Dump A of each export track, from the flat store (with its per-note dumps), in export order
    inline static loia::UniqueFn<void(loia::u64, const loia::String &, const mpe::TrackEvents &) const> track;
    inline static loia::UniqueFn<void(loia::StrView) const> synth;
    inline static loia::HashMap<const void *, unsigned> ids;

    static unsigned id(const void *source) {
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
} // namespace muse::audio::test
#endif
