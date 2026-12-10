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

#include "durationelement.h"

#include "chordrest.h"
#include "editing/mutationsession.h"
#include "measure.h"
#include "measurerepeat.h"
#include "property.h"
#include "score.h"
#include "staff.h"
#include "tuplet.h"

using namespace mu;
using namespace mu::engraving;

namespace mu::engraving {

Measure *DurationElement::measure() const {
    if (is_chord()) {
        EngravingObject *e = ownership_parent();
        for (; e && !e->is_measure(); e = e->ownership_parent()) {}
        return to_measure(e);
    }
    if (is_rest_family()) {
        return ownership_parent() ? to_measure(ownership_parent()->ownership_parent()) : nullptr;
    }
    return to_measure(ownership_parent());
}

//---------------------------------------------------------
//   DurationElement
//---------------------------------------------------------

DurationElement::DurationElement(const ElementType &type, EngravingObject *parent, ElementFlags f) : EngravingItem(type, parent, f) {}

//---------------------------------------------------------
//   DurationElement
//---------------------------------------------------------

DurationElement::DurationElement(const DurationElement &e, bool link) : DurationElement(e.type(), e, link) {}

DurationElement::DurationElement(ElementType type, const DurationElement &e, bool link) : EngravingItem(type, e, link) {
    duration_ = e.duration_;
    if (is_checkpoint_copy_active()) {
        tuplet_ = e.tuplet_;
    }
}

//---------------------------------------------------------
//   ~DurationElement
//---------------------------------------------------------

DurationElement::~DurationElement() {
    if (tuplet_) {
        set_tuplet(nullptr);
    }
}

Beam *DurationElement::beam() const { return is_chord_rest() ? to_chord_rest(this)->beam() : nullptr; }

Fraction DurationElement::measure_repeat_ticks() const { return to_measure_repeat(this)->ticks_impl(); }

//---------------------------------------------------------
//   topTuplet
//---------------------------------------------------------

Tuplet *DurationElement::top_tuplet() const {
    Tuplet *t = tuplet();
    if (t) {
        while (t->tuplet()) {
            t = t->tuplet();
        }
    }
    return t;
}

//---------------------------------------------------------
//   globalTicks
//---------------------------------------------------------

Fraction DurationElement::global_ticks() const {
    Fraction f(duration_);
    for (Tuplet *t = tuplet(); t; t = t->tuplet()) {
        f /= t->ratio();
    }
    return f;
}

float DurationElement::time_stretch_factor() const {
    int nominal_duration = duration_.ticks();
    int actual_duration = actual_ticks().ticks();

    return actual_duration / static_cast<float>(nominal_duration);
}

//---------------------------------------------------------
//   actualTicks
//---------------------------------------------------------

Fraction DurationElement::actual_ticks_at(const Fraction &tick) const {
    // Use when tick() is unreliable, for example when pasting
    return global_ticks() / (is_layout_copy() ? staff()->rendered_time_stretch(tick) : staff()->time_stretch(tick));
}

Fraction DurationElement::actual_ticks() const { return actual_ticks_at(tick()); }

//---------------------------------------------------------
//   readAddTuplet
//---------------------------------------------------------

void DurationElement::read_add_tuplet(Tuplet *t) {
    set_tuplet(t);
    if (!score()->mutation_session()->is_active()) { // HACK, also added in Undo::AddElement()
        t->add(this);
    }
}

Tuplet *DurationElement::tuplet() const { return resolve(tuplet_); }

void DurationElement::set_tuplet(Tuplet *t) {
    if (Tuplet *old = resolve(tuplet_)) {
        old->remove_duration_element(this);
    }

    tuplet_ = EngravingObject::dom_handle(t);

    if (t) {
        t->add_duration_element(this);
    }
}

//---------------------------------------------------------
//   getProperty
//---------------------------------------------------------

PropertyValue DurationElement::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::DURATION: return PropertyValue::from_value(duration_);
        default: return EngravingItem::get_property_impl(property_id);
    }
}

//---------------------------------------------------------
//   setProperty
//---------------------------------------------------------

bool DurationElement::set_property_impl(Pid property_id, const PropertyValue &v) {
    switch (property_id) {
        case Pid::DURATION: {
            Fraction f(v.value<Fraction>());
            set_ticks(f);
            trigger_layout();
        } break;
        default: return EngravingItem::set_property_impl(property_id, v);
    }
    return true;
}
} // namespace mu::engraving
