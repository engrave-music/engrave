module;
#include <loia/macros/assert.h>

module engrave.score.dom:impl_stafftypelist;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :infra_style;
import :infra_rhythm;
import :infra_harmony;
import :infra_staff;
import :object;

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

namespace engrave::score {
//---------------------------------------------------------
//   staffType
//---------------------------------------------------------

const StaffType &StaffTypeList::staff_type(const Fraction &tick) const {
    if (tick.negative()) {
        static const StaffType st;
        return st;
    }

    if (staff_type_changes_.empty()) {
        return first_staff_type_.value;
    }

    auto i = staff_type_changes_.upper_bound(tick.ticks());
    if (i == staff_type_changes_.begin()) {
        return first_staff_type_.value;
    }

    return (--i)->second.value;
}

//---------------------------------------------------------
//   staffType
//---------------------------------------------------------

StaffType &StaffTypeList::staff_type(const Fraction &tick) {
    LOIA_DEBUG_ASSERT(!tick.negative());

    if (staff_type_changes_.empty()) {
        return first_staff_type_.value;
    }

    auto i = staff_type_changes_.upper_bound(tick.ticks());
    if (i == staff_type_changes_.begin()) {
        return first_staff_type_.value;
    }
    return (--i)->second.value;
}

//---------------------------------------------------------
//   setStaffType
//---------------------------------------------------------

StaffType *StaffTypeList::set_staff_type(const Fraction &tick, const StaffType &st) {
    LOIA_DEBUG_ASSERT(!tick.negative());

    if (tick.is_zero()) {
        first_staff_type_.value = st;
        return &first_staff_type_.value;
    }
    auto i = staff_type_changes_.find(tick.ticks());
    if (i == staff_type_changes_.end()) {
        const auto serial = issue_entry_serial();
        i = staff_type_changes_.emplace(tick.ticks(), StaffTypeEntry{serial, st}).first;
        ticks_.emplace(serial, tick.ticks());
    } else {
        i->second.value = st;
    }
    return &i->second.value;
}

loia::u64 StaffTypeList::entry_at(int tick) const {
    if (!tick) return first_staff_type_.serial;
    const auto i = staff_type_changes_.find(tick);
    return i == staff_type_changes_.end() ? 0 : i->second.serial;
}

StaffType *StaffTypeList::resolve_entry(loia::u64 serial) {
    if (serial == first_staff_type_.serial) return &first_staff_type_.value;
    const auto i = ticks_.find(serial);
    if (i == ticks_.end()) return nullptr;
    auto entry = staff_type_changes_.find(i->second);
    return entry != staff_type_changes_.end() && entry->second.serial == serial ? &entry->second.value : nullptr;
}

bool StaffTypeList::remove_staff_type(const Fraction &tick) {
    if (tick.is_zero()) {
        first_staff_type_ = StaffTypeEntry{issue_entry_serial(), {}};
        return true;
    }
    auto i = staff_type_changes_.find(tick.ticks());
    if (i == staff_type_changes_.end()) return false;
    ticks_.erase(i->second.serial);
    staff_type_changes_.erase(i);
    return true;
}

bool StaffTypeList::is_staff_type_start_from(const Fraction &tick) const {
    return staff_type_changes_.find(tick.ticks()) != staff_type_changes_.end();
}

void StaffTypeList::move_staff_type(const Fraction &from, const Fraction &to) {
    if (from == to) return;
    const auto serial = entry_at(from.ticks());
    if (!serial) return;
    StaffTypeEntry moved{serial, staff_type(from)};
    remove_staff_type(from);
    if (to.is_zero()) {
        first_staff_type_ = loia::move(moved);
    } else {
        remove_staff_type(to);
        staff_type_changes_.emplace(to.ticks(), loia::move(moved));
        ticks_.emplace(serial, to.ticks());
    }
}

//---------------------------------------------------------
//   staffTypeRange
//---------------------------------------------------------

loia::Pair<int, int> StaffTypeList::staff_type_range(const Fraction &tick) const {
    if (tick.negative()) {
        return {-1, -1};
    }

    auto i = staff_type_changes_.upper_bound(tick.ticks());
    const int end = (i == staff_type_changes_.end()) ? -1 : i->first;
    const int start = (i == staff_type_changes_.begin()) ? 0 : (--i)->first;

    return {start, end};
}
} // namespace engrave::score
