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

#include "textlinebase.h"

namespace mu::engraving {
struct Note;

struct TextLine final : TextLineBase {
private:
    DECLARE_CLASSOF(ElementType::TEXTLINE)

public:
    TextLine(DummyParentOr<EngravingItem> parent, bool system = false);
    TextLine(const TextLine &);

    inline ~TextLine() {}

    void change_property_impl(Pid id, const PropertyValue &, PropertyFlags ps);

    void init_style();

    static const ElementStyle &style_for_system(bool system);

    PropertyValue property_default_impl(Pid) const;
    bool set_property_impl(Pid id, const PropertyValue &);
    PropertyValue get_property_impl(Pid id) const;
};

inline TextLine *to_text_line(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_text_line());
    return static_cast<TextLine *>(e);
}

inline const TextLine *to_text_line(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_text_line());
    return static_cast<const TextLine *>(e);
}
} // namespace mu::engraving
