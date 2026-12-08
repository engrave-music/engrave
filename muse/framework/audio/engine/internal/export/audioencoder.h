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

#pragma once

#include <loia/dyn.h>
#include <loia/expected.h>
#include <loia/string.h>
#include <loia/types.h>

#include "audio/common/audiotypes.h"

namespace muse::audio::encode {
struct EncoderTrait {
    struct VTable {
        bool (*begin)(void *, samples_t);
        loia::usize (*encode)(void *, samples_t, const float *);
        loia::Expected<void, loia::String> (*end)(void *);

        template <class T>
            requires requires(T &m, samples_t total_samples, samples_t samples_per_channel, const float *input) {
                { m.begin(total_samples) } -> loia::ConvertibleTo<bool>;
                { m.encode(samples_per_channel, input) } -> loia::ConvertibleTo<loia::usize>;
                { m.end() } -> loia::ConvertibleTo<loia::Expected<void, loia::String>>;
            }
        static consteval VTable make() noexcept {
            return {
                [](void *p, samples_t total_samples) -> bool { return static_cast<T *>(p)->begin(total_samples); },
                [](void *p, samples_t samples_per_channel, const float *input) -> loia::usize {
                    return static_cast<T *>(p)->encode(samples_per_channel, input);
                },
                [](void *p) -> loia::Expected<void, loia::String> { return static_cast<T *>(p)->end(); },
            };
        }
    };

    struct Interface {
        bool begin(this loia::DynMutable auto &&self, samples_t total_samples) { return self.vtable()->begin(self.data(), total_samples); }

        loia::usize encode(this loia::DynMutable auto &&self, samples_t samples_per_channel, const float *input) {
            return self.vtable()->encode(self.data(), samples_per_channel, input);
        }

        loia::Expected<void, loia::String> end(this loia::DynMutable auto &&self) { return self.vtable()->end(self.data()); }
    };
};

// Sole ownership of an optional encoder (16-byte niche Optional<Box<Dyn<>>>).
// Accepts loia::Box<T>, loia::Optional<loia::Box<T>>, and loia::nullopt; rejects raw and shared pointers.
using AudioEncoder = loia::Optional<loia::Box<loia::Dyn<EncoderTrait>>>;
} // namespace muse::audio::encode
