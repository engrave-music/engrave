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
#include <loia/string.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "textbase.h"

namespace muse::draw {
struct Painter;
} // namespace muse::draw

namespace mu::engraving {
struct Expression;
struct Measure;
struct Segment;

struct Dyn {
    DynamicType type = DynamicType::OTHER;
    int velocity = -1; // associated midi velocity (0-127, -1 = none)
    int change_in_velocity = 0;
    bool accent = 0;            // if true add velocity to current chord velocity
    const char *text = nullptr; // utf8 text of dynamic
};

//-----------------------------------------------------------------------------
//   @@ Dynamic
///    dynamics marker; determines midi velocity
//
//   @P range  enum (Dynamic.STAFF, .PART, .SYSTEM)
//-----------------------------------------------------------------------------

struct Dynamic final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::DYNAMIC)

public:
    struct ChangeSpeedItem {
        DynamicSpeed speed = DynamicSpeed::NORMAL;
        const char *name = nullptr;
    };

    Dynamic(DummyParentOr<Segment> parent);
    Dynamic(const Dynamic &);

    struct LayoutData : TextBase::LayoutData {
        loia::Optional<PlacementV> voice_placement;
        HairpinId left_hairpin{};
        HairpinId right_hairpin{};
    };
    DECLARE_LAYOUTDATA_METHODS(Dynamic)

    inline PlacementV placement_impl() const {
        const auto *ld = ldata();
        return is_layout_data_current() && ld->voice_placement ? *ld->voice_placement : directed_placement();
    }

    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    inline Measure *measure() const { return (Measure *) ownership_parent()->ownership_parent(); }

    inline void set_dynamic_type(DynamicType val) { dynamic_type_ = val; }

    void set_dynamic_type(const loia::String &);

    inline DynamicType dynamic_type() const { return dynamic_type_; }

    void reset_impl();

    inline void set_velocity(int v) { velocity_ = v; }

    int velocity() const;

    int change_in_velocity() const;
    void set_change_in_velocity(int val);
    Fraction velocity_change_length(BeatsPerSecond tempo) const;
    bool is_velocity_change_available() const;

    inline DynamicSpeed vel_change_speed() const { return vel_change_speed_; }

    inline void set_vel_change_speed(DynamicSpeed val) { vel_change_speed_ = val; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;
    Sid get_property_style_impl(Pid) const;

    static loia::String dynamic_text(DynamicType t);

    inline bool has_custom_text() const { return dynamic_text(dynamic_type_) != xml_text(); }

    Expression *snapped_expression() const;
    SnapNode find_snap_before_hairpin_across_system_break() const;

    inline bool play_dynamic() const { return play_dynamic_; }

    inline void set_play_dynamic(bool v) { play_dynamic_ = v; }

    static int dynamic_velocity(DynamicType t);

    static inline const loia::Vec<Dyn> &dynamic_list() { return ::mu::engraving::Dynamic::dyn_list; }

    inline bool size_is_spatium_dependent_impl() const { return true; }

    Hairpin *left_hairpin() const;

    Hairpin *right_hairpin() const;

    HairpinId left_hairpin_id() const;

    HairpinId right_hairpin_id() const;

    bool has_left_grip() const;
    bool has_right_grip() const;

    inline void reset_left_drag_offset() { left_drag_offset_ = 0.0; }

    inline void reset_right_drag_offset() { right_drag_offset_ = 0.0; }

    inline double left_drag_offset() const { return left_drag_offset_; }

    inline double right_drag_offset() const { return right_drag_offset_; }

    void find_adjacent_hairpins();

    Shape sym_shape_with_cutouts_impl(SymId id) const;

    static Dyn dyn_info(DynamicType type);

private:

    M_PROPERTY(bool, avoid_bar_lines, set_avoid_bar_lines)
    M_PROPERTY(bool, center_on_notehead, set_center_on_notehead)

    loia::Pair<DynamicType, loia::String> parse_dynamic_text(const loia::String &) const;
    DynamicType dynamic_type_ = DynamicType::OTHER;
    bool play_dynamic_ = true;

    mutable PointF drag_offset_;
    int velocity_ = -1; // associated midi velocity 0-127

    int change_in_velocity_ = 128;
    DynamicSpeed vel_change_speed_ = DynamicSpeed::NORMAL;

    static const loia::Vec<Dyn> dyn_list;

    double left_drag_offset_ = 0.0;
    double right_drag_offset_ = 0.0;
};

inline Dynamic *to_dynamic(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_dynamic());
    return static_cast<Dynamic *>(e);
}

inline const Dynamic *to_dynamic(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_dynamic());
    return static_cast<const Dynamic *>(e);
}
} // namespace mu::engraving
