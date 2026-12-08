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

#ifndef MUSE_AUDIO_SIMDTYPES_NEON_H
#define MUSE_AUDIO_SIMDTYPES_NEON_H

#include <arm_neon.h>
#define __finl inline __attribute__((always_inline))
#define __vecc

/*
  Neon version of SIMD types.
 */

namespace muse::audio::fx::simd {
struct FloatX4 {
    float32x4_t s;

    __finl FloatX4() {}

    /// enables math like: float_x4 a = 0.5f * float_x4{1.f, 2.f, 3.f, 4.f};
    __finl FloatX4(float val) { s = vdupq_n_f32(val); }

    __finl FloatX4(const float32x4_t &val) : s(val) {}

    /// enables assignments like: float_x4 a = {1.f, 2.f, 3.f, 4.f};
    __finl FloatX4(float v0, float v1, float v2, float v3) {
        const float init[4] = {v0, v1, v2, v3};
        s = vld1q_f32(init);
    }

private:
    // this helper class allows writing to the single registers for clang
    // __mm128 is a built-in type -> we can't return a float& reference.
    // this is just syntax sugar and clang will remove it during builds.
    //
    // it allows to write
    // float_x4 a;
    // a[1] = 2.f;
    struct RegisterAccessWrapper {
        float32x4_t &val;
        int i;

        void operator=(float x) { val[i] = x; }

        operator float() noexcept { return val[i]; }
    };

public:
    __finl RegisterAccessWrapper operator[](int n) {
        RegisterAccessWrapper raw = {s, n};
        return raw;
    }

    __finl float operator[](int n) const { return s[n]; }
};

__finl FloatX4 __vecc operator+(FloatX4 a, FloatX4 b) { return vaddq_f32(a.s, b.s); }

__finl FloatX4 __vecc operator-(FloatX4 a, FloatX4 b) { return vsubq_f32(a.s, b.s); }

__finl FloatX4 __vecc operator*(FloatX4 a, FloatX4 b) { return vmulq_f32(a.s, b.s); }
} // namespace muse::audio::fx::simd

#endif // MUSE_AUDIO_SIMDTYPES_NEON_H
