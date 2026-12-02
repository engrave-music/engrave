// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <functional>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include <loia/hash.h>
#include <loia/hash_map.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/traits.h>
#include <loia/types.h>
#include <loia/utility.h>

namespace muse {

namespace detail {

template <class Key>
concept LoiaHashable = loia::is_default_constructible_v<loia::Hash<loia::remove_cv_t<Key>>> &&
                       requires(const loia::Hash<loia::remove_cv_t<Key>> &h, const Key &v) {
                           { h(v) } -> loia::ConvertibleTo<loia::u64>;
                       };

} // namespace detail

template <class Key, class Enable = void>
struct Hash : std::hash<Key> {};

template <class Key>
struct Hash<Key, loia::enable_if_t<detail::LoiaHashable<Key>>> : loia::Hash<Key> {};

template <class A, class B>
struct Hash<std::pair<A, B>> {
    using is_avalanching = void;

    [[nodiscard]] constexpr loia::u64 operator()(const std::pair<A, B> &p) const
        noexcept(noexcept(Hash<loia::remove_cv_t<A>>{}(p.first)) && noexcept(Hash<loia::remove_cv_t<B>>{}(p.second))) {
        return loia::hash_combine(static_cast<loia::u64>(Hash<loia::remove_cv_t<A>>{}(p.first)),
                                  static_cast<loia::u64>(Hash<loia::remove_cv_t<B>>{}(p.second)));
    }
};

using TransparentStringHash = loia::TransparentStrHash;
using TransparentStringEqual = loia::TransparentStrEqual;

template <class Key>
using KeyEqual = loia::EqualTo<Key>;

template <class Key>
inline constexpr bool is_string_key_v = loia::SameAs<Key, loia::String> || loia::SameAs<Key, loia::StrView> ||
                                        loia::SameAs<Key, std::string> || loia::SameAs<Key, std::string_view>;

template <class Key>
using DefaultHash = loia::conditional_t<is_string_key_v<Key>, TransparentStringHash, Hash<Key>>;

template <class Key>
using DefaultKeyEqual = loia::conditional_t<is_string_key_v<Key>, TransparentStringEqual, KeyEqual<Key>>;

template <class Key, class Value, class H = DefaultHash<Key>, class Eq = DefaultKeyEqual<Key>>
class HashMap : public loia::HashMap<Key, Value, H, Eq> {
    using Base = loia::HashMap<Key, Value, H, Eq>;

public:
    using typename Base::const_iterator;
    using typename Base::const_pointer;
    using typename Base::const_reference;
    using typename Base::difference_type;
    using typename Base::hasher;
    using typename Base::iterator;
    using typename Base::key_equal;
    using typename Base::key_type;
    using typename Base::mapped_type;
    using typename Base::pointer;
    using typename Base::reference;
    using typename Base::size_type;
    using typename Base::value_type;

    using Base::Base;
    using Base::insert;

    HashMap() = default;
    HashMap(const HashMap &) = default;
    HashMap(HashMap &&) = default;
    HashMap &operator=(const HashMap &) = default;
    HashMap &operator=(HashMap &&) = default;

    HashMap(std::initializer_list<value_type> init, size_type bucket_count = 0, const hasher &hash = hasher(),
            const key_equal &eq = key_equal())
        requires(loia::is_copy_constructible_v<key_type> && loia::is_copy_constructible_v<mapped_type>)
        : Base(bucket_count, hash, eq) {
        this->reserve(init.size());
        for (const auto &v : init) {
            Base::insert(v);
        }
    }

    HashMap &operator=(std::initializer_list<value_type> init)
        requires(loia::is_copy_constructible_v<key_type> && loia::is_copy_constructible_v<mapped_type>)
    {
        this->clear();
        this->reserve(init.size());
        for (const auto &v : init) {
            Base::insert(v);
        }
        return *this;
    }

    void insert(std::initializer_list<value_type> init)
        requires(loia::is_copy_constructible_v<key_type> && loia::is_copy_constructible_v<mapped_type>)
    {
        for (const auto &v : init) {
            Base::insert(v);
        }
    }

    [[nodiscard]] mapped_type &at(const key_type &k) [[clang::lifetimebound]] {
        auto it = this->find(k);
        if (it == this->end()) {
            throw std::out_of_range("muse::HashMap::at");
        }
        return it->second;
    }

    [[nodiscard]] const mapped_type &at(const key_type &k) const [[clang::lifetimebound]] {
        auto it = this->find(k);
        if (it == this->end()) {
            throw std::out_of_range("muse::HashMap::at");
        }
        return it->second;
    }

    template <class KArg>
        requires(loia::is_transparent_v<hasher> && loia::is_transparent_v<key_equal> &&
                 !loia::SameAs<loia::remove_cvref_t<KArg>, key_type> && requires(const Base &b, const KArg &k) { b.find(k); })
    [[nodiscard]] mapped_type &at(const KArg &k) [[clang::lifetimebound]] {
        auto it = this->find(k);
        if (it == this->end()) {
            throw std::out_of_range("muse::HashMap::at");
        }
        return it->second;
    }

    template <class KArg>
        requires(loia::is_transparent_v<hasher> && loia::is_transparent_v<key_equal> &&
                 !loia::SameAs<loia::remove_cvref_t<KArg>, key_type> && requires(const Base &b, const KArg &k) { b.find(k); })
    [[nodiscard]] const mapped_type &at(const KArg &k) const [[clang::lifetimebound]] {
        auto it = this->find(k);
        if (it == this->end()) {
            throw std::out_of_range("muse::HashMap::at");
        }
        return it->second;
    }

    friend void swap(HashMap &lhs, HashMap &rhs) noexcept(noexcept(lhs.swap(rhs))) { lhs.swap(rhs); }
};

template <class Key, class H = DefaultHash<Key>, class Eq = DefaultKeyEqual<Key>>
class HashSet : public loia::HashSet<Key, H, Eq> {
    using Base = loia::HashSet<Key, H, Eq>;

public:
    using typename Base::const_iterator;
    using typename Base::const_pointer;
    using typename Base::const_reference;
    using typename Base::difference_type;
    using typename Base::hasher;
    using typename Base::iterator;
    using typename Base::key_equal;
    using typename Base::key_type;
    using typename Base::pointer;
    using typename Base::reference;
    using typename Base::size_type;
    using typename Base::value_type;

    using Base::Base;
    using Base::insert;

    HashSet() = default;
    HashSet(const HashSet &) = default;
    HashSet(HashSet &&) = default;
    HashSet &operator=(const HashSet &) = default;
    HashSet &operator=(HashSet &&) = default;

    HashSet(std::initializer_list<value_type> init, size_type bucket_count = 0, const hasher &hash = hasher(),
            const key_equal &eq = key_equal())
        requires(loia::is_copy_constructible_v<value_type>)
        : Base(bucket_count, hash, eq) {
        this->reserve(init.size());
        for (const auto &v : init) {
            Base::insert(v);
        }
    }

    HashSet &operator=(std::initializer_list<value_type> init)
        requires(loia::is_copy_constructible_v<value_type>)
    {
        this->clear();
        this->reserve(init.size());
        for (const auto &v : init) {
            Base::insert(v);
        }
        return *this;
    }

    void insert(std::initializer_list<value_type> init)
        requires(loia::is_copy_constructible_v<value_type>)
    {
        for (const auto &v : init) {
            Base::insert(v);
        }
    }

    friend void swap(HashSet &lhs, HashSet &rhs) noexcept(noexcept(lhs.swap(rhs))) { lhs.swap(rhs); }
};

template <class Key, class Value, class H = DefaultHash<Key>, class Eq = DefaultKeyEqual<Key>>
class SegmentedHashMap : public loia::SegmentedHashMap<Key, Value, H, Eq> {
    using Base = loia::SegmentedHashMap<Key, Value, H, Eq>;

public:
    using typename Base::const_iterator;
    using typename Base::const_pointer;
    using typename Base::const_reference;
    using typename Base::difference_type;
    using typename Base::hasher;
    using typename Base::iterator;
    using typename Base::key_equal;
    using typename Base::key_type;
    using typename Base::mapped_type;
    using typename Base::pointer;
    using typename Base::reference;
    using typename Base::size_type;
    using typename Base::value_type;

    using Base::Base;
    using Base::insert;

    SegmentedHashMap() = default;
    SegmentedHashMap(const SegmentedHashMap &) = default;
    SegmentedHashMap(SegmentedHashMap &&) = default;
    SegmentedHashMap &operator=(const SegmentedHashMap &) = default;
    SegmentedHashMap &operator=(SegmentedHashMap &&) = default;

    SegmentedHashMap(std::initializer_list<value_type> init, size_type bucket_count = 0, const hasher &hash = hasher(),
                     const key_equal &eq = key_equal())
        requires(loia::is_copy_constructible_v<key_type> && loia::is_copy_constructible_v<mapped_type>)
        : Base(bucket_count, hash, eq) {
        this->reserve(init.size());
        for (const auto &v : init) {
            Base::insert(v);
        }
    }

    SegmentedHashMap &operator=(std::initializer_list<value_type> init)
        requires(loia::is_copy_constructible_v<key_type> && loia::is_copy_constructible_v<mapped_type>)
    {
        this->clear();
        this->reserve(init.size());
        for (const auto &v : init) {
            Base::insert(v);
        }
        return *this;
    }

    void insert(std::initializer_list<value_type> init)
        requires(loia::is_copy_constructible_v<key_type> && loia::is_copy_constructible_v<mapped_type>)
    {
        for (const auto &v : init) {
            Base::insert(v);
        }
    }

    [[nodiscard]] mapped_type &at(const key_type &k) [[clang::lifetimebound]] {
        auto it = this->find(k);
        if (it == this->end()) {
            throw std::out_of_range("muse::SegmentedHashMap::at");
        }
        return it->second;
    }

    [[nodiscard]] const mapped_type &at(const key_type &k) const [[clang::lifetimebound]] {
        auto it = this->find(k);
        if (it == this->end()) {
            throw std::out_of_range("muse::SegmentedHashMap::at");
        }
        return it->second;
    }

    template <class KArg>
        requires(loia::is_transparent_v<hasher> && loia::is_transparent_v<key_equal> &&
                 !loia::SameAs<loia::remove_cvref_t<KArg>, key_type> && requires(const Base &b, const KArg &k) { b.find(k); })
    [[nodiscard]] mapped_type &at(const KArg &k) [[clang::lifetimebound]] {
        auto it = this->find(k);
        if (it == this->end()) {
            throw std::out_of_range("muse::SegmentedHashMap::at");
        }
        return it->second;
    }

    template <class KArg>
        requires(loia::is_transparent_v<hasher> && loia::is_transparent_v<key_equal> &&
                 !loia::SameAs<loia::remove_cvref_t<KArg>, key_type> && requires(const Base &b, const KArg &k) { b.find(k); })
    [[nodiscard]] const mapped_type &at(const KArg &k) const [[clang::lifetimebound]] {
        auto it = this->find(k);
        if (it == this->end()) {
            throw std::out_of_range("muse::SegmentedHashMap::at");
        }
        return it->second;
    }

    friend void swap(SegmentedHashMap &lhs, SegmentedHashMap &rhs) noexcept(noexcept(lhs.swap(rhs))) { lhs.swap(rhs); }
};

template <class Key, class H = DefaultHash<Key>, class Eq = DefaultKeyEqual<Key>>
class SegmentedHashSet : public loia::SegmentedHashSet<Key, H, Eq> {
    using Base = loia::SegmentedHashSet<Key, H, Eq>;

public:
    using typename Base::const_iterator;
    using typename Base::const_pointer;
    using typename Base::const_reference;
    using typename Base::difference_type;
    using typename Base::hasher;
    using typename Base::iterator;
    using typename Base::key_equal;
    using typename Base::key_type;
    using typename Base::pointer;
    using typename Base::reference;
    using typename Base::size_type;
    using typename Base::value_type;

    using Base::Base;
    using Base::insert;

    SegmentedHashSet() = default;
    SegmentedHashSet(const SegmentedHashSet &) = default;
    SegmentedHashSet(SegmentedHashSet &&) = default;
    SegmentedHashSet &operator=(const SegmentedHashSet &) = default;
    SegmentedHashSet &operator=(SegmentedHashSet &&) = default;

    SegmentedHashSet(std::initializer_list<value_type> init, size_type bucket_count = 0, const hasher &hash = hasher(),
                     const key_equal &eq = key_equal())
        requires(loia::is_copy_constructible_v<value_type>)
        : Base(bucket_count, hash, eq) {
        this->reserve(init.size());
        for (const auto &v : init) {
            Base::insert(v);
        }
    }

    SegmentedHashSet &operator=(std::initializer_list<value_type> init)
        requires(loia::is_copy_constructible_v<value_type>)
    {
        this->clear();
        this->reserve(init.size());
        for (const auto &v : init) {
            Base::insert(v);
        }
        return *this;
    }

    void insert(std::initializer_list<value_type> init)
        requires(loia::is_copy_constructible_v<value_type>)
    {
        for (const auto &v : init) {
            Base::insert(v);
        }
    }

    friend void swap(SegmentedHashSet &lhs, SegmentedHashSet &rhs) noexcept(noexcept(lhs.swap(rhs))) { lhs.swap(rhs); }
};

template <class Key, class Value, class H, class Eq, class Pred>
inline loia::usize erase_if(HashMap<Key, Value, H, Eq> &c, Pred pred) {
    return c.erase_if(loia::move(pred));
}

template <class Key, class H, class Eq, class Pred>
inline loia::usize erase_if(HashSet<Key, H, Eq> &c, Pred pred) {
    return c.erase_if(loia::move(pred));
}

template <class Key, class Value, class H, class Eq, class Pred>
inline loia::usize erase_if(SegmentedHashMap<Key, Value, H, Eq> &c, Pred pred) {
    return c.erase_if(loia::move(pred));
}

template <class Key, class H, class Eq, class Pred>
inline loia::usize erase_if(SegmentedHashSet<Key, H, Eq> &c, Pred pred) {
    return c.erase_if(loia::move(pred));
}

} // namespace muse

namespace loia {

template <class Key, class Value, class H, class Eq>
struct IsTriviallyRelocatable<muse::HashMap<Key, Value, H, Eq>>
    : bool_constant<is_trivially_relocatable_v<H> && is_trivially_relocatable_v<Eq>> {};

template <class Key, class H, class Eq>
struct IsTriviallyRelocatable<muse::HashSet<Key, H, Eq>> : bool_constant<is_trivially_relocatable_v<H> && is_trivially_relocatable_v<Eq>> {
};

template <class Key, class Value, class H, class Eq>
struct IsTriviallyRelocatable<muse::SegmentedHashMap<Key, Value, H, Eq>>
    : bool_constant<is_trivially_relocatable_v<H> && is_trivially_relocatable_v<Eq>> {};

template <class Key, class H, class Eq>
struct IsTriviallyRelocatable<muse::SegmentedHashSet<Key, H, Eq>>
    : bool_constant<is_trivially_relocatable_v<H> && is_trivially_relocatable_v<Eq>> {};

} // namespace loia
