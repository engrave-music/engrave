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

#include "draw/types/painterpath.h"
#include "engravingitem.h"
#include "measure.h"

namespace mu::engraving {
struct Factory;

//---------------------------------------------------------
//   SpacerType
//---------------------------------------------------------

enum class SpacerType : char { UP, DOWN, FIXED };

//-------------------------------------------------------------------
//   @@ Spacer
///    Vertical spacer element to adjust the distance of staves.
//-------------------------------------------------------------------

struct Spacer final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::SPACER)

public:

    inline Measure *measure() const { return to_measure(ownership_parent()); }

    inline SpacerType spacer_type() const { return spacer_type_; }

    inline void set_spacer_type(SpacerType t) { spacer_type_ = t; }

    void set_gap(Spatium sp);

    inline Spatium gap() const { return gap_; }

    inline double absolute_gap() const { return absolute_from_spatium(gap_); }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;
    void trigger_layout_impl() const;

    struct LayoutData : public EngravingItem::LayoutData {
        PainterPath path;
    };
    DECLARE_LAYOUTDATA_METHODS(Spacer)

private:

    friend struct CheckpointAccess;
    friend struct CloneDispatch;
    friend struct Factory;
    Spacer(DummyParentOr<Measure> parent);
    Spacer(const Spacer &);

    SpacerType spacer_type_ = SpacerType::UP;
    Spatium gap_;
};

inline Spacer *to_spacer(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_spacer());
    return static_cast<Spacer *>(e);
}

inline const Spacer *to_spacer(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_spacer());
    return static_cast<const Spacer *>(e);
}
} // namespace mu::engraving
