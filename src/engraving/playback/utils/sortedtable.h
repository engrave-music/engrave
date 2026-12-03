// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstddef>

#include <loia/algo.h>
#include <loia/array.h>
#include <loia/utility.h>

#include "global/flatmap.h"

namespace mu::engraving {
// Immutable contiguous lookup. Stable sorting preserves the first initializer for duplicate keys.
template <class K, class V, std::size_t N>
struct SortedTable {
    loia::Array<muse::FlatMapEntry<K, V>, N> entries;

    explicit SortedTable(muse::FlatMapEntry<K, V> (&&values)[N]) {
        for (std::size_t i = 0; i < N; ++i) {
            entries[i] = loia::move(values[i]);
        }
        auto comp = [](const auto &a, const auto &b) noexcept { return loia::Less{}(a.first, b.first); };
        loia::insertion_sort(entries.begin(), entries.end(), comp);
    }

    auto cend() const { return entries.end(); }

    auto end() const { return entries.end(); }

    auto find(const K &key) const {
        auto it = loia::lower_bound(entries.begin(), entries.end(), key,
                                    [](const auto &entry, const K &k) noexcept { return loia::Less{}(entry.first, k); });
        return it != entries.end() && !loia::Less{}(key, it->first) ? it : entries.end();
    }
};

template <class K, class V, std::size_t N>
auto make_sorted_table(muse::FlatMapEntry<K, V> (&&values)[N]) {
    return SortedTable<K, V, N>(loia::move(values));
}

template <class T, std::size_t N>
constexpr auto sorted_values(T (&&values)[N]) {
    loia::Array<T, N> result{};
    for (std::size_t i = 0; i < N; ++i) {
        result[i] = loia::move(values[i]);
    }
    loia::sort(result.begin(), result.end());
    return result;
}
} // namespace mu::engraving
