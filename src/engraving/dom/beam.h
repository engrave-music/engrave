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
#include <loia/optional.h>
#include <loia/small_vec.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "beambase.h"
#include "engravingitem.h"
#include "property.h"

namespace mu::engraving {
struct Chord;
struct ChordRest;
struct Factory;
struct Skyline;
struct System;
enum class SpannerSegmentType : unsigned char;

struct TremAnchor {
    ChordId chord1{};
    double y1 = 0.;
    double y2 = 0.;
};

//---------------------------------------------------------
//   @@ Beam
//---------------------------------------------------------

struct Beam final : BeamBase {
private:
    DECLARE_CLASSOF(ElementType::BEAM)

public:
    AuthoredOverrideTable authored_overrides;

    ~Beam();

    inline void clear_dom_links_for_rollback() noexcept {
        elements_.clear();
        tab_ = nullptr;
        EngravingItem::clear_dom_links_for_rollback();
    }

    Fraction tick_impl() const;
    Fraction rtick_impl() const;
    Fraction ticks() const;

    void spatium_changed_impl(double /*oldValue*/, double /*newValue*/);

    void reset_impl();

    // Authored beams follow source membership; automatic beams belong to the output store.
    System *system() const;
    EngravingItem *layout_parent_impl() const;
    staff_idx_t v_staff_idx_impl() const;
    Staff *visual_staff() const;
    double visual_spatium() const;

    loia::SmallVec<ChordRest *, 8> elements() const;

    inline const loia::Vec<ChordRestId> &element_ids() const noexcept { return elements_; }

    void remove_element_id(ChordRestId id);

    inline void clear() { elements_.clear(); }

    bool empty() const;

    loia::SmallVec<ChordRest *, 8> rendered_elements() const;
    loia::Vec<ChordRest *> &rendered_elements();
    void add_rendered(ChordRest *cr);
    void remove_rendered(ChordRest *cr);

    bool contains(const ChordRest *cr) const;

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);

    void move_impl(const PointF &);

    void set_direction_impl(DirectionV d);
    loia::Vec<ChordRest *> source_elements() const;
    loia::Pair<int, int> source_staff_move_bounds() const;
    static bool can_continue_across_measure(const ChordRest *prev, const ChordRest *next);

    void calc_beam_breaks(const ChordRest *chord, const ChordRest *prev_chord, int level, bool &is_broken32, bool &is_broken64) const;

    //!Note Unfortunately we have no FEATHERED_BEAM_MODE for now int BeamMode enum, so we'll handle this locally
    void set_as_feathered(const bool slower);

    inline double grow_left() const { return grow_left_; }

    inline double grow_right() const { return grow_right_; }

    inline void set_grow_left(double val) { grow_left_ = val; }

    inline void set_grow_right(double val) { grow_right_ = val; }

    PairF beam_pos() const;
    void set_beam_pos(const PairF &bp);

    inline double beam_dist() const { return beam_dist_; }

    inline void set_beam_dist(double d) { beam_dist_ = d; }

    inline double beam_width() const { return beam_width_; }

    inline void set_beam_width(double w) { beam_width_ = w; }

    inline int beam_spacing() const { return beam_spacing_; }

    inline void set_beam_spacing(int val) { beam_spacing_ = val; }

    inline bool no_slope() const { return no_slope_; }

    void set_no_slope(bool b);

    inline double slope() const { return slope_; }

    void compute_and_set_slope();

    inline void set_slope(double val) { slope_ = val; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;

    inline void set_is_grace(bool val) { is_grace_ = val; }

    inline bool is_grace() const { return is_grace_; }

    inline bool cross() const { return cross_; }

    inline void set_cross(bool val) { cross_ = val; }

    inline bool full_cross() const { return full_cross_; }

    inline void set_full_cross(bool v) { full_cross_ = v; }

    inline int min_cr_move_impl() const { return min_cr_move_; }

    inline void set_min_move(int val) { min_cr_move_ = val; }

    inline int max_cr_move_impl() const { return max_cr_move_; }

    inline void set_max_move(int val) { max_cr_move_ = val; }

    void add_skyline(Skyline &);

    void trigger_layout_impl() const;

    bool has_all_rests();

    inline const loia::Vec<TremAnchor> &trem_anchors() const { return trem_anchors_; }

    inline loia::Vec<TremAnchor> &trem_anchors() { return trem_anchors_; }

    inline const loia::Vec<BeamFragment *> &beam_fragments() const { return ldata()->fragments; }

    inline loia::Vec<BeamFragment *> &beam_fragments() { return mutldata()->fragments; }

    inline void add_beam_fragment(BeamFragment *f) { mutldata()->fragments.push_back(f); }

    struct LayoutData : BeamBase::LayoutData {
        ~LayoutData();
        loia::Vec<BeamFragment *> fragments;
        loia::Optional<loia::Vec<ChordRest *>> members;
        loia::Optional<staff_idx_t> visual_staff_idx;
    };
    DECLARE_LAYOUTDATA_METHODS(Beam)

    void clear_beam_segments_impl();

    inline const StaffType *tab() const { return tab_; }

    inline void set_tab(const StaffType *t) { tab_ = t; }

    inline bool is_beside_tab_staff() const { return is_beside_tab_staff_; }

    inline void set_is_beside_tab_staff(bool val) { is_beside_tab_staff_ = val; }

    inline const loia::Vec<NotePosition> &note_positions() const { return note_positions_; }

    inline loia::Vec<NotePosition> &note_positions() { return note_positions_; }

    const Chord *find_chord_with_custom_stem_direction() const;

    const BeamSegment *top_level_segment_for_element(const ChordRest *element) const;

private:

    friend struct CheckpointAccess;
    friend struct Factory;
    friend struct CloneDispatch;
    friend struct BeamSegment;
    Beam(Score *parent);
    Beam(const Beam &);

    static constexpr loia::Array max_slopes = {0, 1, 2, 3, 4, 5, 6, 7};

    void add_chord_rest(ChordRest *a);
    void remove_chord_rest(ChordRest *a);

    loia::Vec<ChordRestId> elements_; // must be sorted by tick

    bool is_grace_ = false;
    bool cross_ = false;
    bool full_cross_ = false;

    double grow_left_ = 1.0; // define "feather" beams
    double grow_right_ = 1.0;
    double beam_dist_ = 0.0;
    int beam_spacing_ = 3;    // how far apart beams are spaced in quarter spaces
    double beam_width_ = 0.0; // how wide each beam is

    // for tabs
    bool is_beside_tab_staff_ = false;
    const StaffType *tab_ = nullptr;

    int min_cr_move_ = 0; // set in layout1()
    int max_cr_move_ = 0;
    int cross_beam_pos_ = 0;

    bool no_slope_ = false;
    real_t slope_ = 0.0;

    loia::Vec<NotePosition> note_positions_;
    loia::Vec<TremAnchor> trem_anchors_;
};

inline Beam *to_beam(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_beam());
    return static_cast<Beam *>(e);
}

inline const Beam *to_beam(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_beam());
    return static_cast<const Beam *>(e);
}
} // namespace mu::engraving
