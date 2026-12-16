module;
#include "engrave/base/macros/global.h"

module engrave.score.dom:impl_image;

import loia;
import engrave;
import engrave.base;
import engrave.draw;
import engrave.score.types;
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

using namespace engrave::base::draw;
using namespace engrave::score;

namespace engrave::score {
static bool default_auto_scale = false;
static bool default_lock_aspect_ratio = true;
static bool default_size_is_spatium = true;

static engrave::base::SizeF svg_intrinsic_size(loia::Span<const loia::u8> data) {
    engrave::base::XmlStreamReader xml(data);
    if (!xml.read_next_start_element() || xml.name() != "svg") return {};
    const auto length = [](loia::StrView value) {
        value = engrave::base::text_ops::trim_unicode(value);
        const auto unit = engrave::base::text_ops::right(value, 2);
        double scale = 1.0;
        if (unit == "in")
            scale = 96.0;
        else if (unit == "cm")
            scale = 96.0 / 2.54;
        else if (unit == "mm")
            scale = 96.0 / 25.4;
        else if (unit == "pt")
            scale = 96.0 / 72.0;
        else if (unit == "pc")
            scale = 16.0;
        if (scale != 1.0 || unit == "px") value = engrave::base::text_ops::left(value, value.size() - 2);
        bool ok = false;
        const double result = engrave::base::text_ops::to_double(value, &ok) * scale;
        return ok && loia::is_finite(result) && result > 0.0 ? result : 0.0;
    };
    double width = length(xml.attribute("width"));
    double height = length(xml.attribute("height"));
    loia::String view_box = xml.attribute("viewBox");
    engrave::base::text_ops::replace_in_place(view_box, ",", " ");
    const auto box = engrave::base::text_ops::split(view_box, ' ');
    if (box.size() == 4) {
        const double box_width = length(box[2]);
        const double box_height = length(box[3]);
        if (box_width > 0.0 && box_height > 0.0) {
            if (!width && !height) {
                width = box_width;
                height = box_height;
            } else if (!width)
                width = height * box_width / box_height;
            else if (!height)
                height = width * box_height / box_width;
        }
    }
    return engrave::base::SizeF(width, height);
}

Image::Image(DummyParentOr<EngravingItem> parent) : BSymbol(ElementType::IMAGE, parent, ElementFlag::NOTHING) {
    image_type_ = ImageType::NONE;
    size_ = SizeF(0.0, 0.0);
    dirty_ = false;
    lock_aspect_ratio_ = default_lock_aspect_ratio;
    auto_scale_ = default_auto_scale;
    size_is_spatium_ = default_size_is_spatium;
}

Image::Image(const Image &img) : BSymbol(img) {
    image_type_ = img.image_type_;
    buffer_ = img.buffer_;
    size_ = img.size_;
    lock_aspect_ratio_ = img.lock_aspect_ratio_;
    auto_scale_ = img.auto_scale_;
    dirty_ = img.dirty_;
    size_is_spatium_ = img.size_is_spatium_;
    if (is_checkpoint_copy_active()) {
        store_item_ = img.store_item_;
        if (store_item_) {
            store_item_->retain_checkpoint();
            checkpoint_reference_ = true;
        }
        store_path_ = img.store_path_;
        if (img.raster_doc_) {
            raster_doc_ = loia::make_box<Pixmap>(**img.raster_doc_);
        }
        return;
    }
    set_store_item(img.store_item_);
    if (image_type_ == ImageType::RASTER) {
        if (img.raster_doc_) {
            raster_doc_ = loia::make_box<Pixmap>(**img.raster_doc_);
        }
    }
    set_z(img.z());
}

Image::~Image() { set_store_item(nullptr); }

void Image::set_store_item(ImageStoreItem *item) {
    before_write();
    if (store_item_ == item) {
        return;
    }
    if (store_item_) {
        store_item_->dereference(this);
    }
    store_item_ = item;
    if (store_item_) {
        store_item_->reference(this);
    }
}

void Image::set_image_type(ImageType t) {
    before_write();
    raster_doc_.reset();
    image_type_ = t;
    if (image_type_ != ImageType::SVG && image_type_ != ImageType::RASTER) {
        LOGD("illegal image type");
    }
}

engrave::base::SizeF Image::image_size() const {
    if (!is_valid()) {
        return engrave::base::SizeF();
    }

    if (image_type_ == ImageType::RASTER) {
        engrave::base::Size raster_size = (*raster_doc_)->size();
        return engrave::base::SizeF(raster_size.width(), raster_size.height());
    }

    return svg_intrinsic_size(store_item_->buffer());
}

bool Image::is_image_framed() const {
    if (!ownership_parent()) {
        return false;
    }

    return ownership_parent()->is_box();
}

double Image::image_aspect_ratio() const {
    const SizeF effective = size();
    return effective.width() / effective.height();
}

void Image::update_image_height(const double &height) {
    double aspect_ratio = image_aspect_ratio();

    size_.set_height(height);

    if (lock_aspect_ratio_) {
        size_.set_width(height * aspect_ratio);
    }
}

void Image::update_image_width(const double &width) {
    double aspect_ratio = image_aspect_ratio();

    size_.set_width(width);

    if (lock_aspect_ratio_) {
        size_.set_height(width / aspect_ratio);
    }
}

double Image::image_height() const { return size().height(); }

double Image::image_width() const { return size().width(); }

static bool is_svg_path(loia::StrView path) noexcept {
    loia::StrView ext = loia::path::extension(path);
    if (!ext.empty() && ext[0] == '.') {
        ext = ext.substr(1);
    }
    auto eq_icase = [](loia::StrView a, loia::StrView b) noexcept {
        if (a.size() != b.size()) return false;
        for (loia::usize i = 0; i < a.size(); ++i) {
            char ca = a[i];
            if (ca >= 'A' && ca <= 'Z') ca = static_cast<char>(ca - 'A' + 'a');
            if (ca != b[i]) return false;
        }
        return true;
    };
    return eq_icase(ext, "svg") || eq_icase(ext, "svgz");
}

bool Image::load_from_store(loia::StrView store_path) {
    if (store_path.empty()) {
        return false;
    }

    auto *item = image_store().get_image(store_path);
    if (!item) {
        return false;
    }
    set_store_item(item);
    store_path_ = store_path;
    if (is_svg_path(store_path)) {
        set_image_type(ImageType::SVG);
    } else {
        set_image_type(ImageType::RASTER);
    }

    return true;
}

bool Image::load_from_file(loia::StrView path) {
    if (path.empty()) {
        return false;
    }

    loia::String resolved(path);
    if (!loia::path::is_absolute(resolved) && !resolved.view().starts_with(":/")) {
        const loia::String &score_path = master_score()->file_path();
        if (!score_path.empty()) {
            auto abs = loia::fs::absolute(score_path);
            const loia::String normalized = loia::path::lexically_normal(abs ? loia::StrView(*abs) : loia::StrView(score_path));
            resolved = loia::path::join(loia::path::parent(normalized), path);
        } else {
            auto cwd = loia::fs::current_path();
            if (cwd) {
                resolved = loia::path::join(*cwd, path);
            }
        }
    }

    auto data = engrave::base::io::file_system()->read_file(resolved);
    if (!data) {
        LOGD() << "failed load file: " << resolved << ": " << data.error().message;
        return false;
    }

    set_store_item(image_store().add(resolved, *data));
    if (is_svg_path(resolved)) {
        set_image_type(ImageType::SVG);
    } else {
        set_image_type(ImageType::RASTER);
    }
    return true;
}

bool Image::load_from_data(loia::StrView name, loia::Span<const loia::u8> ba) {
    set_store_item(image_store().add(name, ba));

    if (is_svg_path(name)) {
        set_image_type(ImageType::SVG);
    } else {
        set_image_type(ImageType::RASTER);
    }
    return true;
}

SizeF Image::source_size(double spatium) const {
    return size_.is_null() ? image_size() / (size_is_spatium_ ? spatium : ::engrave::score::dpmm) : size_;
}

SizeF Image::pixel2size(const SizeF &s) const { return s / (size_is_spatium_ ? spatium() : ::engrave::score::dpmm); }

SizeF Image::size2pixel(const SizeF &s) const { return s * (size_is_spatium_ ? spatium() : ::engrave::score::dpmm); }

void Image::init() {}

PropertyValue Image::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::AUTOSCALE: return auto_scale();
        case Pid::SIZE: return PropertyValue::from_value(size());
        case Pid::IMAGE_HEIGHT: return image_height();
        case Pid::IMAGE_WIDTH: return image_width();
        case Pid::IMAGE_FRAMED: return is_image_framed();
        case Pid::LOCK_ASPECT_RATIO: return lock_aspect_ratio();
        case Pid::SIZE_IS_SPATIUM: return size_is_spatium();
        default: return EngravingItem::get_property_impl(property_id);
    }
}

bool Image::set_property_impl(Pid property_id, const PropertyValue &v) {
    before_write();
    bool rv = true;
    switch (property_id) {
        case Pid::AUTOSCALE: set_auto_scale(v.to_bool()); break;
        case Pid::SIZE: set_size(v.value<SizeF>()); break;
        case Pid::IMAGE_HEIGHT: update_image_height(v.to_double()); break;
        case Pid::IMAGE_WIDTH: update_image_width(v.to_double()); break;
        case Pid::IMAGE_FRAMED: break;
        case Pid::LOCK_ASPECT_RATIO: set_lock_aspect_ratio(v.to_bool()); break;
        case Pid::SIZE_IS_SPATIUM: {
            SizeF s = size2pixel(size_);
            set_size_is_spatium(v.to_bool());
            size_ = pixel2size(s);
        } break;
        default: rv = EngravingItem::set_property_impl(property_id, v); break;
    }
    set_generated(false);
    dirty_ = true;
    trigger_layout();
    return rv;
}

PropertyValue Image::property_default_impl(Pid id) const {
    switch (id) {
        case Pid::AUTOSCALE: return default_auto_scale;
        case Pid::SIZE: return PropertyValue::from_value(pixel2size(image_size()));
        case Pid::IMAGE_HEIGHT: return pixel2size(image_size()).height();
        case Pid::IMAGE_WIDTH: return pixel2size(image_size()).width();
        case Pid::IMAGE_FRAMED: return is_image_framed();
        case Pid::LOCK_ASPECT_RATIO: return default_lock_aspect_ratio;
        case Pid::SIZE_IS_SPATIUM: return default_size_is_spatium;
        default: return EngravingItem::property_default_impl(id);
    }
}
} // namespace engrave::score
