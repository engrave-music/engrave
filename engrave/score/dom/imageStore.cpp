module;
#include "engrave/base/macros/global.h"

module engrave.engraving.dom:impl_imageStore;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :infra_style;
import :infra_rhythm;
import :infra_harmony;
import :infra_staff;
import :object;
import :item_bases;
import :measure;
import :chord_note;
import :text;
import :staff;
import :parts;
import :page_layout;
import :score;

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

using namespace mu;
using namespace muse;

namespace mu::engraving {
namespace {
constinit ImageStore *s_image_store = nullptr;
} // namespace

ImageStore::ImageStore() { s_image_store = this; }

ImageStore &image_store() { return *s_image_store; }

//---------------------------------------------------------
//   ImageStoreItem
//---------------------------------------------------------

ImageStoreItem::ImageStoreItem(loia::StrView type) : type_(type) {}

//---------------------------------------------------------
//   dereference
//    decrement usage count of image in score
//---------------------------------------------------------

void ImageStoreItem::dereference(Image *image) {
    references_.erase_if([image](const Image *item) noexcept { return item == image; });
}

//---------------------------------------------------------
//   reference
//    increment usage count of image in score
//---------------------------------------------------------

void ImageStoreItem::reference(Image *image) { references_.push_back(image); }

//---------------------------------------------------------
//   isUsed
//    check if item is used in score
//---------------------------------------------------------

bool ImageStoreItem::is_used(Score *score) const {
    for (Image *image : references_) {
        if (image->score() == score && image->ownership_parent()) {
            return true;
        }
    }
    return false;
}

//---------------------------------------------------------
//   hashName
//---------------------------------------------------------

loia::String ImageStoreItem::hash_name() const {
    const char hex[17] = "0123456789abcdef";
    char p[33];
    for (int i = 0; i < 16; ++i) {
        p[i * 2] = hex[(hash_[i] >> 4) & 0xf];
        p[i * 2 + 1] = hex[hash_[i] & 0xf];
    }
    p[32] = 0;
    return loia::String(p) + "." + type_;
}

//---------------------------------------------------------
//   toInt
//---------------------------------------------------------

inline static int to_int(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    return c - 'a' + 10;
}

//---------------------------------------------------------
//   ~ImageStore
//---------------------------------------------------------

ImageStore::~ImageStore() {
    muse::delete_all(items_);
    s_image_store = nullptr;
}

//---------------------------------------------------------
//   getImage
//---------------------------------------------------------

ImageStoreItem *ImageStore::get_image(loia::StrView name) const {
    const loia::StrView stem = loia::path::stem(name);
    if (stem.size() != 32) {
        return nullptr;
    }
    loia::Vec<loia::u8> hash(16);
    for (int i = 0; i < 16; ++i) {
        hash[i] = static_cast<loia::u8>(to_int(stem[i * 2]) * 16 + to_int(stem[i * 2 + 1]));
    }
    for (ImageStoreItem *item : items_) {
        if (item->hash() == hash) {
            return item;
        }
    }
    LOGW() << "image not found: " << stem;
    return nullptr;
}

//---------------------------------------------------------
//   add
//---------------------------------------------------------

// The store's 16 byte content key: two FNV-1a passes with distinct offset bases.
// Upstream used an MD4 service that this engine does not provide; the key only
// deduplicates images and names their files in the archive.
static loia::Vec<loia::u8> content_key(loia::Span<const loia::u8> ba) {
    loia::u64 a = 14695981039346656037ull;
    loia::u64 b = 0x84222325cbf29ce4ull;
    for (loia::usize i = 0; i < ba.size(); ++i) {
        a = (a ^ ba[i]) * 1099511628211ull;
        b = (b ^ ba[i]) * 1099511628211ull;
    }
    loia::u8 key[16];
    for (int i = 0; i < 8; ++i) {
        key[i] = static_cast<loia::u8>(a >> (8 * i));
        key[8 + i] = static_cast<loia::u8>(b >> (8 * i));
    }
    return loia::Vec<loia::u8>::from_span(loia::Span<const loia::u8>(key, sizeof(key)));
}

ImageStoreItem *ImageStore::add(loia::StrView name, loia::Span<const loia::u8> ba) {
    loia::Vec<loia::u8> hash = content_key(ba);
    for (ImageStoreItem *item : items_) {
        if (item->hash() == hash) {
            return item;
        }
    }
    loia::StrView ext = loia::path::extension(name);
    if (!ext.empty() && ext[0] == '.') {
        ext = ext.substr(1);
    }
    loia::String ext_lower(ext);
    for (char &c : ext_lower) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    ImageStoreItem *item = new ImageStoreItem(ext_lower);
    item->set(ba, hash);
    items_.push_back(item);
    return item;
}

//---------------------------------------------------------
//   clearUnused
//---------------------------------------------------------

void ImageStore::clear_unused() {
    items_.erase_if([](ImageStoreItem *i) {
        const bool remove = !i->is_used();
        if (remove) {
            delete i;
        }
        return remove;
    });
}
} // namespace mu::engraving
