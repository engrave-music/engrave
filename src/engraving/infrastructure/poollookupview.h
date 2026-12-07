/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

#include <cstdint>
#include <cstring>

#include <loia/types.h>

#include "../dom/domid.h"

namespace mu::engraving {

// Compact 16-byte type-erased lookup descriptor into a TypedDomPool<T, ChunkSize>.
// Kept synchronized in DomPoolStore::views_[] so hot DOM handle resolution inlines
// without pulling in all 105 concrete DOM headers or doing indirect function calls.
struct alignas(16) PoolLookupView {
    const void *chunks = nullptr;      // Points to TypedDomPool::chunks_.data() (array of Chunk*)
    uint32_t next_fresh = 0;           // Upper bound on allocated slot indices
    uint16_t slot_stride = 0;          // sizeof(TypedDomPool::SlotStorage)
    uint8_t storage_offset_qwords = 0; // offsetof(Chunk, storage) >> 3
    uint8_t chunk_shift = 0;           // log2(ChunkSize) in [3..6]

    void *lookup_raw(DomId id) const noexcept {
        const uint32_t idx = id.index();
        if (idx >= next_fresh) [[unlikely]] {
            return nullptr;
        }
        const uint8_t shift = chunk_shift;
        const uint8_t *chunk = nullptr;
        std::memcpy(&chunk, static_cast<const uint8_t *>(chunks) + static_cast<loia::usize>(idx >> shift) * sizeof(void *), sizeof(chunk));
        const uint32_t local = idx & ((uint32_t{1} << shift) - 1u);
        uint64_t live_mask = 0;
        std::memcpy(&live_mask, chunk, sizeof(live_mask));
        if ((live_mask & (uint64_t{1} << local)) == 0) [[unlikely]] {
            return nullptr;
        }
        uint32_t gen = 0;
        std::memcpy(&gen, chunk + 16u + static_cast<loia::usize>(local) * sizeof(uint32_t), sizeof(gen));
        if (gen != id.generation()) [[unlikely]] {
            return nullptr;
        }
        const loia::usize off = (static_cast<loia::usize>(storage_offset_qwords) << 3) +
                                static_cast<loia::usize>(local) * static_cast<loia::usize>(slot_stride);
        return const_cast<uint8_t *>(chunk + off);
    }

    template <loia::usize ChunkSize>
    void *lookup_raw_fixed(DomId id) const noexcept {
        static_assert(ChunkSize >= 8 && ChunkSize <= 64 && (ChunkSize & (ChunkSize - 1)) == 0,
                      "PoolLookupView ChunkSize must be a power of 2 in [8, 64]");
        const uint32_t idx = id.index();
        if (idx >= next_fresh) [[unlikely]] {
            return nullptr;
        }
        constexpr loia::usize mask = ChunkSize - 1u;
        const uint8_t *chunk = nullptr;
        std::memcpy(&chunk, static_cast<const uint8_t *>(chunks) + static_cast<loia::usize>(idx / ChunkSize) * sizeof(void *),
                    sizeof(chunk));
        const loia::usize local = idx & mask;
        uint64_t live_mask = 0;
        std::memcpy(&live_mask, chunk, sizeof(live_mask));
        if ((live_mask & (uint64_t{1} << local)) == 0) [[unlikely]] {
            return nullptr;
        }
        uint32_t gen = 0;
        std::memcpy(&gen, chunk + 16u + local * sizeof(uint32_t), sizeof(gen));
        if (gen != id.generation()) [[unlikely]] {
            return nullptr;
        }
        const loia::usize off = (static_cast<loia::usize>(storage_offset_qwords) << 3) + local * static_cast<loia::usize>(slot_stride);
        return const_cast<uint8_t *>(chunk + off);
    }
};

static_assert(sizeof(PoolLookupView) == 16 && alignof(PoolLookupView) == 16);

} // namespace mu::engraving
