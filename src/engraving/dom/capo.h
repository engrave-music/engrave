/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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
#include <loia/types.h>

#include "stafftextbase.h"

namespace mu::engraving {
struct Capo final : StaffTextBase {
private:
    DECLARE_CLASSOF(ElementType::CAPO)

public:
    Capo(DummyParentOr<Segment> parent, TextStyleType text_style_type = TextStyleType::STAFF);

    PropertyValue get_property_impl(Pid id) const;
    PropertyValue property_default_impl(Pid id) const;
    bool set_property_impl(Pid id, const PropertyValue &val);

    const CapoParams &params() const;
    void set_params(const CapoParams &params);

    bool should_automatically_generate_text() const;
    loia::String generate_text(loia::usize string_count) const;

    void added_impl();
    void removed_impl();

private:
    CapoParams params_;
    bool should_automatically_generate_text_ = true;
};

inline Capo *to_capo(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_capo());
    return static_cast<Capo *>(e);
}

inline const Capo *to_capo(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_capo());
    return static_cast<const Capo *>(e);
}
} // namespace mu::engraving
