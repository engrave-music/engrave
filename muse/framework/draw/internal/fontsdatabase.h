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
#pragma once

#include <stdint.h>

#include <loia/arc.h>
#include <loia/hash_map.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "draw/types/fontstypes.h"
#include "global/io/iodevice.h"

namespace muse::draw {
struct FontsDatabase {
    FontsDatabase() = default;

    void set_default_font(Font::Type type, const FontDataKey &key);
    void insert_substitution(loia::StrView f1, loia::StrView substitute_name);
    void remove_substitutions(loia::StrView f1, loia::Span<const loia::String> substitute_names);

    int add_font(const FontDataKey &key, loia::StrView path);
    int add_font(const FontDataKey &key, io::IODevice &device);
    void remove_font(const FontDataKey &key);

    FontDataKey actual_font(const FontDataKey &require_key, Font::Type type) const;
    loia::Vec<FontDataKey> substitution_fonts(const FontDataKey &require_key) const;
    FontData font_data(const FontDataKey &require_key, Font::Type type) const;
    loia::Optional<loia::Arc<const loia::Vec<loia::u8>>> font_bytes(const FontDataKey &key) const;

    uint64_t revision() const;

private:

    struct FontInfo {
        int id = -1;
        FontDataKey key;
        loia::Span<const loia::u8> bytes;
        loia::Optional<loia::Arc<const loia::Vec<loia::u8>>> owner;

        bool valid() const { return id > -1; }
    };

    int add_font_bytes(const FontDataKey &key, loia::Vec<loia::u8> data);
    const FontDataKey &default_font(Font::Type type) const;
    const FontInfo &font_info(const FontDataKey &key) const;
    void release(const FontInfo &fi);

    loia::SegmentedHashMap<Font::Type, FontDataKey> defaults_;
    loia::HashMap<FontDataKey, loia::Vec<FontDataKey>, FontDataKeyHash> family_substitutions_;
    loia::HashMap<FontDataKey, FontInfo, FontDataKeyHash> fonts_;
    // Stable resource storage, including retired versions borrowed by old faces.
    // Every FontsEngine/FontFaceFT using this database must be destroyed first.
    loia::Vec<loia::Arc<const loia::Vec<loia::u8>>> font_bytes_;
    uint64_t revision_ = 0;
    int font_id_ = -1;
};
} // namespace muse::draw
