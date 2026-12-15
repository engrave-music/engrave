// SPDX-License-Identifier: GPL-3.0-only
module;

#include "engrave/base/macros/global.h"

export module engrave.base:base;

import loia;
import loia.compare;

// === realfn ===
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

export namespace engrave::base {
// default
inline constexpr double default_compare_double_epsilon(1000000000.0);
inline constexpr double default_compare_double_null(0.000000001);
inline constexpr float default_compare_float_epsilon(1000000.0);
inline constexpr float default_compare_float_null(0.000001F);

// use
inline double compare_double_epsilon_value(::engrave::base::default_compare_double_epsilon);
inline double compare_double_null_value(::engrave::base::default_compare_double_null);
inline double compare_float_epsilon_value(::engrave::base::default_compare_float_epsilon);
inline double compare_float_null_value(::engrave::base::default_compare_float_null);

inline constexpr int pow10(int power) noexcept {
    int result = 1;
    for (int i = 0; i < power; ++i) {
        result *= 10;
    }
    return result;
}

inline void set_compare_double_precision(int prec) {
    compare_double_epsilon_value = pow10(prec);
    compare_double_null_value = 1.0 / compare_double_epsilon_value;
}

inline void set_default_compare_double_precision() {
    compare_double_epsilon_value = ::engrave::base::default_compare_double_epsilon;
    compare_double_null_value = ::engrave::base::default_compare_double_null;
}

inline void set_compare_float_precision(int prec) {
    compare_float_epsilon_value = pow10(prec);
    compare_float_null_value = 1.0 / compare_float_epsilon_value;
}

inline void set_default_compare_float_precision() {
    compare_float_epsilon_value = ::engrave::base::default_compare_float_epsilon;
    compare_float_null_value = ::engrave::base::default_compare_float_null;
}

// both double and float
inline void set_compare_real_precision(int prec) {
    set_compare_double_precision(prec);
    set_compare_float_precision(prec);
}

inline void set_default_compare_real_precision() {
    set_default_compare_double_precision();
    set_default_compare_float_precision();
}

inline bool real_is_equal(double p1, double p2) noexcept {
    return loia::abs(p1 - p2) * compare_double_epsilon_value <= loia::min(loia::abs(p1), loia::abs(p2));
}

inline bool real_is_equal(float p1, float p2) noexcept {
    return loia::fabs(p1 - p2) * compare_float_epsilon_value <= loia::min(loia::fabs(p1), loia::fabs(p2));
}

inline bool real_is_equal(const loia::Vec<double> &v1, const loia::Vec<double> &v2) noexcept {
    if (v1.size() != v2.size()) {
        return false;
    }

    for (loia::usize i = 0; i < v1.size(); ++i) {
        if (!real_is_equal(v1[i], v2[i])) {
            return false;
        }
    }

    return true;
}

inline bool real_is_equal(const loia::Vec<float> &v1, const loia::Vec<float> &v2) noexcept {
    if (v1.size() != v2.size()) {
        return false;
    }

    for (loia::usize i = 0; i < v1.size(); ++i) {
        if (!real_is_equal(v1[i], v2[i])) {
            return false;
        }
    }

    return true;
}

inline bool real_is_equal_or_more(double p1, double p2) noexcept { return p1 > p2 || real_is_equal(p1, p2); }

inline bool real_is_equal_or_less(double p1, double p2) noexcept { return p1 < p2 || real_is_equal(p1, p2); }

inline bool real_is_equal_or_more(float p1, float p2) noexcept { return p1 > p2 || real_is_equal(p1, p2); }

inline bool real_is_equal_or_less(float p1, float p2) noexcept { return p1 < p2 || real_is_equal(p1, p2); }

inline bool real_is_null(double d) noexcept { return loia::abs(d) <= compare_double_null_value; }

inline bool real_is_null(float d) noexcept { return loia::fabs(d) <= compare_float_null_value; }

inline double real_round(double value, int prec) {
    int round = pow10(prec);
    return loia::floor(value * round + 0.5) / round;
}

inline double real_round(float value, int prec) { return real_round(static_cast<double>(value), prec); }

inline double real_floor(double value, int prec) {
    int round = pow10(prec);
    return loia::floor(value * round) / round;
}

inline double real_floor(float value, int prec) { return real_round(static_cast<double>(value), prec); }
} // namespace engrave::base

// === sortedrange ===
// SPDX-License-Identifier: GPL-3.0-only

//! NOTE: element access for key-sorted ranges of (key, value) entries. An entry is a std::pair
//! (associative containers) or any two-member aggregate (flat records); both destructure

export namespace engrave::base {
template <typename Entry>
constexpr const auto &entry_key(const Entry &entry) noexcept {
    [[maybe_unused]] const auto &[key, value] = entry;
    return key;
}

template <typename Entry>
constexpr const auto &entry_value(const Entry &entry) noexcept {
    [[maybe_unused]] const auto &[key, value] = entry;
    return value;
}

template <typename Range>
using range_entry_t = loia::remove_cvref_t<decltype(*loia::declval<const Range &>().begin())>;

//! NOTE: the key type a lookup takes: key_type where the container declares one, else the entry's key
template <typename Range>
struct SortedKey {
    using type = loia::remove_cvref_t<decltype(entry_key(loia::declval<const range_entry_t<Range> &>()))>;
};

template <typename Range>
    requires requires { typename Range::key_type; }
struct SortedKey<Range> {
    using type = typename Range::key_type;
};

template <typename Range>
using sorted_key_t = typename SortedKey<Range>::type;

template <typename Range>
using sorted_value_t = loia::remove_cvref_t<decltype(entry_value(loia::declval<const range_entry_t<Range> &>()))>;
} // namespace engrave::base

// === checkedbuf ===
// SPDX-License-Identifier: GPL-3.0-only

export namespace engrave::base {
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
} // namespace engrave::base

// === containers ===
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

export namespace engrave::base {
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
inline T take_first(loia::Vec<T> &vec) {
    T v = value(vec, 0);
    if (!vec.empty()) {
        vec.erase(vec.begin());
    }
    return v;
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
        return engrave::base::nidx;
    } else {
        loia::usize idx = 0;
        for (auto it = c.cbegin(); it != c.cend(); ++it, ++idx) {
            if (*it == v) {
                return idx;
            }
        }
        return engrave::base::nidx;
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
} // namespace engrave::base

// === interpolation ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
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

export namespace engrave::base::interpolation {
struct Point {
    double x = 0.0;
    double y = 0.0;
};

inline loia::Vec<Point> lerp(const Point &start, const Point &end, loia::usize steps) {
    if (steps == 0) {
        return {};
    }

    loia::Vec<Point> result;
    result.reserve(steps + 1);

    const double dx = end.x - start.x;
    const double dy = end.y - start.y;

    for (loia::usize i = 0; i <= steps; ++i) {
        const double t = static_cast<double>(i) / steps;

        result.emplace_back(Point{start.x + dx * t, start.y + dy * t});
    }

    return result;
}
} // namespace engrave::base::interpolation

// === pollwait ===
// SPDX-License-Identifier: GPL-3.0-only

export namespace engrave::base {
// A coordinator's bounded wait for state guarded by an external mutex: it
// returns after at most ~1 ms, or earlier once another thread calls signal().
// The waiter re-checks its predicate under the lock, so a signal sent between
// that check and the wait is never lost.
struct PollWait {
    PollWait();
    ~PollWait();
    PollWait(const PollWait &) = delete;
    PollWait &operator=(const PollWait &) = delete;

    // Call with the guarding mutex held, or after releasing it.
    void signal();

    // `guard` must hold `mutex`; it is released during the wait and re-locked before returning.
    template <class T, class Pred>
        requires((!loia::is_void_v<T> && loia::Invocable<Pred &, const T &>) || loia::Invocable<Pred &>)
    void wait([[maybe_unused]] loia::Mutex<T> &mutex, loia::MutexGuard<T> &guard, Pred &&pred) {
#ifdef _WIN32
        if (event_) {
            if (eval_pred(guard, pred)) return;
            guard.unlock();
            wait_win32_unlocked();
            guard = mutex.lock();
            return;
        }
#endif
        loia::ignore = cv_.wait_for(guard, loia::Duration::ms(1), loia::forward<Pred>(pred));
    }
private:
#ifdef _WIN32
    template <class T, class Pred>
    static bool eval_pred(const loia::MutexGuard<T> &guard, Pred &pred) {
        if constexpr (!loia::is_void_v<T>) {
            if constexpr (loia::Invocable<Pred &, const T &>) {
                return static_cast<bool>(loia::invoke(pred, *guard));
            } else {
                return static_cast<bool>(loia::invoke(pred));
            }
        } else {
            return static_cast<bool>(loia::invoke(pred));
        }
    }

    void wait_win32_unlocked();
    // Windows rounds condition-variable timeouts up to the scheduler tick (up to
    // ~15.6 ms); an auto-reset event plus a high-resolution waitable timer keep
    // the 1 ms interval. Null when unavailable, which falls back to the
    // condition variable.
    void *event_ = nullptr, *timer_ = nullptr;
#endif
    loia::CondVar cv_;
};
} // namespace engrave::base

// === slab_pool ===
/* SPDX-License-Identifier: GPL-3.0-only */

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define ENGRAVE_SLAB_POOL_ASAN
#endif
#endif
#if defined(__SANITIZE_ADDRESS__) || defined(ENGRAVE_SLAB_POOL_ASAN)
extern "C" void __asan_poison_memory_region(void const volatile *addr, loia::usize size);
extern "C" void __asan_unpoison_memory_region(void const volatile *addr, loia::usize size);
#endif

export namespace engrave::base {
template <typename T, typename Owner, loia::usize ChunkSize>
struct SlabPool {
    static_assert(ChunkSize > 0 && ChunkSize <= 64 && (ChunkSize & (ChunkSize - 1)) == 0);
    // Match ASan's 8-byte shadow-memory granularity so adjacent slots poison independently.
    static_assert(alignof(T) >= 8 && sizeof(T) % 8 == 0);

    SlabPool() noexcept = default;
    SlabPool(const SlabPool &) = delete;
    SlabPool &operator=(const SlabPool &) = delete;

    ~SlabPool() {
        while (!empty()) {
            for (loia::usize i = 0; i < chunks_.size(); ++i) {
                auto &chunk = *chunks_[i];
                while (chunk.live_mask != 0) {
                    const auto slot = static_cast<loia::u32>(i * ChunkSize + ctz64(chunk.live_mask));
                    finish_destroy(slot, detach(slot));
                }
            }
        }
        ENGRAVE_DEBUG_ASSERT(in_flight_count_ == 0);
        release_all_chunks();
    }

    template <typename... Args>
    loia::Pair<loia::u32, T *> emplace(Owner *owner, Args &&...args) {
        ENGRAVE_DEBUG_ASSERT(owner);
        const auto slot = acquire_slot();
        auto &chunk = *chunks_[slot / ChunkSize];
        const auto local = slot % ChunkSize;
        auto &storage = chunk.storage[local];
        unpoison(&storage, sizeof(storage));
        const InFlightGuard in_flight{in_flight_count_};

        struct ConstructGuard {
            SlabPool &pool;
            Chunk &chunk;
            loia::usize local;
            loia::u32 slot;
            SlotStorage &storage;
            bool constructed = false;

            ~ConstructGuard() noexcept {
                if (!constructed) {
                    poison(&storage, sizeof(storage));
                    pool.free_slot(chunk, local, slot);
                }
            }
        } guard{*this, chunk, local, slot, storage};

        T *ptr = loia::construct_at(reinterpret_cast<T *>(storage.bytes), loia::forward<Args>(args)...);
        guard.constructed = true;
        chunk.meta[local].owner = owner;
        chunk.live_mask |= bit(local);
        ++live_count_;
        return {slot, ptr};
    }

    T *detach(loia::u32 slot) noexcept {
        ENGRAVE_DEBUG_ASSERT(slot < next_fresh_);
        auto &chunk = *chunks_[slot / ChunkSize];
        const auto local = slot % ChunkSize;
        ENGRAVE_DEBUG_ASSERT(chunk.live_mask & bit(local));
        chunk.live_mask &= ~bit(local);
        chunk.meta[local].owner = nullptr;
        --live_count_;
        ++in_flight_count_;
        return payload(chunk, local);
    }

    void finish_destroy(loia::u32 slot, T *ptr) noexcept {
        auto &chunk = *chunks_[slot / ChunkSize];
        const auto local = slot % ChunkSize;
        ENGRAVE_DEBUG_ASSERT(!(chunk.live_mask & bit(local)) && ptr == payload(chunk, local));
        loia::destroy_at(ptr);
        ENGRAVE_DEBUG_ASSERT(in_flight_count_ > 0);
        --in_flight_count_;
        auto &storage = chunk.storage[local];
        poison(&storage, sizeof(storage));
        // A destructor can allocate from this pool. Publish the slot only after it returns.
        free_slot(chunk, local, slot);
    }

    // The callback must detach the passed owner. It may also erase, emplace, or release chunks once empty.
    // Insertions into already visited chunks are left for another pass.
    template <typename Fn>
    void drain_owners(Fn &&fn) noexcept(loia::is_nothrow_invocable_v<Fn &, Owner &>) {
        if (empty()) return;
        for (loia::usize i = 0; i < chunks_.size(); ++i) {
            while (i < chunks_.size() && chunks_[i]->live_mask != 0) {
                auto &chunk = *chunks_[i];
                fn(*chunk.meta[ctz64(chunk.live_mask)].owner);
            }
        }
    }

    // Callbacks can modify payloads. Membership must stay fixed during iteration.
    template <typename Fn>
    void for_each_live(Fn &&fn) noexcept(loia::is_nothrow_invocable_v<Fn &, Owner &, T &>) {
        for_each_live_slot([&](Chunk &chunk, loia::usize local) noexcept(loia::is_nothrow_invocable_v<Fn &, Owner &, T &>) {
            fn(*chunk.meta[local].owner, *payload(chunk, local));
        });
    }

    template <typename Fn>
    void for_each_live_data(Fn &&fn) noexcept(loia::is_nothrow_invocable_v<Fn &, T &>) {
        for_each_live_slot(
            [&](Chunk &chunk, loia::usize local) noexcept(loia::is_nothrow_invocable_v<Fn &, T &>) { fn(*payload(chunk, local)); });
    }

    // Releases chunk storage only when no live, constructing, or detached slots remain.
    bool release_all_chunks() noexcept {
        if (!empty() || in_flight_count_ != 0) return false;
        for (const auto &chunk : chunks_) unpoison(chunk->storage, sizeof(chunk->storage));
        chunks_.clear();
        next_fresh_ = 0;
        free_head_ = invalid_slot;
        return true;
    }

    loia::u32 live_count() const noexcept { return live_count_; }

    bool empty() const noexcept { return live_count_ == 0; }

private:
    struct InFlightGuard {
        loia::u32 &count;

        explicit InFlightGuard(loia::u32 &c) noexcept : count(c) { ++count; }

        ~InFlightGuard() noexcept { --count; }
    };

    struct alignas(T) SlotStorage {
        loia::u8 bytes[sizeof(T)];
    };

    struct Chunk {
        Chunk() noexcept {}

        loia::u64 live_mask = 0;

        union Meta {
            Owner *owner;
            loia::u32 next_free;
        } meta[ChunkSize];

        SlotStorage storage[ChunkSize];
    };

    static constexpr loia::u32 invalid_slot = ~loia::u32{0};

    static constexpr loia::usize ctz64(loia::u64 mask) noexcept {
        return static_cast<loia::usize>(__builtin_ctzll(static_cast<unsigned long long>(mask)));
    }

    static constexpr loia::u64 bit(loia::usize local) noexcept { return loia::u64{1} << local; }

    static T *payload(Chunk &chunk, loia::usize local) noexcept {
        return __builtin_launder(reinterpret_cast<T *>(chunk.storage[local].bytes));
    }

    static void poison([[maybe_unused]] const void *address, [[maybe_unused]] loia::usize size) noexcept {
#if defined(__SANITIZE_ADDRESS__) || defined(ENGRAVE_SLAB_POOL_ASAN)
        __asan_poison_memory_region(address, size);
#endif
    }

    static void unpoison([[maybe_unused]] const void *address, [[maybe_unused]] loia::usize size) noexcept {
#if defined(__SANITIZE_ADDRESS__) || defined(ENGRAVE_SLAB_POOL_ASAN)
        __asan_unpoison_memory_region(address, size);
#endif
    }

    loia::u32 acquire_slot() {
        if (free_head_ != invalid_slot) {
            const auto slot = free_head_;
            free_head_ = chunks_[slot / ChunkSize]->meta[slot % ChunkSize].next_free;
            return slot;
        }
        if (next_fresh_ == invalid_slot) loia::panic("slab pool slot limit");
        if (next_fresh_ / ChunkSize == chunks_.size()) {
            chunks_.push_back(loia::make_box<Chunk>());
            auto &chunk = *chunks_.back();
            poison(chunk.storage, sizeof(chunk.storage));
        }
        return next_fresh_++;
    }

    void free_slot(Chunk &chunk, loia::usize local, loia::u32 slot) noexcept {
        chunk.meta[local].next_free = free_head_;
        free_head_ = slot;
    }

    template <typename Fn>
    void for_each_live_slot(Fn &&fn) noexcept(loia::is_nothrow_invocable_v<Fn &, Chunk &, loia::usize>) {
        if (empty()) return;
        for (auto &chunk : chunks_) {
            for (auto live = chunk->live_mask; live != 0; live &= live - 1) {
                fn(*chunk, ctz64(live));
            }
        }
    }

    loia::Vec<loia::Box<Chunk>> chunks_;
    loia::u32 live_count_ = 0;
    loia::u32 in_flight_count_ = 0;
    loia::u32 next_fresh_ = 0;
    loia::u32 free_head_ = invalid_slot;
};
} // namespace engrave::base

#undef ENGRAVE_SLAB_POOL_ASAN

// === logstream ===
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

export namespace engrave::base::logger {
struct Stream {
    Stream() = default;
    ~Stream() = default;
    Stream(const Stream &) = delete;
    Stream &operator=(const Stream &) = delete;

    Stream &operator<<(bool);
    Stream &operator<<(char);
    Stream &operator<<(short);
    Stream &operator<<(unsigned short);
    Stream &operator<<(char32_t);
    Stream &operator<<(int);
    Stream &operator<<(unsigned int);
    Stream &operator<<(long);
    Stream &operator<<(unsigned long);
    Stream &operator<<(long long);
    Stream &operator<<(unsigned long long);
    Stream &operator<<(float);
    Stream &operator<<(double);
    Stream &operator<<(const void *);
    Stream &operator<<(const char *);
    Stream &operator<<(loia::StrView);

    template <class S>
        requires requires(const S &s) {
            { s.data() } -> loia::SameAs<const char *>;
            { s.size() } -> loia::Integral;
        }
    Stream &operator<<(const S &text) {
        return *this << loia::StrView(text.data(), static_cast<loia::usize>(text.size()));
    }

    inline const loia::String &str() const noexcept { return buf_; }

private:
    loia::String buf_;
};
} // namespace engrave::base::logger

// === logger ===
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

export namespace engrave::base::logger {
enum struct Level { Off, Normal, Debug, Full };

bool enabled(Level level);

struct LogInput {
    explicit LogInput(loia::StrView type);
    ~LogInput();
    LogInput(const LogInput &) = delete;
    LogInput &operator=(const LogInput &) = delete;

    inline Stream &stream() { return stream_; }

    Stream &stream(const char *format, ...);

private:
    loia::StrView type_;
    Stream stream_;
};

void set_level(Level value);
} // namespace engrave::base::logger

// === asserts ===
/*
MIT License

Copyright (c) 2020 Igor Korsukov

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/

export namespace engrave::base::diagnostics {
bool assertion_diagnostics_enabled();
void assertion_failure(loia::StrView, const char *, int);
} // namespace engrave::base::diagnostics

// === flags ===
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

export namespace engrave::base {
struct Flag {
    constexpr inline Flag(int value) noexcept : i(value) {}

    constexpr inline Flag(unsigned int value) noexcept : i(int(value)) {}

    constexpr inline Flag(short value) noexcept : i(int(value)) {}

    constexpr inline Flag(unsigned short value) noexcept : i(int(value)) {}

    constexpr inline operator int() const noexcept { return i; }

    constexpr inline operator unsigned() const noexcept { return unsigned(i); }

private:
    int i = 0;
};

template <typename Enum>
struct Flags {
private:
    static_assert(sizeof(Enum) <= sizeof(int));
    static_assert(loia::is_enum_v<Enum>);

public:
    using Int = loia::conditional_t<loia::is_unsigned_v<loia::underlying_type_t<Enum>>, unsigned int, signed int>;

    using enum_type = Enum;

    constexpr inline Flags() : i(0) {}

    constexpr inline Flags(Enum flags) : i(Int(flags)) {}

    constexpr inline Flags(Flag flag) : i(flag) {}

    constexpr inline Flags &operator&=(int mask) {
        i &= mask;
        return *this;
    }

    constexpr inline Flags &operator&=(unsigned int mask) {
        i &= mask;
        return *this;
    }

    constexpr inline Flags &operator&=(Enum mask) {
        i &= Int(mask);
        return *this;
    }

    constexpr inline Flags &operator|=(Flags other) {
        i |= other.i;
        return *this;
    }

    constexpr inline Flags &operator|=(Enum other) {
        i |= Int(other);
        return *this;
    }

    constexpr inline Flags &operator^=(Flags other) {
        i ^= other.i;
        return *this;
    }

    constexpr inline Flags &operator^=(Enum other) {
        i ^= Int(other);
        return *this;
    }

    constexpr inline operator Int() const { return i; }

    constexpr inline Flags operator|(Flags other) const { return Flags(Flag(i | other.i)); }

    constexpr inline Flags operator|(Enum other) const { return Flags(Flag(i | Int(other))); }

    constexpr inline Flags operator^(Flags other) const { return Flags(Flag(i ^ other.i)); }

    constexpr inline Flags operator^(Enum other) const { return Flags(Flag(i ^ Int(other))); }

    constexpr inline Flags operator&(int mask) const { return Flags(Flag(i & mask)); }

    constexpr inline Flags operator&(unsigned int mask) const { return Flags(Flag(i & mask)); }

    constexpr inline Flags operator&(Enum other) const { return Flags(Flag(i & Int(other))); }

    constexpr inline Flags operator~() const { return Flags(Flag(~i)); }

    constexpr inline bool operator!() const { return !i; }

    constexpr inline bool test_flag(Enum flag) const { return (i & Int(flag)) == Int(flag) && (Int(flag) != 0 || i == Int(flag)); }

    constexpr inline Flags &set_flag(Enum flag, bool on = true) { return on ? (*this |= flag) : (*this &= ~Int(flag)); }

private:
    Int i = 0;
};
} // namespace engrave::base

// === enumset ===
// SPDX-License-Identifier: GPL-3.0-only

export namespace engrave::base {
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
} // namespace engrave::base

// === rgba ===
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

export namespace engrave::base {
using Rgba = loia::u32;

// masks RGB values
inline constexpr Rgba rgb_mask = 0x00ffffff;

// set RGB value
inline constexpr Rgba rgb(int r, int g, int b) noexcept { return (0xffu << 24) | ((r & 0xffu) << 16) | ((g & 0xffu) << 8) | (b & 0xffu); }

// set RGBA value
inline constexpr Rgba rgba(int r, int g, int b, int a) noexcept {
    return ((a & 0xffu) << 24) | ((r & 0xffu) << 16) | ((g & 0xffu) << 8) | (b & 0xffu);
}

// get red part of RGB
inline constexpr int get_red(Rgba rgba) noexcept { return (rgba >> 16) & 0xff; }

// get green part of RGB
inline constexpr int get_green(Rgba rgba) noexcept { return (rgba >> 8) & 0xff; }

// get blue part of RGB
inline constexpr int get_blue(Rgba rgba) noexcept { return rgba & 0xff; }

// get alpha part of RGBA
inline constexpr int get_alpha(Rgba rgba) noexcept { return rgba >> 24; }

inline constexpr bool is_valid_comp(int num) noexcept { return (num >= 0) && (num < 256); }

inline constexpr bool is_rgba_valid(int r, int g, int b, int a) noexcept {
    return is_valid_comp(r) && is_valid_comp(g) && is_valid_comp(b) && is_valid_comp(a);
}
} // namespace engrave::base

// === number ===
export namespace engrave::base {
// default
inline constexpr int compare_real_prec(7);

inline constexpr double pow_minus10(int prec) {
    double result = 1.0;
    for (int i = 0; i < prec; ++i) {
        result /= 10;
    }
    return result;
}

// use
inline constexpr double compare_real_epsilon = pow_minus10(::engrave::base::compare_real_prec);

template <typename T>
inline constexpr bool is_zero(T v) noexcept {
    if constexpr (loia::Limits<T>::is_integer) {
        return v == 0;
    } else {
        return loia::abs(v) <= ::engrave::base::compare_real_epsilon;
    }
}

template <typename T>
inline constexpr bool is_equal(T v1, T v2) noexcept {
    if constexpr (loia::Limits<T>::is_integer) {
        return v1 == v2;
    } else {
        return loia::abs(v1 - v2) <= loia::max(loia::abs(v1), loia::abs(v2)) * ::engrave::base::compare_real_epsilon;
    }
}

template <typename T>
inline T check_valid(T v, T def = T()) noexcept {
    if constexpr (loia::Limits<T>::is_integer) {
        return v;
    } else {
        bool valid = !loia::is_nan(v) && !loia::is_inf(v);
        if (!valid) {
            ENGRAVE_DEBUG_ASSERT(!loia::is_nan(v) && !loia::is_inf(v));
            return def;
        }
        return v;
    }
}

template <typename T>
struct NumberT {

    using value_type = T;

    constexpr NumberT() noexcept = default;

    NumberT(T v) noexcept : val_(engrave::base::check_valid(v)) {}

    //! NOTE At the moment, not all compilers have std::is_nan is constexpr,
    //! so we can't make check_valid is constexpr,
    //! so we can't make a copy constructor is constexpr.
    //! This function is a helper for creating constexpr variables.
    static constexpr NumberT<T> make(T v) noexcept {
        NumberT<T> n;
        n.val_ = v;
        return n;
    }

    NumberT<T> &operator=(T v) noexcept {
        val_ = engrave::base::check_valid(v);
        return *this;
    }

    inline operator T() const noexcept { return val_; }

    template <typename V>
    static T cast(V v) noexcept {
        return static_cast<T>(v);
    }

    inline constexpr T raw() const noexcept { return val_; }

    inline T &raw() noexcept { return val_; }

    inline double to_double() const noexcept { return static_cast<double>(val_); }

    inline NumberT<T> operator-() const noexcept { return NumberT<T>(-val_); }

    inline bool is_zero() const noexcept { return engrave::base::is_zero(val_); }

    inline bool is_negative() const noexcept { return val_ < static_cast<T>(0); }

    inline bool is_positive() const noexcept { return val_ > static_cast<T>(0); }

    inline bool operator==(const NumberT<T> &n) const noexcept { return engrave::base::is_equal(val_, n.val_); }

    inline bool operator==(T n) const noexcept { return engrave::base::is_equal(val_, n); }

    inline bool operator>(const NumberT<T> &n) const noexcept { return val_ > n.val_; }

    inline bool operator<(const NumberT<T> &n) const noexcept { return val_ < n.val_; }

    inline bool operator>(T n) const noexcept { return val_ > n; }

    inline bool operator<(T n) const noexcept { return val_ < n; }

    inline bool operator>=(const NumberT<T> &n) const noexcept { return val_ > n.val_ || engrave::base::is_equal(val_, n.val_); }

    inline bool operator<=(const NumberT<T> &n) const noexcept { return val_ < n.val_ || engrave::base::is_equal(val_, n.val_); }

    inline bool operator>=(T n) const noexcept { return val_ > n || engrave::base::is_equal(val_, n); }

    inline bool operator<=(T n) const noexcept { return val_ < n || engrave::base::is_equal(val_, n); }

    inline NumberT<T> operator+(const NumberT<T> &n) const noexcept { return NumberT<T>(val_ + n.val_); }

    inline NumberT<T> operator-(const NumberT<T> &n) const noexcept { return NumberT<T>(val_ - n.val_); }

    inline NumberT<T> operator+(T n) const noexcept { return NumberT<T>(val_ + n); }

    inline NumberT<T> operator-(T n) const noexcept { return NumberT<T>(val_ - n); }

    inline NumberT<T> &operator+=(const NumberT<T> &n) noexcept {
        val_ += engrave::base::check_valid(n.val_);
        return *this;
    }

    inline NumberT<T> &operator-=(const NumberT<T> &n) noexcept {
        val_ -= engrave::base::check_valid(n.val_);
        return *this;
    }

    inline NumberT<T> &operator+=(T n) noexcept {
        val_ += engrave::base::check_valid(n);
        return *this;
    }

    inline NumberT<T> &operator-=(T n) noexcept {
        val_ -= engrave::base::check_valid(n);
        return *this;
    }

    inline NumberT<T> operator/(const NumberT<T> &n) const noexcept { return NumberT<T>(val_ / n.val_); }

    inline NumberT<T> operator*(const NumberT<T> &n) const noexcept { return NumberT<T>(val_ * n.val_); }

    inline NumberT<T> operator/(T n) const noexcept { return NumberT<T>(val_ / n); }

    inline NumberT<T> operator*(T n) const noexcept { return NumberT<T>(val_ * n); }

    inline NumberT<T> &operator/=(const NumberT<T> &n) noexcept {
        val_ /= engrave::base::check_valid(n.val_, T(1));
        return *this;
    }

    inline NumberT<T> &operator*=(const NumberT<T> &n) noexcept {
        val_ *= engrave::base::check_valid(n.val_);
        return *this;
    }

    inline NumberT<T> &operator/=(T n) noexcept {
        val_ /= engrave::base::check_valid(n, T(1));
        return *this;
    }

    inline NumberT<T> &operator*=(T n) noexcept {
        val_ *= engrave::base::check_valid(n);
        return *this;
    }

protected:

    T val_ = T();
};

template <typename T>
inline NumberT<T> operator*(T a, const NumberT<T> &b) noexcept {
    return NumberT<T>(a * b.raw());
}

using real_t = NumberT<double>;

template <typename T>
const T &min(const T &a, const T &b) {
    return loia::min(a, b);
}

template <typename T>
const T &min(const NumberT<T> &a, const T &b) {
    return loia::min(a.raw(), b);
}

template <typename T>
const T &min(const T &a, const NumberT<T> &b) {
    return loia::min(a, b.raw());
}

template <typename T>
const T &max(const T &a, const T &b) {
    return loia::max(a, b);
}

template <typename T>
const T &max(const NumberT<T> &a, const T &b) {
    return loia::max(a.raw(), b);
}

template <typename T>
const T &max(const T &a, const NumberT<T> &b) {
    return loia::max(a, b.raw());
}

template <typename T>
inline T divide(const T &dividend, const T &divisor) {
    if (is_zero(divisor)) {
        ENGRAVE_DEBUG_ASSERT(!is_zero(divisor));
        return T();
    }
    return dividend / divisor;
}

template <typename T>
inline T divide(const T &dividend, const T &divisor, const T &def) {
    if (is_zero(divisor)) {
        return def;
    }
    return dividend / divisor;
}

template <typename T>
inline NumberT<T> divide(const NumberT<T> &dividend, const NumberT<T> &divisor, const NumberT<T> &def) {
    if (divisor.is_zero()) {
        return def;
    }
    return dividend / divisor;
}
} // namespace engrave::base

export template <typename T>
inline engrave::base::logger::Stream &operator<<(engrave::base::logger::Stream &s, const engrave::base::NumberT<T> &n) {
    s << n.raw();
    return s;
}

// === color ===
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

export namespace engrave::base {
struct Color {
    Color() noexcept;
    Color(const Color &other) noexcept;

    constexpr Color(int r, int g, int b, int a = ::engrave::base::Color::default_alpha) noexcept
        : rgba_(rgba(r, g, b, a)), is_valid_(is_rgba_valid(r, g, b, a)) {}

    Color(const char *color);

    ~Color() = default;

    Color &operator=(const Color &other) noexcept;

    bool operator<(const Color &other) const noexcept;

    loia::String to_string() const;
    static Color from_string(loia::StrView str);
    static Color from_string(const char *str);

    void set_named_color(loia::StrView color);
    void set_named_color(const char *color);
    void set_red(int value) noexcept;
    void set_green(int value) noexcept;
    void set_blue(int value) noexcept;
    void set_alpha(int value) noexcept;

    void apply_tint(double tint) noexcept;

    Color inverted() const noexcept;

    bool operator==(const Color &other) const noexcept;

    bool is_valid() const noexcept;

    int red() const noexcept;
    int green() const noexcept;
    int blue() const noexcept;
    int alpha() const noexcept;

    static constexpr int default_alpha = 255;

    static const Color transparent;
    static const Color black;
    static const Color white;
    static const Color red_color;
    static const Color green_color;
    static const Color blue_color;

private:

    void set_rgba(int r, int g, int b, int a) noexcept;
    void set_rgba(Rgba rgb) noexcept;

    Rgba rgba_ = rgba(0, 0, 0, ::engrave::base::Color::default_alpha);
    bool is_valid_ = false;
};

inline const Color Color::transparent = {255, 255, 255, 0};
inline const Color Color::black = {0, 0, 0, 255};
inline const Color Color::white = {255, 255, 255, 255};
inline const Color Color::red_color = {255, 0, 0, 255};
inline const Color Color::green_color = {0, 255, 0, 255};
inline const Color Color::blue_color{0, 0, 255, 255};

inline Color blend_colors(const Color &c1, const Color &c2) noexcept {
    float alpha1 = c1.alpha() / 255.f;
    float alpha2 = c2.alpha() / 255.f;

    float alpha_out = alpha2 + alpha1 * (1 - alpha2);

    if (is_zero(alpha_out)) {
        return Color(0, 0, 0, 0);
    }
    int r = (c2.red() * alpha2 + c1.red() * alpha1 * (1 - alpha2)) / alpha_out;
    int g = (c2.green() * alpha2 + c1.green() * alpha1 * (1 - alpha2)) / alpha_out;
    int b = (c2.blue() * alpha2 + c1.blue() * alpha1 * (1 - alpha2)) / alpha_out;

    return Color(r, g, b, alpha_out * 255);
}

inline Color blend_colors(const Color &c1, const Color &c2, float alpha) noexcept {
    float alpha1 = 1.0;
    float alpha2 = alpha;

    int r = (c2.red() * alpha2 + c1.red() * alpha1 * (1 - alpha2));
    int g = (c2.green() * alpha2 + c1.green() * alpha1 * (1 - alpha2));
    int b = (c2.blue() * alpha2 + c1.blue() * alpha1 * (1 - alpha2));

    return Color(r, g, b, 255);
}

} // namespace engrave::base

// === datetime ===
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

export namespace engrave::base {
enum struct DateFormat {
    ISO_DATE,
};

struct Date {
    Date() = default;

    inline Date(int y, int m, int d) : year_(y), month_(m), day_(d) {}

    static Date current_date();

    loia::String to_string(DateFormat format = DateFormat::ISO_DATE) const;
    static Date from_string_iso_format(loia::StrView str);

private:
    int year_ = 0;
    int month_ = 0;
    int day_ = 0;
};
} // namespace engrave::base

// === id ===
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

export namespace engrave::base {
struct ID {
    constexpr ID() noexcept = default;
    constexpr ID(const ID &) noexcept = default;
    constexpr ID(ID &&) noexcept = default;
    ID(loia::StrView id);

    constexpr ID(const loia::u64 &id) noexcept : id_(id) {}

    bool is_valid() const;

    constexpr ID &operator=(const ID &) noexcept = default;
    constexpr ID &operator=(ID &&) noexcept = default;
    ID &operator+=(const ID &id);

    ID operator+(const ID &id) const;
    ID operator^(const ID &id) const;

    constexpr bool operator==(const ID &id) const noexcept = default;
    constexpr auto operator<=>(const ID &id) const noexcept = default;

    constexpr bool operator==(loia::u64 id) const noexcept { return id_ == id; }

    loia::u64 to_uint64() const;
    loia::String to_string() const;


private:
    loia::u64 id_ = 0;
};

using IDList = loia::Vec<ID>;

inline bool contains_id(const IDList &list, const ID &id) { return loia::find(list.begin(), list.end(), id) != list.end(); }
} // namespace engrave::base

export inline engrave::base::logger::Stream &operator<<(engrave::base::logger::Stream &s, const engrave::base::ID &v) {
    s << v.to_uint64();
    return s;
}

// === ratio ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2024 MuseScore Limited and others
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

export namespace engrave::base {
[[nodiscard]] inline float db_to_linear(const float v) { return loia::pow(10.0f, v / 20.0f); }

[[nodiscard]] inline float linear_to_db(const float v) { return 20.0f * loia::log10(loia::abs(v)); }

//! NOTE logarithmic ratio (decibel)
using db_t = NumberT<float>;
} // namespace engrave::base

// === secs ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2024 MuseScore Limited and others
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

export namespace engrave::base {
using secs_t = NumberT<double>;
using msecs_t = NumberT<loia::i64>;
using usecs_t = NumberT<loia::i64>;

inline secs_t msecs_to_secs(msecs_t msecs) { return secs_t(msecs.raw() / 1000.0); }

inline msecs_t secs_to_msecs(secs_t secs) { return msecs_t(static_cast<loia::i64>(loia::llround(secs.raw() * 1000.0))); }

inline secs_t usecs_to_secs(usecs_t usecs) { return secs_t(usecs.raw() / 1000000.0); }

inline usecs_t secs_to_usecs(secs_t secs) { return usecs_t(static_cast<loia::i64>(loia::llround(secs.raw() * 1000000.0))); }
} // namespace engrave::base

// === text_ops ===
// SPDX-License-Identifier: GPL-3.0-only

export namespace engrave::base::text_ops {

inline constexpr loia::usize npos = loia::max_value<loia::usize>();

enum SpecialChar : char32_t {
    NUL = 0x0000,
    TABULATION = 0x0009,
    LINE_FEED = 0x000a,
    FORM_FEED = 0x000c,
    CARRIAGE_RETURN = 0x000d,
    SPACE = 0x0020,
    NBSP = 0x00a0,
    SOFT_HYPHEN = 0x00ad,
    REPLACEMENT_CHARACTER = 0xfffd,
    OBJECT_REPLACEMENT_CHARACTER = 0xfffc,
    BYTE_ORDER_MARK = 0xfeff,
    BYTE_ORDER_SWAPPED = 0xfffe,
    PARAGRAPH_SEPARATOR = 0x2029,
    LINE_SEPARATOR = 0x2028,
    LAST_VALID_CODE_POINT = 0x10ffff,
};

enum struct XmlEncoding {
    UNKNOWN,
    UTF_8,
    UTF_16LE,
    UTF_16BE,
};

namespace detail {

[[nodiscard]] constexpr bool is_hex_digit(char c) noexcept {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

// Encodes a single Unicode scalar into a stack-allocated UTF-8 byte sequence,
// mirroring loia::utf8::append by substituting U+FFFD for surrogates and out-of-range values.
struct Utf8CharBuf {
    char data[4]{};
    loia::usize len = 0;

    constexpr explicit Utf8CharBuf(char32_t cp) noexcept {
        if (cp <= 0x7F) {
            data[0] = static_cast<char>(cp);
            len = 1;
        } else if (cp <= 0x7FF) {
            data[0] = static_cast<char>(0xC0 | (cp >> 6));
            data[1] = static_cast<char>(0x80 | (cp & 0x3F));
            len = 2;
        } else if (cp <= 0xFFFF && (cp < 0xD800 || cp > 0xDFFF)) {
            data[0] = static_cast<char>(0xE0 | (cp >> 12));
            data[1] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            data[2] = static_cast<char>(0x80 | (cp & 0x3F));
            len = 3;
        } else if (cp > 0xFFFF && cp <= 0x10FFFF) {
            data[0] = static_cast<char>(0xF0 | (cp >> 18));
            data[1] = static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            data[2] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            data[3] = static_cast<char>(0x80 | (cp & 0x3F));
            len = 4;
        } else {
            data[0] = static_cast<char>(0xEF);
            data[1] = static_cast<char>(0xBF);
            data[2] = static_cast<char>(0xBD);
            len = 3;
        }
    }

    [[nodiscard]] constexpr loia::StrView view() const noexcept { return loia::StrView(data, len); }
};

} // namespace detail

// --- Scalar character classification, case folding & UTF-16 surrogates ---

[[nodiscard]] constexpr bool is_ascii(char32_t c) noexcept { return c <= 0x7f; }

[[nodiscard]] constexpr char to_ascii_char(char32_t c, bool *ok = nullptr) noexcept {
    if (is_ascii(c)) {
        if (ok) {
            *ok = true;
        }
        return static_cast<char>(c);
    }
    if (ok) {
        *ok = false;
    }
    return '?';
}

[[nodiscard]] constexpr bool is_ascii_space(char32_t c) noexcept { return c == U' ' || (c >= U'\t' && c <= U'\r'); }

[[nodiscard]] constexpr bool is_ascii_upper(char32_t c) noexcept { return c >= U'A' && c <= U'Z'; }

[[nodiscard]] constexpr bool is_ascii_lower(char32_t c) noexcept { return c >= U'a' && c <= U'z'; }

[[nodiscard]] constexpr char ascii_lower(char c) noexcept { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c; }

[[nodiscard]] constexpr char ascii_upper(char c) noexcept { return c >= 'a' && c <= 'z' ? static_cast<char>(c - ('a' - 'A')) : c; }

// Matches Char::is_space / QChar::isSpace() without narrowing non-ASCII scalars onto ASCII.
[[nodiscard]] constexpr bool is_unicode_space(char32_t c) noexcept {
    if (c <= 0x7F) {
        return is_ascii_space(c);
    }
    static constexpr loia::Array<char32_t, 19> kNonAsciiSpaces{
        U'\u0085', U'\u00A0', U'\u1680', U'\u2000', U'\u2001', U'\u2002', U'\u2003', U'\u2004', U'\u2005', U'\u2006',
        U'\u2007', U'\u2008', U'\u2009', U'\u200A', U'\u2028', U'\u2029', U'\u202F', U'\u205F', U'\u3000',
    };
    const auto *it = loia::lower_bound(kNonAsciiSpaces.begin(), kNonAsciiSpaces.end(), c);
    return it != kNonAsciiSpaces.end() && *it == c;
}

[[nodiscard]] constexpr bool is_unicode_letter(char32_t c) noexcept { return is_ascii_upper(c) || is_ascii_lower(c); }

[[nodiscard]] constexpr bool is_unicode_digit(char32_t c) noexcept { return c >= U'0' && c <= U'9'; }

[[nodiscard]] constexpr int digit_value(char32_t c) noexcept { return is_unicode_digit(c) ? static_cast<int>(c - U'0') : -1; }

[[nodiscard]] constexpr bool is_unicode_punct(char32_t c) noexcept {
    return (c >= 0x21 && c <= 0x2F) || (c >= 0x3A && c <= 0x40) || (c >= 0x5B && c <= 0x60) || (c >= 0x7B && c <= 0x7E);
}

[[nodiscard]] constexpr char32_t to_lower_char(char32_t c) noexcept { return is_ascii_upper(c) ? c + (U'a' - U'A') : c; }

[[nodiscard]] constexpr char32_t to_upper_char(char32_t c) noexcept { return is_ascii_lower(c) ? c - (U'a' - U'A') : c; }

// Matches legacy Char::is_lower / Char::is_upper: true whenever case folding leaves the scalar unchanged.
[[nodiscard]] constexpr bool is_lower_char(char32_t c) noexcept { return to_lower_char(c) == c; }

[[nodiscard]] constexpr bool is_upper_char(char32_t c) noexcept { return to_upper_char(c) == c; }

[[nodiscard]] constexpr bool is_musicxml_space(char32_t c) noexcept { return is_ascii_space(c) || c == U'\u00A0' || c == U'\u3000'; }

[[nodiscard]] constexpr bool is_line_break(char32_t c) noexcept { return c == U'\n' || c == U'\r' || c == U'\u2028' || c == U'\u2029'; }

[[nodiscard]] constexpr bool is_word_char(char32_t c) noexcept {
    return is_unicode_digit(c) || is_ascii_upper(c) || is_ascii_lower(c) || c == U'_';
}

[[nodiscard]] constexpr bool is_high_surrogate(char32_t ucs4) noexcept { return (ucs4 & 0xfffffc00) == 0xd800; }

[[nodiscard]] constexpr bool is_low_surrogate(char32_t ucs4) noexcept { return (ucs4 & 0xfffffc00) == 0xdc00; }

[[nodiscard]] constexpr bool is_surrogate(char32_t ucs4) noexcept { return ucs4 - 0xd800u < 2048u; }

[[nodiscard]] constexpr char32_t surrogate_to_ucs4(char16_t high, char16_t low) noexcept {
    return (static_cast<char32_t>(high) << 10) + low - 0x35fdc00;
}

[[nodiscard]] constexpr char16_t high_surrogate(char32_t ucs4) noexcept { return static_cast<char16_t>((ucs4 >> 10) + 0xd7c0); }

[[nodiscard]] constexpr char16_t low_surrogate(char32_t ucs4) noexcept { return static_cast<char16_t>(ucs4 % 0x400 + 0xdc00); }

[[nodiscard]] constexpr bool requires_surrogates(char32_t ucs4) noexcept { return ucs4 >= 0x10000; }

// --- UTF-8 / UTF-16 / UCS-4 codecs ---

[[nodiscard]] XmlEncoding xml_encoding(loia::StrView data) noexcept;

[[nodiscard]] inline XmlEncoding xml_encoding(loia::Span<const loia::u8> data) noexcept {
    return xml_encoding(loia::StrView(reinterpret_cast<const char *>(data.data()), data.size()));
}

[[nodiscard]] loia::String utf16le_to_utf8(loia::StrView data) noexcept;
[[nodiscard]] loia::String utf16be_to_utf8(loia::StrView data) noexcept;

[[nodiscard]] inline bool is_valid_utf8(loia::StrView src) noexcept { return loia::utf8::is_valid(src); }

[[nodiscard]] loia::String from_utf8(const char *str) noexcept;
[[nodiscard]] loia::String from_utf8(loia::StrView str) noexcept;

[[nodiscard]] inline loia::String from_utf8(loia::Span<const loia::u8> data) noexcept {
    return from_utf8(loia::StrView(reinterpret_cast<const char *>(data.data()), data.size()));
}

[[nodiscard]] loia::String from_ascii(const char *str, loia::usize size = npos) noexcept;
[[nodiscard]] loia::String from_ascii(loia::StrView str) noexcept;

[[nodiscard]] loia::String from_ucs4(char32_t ch) noexcept;
[[nodiscard]] loia::String from_ucs4(const char32_t *str, loia::usize size = npos) noexcept;

[[nodiscard]] loia::Vec<loia::u8> to_utf8_bytes(loia::StrView str) noexcept;
[[nodiscard]] loia::Vec<loia::u8> to_ascii_bytes(loia::StrView str, bool *ok = nullptr) noexcept;
[[nodiscard]] loia::Vec<char16_t> to_u16_vec(loia::StrView str) noexcept;
[[nodiscard]] loia::Vec<char32_t> to_u32_vec(loia::StrView str) noexcept;

// --- Codepoint navigation & scanning ---

[[nodiscard]] constexpr loia::utf8::Codepoint decode_at(loia::StrView text, loia::usize offset) noexcept {
    const auto step = loia::utf8::decode_next(text, offset);
    loia::utf8::Codepoint out{};
    out.cp = step.cp;
    out.pos = offset;
    out.len = step.len;
    return out;
}

[[nodiscard]] constexpr loia::utf8::Codepoint decode_before(loia::StrView text, loia::usize end_offset) noexcept {
    const auto step = loia::utf8::decode_prev(text, end_offset);
    loia::utf8::Codepoint out{};
    out.cp = step.cp;
    out.pos = loia::min(end_offset, text.size()) - step.len;
    out.len = step.len;
    return out;
}

[[nodiscard]] constexpr char32_t first_codepoint(loia::StrView text) noexcept { return loia::utf8::decode_next(text).cp; }

[[nodiscard]] constexpr loia::usize codepoint_count(loia::StrView text) noexcept { return loia::utf8::codepoint_count(text); }

[[nodiscard]] constexpr loia::usize codepoint_count(loia::StrView text, loia::usize offset, loia::usize len) noexcept {
    return offset < text.size() ? loia::utf8::codepoint_count(text.substr(offset, len)) : 0;
}

[[nodiscard]] constexpr loia::usize offset_for_codepoint(loia::StrView text, loia::usize cp_index) noexcept {
    return loia::utf8::byte_offset_for_codepoint(text, cp_index);
}

[[nodiscard]] constexpr loia::usize consume_musicxml_space(loia::StrView text) noexcept {
    const auto step = loia::utf8::decode_next(text);
    return is_musicxml_space(step.cp) ? step.len : 0;
}

[[nodiscard]] constexpr loia::usize find_line_break(loia::StrView text) noexcept {
    for (const auto step : loia::utf8::codepoints(text)) {
        if (is_line_break(step.cp)) {
            return step.pos;
        }
    }
    return npos;
}

[[nodiscard]] constexpr loia::StrView trim_ascii_start(loia::StrView text) noexcept {
    while (!text.empty() && is_ascii_space(static_cast<unsigned char>(text.front()))) {
        text.remove_prefix(1);
    }
    return text;
}

[[nodiscard]] constexpr loia::usize digit_count(loia::StrView text) noexcept {
    loia::usize i = 0;
    while (i < text.size() && is_unicode_digit(static_cast<unsigned char>(text[i]))) {
        ++i;
    }
    return i;
}

// --- Case folding, comparison & trimming ---

[[nodiscard]] inline loia::String to_lower_ascii(loia::StrView text) noexcept {
    loia::String out(text);
    for (char &c : out) {
        c = ascii_lower(c);
    }
    return out;
}

[[nodiscard]] inline loia::String to_upper_ascii(loia::StrView text) noexcept {
    loia::String out(text);
    for (char &c : out) {
        c = ascii_upper(c);
    }
    return out;
}

[[nodiscard]] inline loia::String to_lower(loia::StrView text) noexcept { return to_lower_ascii(text); }

[[nodiscard]] inline loia::String to_upper(loia::StrView text) noexcept { return to_upper_ascii(text); }

[[nodiscard]] constexpr bool starts_with_ignore_case(loia::StrView text, loia::StrView prefix) noexcept {
    if (text.size() < prefix.size()) {
        return false;
    }
    for (loia::usize i = 0; i < prefix.size(); ++i) {
        if (ascii_lower(text[i]) != ascii_lower(prefix[i])) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] constexpr bool equals_ignore_case(loia::StrView a, loia::StrView b) noexcept {
    return a.size() == b.size() && starts_with_ignore_case(a, b);
}

[[nodiscard]] constexpr bool ends_with_ignore_case(loia::StrView text, loia::StrView suffix) noexcept {
    return text.size() >= suffix.size() && starts_with_ignore_case(text.substr(text.size() - suffix.size()), suffix);
}

[[nodiscard]] constexpr bool contains_ignore_case(loia::StrView text, loia::StrView needle) noexcept {
    if (needle.size() > text.size()) {
        return false;
    }
    for (loia::usize i = 0; i <= text.size() - needle.size(); ++i) {
        if (starts_with_ignore_case(text.substr(i), needle)) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] constexpr loia::StrView trim_ascii(loia::StrView text) noexcept { return text.trim(); }

[[nodiscard]] inline loia::StrView trim_unicode(loia::StrView text) noexcept {
    while (!text.empty()) {
        const auto step = loia::utf8::decode_next(text);
        if (!is_unicode_space(step.cp)) {
            break;
        }
        text.remove_prefix(step.len);
    }
    while (!text.empty()) {
        const auto step = loia::utf8::decode_prev(text, text.size());
        if (!is_unicode_space(step.cp)) {
            break;
        }
        text.remove_suffix(step.len);
    }
    return text;
}

// --- Slicing, searching, counting, splitting & joining ---

[[nodiscard]] constexpr loia::StrView mid(loia::StrView text, loia::usize pos, loia::usize count = npos) noexcept {
    return pos <= text.size() ? text.substr(pos, count) : loia::StrView{};
}

[[nodiscard]] constexpr loia::StrView left(loia::StrView text, loia::usize n) noexcept { return mid(text, 0, n); }

[[nodiscard]] constexpr loia::StrView right(loia::StrView text, loia::usize n) noexcept {
    return n >= text.size() ? text : text.substr(text.size() - n);
}

[[nodiscard]] constexpr loia::Optional<loia::usize> find_char(loia::StrView text, char32_t ch, loia::usize from = 0) noexcept {
    const detail::Utf8CharBuf needle(ch);
    return text.find(needle.view(), from);
}

[[nodiscard]] constexpr loia::Optional<loia::usize> rfind_char(loia::StrView text, char32_t ch, loia::usize from = npos) noexcept {
    const detail::Utf8CharBuf needle(ch);
    return text.rfind(needle.view(), from);
}

[[nodiscard]] constexpr bool contains_char(loia::StrView text, char32_t ch) noexcept { return find_char(text, ch).has_value(); }

[[nodiscard]] constexpr int count(loia::StrView text, loia::StrView needle) noexcept {
    int n = 0;
    if (!needle.empty()) {
        for (auto pos = text.find(needle); pos; pos = text.find(needle, *pos + needle.size())) {
            ++n;
        }
    }
    return n;
}

[[nodiscard]] constexpr int count(loia::StrView text, char32_t ch) noexcept {
    const detail::Utf8CharBuf needle(ch);
    return count(text, needle.view());
}

[[nodiscard]] constexpr bool starts_with_char(loia::StrView text, char32_t ch, bool ignore_case = false) noexcept {
    const detail::Utf8CharBuf needle(ch);
    return ignore_case ? starts_with_ignore_case(text, needle.view()) : text.starts_with(needle.view());
}

[[nodiscard]] constexpr bool ends_with_char(loia::StrView text, char32_t ch, bool ignore_case = false) noexcept {
    const detail::Utf8CharBuf needle(ch);
    return ignore_case ? ends_with_ignore_case(text, needle.view()) : text.ends_with(needle.view());
}

[[nodiscard]] inline loia::Vec<loia::StrView> split(loia::StrView text, char delim, bool skip_empty = false) noexcept {
    loia::Vec<loia::StrView> out;
    loia::usize start = 0;
    while (const auto pos = text.find(delim, start)) {
        if (!skip_empty || *pos != start) {
            out.push_back(text.slice(start, *pos));
        }
        start = *pos + 1;
    }
    if (!skip_empty || start != text.size()) {
        out.push_back(text.substr(start));
    }
    return out;
}

[[nodiscard]] inline loia::Vec<loia::StrView> split(loia::StrView text, loia::StrView delim, bool skip_empty = false) noexcept {
    loia::Vec<loia::StrView> out;
    loia::usize start = 0;
    if (!delim.empty()) {
        while (const auto pos = text.find(delim, start)) {
            if (!skip_empty || *pos != start) {
                out.push_back(text.slice(start, *pos));
            }
            start = *pos + delim.size();
        }
    }
    if (!skip_empty || start != text.size()) {
        out.push_back(text.substr(start));
    }
    return out;
}

[[nodiscard]] inline loia::Vec<loia::StrView> split(loia::StrView text, char32_t delim, bool skip_empty = false) noexcept {
    const detail::Utf8CharBuf needle(delim);
    return split(text, needle.view(), skip_empty);
}

[[nodiscard]] inline loia::Vec<loia::String> split_strings(loia::StrView text, loia::StrView delim, bool skip_empty = false) noexcept {
    const auto parts = split(text, delim, skip_empty);
    loia::Vec<loia::String> out;
    out.reserve(parts.size());
    for (const loia::StrView part : parts) {
        out.emplace_back(part);
    }
    return out;
}

[[nodiscard]] inline loia::Vec<loia::String> split_strings(loia::StrView text, char delim, bool skip_empty = false) noexcept {
    return split_strings(text, loia::StrView(&delim, 1), skip_empty);
}

[[nodiscard]] inline loia::Vec<loia::String> split_strings(loia::StrView text, char32_t delim, bool skip_empty = false) noexcept {
    const detail::Utf8CharBuf needle(delim);
    return split_strings(text, needle.view(), skip_empty);
}

[[nodiscard]] inline loia::String join(loia::Span<const loia::StrView> parts, loia::StrView sep) noexcept {
    if (parts.empty()) {
        return {};
    }
    loia::usize total = sep.size() * (parts.size() - 1);
    for (const loia::StrView part : parts) {
        total += part.size();
    }
    loia::String out = loia::String::with_capacity(total);
    for (loia::usize i = 0; i < parts.size(); ++i) {
        if (i > 0) {
            out.append(sep);
        }
        out.append(parts[i]);
    }
    return out;
}

[[nodiscard]] inline loia::String join(loia::Span<const loia::StrView> parts, char sep) noexcept {
    return join(parts, loia::StrView(&sep, 1));
}

[[nodiscard]] inline loia::String join(loia::Span<const loia::StrView> parts, char32_t sep) noexcept {
    const detail::Utf8CharBuf buf(sep);
    return join(parts, buf.view());
}

[[nodiscard]] inline loia::String join(loia::Span<const loia::String> parts, loia::StrView sep) noexcept {
    if (parts.empty()) {
        return {};
    }
    loia::usize total = sep.size() * (parts.size() - 1);
    for (const loia::String &part : parts) {
        total += part.size();
    }
    loia::String out = loia::String::with_capacity(total);
    for (loia::usize i = 0; i < parts.size(); ++i) {
        if (i > 0) {
            out.append(sep);
        }
        out.append(parts[i].view());
    }
    return out;
}

[[nodiscard]] inline loia::String join(loia::Span<const loia::String> parts, char sep) noexcept {
    return join(parts, loia::StrView(&sep, 1));
}

[[nodiscard]] inline loia::String join(loia::Span<const loia::String> parts, char32_t sep) noexcept {
    const detail::Utf8CharBuf buf(sep);
    return join(parts, buf.view());
}

// --- Value & in-place mutations ---

[[nodiscard]] inline loia::String replace_all(loia::StrView text, loia::StrView from, loia::StrView to) noexcept {
    if (from.empty() || from == to) {
        return loia::String(text);
    }
    auto pos = text.find(from);
    if (!pos) {
        return loia::String(text);
    }
    loia::String out = loia::String::with_capacity(text.size());
    loia::usize start = 0;
    do {
        out.append(text.slice(start, *pos));
        out.append(to);
        start = *pos + from.size();
        pos = text.find(from, start);
    } while (pos);
    out.append(text.substr(start));
    return out;
}

loia::String &replace_in_place(loia::String &s, loia::StrView before, loia::StrView after) noexcept;

inline loia::String &replace_char(loia::String &s, char32_t before, char32_t after) noexcept {
    const detail::Utf8CharBuf b(before);
    const detail::Utf8CharBuf a(after);
    return replace_in_place(s, b.view(), a.view());
}

inline loia::String &remove_all(loia::String &s, loia::StrView needle) noexcept { return replace_in_place(s, needle, loia::StrView{}); }

loia::String &remove_range(loia::String &s, loia::usize position, loia::usize n = npos) noexcept;

// Removes only the first occurrence of ch.
inline loia::String &remove_first_char(loia::String &s, char32_t ch) noexcept {
    const detail::Utf8CharBuf needle(ch);
    if (const auto pos = s.view().find(needle.view())) {
        remove_range(s, *pos, needle.len);
    }
    return s;
}

loia::String &insert_at(loia::String &s, loia::usize position, loia::StrView str) noexcept;
loia::String &prepend(loia::String &s, loia::StrView prefix) noexcept;

inline loia::String &prepend_char(loia::String &s, char32_t ch) noexcept {
    const detail::Utf8CharBuf buf(ch);
    return prepend(s, buf.view());
}

inline loia::String &append_char(loia::String &s, char32_t ch) noexcept {
    loia::utf8::append(s, ch);
    return s;
}

inline void chop(loia::String &s, loia::usize n) noexcept {
    if (n >= s.size()) {
        s.clear();
    } else {
        s.resize(s.size() - n);
    }
}

inline void truncate(loia::String &s, loia::usize position) noexcept {
    if (position < s.size()) {
        s.resize(position);
    }
}

// --- Parsing & formatting ---

template <loia::CharconvInt T = int>
[[nodiscard]] inline loia::Optional<loia::remove_cv_t<T>> parse_int(loia::StrView text, int base = 10) noexcept {
    using U = loia::remove_cv_t<T>;
    loia::StrView sv = trim_ascii(text);
    if (sv.empty()) {
        return loia::nullopt;
    }

    bool negative = false;
    if (sv.front() == '-') {
        negative = true;
        sv.remove_prefix(1);
    } else if (sv.front() == '+') {
        sv.remove_prefix(1);
    }

    if (base == 0) {
        if (sv.size() >= 3 && sv[0] == '0' && (sv[1] == 'x' || sv[1] == 'X') && detail::is_hex_digit(sv[2])) {
            base = 16;
            sv.remove_prefix(2);
        } else if (!sv.empty() && sv[0] == '0') {
            base = 8;
        } else {
            base = 10;
        }
    } else if (base == 16) {
        if (sv.size() >= 3 && sv[0] == '0' && (sv[1] == 'x' || sv[1] == 'X') && detail::is_hex_digit(sv[2])) {
            sv.remove_prefix(2);
        }
    }

    if (sv.empty() || base < 2 || base > 36) {
        return loia::nullopt;
    }

    const auto parsed = loia::from_chars<loia::u64>(sv, base);
    if (!parsed) {
        return loia::nullopt;
    }
    const loia::u64 mag = *parsed;

    if constexpr (loia::is_signed_v<U>) {
        constexpr loia::u64 max_pos = static_cast<loia::u64>(loia::max_value<U>());
        constexpr loia::u64 max_neg = max_pos + 1ULL;
        if (mag > (negative ? max_neg : max_pos)) {
            return loia::nullopt;
        }
        if (negative) {
            if (mag == max_neg) {
                return loia::min_value<U>();
            }
            return static_cast<U>(-static_cast<loia::i64>(mag));
        }
        return static_cast<U>(mag);
    } else {
        if (negative) {
            return loia::nullopt;
        }
        constexpr loia::u64 max_val = static_cast<loia::u64>(loia::max_value<U>());
        if (mag > max_val) {
            return loia::nullopt;
        }
        return static_cast<U>(mag);
    }
}

[[nodiscard]] inline loia::Optional<double> parse_double(loia::StrView text) noexcept {
    loia::StrView sv = trim_ascii(text);
    if (sv.empty()) {
        return loia::nullopt;
    }
    if (sv.front() == '+') {
        sv.remove_prefix(1);
        if (sv.empty() || sv.front() == '+' || sv.front() == '-') {
            return loia::nullopt;
        }
    }
    const auto parsed = loia::from_chars<double>(sv);
    if (!parsed) {
        return loia::nullopt;
    }
    return *parsed;
}

[[nodiscard]] int to_int(loia::StrView sv, bool *ok = nullptr, int base = 10) noexcept;
[[nodiscard]] unsigned int to_u_int(loia::StrView sv, bool *ok = nullptr, int base = 10) noexcept;
[[nodiscard]] double to_double(loia::StrView sv, bool *ok = nullptr) noexcept;

[[nodiscard]] inline float to_float(loia::StrView sv, bool *ok = nullptr) noexcept { return static_cast<float>(to_double(sv, ok)); }

[[nodiscard]] loia::String number(int n, int base = 10) noexcept;
[[nodiscard]] loia::String number(loia::i64 n) noexcept;
[[nodiscard]] loia::String number(loia::usize n) noexcept;
[[nodiscard]] loia::String number(double n, int prec = 6) noexcept;

[[nodiscard]] loia::String do_args(loia::StrView fmt, loia::Span<const loia::StrView> args) noexcept;

namespace detail {

struct ArgValue {
    loia::String owned;
    loia::StrView borrowed;
    bool is_owned = false;

    inline explicit ArgValue(loia::StrView v) noexcept : borrowed(v) {}

    inline explicit ArgValue(const char *s) noexcept : borrowed(s ? loia::StrView(s) : loia::StrView{}) {}

    inline explicit ArgValue(loia::String s) noexcept : owned(loia::move(s)), is_owned(true) {}

    [[nodiscard]] inline loia::StrView view() const noexcept { return is_owned ? owned.view() : borrowed; }
};

template <class T>
[[nodiscard]] inline ArgValue to_arg_value(const T &v) noexcept {
    using U = loia::remove_cvref_t<T>;
    if constexpr (loia::SameAs<U, const char *> || loia::SameAs<U, char *>) {
        return ArgValue(static_cast<const char *>(v));
    } else if constexpr (loia::ConvertibleTo<const T &, loia::StrView>) {
        return ArgValue(loia::StrView(v));
    } else if constexpr (loia::SameAs<U, double> || loia::SameAs<U, float>) {
        return ArgValue(number(static_cast<double>(v)));
    } else if constexpr (loia::is_integral_v<U>) {
        if constexpr (loia::SameAs<U, bool> || (loia::is_signed_v<U> && sizeof(U) <= sizeof(int))) {
            return ArgValue(number(static_cast<int>(v)));
        } else if constexpr (loia::is_signed_v<U>) {
            return ArgValue(number(static_cast<loia::i64>(v)));
        } else {
            return ArgValue(number(static_cast<loia::usize>(v)));
        }
    } else {
        static_assert(loia::SameAs<U, void>, "Unsupported argument type for muse::text_ops::arg");
    }
}

} // namespace detail

template <class... Args>
    requires(sizeof...(Args) >= 1)
[[nodiscard]] inline loia::String arg(loia::StrView fmt, const Args &...args) noexcept {
    const loia::Array<detail::ArgValue, sizeof...(Args)> values{detail::to_arg_value(args)...};
    loia::Array<loia::StrView, sizeof...(Args)> views{};
    for (loia::usize i = 0; i < sizeof...(Args); ++i) {
        views[i] = values[i].view();
    }
    return do_args(fmt, views);
}

// --- XML escaping & entity decoding ---

// Escapes XML special characters and strips XML 1.0 illegal control bytes (< 0x20 except \t, \n, \r).
[[nodiscard]] inline loia::String xml_escape(loia::StrView text) noexcept {
    loia::String out = loia::String::with_capacity(text.size());
    for (char ch : text) {
        switch (ch) {
            case '<': out.append("&lt;"); break;
            case '>': out.append("&gt;"); break;
            case '&': out.append("&amp;"); break;
            case '"': out.append("&quot;"); break;
            default:
                if (static_cast<unsigned char>(ch) < 0x20 && ch != '\t' && ch != '\n' && ch != '\r') {
                    break;
                }
                out.push_back(ch);
        }
    }
    return out;
}

[[nodiscard]] inline loia::String xml_escape(char32_t ch) noexcept {
    const detail::Utf8CharBuf buf(ch);
    return xml_escape(buf.view());
}

[[nodiscard]] loia::String decode_xml_entities(loia::StrView src) noexcept;

} // namespace engrave::base::text_ops

#ifdef ENGRAVE_SLAB_POOL_ASAN
#undef ENGRAVE_SLAB_POOL_ASAN
#endif
