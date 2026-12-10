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

#include <loia/string.h>

#include "textbase.h"

namespace mu::engraving {
//---------------------------------------------------------
//   Text
//---------------------------------------------------------

struct Text final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::TEXT)

public:
    Text(DummyParentOr<EngravingItem> parent, TextStyleType tid = TextStyleType::DEFAULT);

    EngravingObject *property_delegate_impl(Pid) const;
    PropertyValue property_default_impl(Pid id) const;
    PropertyValue get_property_impl(Pid id) const;

    static loia::String read_xml_text(XmlReader &r, Score *score);

    inline void set_layout_to_parent_width(bool v) { layout_to_parent_width_ = v; }

    bool has_voice_assignment_properties_impl() const;
    VoiceAssignment voice_assignment() const;

    bool collect_for_drawing_impl() const;
};

inline Text *to_text(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_text());
    return static_cast<Text *>(e);
}

inline const Text *to_text(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_text());
    return static_cast<const Text *>(e);
}
} // namespace mu::engraving
