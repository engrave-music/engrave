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

#include "chordtextlinebase.h"

namespace mu::engraving {
struct WhammyBar final : ChordTextLineBase {
private:
    DECLARE_CLASSOF(ElementType::WHAMMY_BAR)

public:
    WhammyBar(DummyParentOr<EngravingItem> parent);

    PropertyValue property_default_impl(Pid property_id) const;
    Sid get_property_style_impl(Pid) const;
};

inline WhammyBar *to_whammy_bar(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_whammy_bar());
    return static_cast<WhammyBar *>(e);
}

inline const WhammyBar *to_whammy_bar(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_whammy_bar());
    return static_cast<const WhammyBar *>(e);
}
} // namespace mu::engraving
