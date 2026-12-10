/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

#include <loia/types.h>
#include <loia/utility.h>

#include "../dom/domid.h"

namespace mu::engraving {

// Compact 16-byte type-erased lookup descriptor into a TypedDomPool<T, ChunkSize>.
// Kept synchronized in DomPoolStore::views_[] so hot DOM handle resolution inlines
// without pulling in all 105 concrete DOM headers or doing indirect function calls.
struct alignas(16) PoolLookupView {
    const void *chunks = nullptr;       // Points to TypedDomPool::chunks_.data() (array of Chunk*)
    loia::u32 next_fresh = 0;           // Upper bound on allocated slot indices
    loia::u16 slot_stride = 0;          // sizeof(TypedDomPool::SlotStorage)
    loia::u8 storage_offset_qwords = 0; // offsetof(Chunk, storage) >> 3
    loia::u8 chunk_shift = 0;           // log2(ChunkSize) in [3..6]

    inline void *lookup_raw(DomId id) const noexcept {
        const loia::u32 idx = id.index();
        if (idx >= next_fresh) [[unlikely]] {
            return nullptr;
        }
        const loia::u8 shift = chunk_shift;
        const loia::u8 *chunk = nullptr;
        loia::mem_copy(&chunk, static_cast<const loia::u8 *>(chunks) + static_cast<loia::usize>(idx >> shift) * sizeof(void *),
                       sizeof(chunk));
        const loia::u32 local = idx & ((loia::u32{1} << shift) - 1u);
        loia::u64 live_mask = 0;
        loia::mem_copy(&live_mask, chunk, sizeof(live_mask));
        if ((live_mask & (loia::u64{1} << local)) == 0) [[unlikely]] {
            return nullptr;
        }
        loia::u32 gen = 0;
        loia::mem_copy(&gen, chunk + 16u + static_cast<loia::usize>(local) * sizeof(loia::u32), sizeof(gen));
        if (gen != id.generation()) [[unlikely]] {
            return nullptr;
        }
        const loia::usize off = (static_cast<loia::usize>(storage_offset_qwords) << 3) +
                                static_cast<loia::usize>(local) * static_cast<loia::usize>(slot_stride);
        return const_cast<loia::u8 *>(chunk + off);
    }

    template <loia::usize ChunkSize>
    void *lookup_raw_fixed(DomId id) const noexcept {
        static_assert(ChunkSize >= 8 && ChunkSize <= 64 && (ChunkSize & (ChunkSize - 1)) == 0,
                      "PoolLookupView ChunkSize must be a power of 2 in [8, 64]");
        const loia::u32 idx = id.index();
        if (idx >= next_fresh) [[unlikely]] {
            return nullptr;
        }
        constexpr loia::usize mask = ChunkSize - 1u;
        const loia::u8 *chunk = nullptr;
        loia::mem_copy(&chunk, static_cast<const loia::u8 *>(chunks) + static_cast<loia::usize>(idx / ChunkSize) * sizeof(void *),
                       sizeof(chunk));
        const loia::usize local = idx & mask;
        loia::u64 live_mask = 0;
        loia::mem_copy(&live_mask, chunk, sizeof(live_mask));
        if ((live_mask & (loia::u64{1} << local)) == 0) [[unlikely]] {
            return nullptr;
        }
        loia::u32 gen = 0;
        loia::mem_copy(&gen, chunk + 16u + local * sizeof(loia::u32), sizeof(gen));
        if (gen != id.generation()) [[unlikely]] {
            return nullptr;
        }
        const loia::usize off = (static_cast<loia::usize>(storage_offset_qwords) << 3) + local * static_cast<loia::usize>(slot_stride);
        return const_cast<loia::u8 *>(chunk + off);
    }
};

static_assert(sizeof(PoolLookupView) == 16 && alignof(PoolLookupView) == 16);

} // namespace mu::engraving
