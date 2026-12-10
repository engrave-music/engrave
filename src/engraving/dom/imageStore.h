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

#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

namespace mu::engraving {
struct Image;
struct Score;

//---------------------------------------------------------
//   ImageStoreItem
//---------------------------------------------------------

struct ImageStoreItem {
    ImageStoreItem(loia::StrView p);
    void dereference(Image *);
    void reference(Image *);

    inline loia::Vec<loia::u8> &buffer() { return buffer_; }

    inline const loia::Vec<loia::u8> &buffer() const { return buffer_; }

    inline bool loaded() const { return !buffer_.empty(); }

    bool is_used(Score *) const;

    inline bool is_used() const { return !references_.empty(); }

    loia::String hash_name() const;

    inline const loia::Vec<loia::u8> &hash() const { return hash_; }

    inline const loia::String &type() const { return type_; }

    inline void set(loia::Span<const loia::u8> b, loia::Span<const loia::u8> h) {
        buffer_.assign(b);
        hash_.assign(h);
    }

private:

    loia::Vec<Image *> references_;
    loia::String type_; // image type (file extension)
    loia::Vec<loia::u8> buffer_;
    loia::Vec<loia::u8> hash_; // 16 byte content key of buffer_
};

//---------------------------------------------------------
//   ImageStore
//---------------------------------------------------------

struct ImageStore {
    ImageStore();
    ImageStore(const ImageStore &) = delete;
    ImageStore &operator=(const ImageStore &) = delete;
    ~ImageStore();

    ImageStoreItem *get_image(loia::StrView name) const;
    ImageStoreItem *add(loia::StrView name, loia::Span<const loia::u8>);
    void clear_unused();

    typedef loia::Vec<ImageStoreItem *> ItemList;
    typedef ItemList::iterator iterator;
    typedef ItemList::const_iterator const_iterator;

    inline iterator begin() { return items_.begin(); }

    inline const_iterator begin() const { return items_.begin(); }

    inline iterator end() { return items_.end(); }

    inline const_iterator end() const { return items_.end(); }

private:

    ItemList items_;
};

ImageStore &image_store();
} // namespace mu::engraving
