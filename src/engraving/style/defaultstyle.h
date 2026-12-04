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
#ifndef MU_ENGRAVING_DEFAULTSTYLE_H
#define MU_ENGRAVING_DEFAULTSTYLE_H

#include <loia/box.h>
#include <loia/optional.h>
#include <loia/str_view.h>

#include "style.h"

namespace mu::engraving {
struct DefaultStyle {
    static DefaultStyle *instance();

    void init(loia::StrView default_style_file_path, loia::StrView part_style_file_path, const SizeF &default_page_size);

    static const MStyle &base_style();

    static const MStyle &default_style();
    static const MStyle *default_style_for_parts();

    static const MStyle &resolve_style_defaults(const int defaults_version);

private:
    DefaultStyle() = default;

    static bool do_load_style(MStyle *style, loia::StrView file_path);

    struct LegacyStyleCache {
        loia::Optional<loia::Box<MStyle>> style;
        bool attempted = false;
    };

    MStyle base_style_;    // builtin initial style
    MStyle default_style_; // builtin modified by preferences
    loia::Optional<loia::Box<MStyle>> default_style_for_parts_;
    LegacyStyleCache legacy_v450_;
    LegacyStyleCache legacy_v302_;
    LegacyStyleCache legacy_v3_;
    LegacyStyleCache legacy_v2_;
    LegacyStyleCache legacy_v1_;
};
} // namespace mu::engraving

#endif // MU_ENGRAVING_DEFAULTSTYLE_H
