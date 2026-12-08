/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

#ifndef MUSE_AUDIO_SIMDTYPES_H
#define MUSE_AUDIO_SIMDTYPES_H

#include <loia/alloc.h>
#include <loia/types.h>
#include <loia/utility.h>

#define __finl inline __attribute__((always_inline))
#define __vecc

#if defined(__SSE2__)
#include "simdtypes_sse2.h"
#elif defined(__arm64__) || defined(__aarch64__)
#include "simdtypes_neon.h"
#else
#include "simdtypes_scalar.h"
#endif

/*
  Simd-types for parallel dsp processing.
  Aligned memory allocation for simd vectors.
 */

namespace muse::audio::fx::simd {
struct AlignedAllocHeader {
    void *base;
    loia::usize total_bytes;
    loia::usize alloc_align;
};

/// reserve aligned memory. Needs to be freed with aligned_free()
inline void *aligned_malloc(loia::usize required_bytes, loia::usize alignment) {
    if (alignment == 0 || (alignment & (alignment - 1)) != 0) {
        return nullptr;
    }
    const loia::usize alloc_align = alignment > alignof(AlignedAllocHeader) ? alignment : alignof(AlignedAllocHeader);
    const loia::usize header_space =
        alloc_align >= sizeof(AlignedAllocHeader) ? alloc_align : ((sizeof(AlignedAllocHeader) + alloc_align - 1) & ~(alloc_align - 1));
    if (required_bytes > (~loia::usize(0)) - header_space) {
        return nullptr;
    }
    const loia::usize total_bytes = header_space + required_bytes;
    void *base = loia::alloc_bytes(total_bytes, alloc_align);
    if (base == nullptr) {
        return nullptr;
    }
    auto *user = static_cast<loia::u8 *>(base) + header_space;
    const AlignedAllocHeader header{base, total_bytes, alloc_align};
    loia::mem_copy(user - sizeof(AlignedAllocHeader), &header, sizeof(AlignedAllocHeader));
    return user;
}

/// free memory allocated with aligned_malloc
inline void aligned_free(void *p) {
    if (p) {
        AlignedAllocHeader header{};
        loia::mem_copy(&header, static_cast<const loia::u8 *>(p) - sizeof(AlignedAllocHeader), sizeof(AlignedAllocHeader));
        loia::free_bytes(header.base, header.total_bytes, header.alloc_align);
    }
}

/// create a c++ class at an memory-aligned spot that needs to be deleted using aligned_delete
template <typename cls>
inline cls *aligned_new(int alignment) {
    void *mem = alignment > 0 ? aligned_malloc(sizeof(cls), static_cast<loia::usize>(alignment)) : nullptr;
    if (mem == nullptr) {
        loia::oom_abort();
    }
    return loia::construct_at(static_cast<cls *>(mem));
}

/** delete objects created using aligned_new */
template <typename cls>
inline void aligned_delete(cls *obj) {
    if (obj != nullptr) {
        obj->~cls();
        aligned_free((void *) obj);
    }
}
} // namespace muse::audio::fx::simd

#endif // MUSE_AUDIO_SIMDTYPES_H
