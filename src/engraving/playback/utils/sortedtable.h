// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <loia/algo.h>
#include <loia/array.h>
#include <loia/types.h>
#include <loia/utility.h>

namespace mu::engraving {
// Immutable contiguous lookup. Stable sorting preserves the first initializer for duplicate keys.
template <class K, class V, loia::usize N>
struct SortedTable {
    loia::Array<loia::Pair<K, V>, N> entries;

    explicit SortedTable(loia::Pair<K, V> (&&values)[N]) {
        for (loia::usize i = 0; i < N; ++i) {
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

template <class K, class V, loia::usize N>
auto make_sorted_table(loia::Pair<K, V> (&&values)[N]) {
    return SortedTable<K, V, N>(loia::move(values));
}

template <class T, loia::usize N>
constexpr auto sorted_values(T (&&values)[N]) {
    loia::Array<T, N> result{};
    for (loia::usize i = 0; i < N; ++i) {
        result[i] = loia::move(values[i]);
    }
    loia::sort(result.begin(), result.end());
    return result;
}
} // namespace mu::engraving
