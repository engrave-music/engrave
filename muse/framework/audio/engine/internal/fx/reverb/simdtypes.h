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

#include <assert.h>
#include <stdlib.h>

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
/// reserve aligned memory. Needs to be freed with aligned_free()
inline void *aligned_malloc(loia::usize required_bytes, loia::usize alignment) {
    auto offset = alignment - 1 + sizeof(void *);
    auto p1 = malloc(required_bytes + offset);
    if (p1 == nullptr) {
        return nullptr;
    }
    // figure out aligned position
    void *p2 = (void *) (((loia::usize) (p1) + offset) & ~(alignment - 1));
    // write malloced pointer in front of aligned data
    ((void **) p2)[-1] = p1;
    return p2;
}

/// free memory allocated with aligned_malloc
inline void aligned_free(void *p) {
    if (p) {
        free(((void **) p)[-1]);
    }
}

/// create a c++ class at an memory-aligned spot that needs to be deleted using aligned_delete
template <typename cls>
inline cls *aligned_new(int alignment) {
    void *mem = aligned_malloc(sizeof(cls), alignment);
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
