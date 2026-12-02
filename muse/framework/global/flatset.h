// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <initializer_list>

#include <loia/flat_set.h>
#include <loia/traits.h>
#include <loia/types.h>
#include <loia/utility.h>

namespace muse {

template <class Key, class Compare = loia::detail::flat_detail::DefaultLess<Key>>
class FlatSet : public loia::FlatSet<Key, Compare> {
    using Base = loia::FlatSet<Key, Compare>;

public:
    using typename Base::const_iterator;
    using typename Base::const_pointer;
    using typename Base::const_reference;
    using typename Base::const_reverse_iterator;
    using typename Base::difference_type;
    using typename Base::iterator;
    using typename Base::key_compare;
    using typename Base::key_type;
    using typename Base::pointer;
    using typename Base::reference;
    using typename Base::reverse_iterator;
    using typename Base::size_type;
    using typename Base::value_compare;
    using typename Base::value_type;

    using Base::Base;
    using Base::insert;

    constexpr FlatSet() = default;
    FlatSet(const FlatSet &) = default;
    FlatSet(FlatSet &&) = default;
    FlatSet &operator=(const FlatSet &) = default;
    FlatSet &operator=(FlatSet &&) = default;

    FlatSet(std::initializer_list<value_type> init, const key_compare &comp = key_compare())
        requires(loia::is_copy_constructible_v<value_type>)
        : Base(init.begin(), init.end(), comp) {}

    FlatSet &operator=(std::initializer_list<value_type> init)
        requires(loia::is_copy_constructible_v<value_type>)
    {
        this->clear();
        Base::insert(init.begin(), init.end());
        return *this;
    }

    void insert(std::initializer_list<value_type> init)
        requires(loia::is_copy_constructible_v<value_type>)
    {
        Base::insert(init.begin(), init.end());
    }

    friend void swap(FlatSet &lhs, FlatSet &rhs) noexcept(noexcept(lhs.swap(rhs))) { lhs.swap(rhs); }
};

template <class Key, class Compare, class Pred>
inline loia::usize erase_if(FlatSet<Key, Compare> &c, Pred pred) {
    return c.erase_if(loia::move(pred));
}

} // namespace muse

namespace loia {

template <class Key, class Compare>
struct IsTriviallyRelocatable<muse::FlatSet<Key, Compare>> : bool_constant<is_trivially_relocatable_v<Compare>> {};

} // namespace loia
