// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstddef>
#include <string>

#include <ankerl/unordered_dense.h>
#include <base/str_view.h>
#include <base/string.h>
#include <base/traits.h>

namespace ankerl::unordered_dense {

template <>
struct hash<base::StrView> {
    using is_avalanching = void;

    [[nodiscard]] auto operator()(base::StrView sv) const noexcept -> std::uint64_t {
        return detail::hash_bytes(sv.size() ? sv.data() : "", sv.size());
    }
};

template <>
struct hash<base::String> {
    using is_avalanching = void;

    [[nodiscard]] auto operator()(const base::String &s) const noexcept -> std::uint64_t { return detail::hash_bytes(s.data(), s.size()); }
};

} // namespace ankerl::unordered_dense

namespace muse {

template <class Key>
using Hash = ankerl::unordered_dense::hash<Key>;

// Transparent hash and equality for base::String / base::StrView / std::string / std::string_view / non-null C-string lookups.
struct TransparentStringHash {
    using is_transparent = void;
    using is_avalanching = void;

    [[nodiscard]] std::size_t operator()(base::StrView sv) const noexcept {
        return ankerl::unordered_dense::detail::hash_bytes(sv.size() ? sv.data() : "", sv.size());
    }
};

struct TransparentStringEqual {
    using is_transparent = void;

    [[nodiscard]] constexpr bool operator()(base::StrView a, base::StrView b) const noexcept { return a == b; }
};

template <class Key>
struct KeyEqual {
    [[nodiscard]] constexpr bool operator()(const Key &a, const Key &b) const noexcept(noexcept(a == b)) { return a == b; }
};

template <class Key>
inline constexpr bool is_string_key_v =
    base::SameAs<Key, base::String> || base::SameAs<Key, base::StrView> || base::SameAs<Key, std::string>;

template <class Key>
using DefaultHash = base::conditional_t<is_string_key_v<Key>, TransparentStringHash, Hash<Key>>;

template <class Key>
using DefaultKeyEqual = base::conditional_t<is_string_key_v<Key>, TransparentStringEqual, KeyEqual<Key>>;

template <class Key, class Value, class Hash = DefaultHash<Key>, class KeyEqual = DefaultKeyEqual<Key>>
using HashMap = ankerl::unordered_dense::map<Key, Value, Hash, KeyEqual>;

template <class Key, class Hash = DefaultHash<Key>, class KeyEqual = DefaultKeyEqual<Key>>
using HashSet = ankerl::unordered_dense::set<Key, Hash, KeyEqual>;

template <class Key, class Value, class Hash = DefaultHash<Key>, class KeyEqual = DefaultKeyEqual<Key>>
using SegmentedHashMap = ankerl::unordered_dense::segmented_map<Key, Value, Hash, KeyEqual>;

template <class Key, class Hash = DefaultHash<Key>, class KeyEqual = DefaultKeyEqual<Key>>
using SegmentedHashSet = ankerl::unordered_dense::segmented_set<Key, Hash, KeyEqual>;

} // namespace muse
