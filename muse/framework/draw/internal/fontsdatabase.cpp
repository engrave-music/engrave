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
#include "fontsdatabase.h"

#include <loia/io_error.h>
#include <loia/utility.h>

#include "engrave/src/runtime/resource_filesystem.h"
#include "global/io/buffer.h"
#include "log.h"

using namespace muse;
using namespace muse::draw;

void FontsDatabase::set_default_font(Font::Type type, const FontDataKey &key) {
    defaults_[type] = key;
    ++revision_;
}

void FontsDatabase::insert_substitution(loia::StrView family_name, loia::StrView substitute_name) {
    FontDataKey family_key(family_name);
    FontDataKey substitute_key(substitute_name);
    family_substitutions_[family_key].push_back(substitute_key);

    ++revision_;
}

void FontsDatabase::remove_substitutions(loia::StrView family_name, const loia::Span<const loia::String> substitute_names) {
    auto it = family_substitutions_.find(FontDataKey(family_name));
    if (it == family_substitutions_.end()) {
        return;
    }

    loia::Vec<FontDataKey> &substitutes = it->second;
    size_t removed = 0;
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

const FontDataKey &FontsDatabase::default_font(Font::Type type) const {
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

int FontsDatabase::add_font(const FontDataKey &key, loia::StrView path) {
    io::NativeFileSystem *fs = io::file_system();
    if (!fs) {
        LOGE() << "no file system for font: " << key.family().id();
        return -1;
    }
    loia::IoResult<loia::Vec<loia::u8>> data = fs->read_file(path);
    if (!data) {
        LOGE() << "failed open font: " << key.family().id();
        return -1;
    }
    return add_font(key, std::make_shared<io::Buffer>(loia::move(*data)));
}

int FontsDatabase::add_font(const FontDataKey &key, std::shared_ptr<io::IODevice> device) {
    if (!device) {
        LOGE() << "no device for font: " << key.family().id();
        return -1;
    }

    if (!device->is_open() && !device->open(io::IODevice::READ_ONLY)) {
        LOGE() << "failed open font: " << key.family().id();
        return -1;
    }
    device->seek(0);
    auto bytes = std::make_shared<const loia::Vec<loia::u8>>(device->read_all());
    if (bytes->empty()) {
        LOGE() << "failed read font: " << key.family().id();
        return -1;
    }
    const loia::Span<const loia::u8> view(bytes->data(), bytes->size());
    font_bytes_.push_back(bytes);

    const int id = ++font_id_;

    auto it = fonts_.find(key);
    if (it != fonts_.end()) {
        release(it->second);
        fonts_.erase(it);
    }

    fonts_.insert({key, FontInfo{id, key, view, loia::move(bytes)}});
    ++revision_;

    return id;
}

void FontsDatabase::remove_font(const FontDataKey &key) {
    auto it = fonts_.find(key);
    if (it == fonts_.end()) {
        return;
    }

    release(it->second);
    fonts_.erase(it);
    ++revision_;
}

void FontsDatabase::release([[maybe_unused]] const FontInfo &fi) {}

FontDataKey FontsDatabase::actual_font(const FontDataKey &require_key, Font::Type type) const {
    if (font_info(require_key).valid()) {
        return require_key;
    }

    FontDataKey def = default_font(type);
    LOGW() << "not found required font: " << require_key.family().id() << ", will be using default: " << def.family().id();
    return def;
}

loia::Vec<FontDataKey> FontsDatabase::substitution_fonts(const FontDataKey &require_key) const {
    auto family_it = family_substitutions_.find(FontDataKey(require_key.family()));
    if (family_it != family_substitutions_.end()) {
        return family_it->second;
    }

    return {};
}

FontData FontsDatabase::font_data(const FontDataKey &require_key, Font::Type type) const {
    FontDataKey key = actual_font(require_key, type);
    const FontInfo &info = font_info(key);
    if (!info.valid()) {
        return FontData();
    }

    return FontData{key, info.bytes};
}

std::shared_ptr<const loia::Vec<loia::u8>> FontsDatabase::font_bytes(const FontDataKey &key) const {
    const FontInfo &info = font_info(key);
    return info.valid() ? info.owner : nullptr;
}

uint64_t FontsDatabase::revision() const { return revision_; }

const FontsDatabase::FontInfo &FontsDatabase::font_info(const FontDataKey &key) const {
    auto it = fonts_.find(key);
    if (it != fonts_.end()) {
        return it->second;
    }

    static FontInfo null;
    return null;
}
