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

#include "laissezvib.h"

#include "chord.h"
#include "engraving/style/styletypes.h"
#include "measure.h"
#include "note.h"
#include "score.h"
#include "staff.h"

namespace mu::engraving {
static const ElementStyle laissez_vib_style = ElementStyle::of(StyledProperty{Sid::MIN_LAISSEZ_VIB_LENGTH, Pid::MIN_LENGTH});

LaissezVib::LaissezVib(DummyParentOr<Note> parent) : Tie(ElementType::LAISSEZ_VIB, parent) {
    init_element_style(&::mu::engraving::laissez_vib_style);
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
    switch (property_id) {
        case Pid::MIN_LENGTH: set_min_length(v.value<Spatium>()); break;
        default: return Tie::set_property_impl(property_id, v);
    }
    trigger_layout();
    return true;
}

SymId LaissezVib::sym_id() const { return up() ? SymId::ARTIC_LAISSEZ_VIBRER_ABOVE : SymId::ARTIC_LAISSEZ_VIBRER_BELOW; }

SlurTieSegment *LaissezVib::new_slur_tie_segment_impl() {
    LaissezVibSegment *seg = new LaissezVibSegment(this);
    seg->set_track(track());
    return seg;
}

void LaissezVib::set_end_note_impl(Note *note) { set_end_element(note); }

void LaissezVib::set_end_element_impl([[maybe_unused]] EngravingItem *e) { ASSERT_X("Laissez vibrer ties do not have an end note"); }

LaissezVibSegment::LaissezVibSegment(LaissezVib *sp) : TieSegment(ElementType::LAISSEZ_VIB_SEGMENT, sp) {}

LaissezVibSegment::LaissezVibSegment(const LaissezVibSegment &s) : TieSegment(ElementType::LAISSEZ_VIB_SEGMENT, s) {}
} // namespace mu::engraving
