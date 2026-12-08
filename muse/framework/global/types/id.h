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

#include <loia/algo.h>
#include <loia/compare.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "global/logstream.h"

namespace muse {
struct ID {
    constexpr ID() noexcept = default;
    constexpr ID(const ID &) noexcept = default;
    constexpr ID(ID &&) noexcept = default;
    ID(loia::StrView id);

    constexpr ID(const loia::u64 &id) noexcept : id_(id) {}

    bool is_valid() const;

    constexpr ID &operator=(const ID &) noexcept = default;
    constexpr ID &operator=(ID &&) noexcept = default;
    ID &operator+=(const ID &id);

    ID operator+(const ID &id) const;
    ID operator^(const ID &id) const;

    constexpr bool operator==(const ID &id) const noexcept = default;
    constexpr auto operator<=>(const ID &id) const noexcept = default;

    constexpr bool operator==(loia::u64 id) const noexcept { return id_ == id; }

    loia::u64 to_uint64() const;
    loia::String to_string() const;


private:
    loia::u64 id_ = 0;
};

using IDList = loia::Vec<ID>;

inline bool contains_id(const IDList &list, const ID &id) { return loia::find(list.begin(), list.end(), id) != list.end(); }
} // namespace muse

inline muse::logger::Stream &operator<<(muse::logger::Stream &s, const muse::ID &v) {
    s << v.to_uint64();
    return s;
}
