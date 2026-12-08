// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <loia/expected.h>
#include <loia/limits.h>
#include <loia/traits.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

namespace muse {
//! Returned when a flat playback buffer or an offset in it would leave the uint32 format;
//! the export maps it to RESOURCE_LIMIT. Release builds keep the check.
struct StoreLimit {
    const char *message = "playback buffer exceeds uint32 offset limit";
};

template <class T>
    requires loia::is_trivially_copyable_v<T>
using Buf = loia::Vec<T>;

namespace detail {
template <loia::usize ElementSize>
constexpr loia::Expected<loia::u32, StoreLimit> try_checked_total(loia::u64 size, loia::u64 count) noexcept {
    constexpr loia::u64 limit = loia::max_value<loia::u32>();
    if (size > limit || count > limit - size) {
        return loia::Unexpected(StoreLimit{});
    }
    const loia::u64 total = size + count;
    if (total > loia::max_value<loia::usize>() / ElementSize) {
        return loia::Unexpected(StoreLimit{});
    }
    return static_cast<loia::u32>(total);
}
} // namespace detail

template <class T = loia::u8>
constexpr loia::Expected<loia::u32, StoreLimit> try_checked_grow(loia::u64 size, loia::u64 count) noexcept {
    static_assert(loia::is_trivially_copyable_v<T>);
    return detail::try_checked_total<sizeof(T)>(size, count);
}

template <class T>
loia::Expected<void, StoreLimit> try_reserve_checked(Buf<T> &buf, loia::u64 count) noexcept {
    auto total = try_checked_grow<T>(0, count);
    if (!total) {
        return loia::Unexpected(total.error());
    }
    buf.reserve(*total);
    return {};
}

template <class T, class... Args>
T *try_emplace_checked(Buf<T> &buf, Args &&...args) noexcept {
    if (!try_checked_grow<T>(buf.size(), 1)) {
        return nullptr;
    }
    return &buf.emplace_back(loia::forward<Args>(args)...);
}
} // namespace muse
