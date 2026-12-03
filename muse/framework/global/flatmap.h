// SPDX-License-Identifier: GPL-3.0-only
#pragma once

//! NOTE: FlatMap (playback DoD design 4.3). Sorted contiguous (key, value) vector backed by
//! loia::Vec<FlatMapEntry<K, V>>. Compatible with the sorted-range helpers in global/sortedrange.h
//! via two-member aggregate destructuring.

#include <initializer_list>
#include <iterator>
#include <stdexcept>

#include <loia/algo.h>
#include <loia/limits.h>
#include <loia/traits.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "sortedrange.h"

namespace muse {
//! Thrown when a flat playback buffer or an offset in it would leave the uint32 format; the
//! export maps it to RESOURCE_LIMIT. Release builds keep the check
struct StoreLimit {
    const char *message = "playback buffer exceeds uint32 offset limit";
};

template <class T>
    requires loia::is_trivially_copyable_v<T>
using Buf = loia::Vec<T>;

namespace detail {
template <loia::usize ElementSize>
constexpr loia::u32 checked_total(loia::u64 size, loia::u64 count) {
    constexpr loia::u64 limit = loia::max_value<loia::u32>();
    if (size > limit || count > limit - size) {
        throw StoreLimit{};
    }
    const loia::u64 total = size + count;
    if (total > loia::max_value<loia::usize>() / ElementSize) {
        throw StoreLimit{};
    }
    return static_cast<loia::u32>(total);
}
} // namespace detail

template <class T = loia::u8>
constexpr loia::u32 checked_grow(loia::u64 size, loia::u64 count) {
    static_assert(loia::is_trivially_copyable_v<T>);
    return detail::checked_total<sizeof(T)>(size, count);
}

template <class T>
void reserve_checked(Buf<T> &buf, loia::u64 count) {
    buf.reserve(checked_grow<T>(0, count));
}

template <class T, class... Args>
T &emplace_checked(Buf<T> &buf, Args &&...args) {
    loia::ignore = checked_grow<T>(buf.size(), 1);
    return buf.emplace_back(loia::forward<Args>(args)...);
}

//! Aggregate (key, value) entry that stays trivially copyable whenever K and V are, unlike
//! libstdc++'s std::pair which defines user-provided assignment operators
template <class K, class V>
struct FlatMapEntry {
    K first;
    V second;

    bool operator==(const FlatMapEntry &other) const
        noexcept(noexcept(static_cast<bool>(first == other.first)) && noexcept(static_cast<bool>(second == other.second)))
        requires requires(const K &a, const V &b) {
            static_cast<bool>(a == a);
            static_cast<bool>(b == b);
        }
    {
        return static_cast<bool>(first == other.first) && static_cast<bool>(second == other.second);
    }

    bool operator<(const FlatMapEntry &other) const
        noexcept(noexcept(static_cast<bool>(first < other.first)) && noexcept(static_cast<bool>(other.first < first)) &&
                 noexcept(static_cast<bool>(second < other.second)))
        requires requires(const K &a, const V &b) {
            static_cast<bool>(a < a);
            static_cast<bool>(b < b);
        }
    {
        if (static_cast<bool>(first < other.first)) {
            return true;
        }
        if (static_cast<bool>(other.first < first)) {
            return false;
        }
        return static_cast<bool>(second < other.second);
    }
};

template <class K, class V, class Compare = loia::Less>
struct FlatMap {
    using key_type = K;
    using mapped_type = V;
    using value_type = FlatMapEntry<K, V>;
    using key_compare = Compare;
    using Storage = loia::Vec<value_type>;
    using size_type = loia::usize;
    using difference_type = loia::isize;
    using reference = value_type &;
    using const_reference = const value_type &;
    using pointer = value_type *;
    using const_pointer = const value_type *;
    using iterator = typename Storage::iterator;
    using const_iterator = typename Storage::const_iterator;
    using reverse_iterator = std::reverse_iterator<iterator>;
    using const_reverse_iterator = std::reverse_iterator<const_iterator>;

    FlatMap() = default;

    explicit FlatMap(Compare comp) : comp_(loia::move(comp)) {}

    FlatMap(std::initializer_list<value_type> init, Compare comp = Compare{}) : comp_(loia::move(comp)) {
        reserve(init.size());
        for (const value_type &entry : init) {
            insert(entry);
        }
    }

    template <class InputIt>
    FlatMap(InputIt first, InputIt last, Compare comp = Compare{}) : comp_(loia::move(comp)) {
        insert(first, last);
    }

    iterator begin() noexcept { return data_.begin(); }

    const_iterator begin() const noexcept { return data_.begin(); }

    const_iterator cbegin() const noexcept { return data_.cbegin(); }

    iterator end() noexcept { return data_.end(); }

    const_iterator end() const noexcept { return data_.end(); }

    const_iterator cend() const noexcept { return data_.cend(); }

    reverse_iterator rbegin() noexcept { return reverse_iterator(end()); }

    const_reverse_iterator rbegin() const noexcept { return const_reverse_iterator(end()); }

    const_reverse_iterator crbegin() const noexcept { return const_reverse_iterator(cend()); }

    reverse_iterator rend() noexcept { return reverse_iterator(begin()); }

    const_reverse_iterator rend() const noexcept { return const_reverse_iterator(begin()); }

    const_reverse_iterator crend() const noexcept { return const_reverse_iterator(cbegin()); }

    bool empty() const noexcept { return data_.empty(); }

    size_type size() const noexcept { return static_cast<size_type>(data_.size()); }

    void clear() noexcept { data_.clear(); }

    key_compare key_comp() const { return comp_; }

    void reserve(size_type count) { data_.reserve(detail::checked_total<sizeof(value_type)>(0, count)); }

    iterator lower_bound(const K &key) noexcept(noexcept(comp_(data_[0].first, key))) {
        return loia::lower_bound(
            data_.begin(), data_.end(), key,
            [this](const value_type &entry, const K &k) noexcept(noexcept(comp_(entry.first, k))) { return comp_(entry.first, k); });
    }

    const_iterator lower_bound(const K &key) const noexcept(noexcept(comp_(data_[0].first, key))) {
        return loia::lower_bound(
            data_.begin(), data_.end(), key,
            [this](const value_type &entry, const K &k) noexcept(noexcept(comp_(entry.first, k))) { return comp_(entry.first, k); });
    }

    iterator upper_bound(const K &key) noexcept(noexcept(comp_(key, data_[0].first))) {
        return loia::upper_bound(
            data_.begin(), data_.end(), key,
            [this](const K &k, const value_type &entry) noexcept(noexcept(comp_(k, entry.first))) { return comp_(k, entry.first); });
    }

    const_iterator upper_bound(const K &key) const noexcept(noexcept(comp_(key, data_[0].first))) {
        return loia::upper_bound(
            data_.begin(), data_.end(), key,
            [this](const K &k, const value_type &entry) noexcept(noexcept(comp_(k, entry.first))) { return comp_(k, entry.first); });
    }

    iterator find(const K &key) {
        const iterator it = lower_bound(key);
        return (it != data_.end() && !comp_(key, it->first)) ? it : data_.end();
    }

    const_iterator find(const K &key) const {
        const const_iterator it = lower_bound(key);
        return (it != data_.end() && !comp_(key, it->first)) ? it : data_.end();
    }

    bool contains(const K &key) const { return find(key) != data_.end(); }

    size_type count(const K &key) const { return contains(key) ? 1 : 0; }

    V &at(const K &key) {
        const iterator it = find(key);
        if (it == data_.end()) {
            throw std::out_of_range("FlatMap::at: key not found");
        }
        return it->second;
    }

    const V &at(const K &key) const {
        const const_iterator it = find(key);
        if (it == data_.end()) {
            throw std::out_of_range("FlatMap::at: key not found");
        }
        return it->second;
    }

    V &operator[](const K &key) { return try_emplace(key).first->second; }

    V &operator[](K &&key) { return try_emplace(loia::move(key)).first->second; }

    template <class... Args>
    loia::Pair<iterator, bool> try_emplace(const K &key, Args &&...args) {
        const iterator it = lower_bound(key);
        if (it != data_.end() && !comp_(key, it->first)) {
            return {it, false};
        }
        check_grow();
        return {data_.insert(it, value_type{key, V(loia::forward<Args>(args)...)}), true};
    }

    template <class... Args>
    loia::Pair<iterator, bool> try_emplace(K &&key, Args &&...args) {
        const iterator it = lower_bound(key);
        if (it != data_.end() && !comp_(key, it->first)) {
            return {it, false};
        }
        check_grow();
        return {data_.insert(it, value_type{loia::move(key), V(loia::forward<Args>(args)...)}), true};
    }

    template <class KArg, class... Args>
    loia::Pair<iterator, bool> emplace(KArg &&key, Args &&...args) {
        return try_emplace(K(loia::forward<KArg>(key)), loia::forward<Args>(args)...);
    }

    loia::Pair<iterator, bool> insert(const value_type &value) {
        const iterator it = lower_bound(value.first);
        if (it != data_.end() && !comp_(value.first, it->first)) {
            return {it, false};
        }
        check_grow();
        return {data_.insert(it, value), true};
    }

    loia::Pair<iterator, bool> insert(value_type &&value) {
        const iterator it = lower_bound(value.first);
        if (it != data_.end() && !comp_(value.first, it->first)) {
            return {it, false};
        }
        check_grow();
        return {data_.insert(it, loia::move(value)), true};
    }

    iterator insert(const_iterator /*hint*/, const value_type &value) { return insert(value).first; }

    iterator insert(const_iterator /*hint*/, value_type &&value) { return insert(loia::move(value)).first; }

    template <class InputIt>
    void insert(InputIt first, InputIt last) {
        for (; first != last; ++first) {
            insert(value_type{first->first, first->second});
        }
    }

    void insert(std::initializer_list<value_type> init) { insert(init.begin(), init.end()); }

    template <class M>
    loia::Pair<iterator, bool> insert_or_assign(const K &key, M &&obj) {
        const iterator it = lower_bound(key);
        if (it != data_.end() && !comp_(key, it->first)) {
            it->second = loia::forward<M>(obj);
            return {it, false};
        }
        check_grow();
        return {data_.insert(it, value_type{key, V(loia::forward<M>(obj))}), true};
    }

    template <class M>
    loia::Pair<iterator, bool> insert_or_assign(K &&key, M &&obj) {
        const iterator it = lower_bound(key);
        if (it != data_.end() && !comp_(key, it->first)) {
            it->second = loia::forward<M>(obj);
            return {it, false};
        }
        check_grow();
        return {data_.insert(it, value_type{loia::move(key), V(loia::forward<M>(obj))}), true};
    }

    iterator erase(const_iterator pos) { return data_.erase(pos); }

    iterator erase(const_iterator first, const_iterator last) { return data_.erase(first, last); }

    size_type erase(const K &key) {
        const iterator it = find(key);
        if (it == data_.end()) {
            return 0;
        }
        data_.erase(it);
        return 1;
    }

    bool operator==(const FlatMap &other) const noexcept(noexcept(static_cast<bool>(data_[0] == other.data_[0]))) {
        if (data_.size() != other.data_.size()) {
            return false;
        }
        for (size_type i = 0; i < data_.size(); ++i) {
            if (!static_cast<bool>(data_[i] == other.data_[i])) {
                return false;
            }
        }
        return true;
    }

    bool operator!=(const FlatMap &other) const noexcept(noexcept(*this == other)) { return !(*this == other); }

    bool operator<(const FlatMap &other) const
        noexcept(noexcept(static_cast<bool>(data_[0] < other.data_[0])) && noexcept(static_cast<bool>(other.data_[0] < data_[0]))) {
        const size_type n = data_.size() < other.data_.size() ? data_.size() : other.data_.size();
        for (size_type i = 0; i < n; ++i) {
            if (static_cast<bool>(data_[i] < other.data_[i])) {
                return true;
            }
            if (static_cast<bool>(other.data_[i] < data_[i])) {
                return false;
            }
        }
        return data_.size() < other.data_.size();
    }

    bool operator>(const FlatMap &other) const noexcept(noexcept(other < *this)) { return other < *this; }

    bool operator<=(const FlatMap &other) const noexcept(noexcept(other < *this)) { return !(other < *this); }

    bool operator>=(const FlatMap &other) const noexcept(noexcept(*this < other)) { return !(*this < other); }

private:
    void check_grow(loia::u64 count = 1) const { loia::ignore = detail::checked_total<sizeof(value_type)>(data_.size(), count); }

    Storage data_;
#if defined(_MSC_VER)
    [[msvc::no_unique_address]] Compare comp_{};
#else
    [[no_unique_address]] Compare comp_{};
#endif
};
} // namespace muse

namespace loia {
template <class K, class V>
struct IsTriviallyRelocatable<muse::FlatMapEntry<K, V>> : bool_constant<is_trivially_relocatable_v<K> && is_trivially_relocatable_v<V>> {};

template <class K, class V, class Compare>
struct IsTriviallyRelocatable<muse::FlatMap<K, V, Compare>> : bool_constant<is_trivially_relocatable_v<Compare>> {};
} // namespace loia
