// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <loia/bitset.h>
#include <loia/io.h>
#include <loia/traits.h>
#include <loia/types.h>

namespace muse {
// Enum values are indices starting at -1 (UNDEFINED); traversal is ascending enum order.
template <class E, loia::usize N>
struct EnumSet {
    struct const_iterator {
        using value_type = E;
        using difference_type = loia::isize;
        const EnumSet *owner = nullptr;
        loia::usize index = N + 1;

        E operator*() const { return static_cast<E>(static_cast<loia::isize>(index) - 1); }

        const_iterator &operator++() {
            const auto next = owner->bits_.find_next(index);
            index = next ? *next : N + 1;
            return *this;
        }

        const_iterator operator++(int) {
            auto old = *this;
            ++*this;
            return old;
        }

        bool operator==(const const_iterator &) const = default;
    };

    EnumSet() = default;

    template <class... Es>
        requires(sizeof...(Es) > 0 && (loia::SameAs<Es, E> && ...))
    EnumSet(Es... values) {
        (insert(values), ...);
    }

    bool contains(E value) const {
        auto i = (static_cast<loia::usize>(value) + 1);
        return i < N + 1 && bits_.test(i);
    }

    bool empty() const { return bits_.none(); }

    loia::usize size() const { return bits_.count(); }

    void insert(E value) { bits_.set(checked_index(value)); }

    bool try_insert(E value) noexcept {
        const auto i = static_cast<loia::usize>(value) + 1;
        if (i >= N + 1) {
            return false;
        }
        bits_.set(i);
        return true;
    }

    template <class It>
    void insert(It first, It last) {
        for (; first != last; ++first) {
            insert(*first);
        }
    }

    void emplace(E value) { insert(value); }

    void erase(E value) { bits_.reset(checked_index(value)); }

    bool try_erase(E value) noexcept {
        const auto i = static_cast<loia::usize>(value) + 1;
        if (i >= N + 1) {
            return false;
        }
        bits_.reset(i);
        return true;
    }

    void clear() { bits_.reset(); }

    const_iterator begin() const {
        const auto first = bits_.find_first();
        return {this, first ? *first : N + 1};
    }

    const_iterator end() const { return {this, N + 1}; }

    const_iterator cbegin() const { return begin(); }

    const_iterator cend() const { return end(); }

    const_iterator find(E value) const { return contains(value) ? const_iterator{this, (static_cast<loia::usize>(value) + 1)} : end(); }

    EnumSet &operator|=(const EnumSet &other) noexcept {
        bits_ |= other.bits_;
        return *this;
    }

    bool operator==(const EnumSet &) const = default;
private:
    static loia::usize checked_index(E value) noexcept {
        const auto i = static_cast<loia::usize>(value) + 1;
        if (i >= N + 1) {
            loia::panic("EnumSet index out of range");
        }
        return i;
    }

    loia::BitSet<N + 1> bits_;
};

template <class E, loia::usize N>
bool contains(const EnumSet<E, N> &set, E value) {
    return set.contains(value);
}
} // namespace muse
