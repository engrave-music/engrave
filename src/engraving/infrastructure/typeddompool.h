/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <stdexcept>

#include <loia/box.h>
#include <loia/traits.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "../dom/domid.h"

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define ENGRAVE_DOM_POOL_ASAN
#endif
#endif
#if defined(__SANITIZE_ADDRESS__) || defined(ENGRAVE_DOM_POOL_ASAN)
#include <sanitizer/asan_interface.h>
#endif

namespace mu::engraving {

template <typename T, loia::usize ChunkSize>
struct TypedDomPool {
    static_assert(ChunkSize >= 8 && ChunkSize <= 64 && (ChunkSize & (ChunkSize - 1)) == 0,
                  "TypedDomPool ChunkSize must be a power of 2 in [8, 64]");

    explicit TypedDomPool(ElementType type_tag = ElementType::INVALID, bool layout_pool = false) noexcept
        : type_tag_(type_tag), layout_pool_(layout_pool) {}

    TypedDomPool(const TypedDomPool &) = delete;
    TypedDomPool &operator=(const TypedDomPool &) = delete;

    ~TypedDomPool() noexcept {
        assert(live_count_ == 0 && in_flight_count_ == 0);
        for (const auto &chunk : chunks_) {
            assert((chunk->live_mask & ~chunk->destroying_mask) == 0);
            assert(chunk->live_mask == 0 && chunk->destroying_mask == 0);
            unpoison(chunk->storage, sizeof(chunk->storage));
        }
    }

    template <typename ConstructFn>
    loia::Pair<DomId, T *> emplace_with(ConstructFn &&construct_fn) {
        const uint32_t slot = acquire_slot();
        auto &chunk = *chunks_[slot / ChunkSize];
        const loia::usize local = slot % ChunkSize;
        auto &storage = chunk.storage[local];
        unpoison(&storage, sizeof(storage));
        const InFlightGuard in_flight{in_flight_count_};

        struct ConstructGuard {
            TypedDomPool &pool;
            Chunk &chunk;
            loia::usize local;
            uint32_t slot;
            SlotStorage &storage;
            bool constructed = false;

            ~ConstructGuard() noexcept {
                if (!constructed) {
                    chunk.live_mask &= ~bit(local);
                    --pool.live_count_;
                    poison(&storage, sizeof(storage));
                    if (pool.bump_gen(chunk, local)) {
                        pool.free_slot(chunk, local, slot);
                    }
                }
            }
        } guard{*this, chunk, local, slot, storage};

        // Mark slot live before running T's constructor so children constructed inside
        // T's ctor/copy-ctor can resolve parent_ == T's DomHandle immediately.
        chunk.live_mask |= bit(local);
        ++live_count_;

        const DomId pre_id =
            type_tag_ != ElementType::INVALID ? DomId::make(slot + 1u, chunk.gen[local], type_tag_, layout_pool_) : DomId{};
        T *ptr = [&]() {
            if constexpr (requires { construct_fn(static_cast<void *>(storage.bytes), pre_id); }) {
                return construct_fn(static_cast<void *>(storage.bytes), pre_id);
            } else {
                return construct_fn(static_cast<void *>(storage.bytes));
            }
        }();
        assert(ptr == reinterpret_cast<T *>(storage.bytes));
        guard.constructed = true;

        ElementType tag = type_tag_;
        if constexpr (requires(const T &obj) { obj.type(); }) {
            if constexpr (loia::is_same_v<decltype(ptr->type()), ElementType>) {
                tag = ptr->type();
                assert(type_tag_ == ElementType::INVALID || tag == type_tag_);
            }
        }
        const DomId id = DomId::make(slot + 1u, chunk.gen[local], tag, layout_pool_);
        return {id, ptr};
    }

    template <typename... Args>
    loia::Pair<DomId, T *> emplace(Args &&...args) {
        return emplace_with([&](void *mem) { return loia::construct_at(reinterpret_cast<T *>(mem), loia::forward<Args>(args)...); });
    }

    T *get(DomId id) const noexcept {
        if (id.is_null() || id.is_layout_pool() != layout_pool_) return nullptr;
        if (type_tag_ != ElementType::INVALID && id.type() != type_tag_) return nullptr;
        const uint32_t idx = id.index();
        if (idx >= next_fresh_) return nullptr;
        const auto &chunk = *chunks_[idx / ChunkSize];
        const loia::usize local = idx % ChunkSize;
        if ((chunk.live_mask & bit(local)) == 0) return nullptr;
        if (chunk.gen[local] != id.generation()) return nullptr;
        return payload(chunk, local);
    }

    void destroy(T *ptr, uint32_t slot_index) noexcept {
        assert(slot_index < next_fresh_);
        auto &chunk = *chunks_[slot_index / ChunkSize];
        const loia::usize local = slot_index % ChunkSize;
        assert((chunk.live_mask & bit(local)) != 0);
        assert((chunk.destroying_mask & bit(local)) == 0);
        assert(ptr == payload(chunk, local));

        // Keep live_mask set while ~T() runs so children tearing down inside ~T()
        // still resolve parent() while the parent's base subobject is alive.
        chunk.destroying_mask |= bit(local);
        ++in_flight_count_;
        loia::destroy_at(ptr);
        assert(in_flight_count_ > 0);
        --in_flight_count_;
        chunk.destroying_mask &= ~bit(local);
        chunk.live_mask &= ~bit(local);
        --live_count_;
        poison(&chunk.storage[local], sizeof(SlotStorage));

        // Saturate at 24-bit max generation: once reached, never recycle this slot.
        // Publish to the free list only after ~T() returns (a dtor may re-enter this pool).
        if (bump_gen(chunk, local)) {
            free_slot(chunk, local, slot_index);
        }
    }

    // Callback may mutate payloads, not pool membership.
    template <typename Fn>
    void for_each_live(Fn &&fn) {
        if (empty()) return;
        for (loia::usize c = 0; c < chunks_.size(); ++c) {
            auto &chunk = *chunks_[c];
            for (uint64_t live = chunk.live_mask & ~chunk.destroying_mask; live != 0; live &= live - 1) {
                const loia::usize local = ctz64(live);
                T *ptr = payload(chunk, local);
                if constexpr (requires { fn(DomId{}, *ptr); }) {
                    ElementType tag = type_tag_;
                    if constexpr (requires(const T &obj) { obj.type(); }) {
                        if constexpr (loia::is_same_v<decltype(ptr->type()), ElementType>) {
                            tag = ptr->type();
                        }
                    }
                    const auto slot1 = static_cast<uint32_t>(c * ChunkSize + local + 1u);
                    fn(DomId::make(slot1, chunk.gen[local], tag, layout_pool_), *ptr);
                } else {
                    fn(*ptr);
                }
            }
        }
    }

    template <typename Fn>
    void for_each_live(Fn &&fn) const {
        if (empty()) return;
        for (loia::usize c = 0; c < chunks_.size(); ++c) {
            const auto &chunk = *chunks_[c];
            for (uint64_t live = chunk.live_mask & ~chunk.destroying_mask; live != 0; live &= live - 1) {
                const loia::usize local = ctz64(live);
                const T *ptr = payload(chunk, local);
                if constexpr (requires { fn(DomId{}, *ptr); }) {
                    ElementType tag = type_tag_;
                    if constexpr (requires(const T &obj) { obj.type(); }) {
                        if constexpr (loia::is_same_v<decltype(ptr->type()), ElementType>) {
                            tag = ptr->type();
                        }
                    }
                    const auto slot1 = static_cast<uint32_t>(c * ChunkSize + local + 1u);
                    fn(DomId::make(slot1, chunk.gen[local], tag, layout_pool_), *ptr);
                } else {
                    fn(*ptr);
                }
            }
        }
    }

    bool release_all_chunks() noexcept {
        if (!empty() || in_flight_count_ != 0) return false;
        if (!chunks_.empty()) {
            for (const auto &chunk : chunks_) {
                unpoison(chunk->storage, sizeof(chunk->storage));
            }
            chunks_.clear();
            next_fresh_ = 0;
            free_head_ = invalid_slot;
            min_gen_ = (max_gen_ < DomId::max_generation) ? (max_gen_ + 1u) : DomId::max_generation;
            max_gen_ = min_gen_;
        }
        return true;
    }

    uint32_t live_count() const noexcept { return live_count_; }

    bool empty() const noexcept { return live_count_ == 0; }

    loia::usize chunk_count() const noexcept { return chunks_.size(); }

    void set_generation_for_test(uint32_t slot_index, uint32_t gen) noexcept {
        assert(slot_index < next_fresh_);
        assert(gen >= 1u && gen <= DomId::max_generation);
        chunks_[slot_index / ChunkSize]->gen[slot_index % ChunkSize] = gen;
        if (gen > max_gen_) {
            max_gen_ = gen;
        }
    }

private:
    struct InFlightGuard {
        uint32_t &count;

        explicit InFlightGuard(uint32_t &c) noexcept : count(c) { ++count; }

        ~InFlightGuard() noexcept { --count; }
    };

    // Match ASan's 8-byte shadow granularity so adjacent slots poison independently.
    static constexpr loia::usize slot_align = alignof(T) > 8 ? alignof(T) : 8;
    static constexpr loia::usize slot_size = (sizeof(T) + 7u) & ~loia::usize{7u};

    struct alignas(slot_align) SlotStorage {
        loia::u8 bytes[slot_size];
    };

    struct Chunk {
        explicit Chunk(uint32_t initial_gen) noexcept {
            for (loia::usize i = 0; i < ChunkSize; ++i) {
                gen[i] = initial_gen;
                next_free[i] = invalid_slot;
            }
        }

        uint64_t live_mask = 0;
        uint64_t destroying_mask = 0;
        uint32_t gen[ChunkSize];
        uint32_t next_free[ChunkSize];
        SlotStorage storage[ChunkSize];
    };

    static constexpr uint32_t invalid_slot = ~uint32_t{0};

    static constexpr loia::usize ctz64(uint64_t mask) noexcept {
        return static_cast<loia::usize>(__builtin_ctzll(static_cast<unsigned long long>(mask)));
    }

    static constexpr uint64_t bit(loia::usize local) noexcept { return uint64_t{1} << local; }

    static T *payload(Chunk &chunk, loia::usize local) noexcept {
        return __builtin_launder(reinterpret_cast<T *>(chunk.storage[local].bytes));
    }

    static T *payload(const Chunk &chunk, loia::usize local) noexcept {
        return __builtin_launder(const_cast<T *>(reinterpret_cast<const T *>(chunk.storage[local].bytes)));
    }

    static void poison([[maybe_unused]] const void *address, [[maybe_unused]] loia::usize size) noexcept {
#if defined(__SANITIZE_ADDRESS__) || defined(ENGRAVE_DOM_POOL_ASAN)
        __asan_poison_memory_region(address, size);
#endif
    }

    static void unpoison([[maybe_unused]] const void *address, [[maybe_unused]] loia::usize size) noexcept {
#if defined(__SANITIZE_ADDRESS__) || defined(ENGRAVE_DOM_POOL_ASAN)
        __asan_unpoison_memory_region(address, size);
#endif
    }

    uint32_t acquire_slot() {
        if (free_head_ != invalid_slot) {
            const uint32_t slot = free_head_;
            free_head_ = chunks_[slot / ChunkSize]->next_free[slot % ChunkSize];
            return slot;
        }
        if (next_fresh_ >= DomId::slot_mask) {
            throw std::length_error("typed dom pool slot limit");
        }
        if (next_fresh_ / ChunkSize == chunks_.size()) {
            chunks_.push_back(loia::make_box<Chunk>(min_gen_));
            auto &chunk = *chunks_.back();
            poison(chunk.storage, sizeof(chunk.storage));
        }
        return next_fresh_++;
    }

    bool bump_gen(Chunk &chunk, loia::usize local) noexcept {
        if (chunk.gen[local] >= DomId::max_generation) {
            return false;
        }
        ++chunk.gen[local];
        if (chunk.gen[local] > max_gen_) {
            max_gen_ = chunk.gen[local];
        }
        return true;
    }

    void free_slot(Chunk &chunk, loia::usize local, uint32_t slot) noexcept {
        chunk.next_free[local] = free_head_;
        free_head_ = slot;
    }

    loia::Vec<loia::Box<Chunk>> chunks_;
    uint32_t live_count_ = 0;
    uint32_t in_flight_count_ = 0;
    uint32_t next_fresh_ = 0;
    uint32_t free_head_ = invalid_slot;
    uint32_t min_gen_ = 1u;
    uint32_t max_gen_ = 1u;
    ElementType type_tag_ = ElementType::INVALID;
    bool layout_pool_ = false;
};

} // namespace mu::engraving

#undef ENGRAVE_DOM_POOL_ASAN
