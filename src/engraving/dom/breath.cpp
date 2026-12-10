module engrave.engraving.dom:impl_breath;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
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
import :slurs;
import :notation;
import :staff;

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

using namespace mu;
using namespace mu::engraving;

namespace mu::engraving {
const loia::Vec<BreathType> Breath::breath_list =
    loia::Vec<BreathType>::of(BreathType{SymId::BREATH_MARK_COMMA, false, 0.0}, BreathType{SymId::BREATH_MARK_TICK, false, 0.0},
                              BreathType{SymId::BREATH_MARK_SALZEDO, false, 0.0}, BreathType{SymId::BREATH_MARK_UPBOW, false, 0.0},
                              BreathType{SymId::CAESURA_CURVED, true, 2.0}, BreathType{SymId::CAESURA, true, 2.0},
                              BreathType{SymId::CAESURA_SHORT, true, 2.0}, BreathType{SymId::CAESURA_THICK, true, 2.0},
                              BreathType{SymId::CHANT_CAESURA, true, 2.0}, BreathType{SymId::CAESURA_SINGLE_STROKE, true, 2.0});

Breath::Breath(DummyParentOr<Segment> parent) : EngravingItem(ElementType::BREATH, parent, ElementFlag::ON_STAFF) {
    sym_id_ = SymId::BREATH_MARK_COMMA;
    pause_ = 0.0;
}

bool Breath::is_caesura() const {
    for (const BreathType &bt : ::mu::engraving::Breath::breath_list) {
        if (bt.id == sym_id_) {
            return bt.is_caesura;
        }
    }
    return false;
}

double Breath::mag_impl() const { return staff() ? staff()->staff_mag(tick()) : 1.0; }

PropertyValue Breath::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::SYMBOL: return PropertyValue::from_value(sym_id_);
        case Pid::PAUSE: return pause_;
        default: return EngravingItem::get_property_impl(property_id);
    }
}

bool Breath::set_property_impl(Pid property_id, const PropertyValue &v) {
    switch (property_id) {
        case Pid::SYMBOL: set_sym_id(v.value<SymId>()); break;
        case Pid::PAUSE: set_pause(v.to_double()); break;
        default:
            if (!EngravingItem::set_property_impl(property_id, v)) {
                return false;
            }
            break;
    }
    trigger_layout();
    set_generated(false);
    return true;
}

PropertyValue Breath::property_default_impl(Pid id) const {
    switch (id) {
        case Pid::PAUSE: return 0.0;
        case Pid::PLACEMENT: return track() & 1 ? PlacementV::BELOW : PlacementV::ABOVE;
        default: return EngravingItem::property_default_impl(id);
    }
}
} // namespace mu::engraving
