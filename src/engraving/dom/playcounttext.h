/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

#include <loia/string.h>

#include "segment.h"
#include "textbase.h"

namespace mu::engraving {
struct BarLine;

struct PlayCountText final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::PLAY_COUNT_TEXT)

public:
    inline Segment *segment() const { return to_segment(ownership_parent()); }

    BarLine *barline() const;

    inline loia::String play_count_custom_text() const { return play_count_custom_text_; }

    inline void set_play_count_custom_text(const loia::String &v) { play_count_custom_text_ = v; }

    inline void set_play_count_text_setting(const AutoCustomHide &v) { play_count_text_setting_ = v; }

    inline AutoCustomHide play_count_text_setting() const { return play_count_text_setting_; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid property_id) const;

private:
    friend struct Factory;
    PlayCountText(DummyParentOr<Segment> parent, TextStyleType tid = TextStyleType::REPEAT_PLAY_COUNT);

    AutoCustomHide play_count_text_setting_ = AutoCustomHide::AUTO;
    loia::String play_count_custom_text_ = "";
};

inline PlayCountText *to_play_count_text(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_play_count_text());
    return static_cast<PlayCountText *>(e);
}

inline const PlayCountText *to_play_count_text(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_play_count_text());
    return static_cast<const PlayCountText *>(e);
}
} // namespace mu::engraving
