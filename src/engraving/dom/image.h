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

#include <loia/box.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>

#include "bsymbol.h"
#include "draw/types/pixmap.h"

namespace muse::draw {

struct Pixmap;
} // namespace muse::draw

namespace mu::engraving {
struct ImageStoreItem;

enum class ImageType : char { NONE, RASTER, SVG };

//---------------------------------------------------------
//   @@ Image
//---------------------------------------------------------

struct Image final : BSymbol {
private:
    DECLARE_CLASSOF(ElementType::IMAGE)

public:
    Image(DummyParentOr<EngravingItem> parent);
    Image(const Image &);
    ~Image();

    inline void clear_dom_links_for_rollback() noexcept {
        store_item_ = nullptr;
        BSymbol::clear_dom_links_for_rollback();
    }

    inline void detach_store_item_for_rollback() { set_store_item(nullptr); }

    inline void rebind_store_item_after_restore() {
        ImageStoreItem *saved = store_item_;
        store_item_ = nullptr;
        if (saved) {
            set_store_item(saved);
        }
    }

    bool load_from_store(loia::StrView store_path);
    bool load_from_file(loia::StrView path);
    bool load_from_data(loia::StrView suffix, loia::Span<const loia::u8>);

    void init();

    bool is_image_framed() const;
    double image_aspect_ratio() const;

    inline void set_size(const SizeF &s) { size_ = s; }

    inline SizeF size() const { return size_.is_null() ? pixel2size(image_size()) : size_; }

    SizeF source_size(double spatium) const;

    void update_image_height(const double &height);
    void update_image_width(const double &width);
    double image_height() const;
    double image_width() const;

    inline bool lock_aspect_ratio() const { return lock_aspect_ratio_; }

    inline void set_lock_aspect_ratio(bool v) { lock_aspect_ratio_ = v; }

    inline bool auto_scale() const { return auto_scale_; }

    inline void set_auto_scale(bool v) { auto_scale_ = v; }

    inline ImageStoreItem *store_item() const { return store_item_; }

    inline bool size_is_spatium() const { return size_is_spatium_; }

    inline void set_size_is_spatium(bool val) { size_is_spatium_ = val; }

    inline const loia::String &store_path() const { return store_path_; }

    inline void set_store_path(loia::StrView p) { store_path_ = p; }

    PropertyValue get_property_impl(Pid) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;

    SizeF image_size() const;

    void set_image_type(ImageType);

    inline ImageType image_type() const { return image_type_; }

    inline bool is_valid() const { return raster_doc_.has_value() || (image_type_ == ImageType::SVG && store_item_ != nullptr); }

    inline const muse::draw::Pixmap *raster_image() const { return raster_doc_ ? raster_doc_->get() : nullptr; }

    SizeF pixel2size(const SizeF &s) const;
    SizeF size2pixel(const SizeF &s) const;

    inline const muse::draw::Pixmap &buffer() const { return buffer_; }

    inline void set_buffer(const muse::draw::Pixmap &p) const { buffer_ = p; }

    inline bool dirty() const { return dirty_; }

    inline void set_dirty(bool val) const { dirty_ = val; }

private:
    void set_store_item(ImageStoreItem *item);

    ImageStoreItem *store_item_ = nullptr;
    loia::String store_path_;           // the path of the img in the ImageStore
    mutable muse::draw::Pixmap buffer_; // cached rendering
    SizeF size_;                        // in absolute or spatium units
    bool lock_aspect_ratio_ = false;
    bool auto_scale_ = false; // fill parent frame
    bool size_is_spatium_ = false;
    mutable bool dirty_ = false;

    loia::Optional<loia::Box<muse::draw::Pixmap>> raster_doc_;

    ImageType image_type_ = ImageType::NONE;
};

inline Image *to_image(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_image());
    return static_cast<Image *>(e);
}

inline const Image *to_image(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_image());
    return static_cast<const Image *>(e);
}
} // namespace mu::engraving
