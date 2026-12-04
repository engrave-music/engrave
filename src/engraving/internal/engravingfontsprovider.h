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

#include <memory>
#include <vector>

#include <loia/hash_map.h>
#include <loia/str_view.h>
#include <loia/string.h>

#include "engravingfont.h"
#include "global/io/iodevice.h"

namespace mu::engraving {
struct EngravingFont;

struct EngravingFontsProvider {

    explicit EngravingFontsProvider(muse::draw::FontProvider &font_provider) : font_provider_(font_provider) {}

    void deinit();

    void add_internal_font(loia::StrView name, loia::StrView family, loia::StrView file_path);
    void add_external_font(loia::StrView name, loia::StrView family, loia::StrView file_path, loia::StrView metadata_path);
    void add_external_font(loia::StrView name, loia::StrView family, std::shared_ptr<muse::io::IODevice> font,
                           std::shared_ptr<muse::io::IODevice> metadata);
    EngravingFontPtr font_by_name(loia::StrView name) const;
    std::vector<EngravingFontPtr> fonts() const;

    void set_fallback_font(loia::StrView name);
    EngravingFontPtr fallback_font() const;
    bool is_fallback_font(const EngravingFont *f) const;

    void clear_external_fonts();

    void load_all_fonts();

private:
    std::shared_ptr<EngravingFont> do_font_by_name(loia::StrView name) const;
    std::shared_ptr<EngravingFont> do_fallback_font() const;

    struct Fallback {
        loia::String name;
        std::shared_ptr<EngravingFont> font;
    };

    muse::draw::FontProvider &font_provider_;
    mutable Fallback fallback_;
    std::vector<std::shared_ptr<EngravingFont>> symbol_fonts_;
    loia::HashMap<loia::String, std::shared_ptr<EngravingFont>> external_symbol_fonts_;
};
} // namespace mu::engraving
