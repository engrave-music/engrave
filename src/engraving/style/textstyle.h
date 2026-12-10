/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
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

#include <loia/array.h>
#include <loia/io.h>
#include <loia/vec.h>

#include "../types/types.h"
#include "sid.h"

namespace mu::engraving {
enum class Pid : short;

struct OffsetSids {
    Sid above = Sid::NOSTYLE;
    Sid below = Sid::NOSTYLE;
};

enum class TextStylePropertyType : char {
    UNDEFINED = 0,
    FONT_FACE,
    FONT_SIZE,
    LINE_SPACING,
    SIZE_SPATIUM_DEPENDENT,
    FONT_STYLE,
    COLOR,
    TEXT_ALIGN,
    OFFSET,
    FRAME_TYPE,
    FRAME_PADDING,
    FRAME_WIDTH,
    FRAME_ROUND,
    FRAME_BORDER_COLOR,
    FRAME_FILL_COLOR,
    MUSICAL_SYMBOLS_SCALE,
    MUSICAL_SYMBOLS_SIZE,
    POSITION
};

struct TextStyleProperty {
    TextStylePropertyType type;
    Sid sid;
    Pid pid;
};

inline constexpr loia::usize text_style_size = 16;

struct TextStyle {
    loia::Array<TextStyleProperty, ::mu::engraving::text_style_size> properties;
    OffsetSids offset_sids;

    inline auto begin() { return properties.begin(); }

    inline auto end() { return properties.end(); }

    inline auto begin() const { return properties.begin(); }

    inline auto end() const { return properties.end(); }

    inline auto size() const { return properties.size(); }

    inline auto &operator[](loia::usize i) { return properties[i]; }

    inline const auto &operator[](loia::usize i) const { return properties[i]; }

    inline auto &at(loia::usize i) {
        if (i >= properties.size()) {
            loia::panic("TextStyle::at");
        }
        return properties[i];
    }

    inline const auto &at(loia::usize i) const {
        if (i >= properties.size()) {
            loia::panic("TextStyle::at");
        }
        return properties[i];
    }
};

const TextStyle *text_style(TextStyleType);
const loia::Vec<TextStyleType> &all_text_styles();
const loia::Vec<TextStyleType> &editable_text_styles();
const loia::Vec<TextStyleType> &primary_text_styles();
} // namespace mu::engraving
