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

#include <algorithm>
#include <array>
#include <functional>
#include <iterator>
#include <ranges>
#include <vector>

#include "flatset.h"
#include "sortedrange.h"

namespace muse {
static constexpr size_t nidx = static_cast<size_t>(-1);

// vector
template <typename T>
inline bool contains(const std::vector<T> &vec, const T &v) {
    return std::find(vec.cbegin(), vec.cend(), v) != vec.cend();
}

template <typename T, typename Predicate>
inline bool contains_if(const std::vector<T> &vec, Predicate &&pred) {
    return std::find_if(vec.cbegin(), vec.cend(), std::forward<Predicate>(pred)) != vec.cend();
}

template <typename T>
inline T value(const std::vector<T> &vec, size_t idx) {
    if (idx < vec.size()) {
        return vec.at(idx);
    }

    if constexpr (std::is_pointer<T>::value) {
        return nullptr;
    } else {
        return T();
    }
}

template <typename T>
inline bool remove(std::vector<T> &vec, const T &v) {
    size_t orig_size = vec.size();
    vec.erase(std::remove(vec.begin(), vec.end(), v), vec.end());
    return orig_size != vec.size();
}

template <typename T, typename Predicate>
inline bool remove_if(std::vector<T> &vec, Predicate p) {
    size_t orig_size = vec.size();
    vec.erase(std::remove_if(vec.begin(), vec.end(), p), vec.end());
    return orig_size != vec.size();
}

template <typename T>
inline void remove_first(std::vector<T> &vec) {
    vec.erase(vec.begin());
}

template <typename T>
inline T take_at(std::vector<T> &vec, size_t idx) {
    T v = value(vec, idx);
    vec.erase(vec.begin() + idx);
    return v;
}

template <typename T>
inline T take_first(std::vector<T> &vec) {
    return take_at(vec, 0);
}

template <typename T>
inline T take_last(std::vector<T> &vec) {
    return take_at(vec, vec.size() - 1);
}

template <typename T>
inline void swap_items_at(std::vector<T> &vec, size_t idx1, size_t idx2) {
    T v1 = vec[idx1];
    vec[idx1] = vec[idx2];
    vec[idx2] = v1;
}

template <typename T>
inline bool move_item(std::vector<T> &vec, size_t old_idx, size_t new_idx) {
    if (old_idx == muse::nidx || old_idx == new_idx) {
        return false;
    }

    new_idx = std::min(vec.size() - 1, new_idx);

    if (old_idx > new_idx) {
        std::rotate(vec.rend() - old_idx - 1, vec.rend() - old_idx, vec.rend() - new_idx);
    } else {
        std::rotate(vec.begin() + old_idx, vec.begin() + old_idx + 1, vec.begin() + new_idx + 1);
    }

    return true;
}

template <typename T>
std::vector<T> mid(const std::vector<T> &c, size_t pos, int alength = -1) {
    if (c.empty()) {
        return std::vector<T>();
    }

    size_t end = 0;
    if (alength < 0) {
        end = c.size();
    } else {
        end = pos + static_cast<size_t>(alength);
    }

    if (end > (c.size())) {
        end = c.size();
    }

    if (end == 0) {
        return std::vector<T>();
    }

    if (pos >= end) {
        return std::vector<T>();
    }

    std::vector<T> sub(c.begin() + pos, c.begin() + end);
    return sub;
}

template <typename T>
inline void join(std::vector<T> &l1, const std::vector<T> &l2) {
    l1.insert(l1.end(), l2.begin(), l2.end());
}

template <typename T, size_t size>
inline bool contains(const std::array<T, size> &s, const T &v) {
    return std::find(s.begin(), s.end(), v) != s.cend();
}

template <typename Container, typename T>
inline size_t index_of(const Container &c, const T &v) {
    auto it = std::find(c.cbegin(), c.cend(), v);
    if (it != c.cend()) {
        return std::distance(c.cbegin(), it);
    }
    return muse::nidx;
}

template <typename Container, typename K>
    requires requires(const Container &c, const K &key) {
        { c.find(key) != c.end() } -> std::convertible_to<bool>;
    }
inline bool contains(const Container &c, const K &key) {
    return c.find(key) != c.end();
}

template <typename Map>
inline auto unique_keys(const Map &m) {
    FlatSet<typename Map::key_type> result;
    for (const auto &entry : m) {
        result.insert(entry.first);
    }
    return result;
}

template <typename Map, typename K = typename Map::key_type>
inline auto values(const Map &m, const K &key) -> std::vector<typename Map::mapped_type> {
    std::vector<typename Map::mapped_type> result;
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
inline auto values(const Map &m) -> std::vector<typename Map::mapped_type> {
    std::vector<typename Map::mapped_type> result;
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
inline size_t remove_if(Map &c, Predicate pred) {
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
        auto v = std::move(it->second);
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
        return std::ranges::upper_bound(c, k, std::ranges::less{}, [](const auto &entry) -> const auto & { return entry_key(entry); });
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
    return bound == c.begin() ? c.end() : std::prev(bound);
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
