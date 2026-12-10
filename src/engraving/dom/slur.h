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

#include "slurtie.h"

namespace mu::engraving {
struct Slur : SlurTie {
private:
    DECLARE_CLASSOF(ElementType::SLUR)

public:
    Slur(DummyParentOr<EngravingItem> parent, ElementType type = ElementType::SLUR);
    Slur(const Slur &);

    struct StemFloated {
        bool left = false;
        bool right = false;

        inline void reset() {
            left = false;
            right = false;
        }
    };

    /// temporary HACK for correct guitar pro import
    enum ConnectedElement : unsigned char { NONE, GLISSANDO };

    inline ~Slur() {}

    void set_track_impl(track_idx_t val);

    PropertyValue get_property_impl(Pid property_id) const;
    PropertyValue property_default_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);

    bool is_cross_staff();
    bool has_cross_beams();

    inline const StemFloated &stem_floated() const { return stem_floated_; }

    inline StemFloated &stem_floated() { return stem_floated_; }

    double scaling_factor_impl() const;

    void change_incoming(bool incoming);
    void change_outgoing(bool outgoing);
    void set_incoming(bool incoming);
    void set_outgoing(bool outgoing);
    bool is_incoming() const;
    bool is_outgoing() const;

    void change_start_end_elements(ChordRest *scr, ChordRest *ecr);

protected:
    Slur(ElementType type, const Slur &);

private:
    M_PROPERTY2(ConnectedElement, connected_element, set_connected_element, ConnectedElement::NONE)
    M_PROPERTY2(PartialSpannerDirection, partial_spanner_direction, set_partial_spanner_direction, PartialSpannerDirection::NONE)

    PartialSpannerDirection calc_incoming_direction(bool incoming);
    PartialSpannerDirection calc_outgoing_direction(bool outgoing);

    friend struct Factory;

    StemFloated stem_floated_; // end point position is attached to stem but floated towards the note
};

inline Slur *to_slur(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_slur());
    return static_cast<Slur *>(e);
}

inline const Slur *to_slur(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_slur());
    return static_cast<const Slur *>(e);
}
} // namespace mu::engraving
