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
#ifndef MUSE_GLOBAL_DEFER_H
#define MUSE_GLOBAL_DEFER_H

#include <loia/traits.h>
#include <loia/utility.h>

namespace muse {
template <class F>
struct Defer {
    Defer(F f) : f_(loia::move(f)) {}

    Defer(const Defer &) = delete;
    Defer &operator=(const Defer &) = delete;

    ~Defer() {
        if constexpr (loia::is_pointer_v<F>) {
            if (!f_) {
                return;
            }
        }
        f_();
    }
private:
    F f_;
};
} // namespace muse

#define CONCAT_IMPL(x, y) x##y
#define MACRO_CONCAT(x, y) CONCAT_IMPL(x, y)

#define DEFER const ::muse::Defer MACRO_CONCAT(defer_, __LINE__) = [&]()

#endif // MUSE_GLOBAL_DEFER_H
