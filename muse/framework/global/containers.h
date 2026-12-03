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

#include <iterator>
#include <vector>

#include <loia/algo.h>
#include <loia/array.h>
#include <loia/flat_set.h>
#include <loia/traits.h>
#include <loia/utility.h>

#include "sortedrange.h"

namespace muse {
static constexpr size_t nidx = static_cast<size_t>(-1);

// vector
template <typename T>
inline bool contains(const std::vector<T> &vec, const T &v) {
    return loia::find(vec.cbegin(), vec.cend(), v) != vec.cend();
}

template <typename T, typename Predicate>
inline bool contains_if(const std::vector<T> &vec, Predicate &&pred) {
    return loia::find_if(vec.cbegin(), vec.cend(), loia::forward<Predicate>(pred)) != vec.cend();
}

template <typename T>
inline T value(const std::vector<T> &vec, size_t idx) {
    if (idx < vec.size()) {
        return vec.at(idx);
    }

    if constexpr (loia::is_pointer_v<T>) {
        return nullptr;
    } else {
        return T();
    }
}

template <typename T>
inline bool remove(std::vector<T> &vec, const T &v) {
    size_t orig_size = vec.size();
    auto dst = vec.begin();
    for (auto it = vec.begin(); it != vec.end(); ++it) {
        if (!(*it == v)) {
            if (dst != it) {
                *dst = loia::move(*it);
            }
            ++dst;
        }
    }
    vec.erase(dst, vec.end());
    return orig_size != vec.size();
}

template <typename T, typename Predicate>
inline bool remove_if(std::vector<T> &vec, Predicate p) {
    size_t orig_size = vec.size();
    auto dst = vec.begin();
    for (auto it = vec.begin(); it != vec.end(); ++it) {
        if (!p(*it)) {
            if (dst != it) {
                *dst = loia::move(*it);
            }
            ++dst;
        }
    }
    vec.erase(dst, vec.end());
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

    new_idx = loia::min(vec.size() - 1, new_idx);

    T item = loia::move(vec[old_idx]);
    if (old_idx > new_idx) {
        for (size_t i = old_idx; i > new_idx; --i) {
            vec[i] = loia::move(vec[i - 1]);
        }
    } else {
        for (size_t i = old_idx; i < new_idx; ++i) {
            vec[i] = loia::move(vec[i + 1]);
        }
    }
    vec[new_idx] = loia::move(item);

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

template <typename T, loia::usize size>
inline bool contains(const loia::Array<T, size> &s, const T &v) {
    return loia::find(s.begin(), s.end(), v) != s.end();
}

template <typename Container, typename T>
inline size_t index_of(const Container &c, const T &v) {
    auto it = loia::find(c.cbegin(), c.cend(), v);
    if (it != c.cend()) {
        return std::distance(c.cbegin(), it);
    }
    return muse::nidx;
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
