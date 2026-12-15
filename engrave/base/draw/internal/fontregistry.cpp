/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2024 MuseScore Limited and others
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

module;

#include "engrave/base/macros/global.h"

module engrave.draw;

import loia;
import engrave.base;

using namespace engrave::base;
using namespace engrave::base::draw;

void FontRegistry::set_default_font(Font::Type type, const FontDataKey &key) {
    defaults_[type] = key;
    ++revision_;
}

void FontRegistry::insert_substitution(loia::StrView family_name, loia::StrView substitute_name) {
    FontDataKey family_key(family_name);
    FontDataKey substitute_key(substitute_name);
    family_substitutions_[family_key].push_back(substitute_key);

    ++revision_;
}

void FontRegistry::remove_substitutions(loia::StrView family_name, const loia::Span<const loia::String> substitute_names) {
    auto it = family_substitutions_.find(FontDataKey(family_name));
    if (it == family_substitutions_.end()) {
        return;
    }

    loia::Vec<FontDataKey> &substitutes = it->second;
    loia::usize removed = 0;
    for (const loia::String &substitute_name : substitute_names) {
        const FontDataKey target(substitute_name);
        removed += substitutes.erase_if([&target](const FontDataKey &k) noexcept { return k == target; });
    }

    if (removed == 0) {
        return;
    }

    if (substitutes.empty()) {
        family_substitutions_.erase(it);
    }

    ++revision_;
}

const FontDataKey &FontRegistry::default_font(Font::Type type) const {
    auto it = defaults_.find(type);
    if (it != defaults_.end()) {
        return it->second;
    }

    it = defaults_.find(Font::Type::UNKNOWN);
    IF_ASSERT_FAILED(it != defaults_.end()) {
        static FontDataKey null;
        return null;
    }
    return it->second;
}

int FontRegistry::add_font(const FontDataKey &key, loia::StrView path) {
    engrave::base::io::NativeFileSystem *fs = engrave::base::io::file_system();
    if (!fs) {
        LOGE() << "no file system for font: " << key.family().id();
        return -1;
    }
    loia::IoResult<loia::Vec<loia::u8>> data = fs->read_file(path);
    if (!data) {
        LOGE() << "failed open font: " << key.family().id();
        return -1;
    }
    return add_font_bytes(key, loia::move(*data));
}

int FontRegistry::add_font(const FontDataKey &key, engrave::base::io::IODevice &device) {
    if (!device.is_open() && !device.open(engrave::base::io::IODevice::READ_ONLY)) {
        LOGE() << "failed open font: " << key.family().id();
        return -1;
    }
    device.seek(0);
    return add_font_bytes(key, device.read_all());
}

int FontRegistry::add_font_bytes(const FontDataKey &key, loia::Vec<loia::u8> data) {
    if (data.empty()) {
        LOGE() << "failed read font: " << key.family().id();
        return -1;
    }
    auto bytes = loia::make_arc<const loia::Vec<loia::u8>>(loia::move(data));
    const loia::Span<const loia::u8> view(bytes->data(), bytes->size());
    font_bytes_.push_back(bytes);

    const int id = ++font_id_;

    auto it = fonts_.find(key);
    if (it != fonts_.end()) {
        fonts_.erase(it);
    }

    fonts_.insert({key, FontInfo{id, key, view, loia::move(bytes)}});
    ++revision_;

    return id;
}

void FontRegistry::remove_font(const FontDataKey &key) {
    auto it = fonts_.find(key);
    if (it == fonts_.end()) {
        return;
    }

    fonts_.erase(it);
    ++revision_;
}

void FontRegistry::set_runtime_font(const FontDataKey &key, loia::Arc<const loia::Vec<loia::u8>> bytes) {
    if (loia::none_of(font_bytes_.begin(), font_bytes_.end(),
                      [&](const loia::Arc<const loia::Vec<loia::u8>> &existing) { return existing.get() == bytes.get(); })) {
        font_bytes_.push_back(bytes);
    }

    bool replaced = false;
    for (RuntimeEntry &entry : runtime_fonts_) {
        if (entry.key == key) {
            entry.bytes = loia::move(bytes);
            replaced = true;
            break;
        }
    }
    if (!replaced) {
        runtime_fonts_.push_back(RuntimeEntry{key, loia::move(bytes)});
    }
    ++revision_;
}

FontDataKey FontRegistry::builtin_actual_font(const FontDataKey &require_key, Font::Type type) const {
    if (font_info(require_key).valid()) {
        return require_key;
    }

    FontDataKey def = default_font(type);
    LOGW() << "not found required font: " << require_key.family().id() << ", will be using default: " << def.family().id();
    return def;
}

const FontRegistry::RuntimeEntry *FontRegistry::find_runtime(const FontDataKey &key) const {
    for (const RuntimeEntry &entry : runtime_fonts_) {
        // FontDataKey equality: case-insensitive family, exact bold/italic.
        if (entry.key == key) {
            return &entry;
        }
    }
    return nullptr;
}

const FontRegistry::RuntimeEntry *FontRegistry::find_regular_family_fallback(const FontDataKey &key) const {
    // Families such as Ubuntu ship a Medium face that FreeType flags as bold,
    // so a regular query has no exact record. Upstream/desktop resolves by
    // family and the closest available style; choose an upright face of the
    // requested family when the exact regular style is absent. Bold/italic
    // queries keep exact-key semantics (no synthetic styling is invented).
    if (key.bold() || key.italic()) {
        return nullptr;
    }
    const RuntimeEntry *italic = nullptr;
    for (const RuntimeEntry &entry : runtime_fonts_) {
        if (entry.key.family() != key.family()) {
            continue;
        }
        if (!entry.key.italic()) {
            return &entry;
        }
        if (!italic) {
            italic = &entry;
        }
    }
    return italic;
}

FontDataKey FontRegistry::actual_font(const FontDataKey &require_key, Font::Type type) const {
    if (const RuntimeEntry *exact = find_runtime(require_key)) {
        return exact->key;
    }

    const FontDataKey base_key = builtin_actual_font(require_key, type);
    if (const RuntimeEntry *overridden = find_runtime(base_key)) {
        return overridden->key;
    }

    // Built-in families keep priority; only a family the built-in registry
    // cannot provide at all falls back to its registered runtime face.
    // FontEngine normalises Undefined/Unknown to Text before querying, so
    // this fallback must not apply to symbol/music faces.
    if (type == Font::Type::TEXT && base_key.family() != require_key.family()) {
        if (const RuntimeEntry *fallback = find_regular_family_fallback(require_key)) {
            return fallback->key;
        }
    }

    // Only the built-in registry's own default fallback is accepted here
    // when no registered face can represent the requested family.
    return base_key;
}

loia::Vec<FontDataKey> FontRegistry::substitution_fonts(const FontDataKey &require_key) const {
    loia::Vec<FontDataKey> result;
    auto family_it = family_substitutions_.find(FontDataKey(require_key.family()));
    if (family_it != family_substitutions_.end()) {
        result = family_it->second;
    }

    // Keep registered runtime faces as extra glyph-fallback candidates: the
    // primary face is always tried first, so this only changes codepoints it
    // cannot render (for example CJK text in a score that names a Latin-only family).
    result.reserve(result.size() + runtime_fonts_.size());
    for (const RuntimeEntry &entry : runtime_fonts_) {
        if (loia::find(result.begin(), result.end(), entry.key) == result.end()) {
            result.push_back(entry.key);
        }
    }
    return result;
}

FontData FontRegistry::font_data(const FontDataKey &require_key, Font::Type type) const {
    const FontDataKey actual_key = actual_font(require_key, type);
    if (const RuntimeEntry *entry = find_runtime(actual_key)) {
        return FontData{entry->key, {entry->bytes->data(), entry->bytes->size()}};
    }

    const FontInfo &info = font_info(actual_key);
    if (!info.valid()) {
        return FontData();
    }

    return FontData{actual_key, info.bytes};
}

loia::Optional<loia::Arc<const loia::Vec<loia::u8>>> FontRegistry::retain_font(const FontDataKey &key) const {
    if (const RuntimeEntry *entry = find_runtime(key)) {
        return entry->bytes;
    }
    const FontInfo &info = font_info(key);
    return info.valid() ? info.owner : loia::nullopt;
}

loia::u64 FontRegistry::revision() const { return revision_; }

const FontRegistry::FontInfo &FontRegistry::font_info(const FontDataKey &key) const {
    auto it = fonts_.find(key);
    if (it != fonts_.end()) {
        return it->second;
    }

    static FontInfo null;
    return null;
}
