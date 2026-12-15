module;
#include "engrave/base/macros/global.h"

module engrave.engraving.dom:impl_defaultstyle;

import loia;
import engrave;
import muse.global;
import muse.draw;
import engrave.engraving.types;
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

using namespace mu;
using namespace muse::io;
using namespace mu::engraving;

static const int legacy_msc_version_v450 = 450;
static const int legacy_msc_version_v302 = 302;
static const int legacy_msc_version_v3 = 301;
static const int legacy_msc_version_v2 = 206;
static const int legacy_msc_version_v1 = 114;

static constexpr loia::StrView legacy_mss_v1_path = ":/engraving/styles/legacy-style-defaults-v1.mss";
static constexpr loia::StrView legacy_mss_v2_path = ":/engraving/styles/legacy-style-defaults-v2.mss";
static constexpr loia::StrView legacy_mss_v3_path = ":/engraving/styles/legacy-style-defaults-v3.mss";
static constexpr loia::StrView legacy_mss_v302_path = ":/engraving/styles/legacy-style-defaults-v302.mss";
static constexpr loia::StrView legacy_mss_v450_path = ":/engraving/styles/legacy-style-defaults-v450.mss";

DefaultStyle *DefaultStyle::instance() {
    static DefaultStyle s;
    return &s;
}

static void apply_page_size_to_style(MStyle *style, const SizeF &page_size) {
    double old_width = style->style_d(Sid::PAGE_WIDTH);
    double new_printable_width = style->style_d(Sid::PAGE_PRINTABLE_WIDTH) + (page_size.width() - old_width);

    style->set(Sid::PAGE_WIDTH, page_size.width());
    style->set(Sid::PAGE_HEIGHT, page_size.height());
    style->set(Sid::PAGE_PRINTABLE_WIDTH, new_printable_width);
}

void DefaultStyle::init(loia::StrView default_style_file_path, loia::StrView part_style_file_path, const SizeF &default_page_size) {
    base_style_.precompute_values();
    default_style_ = MStyle();
    default_style_for_parts_.reset();
    legacy_v450_ = {};
    legacy_v302_ = {};
    legacy_v3_ = {};
    legacy_v2_ = {};
    legacy_v1_ = {};

    {
        apply_page_size_to_style(&default_style_, default_page_size);

        if (!default_style_file_path.empty()) {
            bool ok = do_load_style(&default_style_, default_style_file_path);
            if (!ok) {
                LOGW() << "Failed to load default style file from " << default_style_file_path;
            }
        }

        default_style_.precompute_values();
    }

    if (!part_style_file_path.empty()) {
        default_style_for_parts_ = loia::make_box<MStyle>();

        apply_page_size_to_style(default_style_for_parts_->get(), default_page_size);

        bool ok = do_load_style(default_style_for_parts_->get(), part_style_file_path);
        if (!ok) {
            LOGW() << "Failed to load default part style file from " << part_style_file_path;
            default_style_for_parts_.reset();
        } else {
            (*default_style_for_parts_)->precompute_values();
        }
    }
}

bool DefaultStyle::do_load_style(MStyle *style, loia::StrView file_path) {
    auto data = muse::io::file_system()->read_file(file_path);
    if (!data) {
        LOGE() << "failed load style: " << file_path << ": " << data.error().message;
        return false;
    }

    auto buf = Buffer::opened(IODevice::READ_ONLY, loia::move(*data));
    return style->read(&buf);
}

// Static

const MStyle &DefaultStyle::base_style() { return instance()->base_style_; }

const MStyle &DefaultStyle::default_style() { return instance()->default_style_; }

const MStyle *DefaultStyle::default_style_for_parts() {
    const auto &parts_style = instance()->default_style_for_parts_;
    return parts_style ? parts_style->get() : nullptr;
}

const MStyle &DefaultStyle::resolve_style_defaults(const int defaults_version) {
    auto load = [](LegacyStyleCache &entry, loia::StrView path) -> const MStyle & {
        if (!entry.attempted) {
            entry.attempted = true;
            auto style = loia::make_box<MStyle>();
            if (do_load_style(style.get(), path)) {
                entry.style = loia::move(style);
            }
        }
        return entry.style ? **entry.style : base_style();
    };

    DefaultStyle *self = instance();
    switch (defaults_version) {
        case ::legacy_msc_version_v450: return load(self->legacy_v450_, ::legacy_mss_v450_path);
        case ::legacy_msc_version_v302: return load(self->legacy_v302_, ::legacy_mss_v302_path);
        case ::legacy_msc_version_v3: return load(self->legacy_v3_, ::legacy_mss_v3_path);
        case ::legacy_msc_version_v2: return load(self->legacy_v2_, ::legacy_mss_v2_path);
        case ::legacy_msc_version_v1: return load(self->legacy_v1_, ::legacy_mss_v1_path);
        default: return base_style();
    }
}
