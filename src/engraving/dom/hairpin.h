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

#include <loia/optional.h>

#include "../types/types.h"
#include "textlinebase.h"

namespace mu::engraving {
struct Dynamic;
struct Hairpin;

enum class HairpinType : signed char { INVALID = -1, CRESC_HAIRPIN, DIM_HAIRPIN, CRESC_LINE, DIM_LINE };

struct Hairpin final : TextLineBase {
private:
    DECLARE_CLASSOF(ElementType::HAIRPIN)

public:
    Hairpin(DummyParentOr<EngravingItem> parent);

    struct LayoutData : TextLineBase::LayoutData {
        loia::Optional<PlacementV> voice_placement;
    };
    DECLARE_LAYOUTDATA_METHODS(Hairpin)

    inline PlacementV placement_impl() const {
        const auto *ld = ldata();
        return is_layout_data_current() && ld->voice_placement ? *ld->voice_placement : directed_placement();
    }

    DynamicType dynamic_type_from() const;
    DynamicType dynamic_type_to() const;
    // Source endpoint matching, shared by automation and visual snapping.
    TextBase *find_start_dynamic_or_expression(PlacementV placement, bool ignore_invisible = true) const;
    TextBase *find_end_dynamic_or_expression(PlacementV placement, bool ignore_invisible, bool require_playable) const;
    SnapNode find_element_to_snap_before(PlacementV seg_placement, bool ignore_invisible = true) const;
    SnapNode find_element_to_snap_after(PlacementV seg_placement, bool ignore_invisible = true, bool require_playable = false) const;

    const Dynamic *dynamic_snapped_before() const;
    const Dynamic *dynamic_snapped_after() const;

    inline HairpinType hairpin_type() const { return hairpin_type_; }

    void set_hairpin_type(HairpinType val);

    inline bool hairpin_circled_tip() const { return hairpin_circled_tip_; }

    inline void set_hairpin_circled_tip(bool val) { hairpin_circled_tip_ = val; }

    inline int velo_change() const { return velo_change_; }

    inline void set_velo_change(int v) { velo_change_ = v; }

    inline Spatium hairpin_height() const { return hairpin_height_; }

    inline void set_hairpin_height(Spatium val) { hairpin_height_ = val; }

    inline Spatium hairpin_cont_height() const { return hairpin_cont_height_; }

    inline void set_hairpin_cont_height(Spatium val) { hairpin_cont_height_ = val; }

    inline bool single_note_dynamics() const { return single_note_dynamics_; }

    inline void set_single_note_dynamics(bool val) { single_note_dynamics_ = val; }

    inline ChangeMethod velo_change_method() const { return velo_change_method_; }

    inline void set_velo_change_method(ChangeMethod val) { velo_change_method_ = val; }

    inline bool is_crescendo() const { return hairpin_type_ == HairpinType::CRESC_HAIRPIN || hairpin_type_ == HairpinType::CRESC_LINE; }

    inline bool is_decrescendo() const { return hairpin_type_ == HairpinType::DIM_HAIRPIN || hairpin_type_ == HairpinType::DIM_LINE; }

    PropertyValue get_property_impl(Pid id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;

    inline bool is_line_type() const { return hairpin_type_ == HairpinType::CRESC_LINE || hairpin_type_ == HairpinType::DIM_LINE; }

    PointF line_pos_impl(Grip grip, System **system) const;

    void reset_impl();

    inline void set_voice_assignment(VoiceAssignment v) { voice_assignment_ = v; }

    inline VoiceAssignment voice_assignment() const { return voice_assignment_; }

    inline void set_direction(DirectionV v) { direction_ = v; }

    inline DirectionV direction() const { return direction_; }

    inline void set_center_between_staves(AutoOnOff v) { center_between_staves_ = v; }

    inline AutoOnOff center_between_staves() const { return center_between_staves_; }

    inline bool snap_to_item_before() const { return snap_to_item_before_; }

    inline void set_snap_to_item_before(bool v) { snap_to_item_before_ = v; }

    inline bool snap_to_item_after() const { return snap_to_item_after_; }

    inline void set_snap_to_item_after(bool v) { snap_to_item_after_ = v; }

private:
    friend struct PropertyDispatch;

    Sid get_property_style_impl(Pid) const;

    HairpinType hairpin_type_ = HairpinType::INVALID;
    int velo_change_ = 0;
    bool hairpin_circled_tip_ = false;
    bool single_note_dynamics_ = false;
    ChangeMethod velo_change_method_ = ChangeMethod::NORMAL;

    Spatium hairpin_height_;
    Spatium hairpin_cont_height_;

    VoiceAssignment voice_assignment_ = VoiceAssignment::ALL_VOICE_IN_INSTRUMENT;
    DirectionV direction_ = DirectionV::AUTO;
    AutoOnOff center_between_staves_ = AutoOnOff::AUTO;

    bool snap_to_item_before_ = true;
    bool snap_to_item_after_ = true;
};

inline Hairpin *to_hairpin(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_hairpin());
    return static_cast<Hairpin *>(e);
}

inline const Hairpin *to_hairpin(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_hairpin());
    return static_cast<const Hairpin *>(e);
}
} // namespace mu::engraving
