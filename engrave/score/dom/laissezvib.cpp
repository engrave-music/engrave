module;
#include "engrave/base/macros/global.h"

module engrave.score.dom:impl_laissezvib;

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
import :slurs;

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
static const ElementStyle laissez_vib_style = ElementStyle::of(StyledProperty{Sid::MIN_LAISSEZ_VIB_LENGTH, Pid::MIN_LENGTH});

LaissezVib::LaissezVib(DummyParentOr<Note> parent) : Tie(ElementType::LAISSEZ_VIB, parent) {
    init_element_style(&::engrave::score::laissez_vib_style);
}

LaissezVib::LaissezVib(const LaissezVib &lv) : Tie(ElementType::LAISSEZ_VIB, lv), min_length_(lv.min_length_) {}

PropertyValue LaissezVib::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::MIN_LENGTH: return min_length();
        default: return Tie::get_property_impl(property_id);
    }
}

PropertyValue LaissezVib::property_default_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::MIN_LENGTH: return 2.0_sp;
        default: return Tie::property_default_impl(property_id);
    }
}

bool LaissezVib::set_property_impl(Pid property_id, const PropertyValue &v) {
    before_write();
    switch (property_id) {
        case Pid::MIN_LENGTH: set_min_length(v.value<Spatium>()); break;
        default: return Tie::set_property_impl(property_id, v);
    }
    trigger_layout();
    return true;
}

SymId LaissezVib::sym_id() const { return up() ? SymId::ARTIC_LAISSEZ_VIBRER_ABOVE : SymId::ARTIC_LAISSEZ_VIBRER_BELOW; }

void LaissezVib::set_end_note_impl(Note *note) {
    before_write();
    set_end_element(note);
}

void LaissezVib::set_end_element_impl([[maybe_unused]] EngravingItem *e) {
    before_write();
    ASSERT_X("Laissez vibrer ties do not have an end note");
}
} // namespace engrave::score
