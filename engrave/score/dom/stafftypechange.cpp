module engrave.score.dom:impl_stafftypechange;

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

using namespace engrave::score;

//---------------------------------------------------------
//   StaffTypeChange
//---------------------------------------------------------

StaffTypeChange::StaffTypeChange(DummyParentOr<MeasureBase> parent) : EngravingItem(ElementType::STAFFTYPE_CHANGE, parent) {
    lw_ = spatium() * 0.3;
}

StaffTypeChange::StaffTypeChange(const StaffTypeChange &other) : EngravingItem(other), lw_(other.lw_) {
    if (is_checkpoint_copy_active()) {
        detached_ = other.detached_;
        attached_ = other.attached_;
    } else if (auto *type = other.staff_type()) {
        detached_ = *type;
    }
}

void StaffTypeChange::attach_staff_type(Staff &staff, const Fraction &tick) {
    before_write();
    const auto entry = staff.staff_type_entry(tick);
    if (!entry) loia::panic("missing staff type entry");
    detached_.reset();
    attached_ = StaffTypeRef{staff.dom_handle<Staff>(), entry};
}

StaffType *StaffTypeChange::staff_type() {
    if (detached_) return &*detached_;
    auto *owner = attached_ ? resolve(attached_->staff) : nullptr;
    return owner ? owner->resolve_staff_type(attached_->entry) : nullptr;
}

const StaffType *StaffTypeChange::staff_type() const {
    if (detached_) return &*detached_;
    auto *owner = attached_ ? resolve(attached_->staff) : nullptr;
    return owner ? owner->resolve_staff_type(attached_->entry) : nullptr;
}

//---------------------------------------------------------
//   spatiumChanged
//---------------------------------------------------------

void StaffTypeChange::spatium_changed_impl(double, double) {
    before_write();
    lw_ = spatium() * 0.3;
}

//---------------------------------------------------------
//   getProperty
//---------------------------------------------------------

PropertyValue StaffTypeChange::get_property_impl(Pid property_id) const {
    const auto *type = staff_type();
    if (!type) return EngravingItem::get_property_impl(property_id);
    switch (property_id) {
        case Pid::STEP_OFFSET: return type->step_offset();
        case Pid::STAFF_LINES: return type->lines();
        case Pid::LINE_DISTANCE: return type->line_distance();
        case Pid::STAFF_SHOW_BARLINES: return type->show_barlines();
        case Pid::STAFF_SHOW_LEDGERLINES: return type->show_ledger_lines();
        case Pid::STAFF_STEMLESS: return type->stemless();
        case Pid::HEAD_SCHEME: return type->note_head_scheme();
        case Pid::STAFF_INSTRUMENT_LABEL_VISIBILITY: return type->instrument_label_visibility();
        case Pid::STAFF_GEN_CLEF: return type->gen_clef();
        case Pid::STAFF_GEN_TIMESIG: return type->gen_timesig();
        case Pid::STAFF_GEN_KEYSIG: return type->gen_keysig();
        case Pid::MAG: return type->user_mag();
        case Pid::SMALL: return type->is_small();
        case Pid::STAFF_INVISIBLE: return type->invisible();
        case Pid::STAFF_COLOR: return PropertyValue::from_value(type->color());
        case Pid::STAFF_YOFFSET: return type->yoffset();
        case Pid::STAFF_LONG_NAME: return type->long_name();
        case Pid::STAFF_SHORT_NAME: return type->short_name();
        default: return EngravingItem::get_property_impl(property_id);
    }
}

//---------------------------------------------------------
//   setProperty
//---------------------------------------------------------

bool StaffTypeChange::set_property_impl(Pid property_id, const PropertyValue &v) {
    before_write();
    auto *type = staff_type();
    if (!type) return false;
    if (attached_)
        record_timeline_write(*resolve(attached_->staff));
    else
        record_timeline_write(*this);
    switch (property_id) {
        case Pid::STEP_OFFSET: type->set_step_offset(v.to_int()); break;
        case Pid::STAFF_LINES: type->set_lines(v.to_int()); break;
        case Pid::LINE_DISTANCE: type->set_line_distance(v.value<Spatium>()); break;
        case Pid::STAFF_SHOW_BARLINES: type->set_show_barlines(v.to_bool()); break;
        case Pid::STAFF_SHOW_LEDGERLINES: type->set_show_ledger_lines(v.to_bool()); break;
        case Pid::STAFF_STEMLESS: type->set_stemless(v.to_bool()); break;
        case Pid::HEAD_SCHEME: type->set_note_head_scheme(v.value<NoteHeadScheme>()); break;
        case Pid::STAFF_INSTRUMENT_LABEL_VISIBILITY: type->set_instrument_label_visibility(v.value<InstrumentLabelVisibility>()); break;
        case Pid::STAFF_GEN_CLEF: type->set_gen_clef(v.to_bool()); break;
        case Pid::STAFF_GEN_TIMESIG: type->set_gen_timesig(v.to_bool()); break;
        case Pid::STAFF_GEN_KEYSIG: type->set_gen_keysig(v.to_bool()); break;
        case Pid::MAG: {
            double spatium_value = spatium();
            type->set_user_mag(v.to_double());
            Staff *staff_value = staff();
            if (staff_value) {
                staff_value->set_local_spatium(spatium_value, spatium(), tick());
            }
        } break;
        case Pid::SMALL: {
            double spatium_value = spatium();
            type->set_small(v.to_bool());
            Staff *staff_value = staff();
            if (staff_value) {
                staff_value->set_local_spatium(spatium_value, spatium(), tick());
            }
        } break;
        case Pid::STAFF_INVISIBLE: type->set_invisible(v.to_bool()); break;
        case Pid::STAFF_COLOR: type->set_color(v.value<Color>()); break;
        case Pid::STAFF_YOFFSET: type->set_yoffset(v.value<Spatium>()); break;
        case Pid::STAFF_LONG_NAME: type->set_long_name(v.value<loia::String>()); break;
        case Pid::STAFF_SHORT_NAME: type->set_short_name(v.value<loia::String>()); break;
        default:
            if (!EngravingItem::set_property_impl(property_id, v)) {
                return false;
            }
            break;
    }

    if (attached_ && ownership_parent()) resolve(attached_->staff)->staff_type_list_changed(measure()->tick());
    return true;
}

//---------------------------------------------------------
//   propertyDefault
//---------------------------------------------------------

PropertyValue StaffTypeChange::property_default_impl(Pid id) const {
    switch (id) {
        case Pid::STEP_OFFSET: return 0;
        case Pid::STAFF_LINES: return 5;
        case Pid::LINE_DISTANCE: return 1.0_sp;
        case Pid::STAFF_SHOW_BARLINES: return true;
        case Pid::STAFF_SHOW_LEDGERLINES: return true;
        case Pid::STAFF_STEMLESS: return false;
        case Pid::HEAD_SCHEME: return NoteHeadScheme::HEAD_NORMAL;
        case Pid::STAFF_INSTRUMENT_LABEL_VISIBILITY: return InstrumentLabelVisibility::AUTO;
        case Pid::STAFF_GEN_CLEF: return true;
        case Pid::STAFF_GEN_TIMESIG: return true;
        case Pid::STAFF_GEN_KEYSIG: return true;
        case Pid::MAG: return 1.0;
        case Pid::SMALL: return false;
        case Pid::STAFF_INVISIBLE: return false;
        case Pid::STAFF_COLOR: return PropertyValue::from_value(configuration()->default_color());
        case Pid::STAFF_YOFFSET: return 0.0_sp;
        case Pid::STAFF_LONG_NAME: return loia::String();
        case Pid::STAFF_SHORT_NAME: return loia::String();
        default: return EngravingItem::property_default_impl(id);
    }
}
