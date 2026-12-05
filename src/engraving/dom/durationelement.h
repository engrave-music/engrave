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

#ifndef MU_ENGRAVING_DURATION_H
#define MU_ENGRAVING_DURATION_H

#include "durationtype.h"
#include "engravingitem.h"

namespace mu::engraving {
struct Beam;
struct Tuplet;

//---------------------------------------------------------
//   @@ DurationElement
///    Virtual base class for Chord, Rest and Tuplet.
//
//   @P duration       Fraction  duration (as written)
//   @P globalDuration Fraction  played duration
//---------------------------------------------------------

struct DurationElement : EngravingItem {
public:
    ~DurationElement();

    void clear_dom_links_for_rollback() noexcept {
        tuplet_ = {};
        EngravingItem::clear_dom_links_for_rollback();
    }

    Measure *measure() const {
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

    void read_add_tuplet(Tuplet *t);

    void set_tuplet(Tuplet *t);

    Tuplet *tuplet() const;

    TupletId tuplet_id() const noexcept { return tuplet_; }

    Tuplet *top_tuplet() const;

    Beam *beam() const;

    Fraction actual_ticks_at(const Fraction &tick) const;
    Fraction actual_ticks() const;

    Fraction end_tick() const { return tick() + actual_ticks(); }

    // Length expressed as a fraction of a whole note
    Fraction ticks() const {
        if (is_measure_repeat()) {
            return measure_repeat_ticks();
        }
        return duration_;
    }

    Fraction global_ticks() const;
    float time_stretch_factor() const;

    void set_ticks(const Fraction &f) { duration_ = f; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);

protected:
    DurationElement(const ElementType &type, EngravingObject *parent = nullptr, ElementFlags = ElementFlag::ON_STAFF);
    DurationElement(const DurationElement &e, bool link = false);
    DurationElement(ElementType type, const DurationElement &e, bool link = false);

    Fraction raw_ticks() const { return duration_; }

private:
    Fraction measure_repeat_ticks() const;

    Fraction duration_;
    TupletId tuplet_{};
};
} // namespace mu::engraving

#endif
