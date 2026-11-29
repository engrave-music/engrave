// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstddef>

#include <base/algo.h>
#include <base/array.h>
#include <base/utility.h>

#include "global/flatmap.h"

namespace mu::engraving {
// Immutable contiguous lookup. Stable sorting preserves the first initializer for duplicate keys.
template <class K, class V, std::size_t N>
struct SortedTable {
    base::Array<muse::FlatMapEntry<K, V>, N> entries;

    explicit SortedTable(muse::FlatMapEntry<K, V> (&&values)[N]) {
        for (std::size_t i = 0; i < N; ++i) {
            entries[i] = base::move(values[i]);
        }
        auto comp = [](const auto &a, const auto &b) { return base::Less{}(a.first, b.first); };
        base::detail::insertion_sort(entries.begin(), entries.end(), comp);
    }

    auto cend() const { return entries.end(); }

    auto end() const { return entries.end(); }

    auto find(const K &key) const {
        auto it = base::lower_bound(entries.begin(), entries.end(), key,
                                    [](const auto &entry, const K &k) { return base::Less{}(entry.first, k); });
        return it != entries.end() && !base::Less{}(key, it->first) ? it : entries.end();
    }
};

template <class K, class V, std::size_t N>
auto make_sorted_table(muse::FlatMapEntry<K, V> (&&values)[N]) {
    return SortedTable<K, V, N>(base::move(values));
}

template <class T, std::size_t N>
constexpr auto sorted_values(T (&&values)[N]) {
    base::Array<T, N> result{};
    for (std::size_t i = 0; i < N; ++i) {
        result[i] = base::move(values[i]);
    }
    base::sort(result.begin(), result.end());
    return result;
}
} // namespace mu::engraving
