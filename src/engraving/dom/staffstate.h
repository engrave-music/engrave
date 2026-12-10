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

#include "draw/types/painterpath.h"
#include "engravingitem.h"
#include "instrument.h"

namespace mu::engraving {
enum class StaffStateType : char { INSTRUMENT, TYPE, VISIBLE, INVISIBLE };

//---------------------------------------------------------
//   @@ StaffState
//---------------------------------------------------------

struct StaffState final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::STAFF_STATE)

public:

    ~StaffState();

    void set_staff_state_type(const loia::String &);

    inline void set_staff_state_type(StaffStateType st) { staff_state_type_ = st; }

    inline StaffStateType staff_state_type() const { return staff_state_type_; }

    loia::String staff_state_type_name() const;

    inline Instrument *instrument() const { return instrument_; }

    inline void set_instrument(const Instrument *i) { *instrument_ = *i; }

    inline void set_instrument(const Instrument &&i) { *instrument_ = i; }

    inline Segment *segment() { return (Segment *) ownership_parent(); }

    struct LayoutData : public EngravingItem::LayoutData {
        double lw = 0.0;
        muse::draw::PainterPath path;
    };
    DECLARE_LAYOUTDATA_METHODS(StaffState)

private:

    friend struct CheckpointAccess;
    friend struct CloneDispatch;
    friend struct Factory;
    StaffState(DummyParentOr<EngravingItem> parent);
    StaffState(const StaffState &);

    StaffStateType staff_state_type_ = StaffStateType::INVISIBLE;

    Instrument *instrument_ = nullptr;
};

inline StaffState *to_staff_state(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_staff_state());
    return static_cast<StaffState *>(e);
}

inline const StaffState *to_staff_state(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_staff_state());
    return static_cast<const StaffState *>(e);
}
} // namespace mu::engraving
