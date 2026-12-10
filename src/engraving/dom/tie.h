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
struct TieJumpPointList;
struct TieJumpPoint;

struct Tie : SlurTie {
private:
    DECLARE_CLASSOF(ElementType::TIE)

public:
    Tie(EngravingObject *parent = 0);
    Tie(const Tie &t);

    ~Tie() = default;

    Note *start_note() const;
    Note *start_note_impl() const;
    void set_start_note(Note *note);
    void set_start_note_impl(Note *note);
    Note *end_note() const;

    void set_end_note(Note *note);

    inline void set_end_note_impl(Note *note) { set_end_element((EngravingItem *) note); }

    inline bool is_inside() const { return is_inside_; }

    inline void set_is_inside(bool val) { is_inside_ = val; }

    bool is_outer_tie_of_chord(Grip start_or_end) const;
    bool has_tied_second_inside() const;
    bool is_cross_staff() const;

    PropertyValue get_property_impl(Pid property_id) const;
    PropertyValue property_default_impl(Pid id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);

    double scaling_factor_impl() const;
    double min_shoulder_height() const;
    double max_shoulder_height() const;

    inline const TiePlacement &tie_placement() const { return tie_placement_; }

    inline void set_tie_placement(const TiePlacement &val) { tie_placement_ = val; }

    // Outgoing ties before repeats
    void update_possible_jump_points();
    void add_ties_to_jump_points();
    void remove_ties_from_jump_points();
    bool all_jump_points_inactive() const;
    bool all_jump_points_inactive_impl() const;
    TieJumpPointList *tie_jump_points();
    TieJumpPointList *tie_jump_points_impl();
    const TieJumpPointList *tie_jump_points() const;
    const TieJumpPointList *tie_jump_points_impl() const;

    // Incoming ties after repeats
    inline void set_jump_point(TieJumpPoint *jump_point) { jump_point_ = jump_point; }

    void update_start_tie_on_removal();

    inline TieJumpPoint *jump_point() const { return jump_point_; }

    Tie *start_tie() const;

    static void change_tie_type(Tie *old_tie, Note *end_note = nullptr);

protected:
    Tie(const ElementType &type, EngravingObject *parent = nullptr);
    Tie(ElementType type, const Tie &t);

    bool is_inside_ = false;
    TiePlacement tie_placement_ = TiePlacement::AUTO;

    // Jump point information for incoming ties after repeats
    TieJumpPoint *jump_point_ = nullptr;
    TieJumpPointList *start_tie_jump_points() const;
};

inline Tie *to_tie(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_tie());
    return static_cast<Tie *>(e);
}

inline const Tie *to_tie(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_tie());
    return static_cast<const Tie *>(e);
}
} // namespace mu::engraving
