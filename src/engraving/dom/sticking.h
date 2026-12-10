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

#include "textbase.h"

namespace mu::engraving {
//-----------------------------------------------------------------------------
//   @@ Sticking
///    Drum sticking
//-----------------------------------------------------------------------------

struct Sticking final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::STICKING)

    friend struct PropertyDispatch;
    PropertyValue property_default_impl(Pid id) const;

public:
    Sticking(DummyParentOr<Segment> parent);

    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    inline Measure *measure() const { return (Measure *) ownership_parent()->ownership_parent(); }
};

inline Sticking *to_sticking(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_sticking());
    return static_cast<Sticking *>(e);
}

inline const Sticking *to_sticking(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_sticking());
    return static_cast<const Sticking *>(e);
}
} // namespace mu::engraving
