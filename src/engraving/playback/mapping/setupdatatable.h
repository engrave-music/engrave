// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <loia/algo.h>
#include <loia/array.h>
#include <loia/initializer_list.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/types.h>

#include "mpe/playbacksetupdata.h"

namespace mu::engraving {
struct SetupSubCategories {
    loia::Array<muse::mpe::SoundSubCategory, 7> values{};
    unsigned count = 0;

    constexpr SetupSubCategories() = default;

    consteval SetupSubCategories(loia::InitList<muse::mpe::SoundSubCategory> categories) {
        const auto end = loia::copy(categories.begin(), categories.end(), values.begin());
        // Match SoundSubCategories' set ordering and uniqueness.
        loia::sort(values.begin(), end);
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
    loia::StrView id;

    struct {
        muse::mpe::SoundId sound_id;
        muse::mpe::SoundCategory category;
        SetupSubCategories sub_categories{};
    } data;
};

template <loia::usize N>
consteval auto sorted_setup_data(const SetupDataEntry (&entries)[N]) {
    loia::Array<loia::usize, N> order{};
    for (loia::usize i = 0; i < N; ++i) {
        order[i] = i;
    }
    loia::sort(order.begin(), order.end(), [&entries](auto a, auto b) noexcept {
        // Lookup must prefer the first source entry when keys repeat.
        const int cmp = entries[a].id.compare(entries[b].id);
        return cmp == 0 ? a < b : cmp < 0;
    });

    loia::Array<SetupDataEntry, N> sorted{};
    for (loia::usize i = 0; i < N; ++i) {
        sorted[i] = entries[order[i]];
    }
    return sorted;
}

muse::mpe::PlaybackSetupData resolve_setup_data(loia::Span<const SetupDataEntry> entries, loia::StrView id);
} // namespace mu::engraving
