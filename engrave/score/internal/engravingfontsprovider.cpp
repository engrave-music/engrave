module;
#include "engrave/base/macros/global.h"

module engrave.score.dom:impl_engravingfontsprovider;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_style;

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

using namespace engrave::score;

void EngravingFontsProvider::deinit() {
    symbol_fonts_.clear();
    external_symbol_fonts_.clear();
    fallback_.font = nullptr;
}

void EngravingFontsProvider::add_internal_font(loia::StrView name, loia::StrView family, loia::StrView file_path) {
    const loia::String metadata_path = loia::path::join(loia::path::parent(file_path), "metadata.json");
    symbol_fonts_.push_back(loia::make_arc<EngravingFont>(font_engine_, *this, name, family, file_path, metadata_path));
    fallback_.font = do_font_by_name(fallback_.name);
}

void EngravingFontsProvider::add_external_font(loia::StrView name, loia::StrView family, loia::StrView file_path,
                                               loia::StrView metadata_path) {
    external_symbol_fonts_.emplace(engrave::base::text_ops::to_lower_ascii(name),
                                   loia::make_arc<EngravingFont>(font_engine_, *this, name, family, file_path, metadata_path));
    fallback_.font = do_font_by_name(fallback_.name);
}

EngravingFont *EngravingFontsProvider::do_font_by_name(loia::StrView name) const {
    // External fonts should have higher priority than internal fonts
    const loia::String name_lo = engrave::base::text_ops::to_lower_ascii(name);
    auto it = external_symbol_fonts_.find(name_lo);
    if (it != external_symbol_fonts_.end()) {
        return it->second.get();
    }
    for (const loia::Arc<EngravingFont> &f : symbol_fonts_) {
        if (engrave::base::text_ops::equals_ignore_case(f->name(), name_lo)) {
            return f.get();
        }
    }
    return nullptr;
}

EngravingFontPtr EngravingFontsProvider::font_by_name(loia::StrView name) const {
    EngravingFont *font = do_font_by_name(name);
    if (!font) {
        font = do_fallback_font();
    }

    font->ensure_load();
    return font;
}

loia::Vec<EngravingFontPtr> EngravingFontsProvider::fonts() const {
    loia::Vec<EngravingFontPtr> fs;
    for (const loia::Arc<EngravingFont> &f : symbol_fonts_) {
        const loia::String name_lo = engrave::base::text_ops::to_lower_ascii(f->name());
        if (external_symbol_fonts_.find(name_lo) == external_symbol_fonts_.end()) {
            fs.push_back(f.get());
        }
    }
    for (const auto &[_, f] : external_symbol_fonts_) {
        fs.push_back(f.get());
    }
    return fs;
}

void EngravingFontsProvider::set_fallback_font(loia::StrView name) {
    fallback_.name = name;
    fallback_.font = do_font_by_name(fallback_.name);
}

EngravingFont *EngravingFontsProvider::do_fallback_font() const {
    IF_ASSERT_FAILED(fallback_.font) { return nullptr; }

    return fallback_.font;
}

EngravingFontPtr EngravingFontsProvider::fallback_font() const {
    EngravingFont *font = do_fallback_font();
    font->ensure_load();
    return font;
}

bool EngravingFontsProvider::is_fallback_font(const EngravingFont *f) const { return do_fallback_font() == f; }

void EngravingFontsProvider::clear_external_fonts() {
    external_symbol_fonts_.clear();
    fallback_.font = do_font_by_name(fallback_.name);
}

void EngravingFontsProvider::load_all_fonts() {
    for (loia::Arc<EngravingFont> &f : symbol_fonts_) {
        f->ensure_load();
    }
    for (const auto &[_, f] : external_symbol_fonts_) {
        f->ensure_load();
    }
}
