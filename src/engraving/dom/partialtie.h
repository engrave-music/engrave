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

#include "note.h"
#include "tie.h"

namespace mu::engraving {
struct PartialTie : Tie {
private:
    DECLARE_CLASSOF(ElementType::PARTIAL_TIE);

    M_PROPERTY2(PartialSpannerDirection, partial_spanner_direction, set_partial_spanner_direction, PartialSpannerDirection::OUTGOING)

public:
    PartialTie(DummyParentOr<Note> parent);
    PartialTie(const PartialTie &);

    inline Note *parent_note() const { return parent() ? to_note(parent()) : nullptr; }

    inline bool is_outgoing() const { return partial_spanner_direction_value == PartialSpannerDirection::OUTGOING; }

    PropertyValue get_property_impl(Pid property_id) const;
    PropertyValue property_default_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);

    inline Note *note() const { return is_outgoing() ? start_note() : end_note(); }

    void set_start_note_impl(Note *note);
    void set_end_note_impl(Note *note);

    TieJumpPointList *tie_jump_points_impl();
    const TieJumpPointList *tie_jump_points_impl() const;
    bool all_jump_points_inactive_impl() const;

    Note *start_note_impl() const;
};

inline PartialTie *to_partial_tie(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_partial_tie());
    return static_cast<PartialTie *>(e);
}

inline const PartialTie *to_partial_tie(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_partial_tie());
    return static_cast<const PartialTie *>(e);
}
} // namespace mu::engraving
