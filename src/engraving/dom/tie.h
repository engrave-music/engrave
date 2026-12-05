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

#include <loia/array.h>

#include "slurtie.h"

namespace mu::engraving {
struct TieJumpPointList;
struct TieJumpPoint;
//---------------------------------------------------------
//   @@ TieSegment
///    a single segment of a tie
//---------------------------------------------------------

struct TieSegment : SlurTieSegment {
private:
    DECLARE_CLASSOF(ElementType::TIE_SEGMENT)

public:
    TieSegment(Tie *sp);
    TieSegment(const TieSegment &s);

    void add_adjustment_offset(const PointF &offset, Grip grip) { adjustment_offsets_[static_cast<size_t>(grip)] += offset; }

    void reset_adjustment_offset() { adjustment_offsets_.fill(PointF()); }

    PointF adjustment_offset(Grip grip) { return adjustment_offsets_[static_cast<size_t>(grip)]; }

    void consolidate_adjustment_offset_into_user_offset();

    bool is_edited() const;

    Tie *tie() const { return (Tie *) spanner(); }

    void set_staff_move(int val) { staff_move_ = val; }

    staff_idx_t v_staff_idx() const override { return staff_idx() + staff_move_; }

    double min_shoulder_height() const;
    double max_shoulder_height() const;
    double end_width_impl() const;
    double mid_width_impl() const;
    double dotted_width_impl() const;

    struct LayoutData : public SlurTieSegment::LayoutData {
        bool all_jump_points_inactive = false;
    };
    DECLARE_LAYOUTDATA_METHODS(TieSegment)

protected:
    TieSegment(const ElementType &type, Tie *sp);
    TieSegment(ElementType type, const TieSegment &s);

private:
    int staff_move_ = 0;
    loia::Array<PointF, static_cast<size_t>(Grip::GRIPS)> adjustment_offsets_;
};

//---------------------------------------------------------
//   @@ Tie
//!    a Tie has a Note as startElement/endElement
//---------------------------------------------------------

struct Tie : SlurTie {
private:
    DECLARE_CLASSOF(ElementType::TIE)

public:
    Tie(EngravingObject *parent = 0);
    Tie(const Tie &t);

    ~Tie() override = default;

    Note *start_note() const;
    Note *start_note_impl() const;
    void set_start_note(Note *note);
    void set_start_note_impl(Note *note);
    Note *end_note() const;

    void set_end_note(Note *note);

    void set_end_note_impl(Note *note) { set_end_element((EngravingItem *) note); }

    bool is_inside() const { return is_inside_; }

    void set_is_inside(bool val) { is_inside_ = val; }

    bool is_outer_tie_of_chord(Grip start_or_end) const;
    bool has_tied_second_inside() const;
    bool is_cross_staff() const;

    PropertyValue get_property_impl(Pid property_id) const;
    PropertyValue property_default_impl(Pid id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);

    TieSegment *front_segment() { return to_tie_segment(Spanner::front_segment()); }

    const TieSegment *front_segment() const { return to_tie_segment(Spanner::front_segment()); }

    TieSegment *back_segment() { return to_tie_segment(Spanner::back_segment()); }

    const TieSegment *back_segment() const { return to_tie_segment(Spanner::back_segment()); }

    TieSegment *segment_at(int n) { return to_tie_segment(Spanner::segment_at(n)); }

    const TieSegment *segment_at(int n) const { return to_tie_segment(Spanner::segment_at(n)); }

    SlurTieSegment *new_slur_tie_segment_impl() { return new TieSegment(this); }

    double scaling_factor_impl() const;

    const TiePlacement &tie_placement() const { return tie_placement_; }

    void set_tie_placement(const TiePlacement &val) { tie_placement_ = val; }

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
    void set_jump_point(TieJumpPoint *jump_point) { jump_point_ = jump_point; }

    void update_start_tie_on_removal();

    TieJumpPoint *jump_point() const { return jump_point_; }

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
} // namespace mu::engraving
