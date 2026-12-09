/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

#include <loia/assert.h>
#include <loia/box.h>
#include <loia/io.h>
#include <loia/traits.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define MUSE_SLAB_POOL_ASAN
#endif
#endif
#if defined(__SANITIZE_ADDRESS__) || defined(MUSE_SLAB_POOL_ASAN)
#include <sanitizer/asan_interface.h>
#endif

namespace muse {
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
        LOIA_DEBUG_ASSERT(in_flight_count_ == 0);
        release_all_chunks();
    }

    template <typename... Args>
    loia::Pair<loia::u32, T *> emplace(Owner *owner, Args &&...args) {
        LOIA_DEBUG_ASSERT(owner);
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
        LOIA_DEBUG_ASSERT(slot < next_fresh_);
        auto &chunk = *chunks_[slot / ChunkSize];
        const auto local = slot % ChunkSize;
        LOIA_DEBUG_ASSERT(chunk.live_mask & bit(local));
        chunk.live_mask &= ~bit(local);
        chunk.meta[local].owner = nullptr;
        --live_count_;
        ++in_flight_count_;
        return payload(chunk, local);
    }

    void finish_destroy(loia::u32 slot, T *ptr) noexcept {
        auto &chunk = *chunks_[slot / ChunkSize];
        const auto local = slot % ChunkSize;
        LOIA_DEBUG_ASSERT(!(chunk.live_mask & bit(local)) && ptr == payload(chunk, local));
        loia::destroy_at(ptr);
        LOIA_DEBUG_ASSERT(in_flight_count_ > 0);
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
#if defined(__SANITIZE_ADDRESS__) || defined(MUSE_SLAB_POOL_ASAN)
        __asan_poison_memory_region(address, size);
#endif
    }

    static void unpoison([[maybe_unused]] const void *address, [[maybe_unused]] loia::usize size) noexcept {
#if defined(__SANITIZE_ADDRESS__) || defined(MUSE_SLAB_POOL_ASAN)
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
} // namespace muse

#undef MUSE_SLAB_POOL_ASAN
