// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstddef>
#include <initializer_list>

#include <base/algo.h>
#include <base/array.h>
#include <base/span.h>
#include <base/str_view.h>

#include "mpe/playbacksetupdata.h"

namespace mu::engraving {
struct SetupSubCategories {
    base::Array<muse::mpe::SoundSubCategory, 7> values{};
    unsigned count = 0;

    constexpr SetupSubCategories() = default;

    consteval SetupSubCategories(std::initializer_list<muse::mpe::SoundSubCategory> categories) {
        const auto end = base::copy(categories.begin(), categories.end(), values.begin());
        // Match SoundSubCategories' set ordering and uniqueness.
        base::sort(values.begin(), end);
        auto out = values.begin();
        for (auto it = values.begin(); it != end; ++it) {
            if (out == values.begin() || *(out - 1) != *it) {
                *out++ = *it;
            }
        }
        count = static_cast<unsigned>(out - values.begin());
    }
};

struct SetupDataEntry {
    base::StrView id;

    struct {
        muse::mpe::SoundId sound_id;
        muse::mpe::SoundCategory category;
        SetupSubCategories sub_categories{};
    } data;
};

template <std::size_t N>
consteval auto sorted_setup_data(const SetupDataEntry (&entries)[N]) {
    base::Array<std::size_t, N> order{};
    for (std::size_t i = 0; i < N; ++i) {
        order[i] = i;
    }
    base::sort(order.begin(), order.end(), [&entries](auto a, auto b) {
        // Lookup must prefer the first source entry when keys repeat.
        const int cmp = entries[a].id.compare(entries[b].id);
        return cmp == 0 ? a < b : cmp < 0;
    });

    base::Array<SetupDataEntry, N> sorted{};
    for (std::size_t i = 0; i < N; ++i) {
        sorted[i] = entries[order[i]];
    }
    return sorted;
}

muse::mpe::PlaybackSetupData resolve_setup_data(base::Span<const SetupDataEntry> entries, base::StrView id);
} // namespace mu::engraving
