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

#include <loia/optional.h>

#include "../types/types.h"
#include "note.h"
#include "textbase.h"

namespace mu::engraving {
struct Note;

//---------------------------------------------------------
//   @@ Fingering
//---------------------------------------------------------

struct Fingering final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::FINGERING)

public:
    Fingering(DummyParentOr<Note> parent, TextStyleType tid, ElementFlags ef = ElementFlag::ON_STAFF);
    Fingering(DummyParentOr<Note> parent, ElementFlags ef = ElementFlag::ON_STAFF);

    inline Note *note() const { return to_note(ownership_parent()); }

    ElementType layout_type() const;
    PlacementV calculate_placement() const;

    struct LayoutData : TextBase::LayoutData {
        loia::Optional<PlacementV> placed;
    };
    DECLARE_LAYOUTDATA_METHODS(Fingering)

    inline PlacementV placement_impl() const {
        const auto *ld = ldata();
        return is_styled(Pid::PLACEMENT) && is_layout_data_current() && ld->placed ? *ld->placed : EngravingItem::placement_impl();
    }

    PropertyValue property_default_impl(Pid id) const;

    bool is_on_cross_beam_side() const;
};

inline Fingering *to_fingering(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_fingering());
    return static_cast<Fingering *>(e);
}

inline const Fingering *to_fingering(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_fingering());
    return static_cast<const Fingering *>(e);
}
} // namespace mu::engraving
