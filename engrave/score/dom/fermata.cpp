module engrave.engraving.dom:impl_fermata;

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
import :text;
import :staff;
import :page_layout;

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

Segment *Fermata::segment() const { return to_segment(ownership_parent()); }

//---------------------------------------------------------
//   fermataStyle
//---------------------------------------------------------

static const ElementStyle fermata_style = ElementStyle::of(StyledProperty{Sid::FERMATA_MIN_DISTANCE, Pid::MIN_DISTANCE});

//---------------------------------------------------------
//   Fermata
//---------------------------------------------------------

Fermata::Fermata(EngravingObject *parent) : EngravingItem(ElementType::FERMATA, parent, ElementFlag::ON_STAFF) {
    set_placement(PlacementV::ABOVE);
    sym_id_ = SymId::NO_SYM;
    set_play(true);
    init_element_style(&::mu::engraving::fermata_style);
}

//---------------------------------------------------------
//   measure
//---------------------------------------------------------

Measure *Fermata::measure() const {
    Segment *s = segment();
    return to_measure(s ? s->ownership_parent() : 0);
}

//---------------------------------------------------------
//   system
//---------------------------------------------------------

System *Fermata::system() const {
    Measure *m = measure();
    return m ? m->system() : nullptr;
}

//---------------------------------------------------------
//   page
//---------------------------------------------------------

Page *Fermata::page() const {
    System *s = system();
    return s ? s->page() : nullptr;
}

//---------------------------------------------------------
//   getProperty
//---------------------------------------------------------

PropertyValue Fermata::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::SYMBOL: return PropertyValue::from_value(sym_id_);
        case Pid::TIME_STRETCH: return time_stretch();
        case Pid::PLAY: return play();
        default: return EngravingItem::get_property_impl(property_id);
    }
}

//---------------------------------------------------------
//   setProperty
//---------------------------------------------------------

bool Fermata::set_property_impl(Pid property_id, const PropertyValue &v) {
    switch (property_id) {
        case Pid::SYMBOL: set_sym_id_and_time_stretch(v.value<SymId>()); break;
        case Pid::PLACEMENT: {
            PlacementV p = v.value<PlacementV>();
            if (p != placement()) {
                loia::StrView s = SymNames::name_for_sym_id(sym_id_);
                bool up = place_above();
                if (s.ends_with(up ? "Above" : "Below")) {
                    loia::String s2 = loia::String(s.substr(0, s.size() - 5)) + (up ? "Below" : "Above");
                    sym_id_ = SymNames::sym_id_by_name(s2);
                }
                set_placement(p);
            }
        } break;
        case Pid::PLAY: set_play(v.to_bool()); break;
        case Pid::TIME_STRETCH: set_time_stretch(v.to_double()); break;
        default: return EngravingItem::set_property_impl(property_id, v);
    }
    trigger_layout();
    return true;
}

//---------------------------------------------------------
//   propertyDefault
//---------------------------------------------------------

PropertyValue Fermata::property_default_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::PLACEMENT: return track() & 1 ? PlacementV::BELOW : PlacementV::ABOVE;
        case Pid::TIME_STRETCH:
            switch (fermata_type()) {
                case FermataType::VERY_SHORT: return 1.25;
                case FermataType::SHORT:
                case FermataType::SHORT_HENZE: return 1.5;
                case FermataType::NORMAL:
                case FermataType::UNDEFINED: return 2.0;
                case FermataType::LONG:
                case FermataType::LONG_HENZE: return 3.0;
                case FermataType::VERY_LONG: return 4.0;
            }
            break;
        case Pid::PLAY: return true;
        default: break;
    }
    return EngravingItem::property_default_impl(property_id);
}

//---------------------------------------------------------
//   resetProperty
//---------------------------------------------------------

void Fermata::reset_property_impl(Pid id) {
    switch (id) {
        case Pid::TIME_STRETCH: set_property(id, property_default(id)); return;

        default: break;
    }
    EngravingItem::reset_property_impl(id);
}

//---------------------------------------------------------
//   mag
//---------------------------------------------------------

double Fermata::mag_impl() const {
    double m = staff() ? staff()->staff_mag(tick()) * style().style_d(Sid::ARTICULATION_MAG) : 1.0;
    if (segment() && segment()->is_chord_rest_type() && segment()->element(track())) {
        m *= to_chord_rest(segment()->element(track()))->intrinsic_mag();
    }
    return m;
}

void Fermata::set_sym_id_and_time_stretch(SymId id) {
    sym_id_ = id;
    time_stretch_ = time_stretch_ == -1 ? property_default(Pid::TIME_STRETCH).value<double>() : -1;
}

FermataType Fermata::fermata_type() const {
    static constexpr loia::Pair<SymId, FermataType> fermata_type_vals[] = {
        {SymId::FERMATA_ABOVE, FermataType::NORMAL},
        {SymId::FERMATA_BELOW, FermataType::NORMAL},
        {SymId::FERMATA_LONG_ABOVE, FermataType::LONG},
        {SymId::FERMATA_LONG_BELOW, FermataType::LONG},
        {SymId::FERMATA_LONG_HENZE_ABOVE, FermataType::LONG_HENZE},
        {SymId::FERMATA_LONG_HENZE_BELOW, FermataType::LONG_HENZE},
        {SymId::FERMATA_VERY_LONG_ABOVE, FermataType::VERY_LONG},
        {SymId::FERMATA_VERY_LONG_BELOW, FermataType::VERY_LONG},
        {SymId::FERMATA_SHORT_HENZE_ABOVE, FermataType::SHORT_HENZE},
        {SymId::FERMATA_SHORT_HENZE_BELOW, FermataType::SHORT_HENZE},
        {SymId::FERMATA_VERY_SHORT_ABOVE, FermataType::VERY_SHORT},
        {SymId::FERMATA_VERY_SHORT_BELOW, FermataType::VERY_SHORT},
        {SymId::FERMATA_SHORT_ABOVE, FermataType::SHORT},
        {SymId::FERMATA_SHORT_BELOW, FermataType::SHORT},
    };
    static const loia::HashMap<SymId, FermataType> fermata_types = loia::HashMap<SymId, FermataType>::from_span(fermata_type_vals);

    auto search = fermata_types.find(sym_id());

    if (search != fermata_types.cend()) {
        return search->second;
    }

    return FermataType::UNDEFINED;
}
} // namespace mu::engraving
