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

#include "engravingitem.h"
#include "measure.h"

namespace mu::engraving {
struct StaffType;

//---------------------------------------------------------
//   @@ StaffTypeChange
//---------------------------------------------------------

struct StaffTypeChange final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::STAFFTYPE_CHANGE)

public:
    ~StaffTypeChange();

    inline void clear_dom_links_for_rollback() noexcept {
        if (!owns_staff_type_) {
            staff_type_ = nullptr;
        }
        EngravingItem::clear_dom_links_for_rollback();
    }

    inline bool owns_staff_type() const noexcept { return owns_staff_type_; }

    inline const StaffType *staff_type() const { return staff_type_; }

    void set_staff_type(StaffType *st, bool owned);

    inline double lw() const { return lw_; }

    inline Measure *measure() const { return to_measure(ownership_parent()); }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

private:

    friend struct CheckpointAccess;
    friend struct CloneDispatch;
    friend struct MutationDispatch;
    friend struct Factory;
    StaffTypeChange(DummyParentOr<MeasureBase> parent);
    StaffTypeChange(const StaffTypeChange &);

    void spatium_changed_impl(double old_value, double new_value);

    StaffType *staff_type_ = nullptr;
    bool owns_staff_type_ = false;
    double lw_ = 0.0;
};

inline StaffTypeChange *to_staff_type_change(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_staff_type_change());
    return static_cast<StaffTypeChange *>(e);
}

inline const StaffTypeChange *to_staff_type_change(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_staff_type_change());
    return static_cast<const StaffTypeChange *>(e);
}
} // namespace mu::engraving
