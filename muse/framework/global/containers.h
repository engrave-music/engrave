/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#pragma once

#include <loia/algo.h>
#include <loia/array.h>
#include <loia/flat_set.h>
#include <loia/traits.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "sortedrange.h"

namespace muse {
inline constexpr loia::usize nidx = static_cast<loia::usize>(-1);

// loia::Vec
template <typename T>
inline bool contains(const loia::Vec<T> &vec, const T &v) {
    return loia::find(vec.cbegin(), vec.cend(), v) != vec.cend();
}

template <typename T>
inline T value(const loia::Vec<T> &vec, loia::usize idx) {
    if (idx < vec.size()) {
        return vec[idx];
    }

    if constexpr (loia::is_pointer_v<T>) {
        return nullptr;
    } else {
        return T();
    }
}

template <typename T, typename U = T>
inline bool remove(loia::Vec<T> &vec, const U &v) {
    return vec.erase_if([&v](const T &item) noexcept(noexcept(item == v)) { return item == v; }) > 0;
}

template <typename T, typename Predicate>
inline bool remove_if(loia::Vec<T> &vec, Predicate p) {
    return vec.erase_if(p) > 0;
}

template <typename T>
inline T take_at(loia::Vec<T> &vec, loia::usize idx) {
    T v = value(vec, idx);
    if (idx < vec.size()) {
        vec.erase(vec.begin() + idx);
    }
    return v;
}

template <typename T>
inline T take_first(loia::Vec<T> &vec) {
    return take_at(vec, 0);
}

template <typename T>
inline T take_last(loia::Vec<T> &vec) {
    return take_at(vec, vec.size() - 1);
}

template <typename T>
inline void swap_items_at(loia::Vec<T> &vec, loia::usize idx1, loia::usize idx2) {
    loia::swap(vec[idx1], vec[idx2]);
}

template <typename T>
inline loia::Vec<T> mid(const loia::Vec<T> &c, loia::usize pos, int alength = -1) {
    if (c.empty()) {
        return {};
    }

    loia::usize end = alength < 0 ? c.size() : pos + static_cast<loia::usize>(alength);
    if (end > c.size()) {
        end = c.size();
    }

    if (end == 0 || pos >= end) {
        return {};
    }

    return loia::Vec<T>(c.begin() + pos, c.begin() + end);
}

template <typename T>
inline void join(loia::Vec<T> &l1, const loia::Vec<T> &l2) {
    l1.append_range(l2.as_span());
}

template <typename T, loia::usize size>
inline bool contains(const loia::Array<T, size> &s, const T &v) {
    return loia::find(s.begin(), s.end(), v) != s.end();
}

template <typename Container, typename T>
inline loia::usize index_of(const Container &c, const T &v) {
    if constexpr (requires(decltype(c.cbegin()) a, decltype(c.cbegin()) b) { b - a; }) {
        auto it = loia::find(c.cbegin(), c.cend(), v);
        if (it != c.cend()) {
            return static_cast<loia::usize>(it - c.cbegin());
        }
        return muse::nidx;
    } else {
        loia::usize idx = 0;
        for (auto it = c.cbegin(); it != c.cend(); ++it, ++idx) {
            if (*it == v) {
                return idx;
            }
        }
        return muse::nidx;
    }
}

template <typename Container, typename K>
    requires requires(const Container &c, const K &key) {
        { c.find(key) != c.end() } -> loia::ConvertibleTo<bool>;
    }
inline bool contains(const Container &c, const K &key) {
    return c.find(key) != c.end();
}

template <typename Container, typename T>
    requires(
        !requires(const Container &c, const T &key) { c.find(key); } &&
        requires(const Container &c) {
            c.begin();
            c.end();
        })
inline bool contains(const Container &c, const T &v) {
    return loia::find(c.begin(), c.end(), v) != c.end();
}

template <typename Map>
inline auto unique_keys(const Map &m) {
    loia::FlatSet<typename Map::key_type> result;
    for (const auto &entry : m) {
        result.insert(entry.first);
    }
    return result;
}

template <typename Map, typename K = typename Map::key_type>
inline auto values(const Map &m, const K &key) -> loia::Vec<typename Map::mapped_type> {
    loia::Vec<typename Map::mapped_type> result;
    if constexpr (requires { m.equal_range(key); }) {
        const auto [first, last] = m.equal_range(key);
        for (auto it = first; it != last; ++it) {
            result.push_back(it->second);
        }
    } else if (auto it = m.find(key); it != m.end()) {
        result.push_back(it->second);
    }
    return result;
}

template <typename Map>
inline auto values(const Map &m) -> loia::Vec<typename Map::mapped_type> {
    loia::Vec<typename Map::mapped_type> result;
    result.reserve(m.size());
    for (const auto &p : m) {
        result.push_back(p.second);
    }
    return result;
}

template <typename Map, typename V, typename K>
inline K key(const Map &m, const V &v, const K &def) {
    for (const auto &p : m) {
        if (p.second == v) {
            return p.first;
        }
    }
    return def;
}

template <typename Map, typename V>
inline auto key(const Map &m, const V &v) -> typename Map::key_type {
    for (const auto &p : m) {
        if (p.second == v) {
            return p.first;
        }
    }
    typename Map::key_type def{};
    return def;
}

template <typename Map, typename K = typename Map::key_type>
inline auto value(const Map &m, const K &k) -> typename Map::mapped_type {
    auto it = m.find(k);
    if (it != m.end()) {
        return it->second;
    }
    typename Map::mapped_type def{};
    return def;
}

template <typename Map, typename K = typename Map::key_type>
inline auto value(const Map &m, const K &k, const typename Map::mapped_type &def) -> typename Map::mapped_type {
    auto it = m.find(k);
    if (it != m.end()) {
        return it->second;
    }
    return def;
}

template <typename Map, typename T>
inline bool remove(Map &c, const T &k) {
    auto it = c.find(k);
    if (it != c.end()) {
        c.erase(it);
        return true;
    }
    return false;
}

template <typename Map, typename Predicate>
inline loia::usize remove_if(Map &c, Predicate pred) {
    auto old_size = c.size();
    for (auto first = c.begin(); first != c.end();) {
        if (pred(*first)) {
            first = c.erase(first);
        } else {
            ++first;
        }
    }
    return old_size - c.size();
}

template <typename Map, typename K>
inline auto take(Map &m, const K &k) -> typename Map::mapped_type {
    auto it = m.find(k);
    if (it != m.end()) {
        auto v = loia::move(it->second);
        m.erase(it);
        return v;
    }
    typename Map::mapped_type def{};
    return def;
}

//! NOTE: an associative container searches with its own upper_bound; any other key-sorted
//! range of (key, value) entries is binary-searched on the entry key
template <typename Container, typename Key>
inline auto sorted_upper_bound(Container &c, const Key &k) {
    if constexpr (requires { c.upper_bound(k); }) {
        return c.upper_bound(k);
    } else {
        return loia::upper_bound(c.begin(), c.end(), k, [](const Key &key, const auto &entry) noexcept { return key < entry_key(entry); });
    }
}

template <bool Inclusive, typename Container>
    requires(!requires { typename Container::hasher; })
auto find_predecessor(Container &c, const sorted_key_t<Container> &k) {
    auto bound = [&] {
        if constexpr (Inclusive) {
            return sorted_upper_bound(c, k);
        } else {
            return c.lower_bound(k);
        }
    }();
    if (bound == c.begin()) {
        return c.end();
    }
    --bound;
    return bound;
}

template <typename Container>
auto find_less_or_equal(Container &c, const sorted_key_t<Container> &k) {
    return find_predecessor<true>(c, k);
}

template <typename Container>
auto find_less(Container &c, const typename Container::key_type &k) {
    return find_predecessor<false>(c, k);
}

template <typename ForwardIterator>
inline void delete_all(ForwardIterator begin, ForwardIterator end) {
    while (begin != end) {
        delete *begin;
        ++begin;
    }
}

template <typename Container>
inline void delete_all(const Container &c) {
    delete_all(c.begin(), c.end());
}
} // namespace muse
