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

#include <loia/arc.h>
#include <loia/hash_map.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/vec.h>

#include "engravingfont.h"

namespace mu::engraving {
struct EngravingFont;

struct EngravingFontsProvider {

    inline explicit EngravingFontsProvider(muse::draw::FontProvider &font_provider) : font_provider_(font_provider) {}

    void deinit();

    void add_internal_font(loia::StrView name, loia::StrView family, loia::StrView file_path);
    void add_external_font(loia::StrView name, loia::StrView family, loia::StrView file_path, loia::StrView metadata_path);
    EngravingFontPtr font_by_name(loia::StrView name) const;
    loia::Vec<EngravingFontPtr> fonts() const;

    void set_fallback_font(loia::StrView name);
    EngravingFontPtr fallback_font() const;
    bool is_fallback_font(const EngravingFont *f) const;

    void clear_external_fonts();

    void load_all_fonts();

private:
    EngravingFont *do_font_by_name(loia::StrView name) const;
    EngravingFont *do_fallback_font() const;

    struct Fallback {
        loia::String name;
        EngravingFont *font = nullptr;
    };

    muse::draw::FontProvider &font_provider_;
    mutable Fallback fallback_;
    loia::Vec<loia::Arc<EngravingFont>> symbol_fonts_;
    loia::HashMap<loia::String, loia::Arc<EngravingFont>> external_symbol_fonts_;
};
} // namespace mu::engraving
