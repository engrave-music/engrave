/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

#include <loia/alloc.h>
#include <loia/assert.h>
#include <loia/box.h>
#include <loia/io.h>
#include <loia/traits.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "../dom/domid.h"
#include "poollookupview.h"

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define ENGRAVE_DOM_POOL_ASAN
#endif
#endif
#if defined(__SANITIZE_ADDRESS__) || defined(ENGRAVE_DOM_POOL_ASAN)
#include <sanitizer/asan_interface.h>
#endif

namespace mu::engraving {

template <typename T, typename Enable = void>
struct DomPoolSnapshotTraits {
    static T *copy_construct(void *mem, const T &src) { return loia::construct_at(reinterpret_cast<T *>(mem), src); }

    static void before_destroy(T &obj) noexcept {
        if constexpr (requires { obj.clear_dom_links_for_rollback(); }) {
            obj.clear_dom_links_for_rollback();
        }
    }
};

template <typename T, loia::usize ChunkSize>
struct TypedDomPool {
    static_assert(ChunkSize >= 8 && ChunkSize <= 64 && (ChunkSize & (ChunkSize - 1)) == 0,
                  "TypedDomPool ChunkSize must be a power of 2 in [8, 64]");

    explicit TypedDomPool(ElementType type_tag = ElementType::INVALID, bool layout_pool = false) noexcept
        : type_tag_(type_tag), layout_pool_(layout_pool) {}

    TypedDomPool(const TypedDomPool &) = delete;
    TypedDomPool &operator=(const TypedDomPool &) = delete;

    ~TypedDomPool() noexcept {
        LOIA_DEBUG_ASSERT(live_count_ == 0 && in_flight_count_ == 0);
        if (lookup_view_) {
            lookup_view_->chunks = nullptr;
            lookup_view_->next_fresh = 0;
        }
        for (Chunk *chunk : chunks_) {
            LOIA_DEBUG_ASSERT((chunk->live_mask & ~chunk->destroying_mask) == 0);
            LOIA_DEBUG_ASSERT(chunk->live_mask == 0 && chunk->destroying_mask == 0);
            free_chunk(chunk);
        }
    }

    void bind_lookup_view(PoolLookupView *view) noexcept {
        lookup_view_ = view;
        if (!lookup_view_) return;
        static_assert(__builtin_offsetof(Chunk, live_mask) == 0, "PoolLookupView assumes Chunk::live_mask at offset 0");
        static_assert(__builtin_offsetof(Chunk, gen) == 16, "PoolLookupView assumes Chunk::gen at offset 16");
        static_assert(__builtin_offsetof(Chunk, storage) % 8 == 0, "PoolLookupView assumes Chunk::storage is 8-byte aligned");
        static_assert((__builtin_offsetof(Chunk, storage) >> 3) <= 255, "Chunk::storage offset exceeds PoolLookupView range");
        static_assert(sizeof(SlotStorage) <= 65535, "SlotStorage size exceeds PoolLookupView slot_stride range");
        lookup_view_->slot_stride = static_cast<loia::u16>(sizeof(SlotStorage));
        lookup_view_->storage_offset_qwords = static_cast<loia::u8>(__builtin_offsetof(Chunk, storage) >> 3);
        lookup_view_->chunk_shift = static_cast<loia::u8>(ctz64(ChunkSize));
        sync_lookup_view();
    }

    template <typename ConstructFn>
    loia::Pair<DomId, T *> emplace_with(ConstructFn &&construct_fn) {
        const loia::u32 slot = acquire_slot();
        auto &chunk = *chunks_[slot / ChunkSize];
        const loia::usize local = slot % ChunkSize;
        auto &storage = chunk.storage[local];
        unpoison(&storage, sizeof(storage));
        const InFlightGuard in_flight{in_flight_count_};

        struct ConstructGuard {
            TypedDomPool &pool;
            Chunk &chunk;
            loia::usize local;
            loia::u32 slot;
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
        LOIA_DEBUG_ASSERT(ptr == reinterpret_cast<T *>(storage.bytes));
        guard.constructed = true;

        ElementType tag = type_tag_;
        if constexpr (requires(const T &obj) { obj.type(); }) {
            if constexpr (loia::is_same_v<decltype(ptr->type()), ElementType>) {
                tag = ptr->type();
                LOIA_DEBUG_ASSERT(type_tag_ == ElementType::INVALID || tag == type_tag_);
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
        const loia::u32 idx = id.index();
        if (idx >= next_fresh_) return nullptr;
        const auto &chunk = *chunks_[idx / ChunkSize];
        const loia::usize local = idx % ChunkSize;
        if ((chunk.live_mask & bit(local)) == 0) return nullptr;
        if (chunk.gen[local] != id.generation()) return nullptr;
        return payload(chunk, local);
    }

    void destroy(T *ptr, loia::u32 slot_index) noexcept {
        LOIA_DEBUG_ASSERT(slot_index < next_fresh_);
        auto &chunk = *chunks_[slot_index / ChunkSize];
        const loia::usize local = slot_index % ChunkSize;
        LOIA_DEBUG_ASSERT((chunk.live_mask & bit(local)) != 0);
        LOIA_DEBUG_ASSERT((chunk.destroying_mask & bit(local)) == 0);
        LOIA_DEBUG_ASSERT(ptr == payload(chunk, local));

        // Keep live_mask set while ~T() runs so children tearing down inside ~T()
        // still resolve parent() while the parent's base subobject is alive.
        chunk.destroying_mask |= bit(local);
        ++in_flight_count_;
        loia::destroy_at(ptr);
        LOIA_DEBUG_ASSERT(in_flight_count_ > 0);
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
            for (loia::u64 live = chunk.live_mask & ~chunk.destroying_mask; live != 0; live &= live - 1) {
                const loia::usize local = ctz64(live);
                T *ptr = payload(chunk, local);
                if constexpr (requires { fn(DomId{}, *ptr); }) {
                    ElementType tag = type_tag_;
                    if constexpr (requires(const T &obj) { obj.type(); }) {
                        if constexpr (loia::is_same_v<decltype(ptr->type()), ElementType>) {
                            tag = ptr->type();
                        }
                    }
                    const auto slot1 = static_cast<loia::u32>(c * ChunkSize + local + 1u);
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
            for (loia::u64 live = chunk.live_mask & ~chunk.destroying_mask; live != 0; live &= live - 1) {
                const loia::usize local = ctz64(live);
                const T *ptr = payload(chunk, local);
                if constexpr (requires { fn(DomId{}, *ptr); }) {
                    ElementType tag = type_tag_;
                    if constexpr (requires(const T &obj) { obj.type(); }) {
                        if constexpr (loia::is_same_v<decltype(ptr->type()), ElementType>) {
                            tag = ptr->type();
                        }
                    }
                    const auto slot1 = static_cast<loia::u32>(c * ChunkSize + local + 1u);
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
            for (Chunk *chunk : chunks_) {
                free_chunk(chunk);
            }
            chunks_.clear();
            next_fresh_ = 0;
            free_head_ = invalid_slot;
            min_gen_ = (max_gen_ < DomId::max_generation) ? (max_gen_ + 1u) : DomId::max_generation;
            max_gen_ = min_gen_;
            sync_lookup_view();
        }
        return true;
    }

    loia::u32 live_count() const noexcept { return live_count_; }

    bool empty() const noexcept { return live_count_ == 0; }

    loia::usize chunk_count() const noexcept { return chunks_.size(); }

    struct ChunkMeta {
        loia::u64 live_mask = 0;
        loia::u32 gen[ChunkSize];
        loia::u32 next_free[ChunkSize];
    };

    // Match ASan's 8-byte shadow granularity so adjacent slots poison independently.
    static constexpr loia::usize slot_align = alignof(T) > 8 ? alignof(T) : 8;
    static constexpr loia::usize slot_size = (sizeof(T) + 7u) & ~loia::usize{7u};

    struct alignas(slot_align) SlotCopy {
        loia::u32 slot_idx = 0;
        alignas(slot_align) loia::u8 storage[slot_size];
    };

    struct PoolSnapshot {
        PoolSnapshot() noexcept = default;
        PoolSnapshot(const PoolSnapshot &) = delete;
        PoolSnapshot &operator=(const PoolSnapshot &) = delete;

        PoolSnapshot(PoolSnapshot &&other) noexcept
            : chunks(loia::move(other.chunks)), entries(loia::exchange(other.entries, nullptr)),
              capacity(loia::exchange(other.capacity, 0)), constructed(loia::exchange(other.constructed, 0)),
              live_count(loia::exchange(other.live_count, 0)), next_fresh(loia::exchange(other.next_fresh, 0)),
              free_head(loia::exchange(other.free_head, invalid_slot)), min_gen(loia::exchange(other.min_gen, 1u)),
              max_gen(loia::exchange(other.max_gen, 1u)) {}

        PoolSnapshot &operator=(PoolSnapshot &&other) noexcept {
            if (this == &other) return *this;
            reset();
            chunks = loia::move(other.chunks);
            entries = loia::exchange(other.entries, nullptr);
            capacity = loia::exchange(other.capacity, 0);
            constructed = loia::exchange(other.constructed, 0);
            live_count = loia::exchange(other.live_count, 0);
            next_fresh = loia::exchange(other.next_fresh, 0);
            free_head = loia::exchange(other.free_head, invalid_slot);
            min_gen = loia::exchange(other.min_gen, 1u);
            max_gen = loia::exchange(other.max_gen, 1u);
            return *this;
        }

        ~PoolSnapshot() noexcept { reset(); }

        void reset() noexcept {
            if (entries) {
                for (loia::usize i = 0; i < constructed; ++i) {
                    T *ptr = entry_ptr(i);
                    DomPoolSnapshotTraits<T>::before_destroy(*ptr);
                    loia::destroy_at(ptr);
                }
                loia::free_bytes(entries, capacity * sizeof(SlotCopy), alignof(SlotCopy));
                entries = nullptr;
                capacity = 0;
                constructed = 0;
            }
            chunks.clear();
            live_count = 0;
            next_fresh = 0;
            free_head = invalid_slot;
            min_gen = 1u;
            max_gen = 1u;
        }

        T *entry_ptr(loia::usize i) noexcept { return __builtin_launder(reinterpret_cast<T *>(entries[i].storage)); }

        const T *entry_ptr(loia::usize i) const noexcept { return __builtin_launder(reinterpret_cast<const T *>(entries[i].storage)); }

        loia::Vec<ChunkMeta> chunks;
        SlotCopy *entries = nullptr;
        loia::usize capacity = 0;
        loia::usize constructed = 0;
        loia::u32 live_count = 0;
        loia::u32 next_fresh = 0;
        loia::u32 free_head = invalid_slot;
        loia::u32 min_gen = 1u;
        loia::u32 max_gen = 1u;
    };

    PoolSnapshot capture_snapshot() const {
        LOIA_DEBUG_ASSERT(in_flight_count_ == 0);
        PoolSnapshot snap;
        snap.live_count = live_count_;
        snap.next_fresh = next_fresh_;
        snap.free_head = free_head_;
        snap.min_gen = min_gen_;
        snap.max_gen = max_gen_;

        snap.chunks.reserve(chunks_.size());
        for (const auto &chunk_box : chunks_) {
            const Chunk &chunk = *chunk_box;
            LOIA_DEBUG_ASSERT(chunk.destroying_mask == 0);
            ChunkMeta meta{};
            meta.live_mask = chunk.live_mask;
            for (loia::usize i = 0; i < ChunkSize; ++i) {
                meta.gen[i] = chunk.gen[i];
                meta.next_free[i] = chunk.next_free[i];
            }
            snap.chunks.push_back(meta);
        }

        if (live_count_ == 0) {
            return snap;
        }

        snap.entries = static_cast<SlotCopy *>(loia::alloc_bytes(live_count_ * sizeof(SlotCopy), alignof(SlotCopy)));
        if (!snap.entries) {
            loia::oom_abort();
        }
        snap.capacity = live_count_;

        for (loia::usize c = 0; c < chunks_.size(); ++c) {
            const Chunk &chunk = *chunks_[c];
            for (loia::u64 live = chunk.live_mask; live != 0; live &= live - 1) {
                const loia::usize local = ctz64(live);
                SlotCopy &dst = snap.entries[snap.constructed];
                dst.slot_idx = static_cast<loia::u32>(c * ChunkSize + local);
                DomPoolSnapshotTraits<T>::copy_construct(dst.storage, *payload(chunk, local));
                ++snap.constructed;
            }
        }
        LOIA_DEBUG_ASSERT(snap.constructed == live_count_);
        return snap;
    }

    void restore_snapshot(PoolSnapshot &&snap) {
        LOIA_DEBUG_ASSERT(in_flight_count_ == 0);

        const bool popped_extra_chunks = chunks_.size() > snap.chunks.size();

        // Tear down any chunks added beyond the snapshot's chunk count.
        for (loia::usize c = snap.chunks.size(); c < chunks_.size(); ++c) {
            Chunk &chunk = *chunks_[c];
            LOIA_DEBUG_ASSERT(chunk.destroying_mask == 0);
            for (loia::u64 live = chunk.live_mask; live != 0; live &= live - 1) {
                const loia::usize local = ctz64(live);
                T *ptr = payload(chunk, local);
                chunk.live_mask &= ~bit(local);
                --live_count_;
                DomPoolSnapshotTraits<T>::before_destroy(*ptr);
                loia::destroy_at(ptr);
                bump_gen(chunk, local);
            }
            LOIA_DEBUG_ASSERT(chunk.live_mask == 0);
        }
        while (chunks_.size() > snap.chunks.size()) {
            free_chunk(chunks_.back());
            chunks_.pop_back();
        }
        if (next_fresh_ > chunks_.size() * ChunkSize) {
            next_fresh_ = static_cast<loia::u32>(chunks_.size() * ChunkSize);
        }
        sync_lookup_view();
        if (popped_extra_chunks && max_gen_ > min_gen_) {
            min_gen_ = max_gen_;
        }
        const loia::u32 init_chunk_gen = (min_gen_ > snap.min_gen) ? min_gen_ : snap.min_gen;
        if (chunks_.size() < snap.chunks.size()) {
            chunks_.reserve(snap.chunks.size());
            sync_lookup_view();
            while (chunks_.size() < snap.chunks.size()) {
                chunks_.push_back(alloc_chunk(init_chunk_gen));
            }
            sync_lookup_view();
        }

        loia::usize snap_cursor = 0;
        for (loia::usize c = 0; c < snap.chunks.size(); ++c) {
            Chunk &chunk = *chunks_[c];
            LOIA_DEBUG_ASSERT(chunk.destroying_mask == 0);
            const ChunkMeta &meta = snap.chunks[c];
            const loia::u64 cur_mask = chunk.live_mask;
            const loia::u64 snap_mask = meta.live_mask;

            // Case B: live now, dead in snapshot.
            for (loia::u64 dead = cur_mask & ~snap_mask; dead != 0; dead &= dead - 1) {
                const loia::usize local = ctz64(dead);
                T *ptr = payload(chunk, local);
                chunk.live_mask &= ~bit(local);
                --live_count_;
                DomPoolSnapshotTraits<T>::before_destroy(*ptr);
                loia::destroy_at(ptr);
                poison(&chunk.storage[local], sizeof(SlotStorage));
                bump_gen(chunk, local);
            }

            // Cases C (live -> live) and D (dead -> live). Case A (dead -> dead) remains poisoned.
            for (loia::u64 live = snap_mask; live != 0; live &= live - 1) {
                const loia::usize local = ctz64(live);
                LOIA_DEBUG_ASSERT(snap_cursor < snap.constructed);
                LOIA_DEBUG_ASSERT(snap.entries[snap_cursor].slot_idx == static_cast<loia::u32>(c * ChunkSize + local));
                if ((cur_mask & bit(local)) != 0) {
                    T *ptr = payload(chunk, local);
                    chunk.live_mask &= ~bit(local);
                    --live_count_;
                    DomPoolSnapshotTraits<T>::before_destroy(*ptr);
                    loia::destroy_at(ptr);
                } else {
                    unpoison(&chunk.storage[local], sizeof(SlotStorage));
                }

                struct RestoreSlotGuard {
                    SlotStorage &storage;
                    bool constructed = false;

                    ~RestoreSlotGuard() noexcept {
                        if (!constructed) {
                            poison(&storage, sizeof(SlotStorage));
                        }
                    }
                } slot_guard{chunk.storage[local]};

                DomPoolSnapshotTraits<T>::copy_construct(chunk.storage[local].bytes, *snap.entry_ptr(snap_cursor));
                slot_guard.constructed = true;
                chunk.live_mask |= bit(local);
                ++live_count_;
                ++snap_cursor;
            }

            LOIA_DEBUG_ASSERT(chunk.live_mask == snap_mask);
            chunk.destroying_mask = 0;
            for (loia::usize i = 0; i < ChunkSize; ++i) {
                if ((snap_mask & bit(i)) != 0) {
                    chunk.gen[i] = meta.gen[i];
                } else if (meta.gen[i] > chunk.gen[i]) {
                    chunk.gen[i] = meta.gen[i];
                }
                if (chunk.gen[i] > max_gen_) {
                    max_gen_ = chunk.gen[i];
                }
                chunk.next_free[i] = meta.next_free[i];
            }
        }
        LOIA_DEBUG_ASSERT(snap_cursor == snap.constructed);
        LOIA_DEBUG_ASSERT(live_count_ == snap.live_count);

        next_fresh_ = snap.next_fresh;
        free_head_ = snap.free_head;
        sync_lookup_view();
        if (snap.min_gen > min_gen_) {
            min_gen_ = snap.min_gen;
        }
        if (snap.max_gen > max_gen_) {
            max_gen_ = snap.max_gen;
        }
        if (min_gen_ > max_gen_) {
            max_gen_ = min_gen_;
        }

        snap.reset();
    }

    void set_generation_for_test(loia::u32 slot_index, loia::u32 gen) noexcept {
        LOIA_DEBUG_ASSERT(slot_index < next_fresh_);
        LOIA_DEBUG_ASSERT(gen >= 1u && gen <= DomId::max_generation);
        chunks_[slot_index / ChunkSize]->gen[slot_index % ChunkSize] = gen;
        if (gen > max_gen_) {
            max_gen_ = gen;
        }
    }

private:
    struct InFlightGuard {
        loia::u32 &count;

        explicit InFlightGuard(loia::u32 &c) noexcept : count(c) { ++count; }

        ~InFlightGuard() noexcept { --count; }
    };

    struct alignas(slot_align) SlotStorage {
        loia::u8 bytes[slot_size];
    };

    struct Chunk {
        explicit Chunk(loia::u32 initial_gen) noexcept {
            for (loia::usize i = 0; i < ChunkSize; ++i) {
                gen[i] = initial_gen;
                next_free[i] = invalid_slot;
            }
        }

        loia::u64 live_mask = 0;
        loia::u64 destroying_mask = 0;
        loia::u32 gen[ChunkSize];
        loia::u32 next_free[ChunkSize];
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

    loia::u32 acquire_slot() {
        if (free_head_ != invalid_slot) {
            const loia::u32 slot = free_head_;
            free_head_ = chunks_[slot / ChunkSize]->next_free[slot % ChunkSize];
            return slot;
        }
        if (next_fresh_ >= DomId::slot_mask) {
            loia::panic("typed dom pool slot limit");
        }
        if (next_fresh_ / ChunkSize == chunks_.size()) {
            Chunk *raw_chunk = alloc_chunk(min_gen_);
            if (!chunks_.try_reserve(chunks_.size() + 1u)) {
                free_chunk(raw_chunk);
                loia::oom_abort();
            }
            chunks_.push_back(raw_chunk);
        }
        const loia::u32 slot = next_fresh_++;
        sync_lookup_view();
        return slot;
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

    void free_slot(Chunk &chunk, loia::usize local, loia::u32 slot) noexcept {
        chunk.next_free[local] = free_head_;
        free_head_ = slot;
    }

    static Chunk *alloc_chunk(loia::u32 initial_gen) {
        auto *mem = static_cast<Chunk *>(loia::alloc_bytes(sizeof(Chunk), alignof(Chunk)));
        if (!mem) {
            loia::oom_abort();
        }
        Chunk *chunk = loia::construct_at(mem, initial_gen);
        poison(chunk->storage, sizeof(chunk->storage));
        return chunk;
    }

    static void free_chunk(Chunk *chunk) noexcept {
        unpoison(chunk->storage, sizeof(chunk->storage));
        loia::destroy_at(chunk);
        loia::free_bytes(chunk, sizeof(Chunk), alignof(Chunk));
    }

    void sync_lookup_view() noexcept {
        if (lookup_view_) {
            lookup_view_->chunks = chunks_.data();
            lookup_view_->next_fresh = next_fresh_;
        }
    }

    loia::Vec<Chunk *> chunks_;
    PoolLookupView *lookup_view_ = nullptr;
    loia::u32 live_count_ = 0;
    loia::u32 in_flight_count_ = 0;
    loia::u32 next_fresh_ = 0;
    loia::u32 free_head_ = invalid_slot;
    loia::u32 min_gen_ = 1u;
    loia::u32 max_gen_ = 1u;
    ElementType type_tag_ = ElementType::INVALID;
    bool layout_pool_ = false;
};

} // namespace mu::engraving

#undef ENGRAVE_DOM_POOL_ASAN
