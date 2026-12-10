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

#include "textlinebase.h"

namespace mu::engraving {
struct Pedal final : TextLineBase {
private:
    DECLARE_CLASSOF(ElementType::PEDAL)

    friend struct PropertyDispatch;

    Sid get_property_style_impl(Pid) const;

public:
    static const loia::String pedal_symbol;
    static const loia::String star_symbol;

    Pedal(DummyParentOr<EngravingItem> parent);

    PointF line_pos_impl(Grip, System **) const;
    PropertyValue property_default_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);

    Pedal *find_next_in_staff() const;
    bool connect45_hook_to_next() const;

    friend struct PedalLine;
};

inline Pedal *to_pedal(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_pedal());
    return static_cast<Pedal *>(e);
}

inline const Pedal *to_pedal(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_pedal());
    return static_cast<const Pedal *>(e);
}
} // namespace mu::engraving
