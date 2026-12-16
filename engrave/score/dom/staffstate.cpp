module engrave.score.dom:impl_staffstate;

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
import :item_bases;
import :measure;
import :chord_note;
import :staff;
import :parts;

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

using namespace engrave::base::draw;

namespace engrave::score {
//---------------------------------------------------------
//   StaffState
//---------------------------------------------------------

StaffState::StaffState(DummyParentOr<EngravingItem> parent)
    : EngravingItem(ElementType::STAFF_STATE, parent), instrument_(loia::make_box<Instrument>()) {
    instrument()->assign_owner(*this, InstrumentOwnerKind::STAFF_STATE);
    staff_state_type_ = StaffStateType::INSTRUMENT;
}

StaffState::StaffState(const StaffState &ss)
    : EngravingItem(ss), staff_state_type_(ss.staff_state_type_), instrument_(loia::make_box<Instrument>(*ss.instrument())) {
    instrument()->assign_owner(*this, InstrumentOwnerKind::STAFF_STATE);
}

StaffState::~StaffState() = default;

//---------------------------------------------------------
//   setStaffStateType
//---------------------------------------------------------

void StaffState::set_staff_state_type(const loia::String &s) {
    before_write();
    if (s == "instrument") {
        set_staff_state_type(StaffStateType::INSTRUMENT);
    } else if (s == "type") {
        set_staff_state_type(StaffStateType::TYPE);
    } else if (s == "visible") {
        set_staff_state_type(StaffStateType::VISIBLE);
    } else if (s == "invisible") {
        set_staff_state_type(StaffStateType::INVISIBLE);
    }
}

//---------------------------------------------------------
//   staffStateTypeName
//---------------------------------------------------------

loia::String StaffState::staff_state_type_name() const {
    switch (staff_state_type()) {
        case StaffStateType::INSTRUMENT: return "instrument";
        case StaffStateType::TYPE: return "type";
        case StaffStateType::VISIBLE: return "visible";
        case StaffStateType::INVISIBLE: return "invisible";
        default: return "??";
    }
}

//---------------------------------------------------------
//   drop
//---------------------------------------------------------

} // namespace engrave::score
