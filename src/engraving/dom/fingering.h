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

#ifndef MU_ENGRAVING_FINGERING_H
#define MU_ENGRAVING_FINGERING_H

#include <loia/optional.h>

#include "../types/types.h"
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

    Fingering *clone() const override { return new Fingering(*this); }

    Note *note() const { return to_note(ownership_parent()); }

    ElementType layout_type() const;
    PlacementV calculate_placement() const;

    struct LayoutData : TextBase::LayoutData {
        loia::Optional<PlacementV> placed;
    };
    DECLARE_LAYOUTDATA_METHODS(Fingering)

    PlacementV placement() const override {
        const auto *ld = ldata();
        return is_styled(Pid::PLACEMENT) && is_layout_data_current() && ld->placed ? *ld->placed : EngravingItem::placement();
    }

    PropertyValue property_default(Pid id) const override;

    bool is_on_cross_beam_side() const;

    bool position_relative_to_notehead_rest() const override { return false; }
};
} // namespace mu::engraving
#endif
