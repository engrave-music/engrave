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

#include <loia/types.h>

namespace muse {
using Rgba = loia::u32;

// masks RGB values
inline constexpr Rgba rgb_mask = 0x00ffffff;

// set RGB value
inline constexpr Rgba rgb(int r, int g, int b) noexcept { return (0xffu << 24) | ((r & 0xffu) << 16) | ((g & 0xffu) << 8) | (b & 0xffu); }

// set RGBA value
inline constexpr Rgba rgba(int r, int g, int b, int a) noexcept {
    return ((a & 0xffu) << 24) | ((r & 0xffu) << 16) | ((g & 0xffu) << 8) | (b & 0xffu);
}

// get red part of RGB
inline constexpr int get_red(Rgba rgba) noexcept { return (rgba >> 16) & 0xff; }

// get green part of RGB
inline constexpr int get_green(Rgba rgba) noexcept { return (rgba >> 8) & 0xff; }

// get blue part of RGB
inline constexpr int get_blue(Rgba rgba) noexcept { return rgba & 0xff; }

// get alpha part of RGBA
inline constexpr int get_alpha(Rgba rgba) noexcept { return rgba >> 24; }

inline constexpr bool is_valid_comp(int num) noexcept { return (num >= 0) && (num < 256); }

inline constexpr bool is_rgba_valid(int r, int g, int b, int a) noexcept {
    return is_valid_comp(r) && is_valid_comp(g) && is_valid_comp(b) && is_valid_comp(a);
}
} // namespace muse
