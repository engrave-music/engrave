/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2022 MuseScore Limited and others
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

#include <loia/optional.h>
#include <loia/string.h>
#include <loia/vec.h>

#include "stafftextbase.h"
#include "stringdata.h"

namespace mu::engraving {
struct StringTunings final : StaffTextBase {
private:
    DECLARE_CLASSOF(ElementType::STRING_TUNINGS)

public:
    explicit StringTunings(DummyParentOr<Segment> parent, TextStyleType text_style_type = TextStyleType::STRING_TUNINGS);
    StringTunings(const StringTunings &s);

    PropertyValue get_property_impl(Pid id) const;
    PropertyValue property_default_impl(Pid id) const;
    bool set_property_impl(Pid id, const PropertyValue &val);

    const StringData *string_data() const;
    void set_string_data(const StringData &string_data);

    const loia::String &preset() const;
    void set_preset(const loia::String &preset);

    const loia::Vec<string_idx_t> &visible_strings() const;
    void set_visible_strings(const loia::Vec<string_idx_t> &visible_strings);

    void update_text();

    bool no_string_visible() const;

    void trigger_layout_impl() const;

private:
    loia::String generate_text() const;

    loia::String preset_;
    loia::Vec<string_idx_t> visible_strings_;
    StringData string_data_;

    bool no_string_visible_ = false;
    loia::Optional<int> strings_number_;
};

inline StringTunings *to_string_tunings(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_string_tunings());
    return static_cast<StringTunings *>(e);
}

inline const StringTunings *to_string_tunings(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_string_tunings());
    return static_cast<const StringTunings *>(e);
}
} // namespace mu::engraving
