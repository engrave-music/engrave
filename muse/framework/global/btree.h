// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <initializer_list>
#include <stdexcept>

#include <loia/btree.h>
#include <loia/traits.h>
#include <loia/types.h>
#include <loia/utility.h>

namespace muse {

template <class Key, class Value, class Compare = loia::detail::btree_detail::DefaultLess<Key>>
class BTreeMap : public loia::BTreeMap<Key, Value, Compare> {
    using Base = loia::BTreeMap<Key, Value, Compare>;

public:
    using typename Base::const_iterator;
    using typename Base::const_pointer;
    using typename Base::const_reference;
    using typename Base::const_reverse_iterator;
    using typename Base::difference_type;
    using typename Base::iterator;
    using typename Base::key_compare;
    using typename Base::key_type;
    using typename Base::mapped_type;
    using typename Base::pointer;
    using typename Base::reference;
    using typename Base::reverse_iterator;
    using typename Base::size_type;
    using typename Base::value_compare;
    using typename Base::value_type;

    using Base::Base;
    using Base::insert;

    constexpr BTreeMap() = default;
    BTreeMap(const BTreeMap &) = default;
    BTreeMap(BTreeMap &&) = default;
    BTreeMap &operator=(const BTreeMap &) = default;
    BTreeMap &operator=(BTreeMap &&) = default;

    BTreeMap(std::initializer_list<value_type> init, const key_compare &comp = key_compare())
        requires(loia::is_copy_constructible_v<value_type>)
        : Base(init.begin(), init.end(), comp) {}

    BTreeMap &operator=(std::initializer_list<value_type> init)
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

    [[nodiscard]] mapped_type &at(const key_type &k) [[clang::lifetimebound]] {
        auto it = this->find(k);
        if (it == this->end()) {
            throw std::out_of_range("muse::BTreeMap::at");
        }
        return it->second;
    }

    [[nodiscard]] const mapped_type &at(const key_type &k) const [[clang::lifetimebound]] {
        auto it = this->find(k);
        if (it == this->end()) {
            throw std::out_of_range("muse::BTreeMap::at");
        }
        return it->second;
    }

    template <class KArg>
        requires(
            requires { typename key_compare::is_transparent; } && !loia::SameAs<loia::remove_cvref_t<KArg>, key_type> &&
            requires(const Base &b, const KArg &k) { b.find(k); })
    [[nodiscard]] mapped_type &at(const KArg &k) [[clang::lifetimebound]] {
        auto it = this->find(k);
        if (it == this->end()) {
            throw std::out_of_range("muse::BTreeMap::at");
        }
        return it->second;
    }

    template <class KArg>
        requires(
            requires { typename key_compare::is_transparent; } && !loia::SameAs<loia::remove_cvref_t<KArg>, key_type> &&
            requires(const Base &b, const KArg &k) { b.find(k); })
    [[nodiscard]] const mapped_type &at(const KArg &k) const [[clang::lifetimebound]] {
        auto it = this->find(k);
        if (it == this->end()) {
            throw std::out_of_range("muse::BTreeMap::at");
        }
        return it->second;
    }

    friend void swap(BTreeMap &lhs, BTreeMap &rhs) noexcept(noexcept(lhs.swap(rhs))) { lhs.swap(rhs); }
};

template <class Key, class Compare = loia::detail::btree_detail::DefaultLess<Key>>
class BTreeSet : public loia::BTreeSet<Key, Compare> {
    using Base = loia::BTreeSet<Key, Compare>;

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

    constexpr BTreeSet() = default;
    BTreeSet(const BTreeSet &) = default;
    BTreeSet(BTreeSet &&) = default;
    BTreeSet &operator=(const BTreeSet &) = default;
    BTreeSet &operator=(BTreeSet &&) = default;

    BTreeSet(std::initializer_list<value_type> init, const key_compare &comp = key_compare())
        requires(loia::is_copy_constructible_v<value_type>)
        : Base(init.begin(), init.end(), comp) {}

    BTreeSet &operator=(std::initializer_list<value_type> init)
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

    friend void swap(BTreeSet &lhs, BTreeSet &rhs) noexcept(noexcept(lhs.swap(rhs))) { lhs.swap(rhs); }
};

template <class Key, class Value, class Compare = loia::detail::btree_detail::DefaultLess<Key>>
class BTreeMultiMap : public loia::BTreeMultiMap<Key, Value, Compare> {
    using Base = loia::BTreeMultiMap<Key, Value, Compare>;

public:
    using typename Base::const_iterator;
    using typename Base::const_pointer;
    using typename Base::const_reference;
    using typename Base::const_reverse_iterator;
    using typename Base::difference_type;
    using typename Base::iterator;
    using typename Base::key_compare;
    using typename Base::key_type;
    using typename Base::mapped_type;
    using typename Base::pointer;
    using typename Base::reference;
    using typename Base::reverse_iterator;
    using typename Base::size_type;
    using typename Base::value_compare;
    using typename Base::value_type;

    using Base::Base;
    using Base::insert;

    constexpr BTreeMultiMap() = default;
    BTreeMultiMap(const BTreeMultiMap &) = default;
    BTreeMultiMap(BTreeMultiMap &&) = default;
    BTreeMultiMap &operator=(const BTreeMultiMap &) = default;
    BTreeMultiMap &operator=(BTreeMultiMap &&) = default;

    BTreeMultiMap(std::initializer_list<value_type> init, const key_compare &comp = key_compare())
        requires(loia::is_copy_constructible_v<value_type>)
        : Base(init.begin(), init.end(), comp) {}

    BTreeMultiMap &operator=(std::initializer_list<value_type> init)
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

    friend void swap(BTreeMultiMap &lhs, BTreeMultiMap &rhs) noexcept(noexcept(lhs.swap(rhs))) { lhs.swap(rhs); }
};

template <class Key, class Compare = loia::detail::btree_detail::DefaultLess<Key>>
class BTreeMultiSet : public loia::BTreeMultiSet<Key, Compare> {
    using Base = loia::BTreeMultiSet<Key, Compare>;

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

    constexpr BTreeMultiSet() = default;
    BTreeMultiSet(const BTreeMultiSet &) = default;
    BTreeMultiSet(BTreeMultiSet &&) = default;
    BTreeMultiSet &operator=(const BTreeMultiSet &) = default;
    BTreeMultiSet &operator=(BTreeMultiSet &&) = default;

    BTreeMultiSet(std::initializer_list<value_type> init, const key_compare &comp = key_compare())
        requires(loia::is_copy_constructible_v<value_type>)
        : Base(init.begin(), init.end(), comp) {}

    BTreeMultiSet &operator=(std::initializer_list<value_type> init)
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

    friend void swap(BTreeMultiSet &lhs, BTreeMultiSet &rhs) noexcept(noexcept(lhs.swap(rhs))) { lhs.swap(rhs); }
};

template <class Key, class Value, class Compare, class Pred>
inline loia::usize erase_if(BTreeMap<Key, Value, Compare> &c, Pred pred) {
    return c.erase_if(loia::move(pred));
}

template <class Key, class Compare, class Pred>
inline loia::usize erase_if(BTreeSet<Key, Compare> &c, Pred pred) {
    return c.erase_if(loia::move(pred));
}

template <class Key, class Value, class Compare, class Pred>
inline loia::usize erase_if(BTreeMultiMap<Key, Value, Compare> &c, Pred pred) {
    return c.erase_if(loia::move(pred));
}

template <class Key, class Compare, class Pred>
inline loia::usize erase_if(BTreeMultiSet<Key, Compare> &c, Pred pred) {
    return c.erase_if(loia::move(pred));
}

} // namespace muse

namespace loia {

template <class Key, class Value, class Compare>
struct IsTriviallyRelocatable<muse::BTreeMap<Key, Value, Compare>> : bool_constant<is_trivially_relocatable_v<Compare>> {};

template <class Key, class Compare>
struct IsTriviallyRelocatable<muse::BTreeSet<Key, Compare>> : bool_constant<is_trivially_relocatable_v<Compare>> {};

template <class Key, class Value, class Compare>
struct IsTriviallyRelocatable<muse::BTreeMultiMap<Key, Value, Compare>> : bool_constant<is_trivially_relocatable_v<Compare>> {};

template <class Key, class Compare>
struct IsTriviallyRelocatable<muse::BTreeMultiSet<Key, Compare>> : bool_constant<is_trivially_relocatable_v<Compare>> {};

} // namespace loia
