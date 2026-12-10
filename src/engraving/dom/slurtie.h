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
#include <loia/types.h>
#include <loia/vec.h>

#include "draw/types/painterpath.h"
#include "mscore.h"
#include "spanner.h"
#include "valuetext.h"

namespace mu::engraving {
struct Chord;
struct System;

struct SlurTiePos {
    PointF p1;                 // start point of slur in system coordinates
    System *system1 = nullptr; // start system of slur
    PointF p2;                 // end point of slur in system coordinates
    System *system2 = nullptr; // end system of slur
};

struct SlurOffsets {
    PointF o[4];
};

struct UP {
    PointF p;   // layout position relative to pos()
    PointF off; // user offset in point units

    inline PointF pos() const noexcept { return p + off; }

    inline bool operator!=(const UP &up) const noexcept { return p != up.p || off != up.off; }
};

//    Helper class to optimize cubic Bezier curve points
//    calculation.

struct CubicBezier {
private:
    PointF p1;
    PointF p2;
    PointF p3;
    PointF p4;

public:
    inline CubicBezier(PointF input_p1, PointF input_p2, PointF input_p3, PointF input_p4)
        : p1(input_p1), p2(input_p2), p3(input_p3), p4(input_p4) {}

    inline PointF point_at_percent(double t) const {
        LOIA_DEBUG_ASSERT(t >= 0.0 && t <= 1.0);
        const double r = 1.0 - t;
        const PointF b123 = r * (r * p1 + t * p2) + t * (r * p2 + t * p3);
        const PointF b234 = r * (r * p2 + t * p3) + t * (r * p3 + t * p4);
        return r * b123 + t * b234;
    }
};

struct HopoTextData {
    Chord *start_chord = nullptr;
    Chord *end_chord = nullptr;
    ValueTextData text;
    bool is_hammer_on = true;
    bool is_valid = true;
};

struct SlurTieSegmentData {
    SpannerSegmentType spanner_segment_type = SpannerSegmentType::SINGLE;
    System *system = nullptr;
    loia::u32 authored_ordinal = 0;

    loia::Array<UP, static_cast<loia::usize>(Grip::GRIPS)> ups_arr{};
    loia::Array<PointF, static_cast<loia::usize>(Grip::GRIPS)> adjustment_offsets{};
    PointF end_point_off1;
    PointF end_point_off2;
    double extra_height = 0.0;

    muse::draw::PainterPath path;
    double mid_thickness = 0.0;
    Shape shape;
    loia::Vec<RectF> mask;
    PointF pos;
    PointF offset;
    Color color;
    int z = -1;
    track_idx_t track = muse::nidx;
    int staff_move = 0;
    double mag = 1.0;
    bool visible = true;
    bool autoplace = true;
    bool skip_draw = false;

    bool all_jump_points_inactive = false;
    SymId symbol = SymId::NO_SYM;
    PointF pos_relative_to_note;

    loia::Vec<HopoTextData> hopo_texts;

    inline const UP &ups(Grip i) const noexcept { return ups_arr[static_cast<loia::usize>(i)]; }

    inline UP &ups(Grip i) noexcept { return ups_arr[static_cast<loia::usize>(i)]; }

    inline void set_slur_offset(Grip i, const PointF &val) noexcept { ups_arr[static_cast<loia::usize>(i)].off = val; }

    inline PointF effective_pos() const noexcept { return pos + offset; }

    inline RectF bbox() const noexcept { return shape.bbox(); }

    inline double width() const noexcept { return bbox().width(); }

    inline staff_idx_t staff_idx() const noexcept { return track2staff(track); }

    inline staff_idx_t v_staff_idx() const noexcept { return track == muse::nidx ? muse::nidx : staff_idx() + staff_move; }

    inline bool is_single_type() const noexcept { return spanner_segment_type == SpannerSegmentType::SINGLE; }

    inline bool is_begin_type() const noexcept { return spanner_segment_type == SpannerSegmentType::BEGIN; }

    inline bool is_single_begin_type() const noexcept { return is_single_type() || is_begin_type(); }

    inline bool is_single_end_type() const noexcept { return is_single_type() || is_end_type(); }

    inline bool is_middle_type() const noexcept { return spanner_segment_type == SpannerSegmentType::MIDDLE; }

    inline bool is_end_type() const noexcept { return spanner_segment_type == SpannerSegmentType::END; }

    inline bool add_to_skyline() const noexcept { return visible && autoplace && !skip_draw; }

    bool autoplace_enabled(const EngravingItem &owner) const;

    inline bool is_edited() const noexcept {
        for (const UP &u : ups_arr) {
            if (!u.off.is_null()) {
                return true;
            }
        }
        return false;
    }

    inline bool is_end_points_edited() const noexcept { return !(ups(Grip::START).off.is_null() && ups(Grip::END).off.is_null()); }

    inline void add_adjustment_offset(const PointF &off, Grip grip) noexcept { adjustment_offsets[static_cast<loia::usize>(grip)] += off; }

    inline void reset_adjustment_offset() noexcept { adjustment_offsets.fill(PointF()); }

    inline PointF adjustment_offset(Grip grip) const noexcept { return adjustment_offsets[static_cast<loia::usize>(grip)]; }

    PointF page_pos() const;
};

//   @P lineType       int  (0 - solid, 1 - dotted, 2 - dashed, 3 - wide dashed)
//   @P slurDirection  enum (Direction.AUTO, Direction.DOWN, Direction.UP)
//   @P maskSlurTie    enum (AutoOnOff.AUTO, AutoOnOff.ON, AutoOnOff.OFF)

struct SlurTie : Spanner {

public:
    SlurTie(const ElementType &type, EngravingObject *parent);
    SlurTie(const SlurTie &);

protected:
    SlurTie(ElementType type, const SlurTie &);

public:
    ~SlurTie();

    struct LayoutData : Spanner::LayoutData {
        loia::Optional<bool> up;
        loia::Vec<SlurTieSegmentData> slur_segments;

        ~LayoutData() noexcept;
    };
    DECLARE_LAYOUTDATA_METHODS(SlurTie)

    inline bool up() const {
        const auto *ld = ldata();
        return is_layout_data_current() ? ld->up.value_or(slur_direction_ != DirectionV::DOWN) : slur_direction_ != DirectionV::DOWN;
    }

    inline void set_up(bool val) { mutldata()->up = val; }

    const loia::Vec<SlurTieSegmentData> &slur_segments() const;

    SlurTieSegmentData *front_slur_segment();
    const SlurTieSegmentData *front_slur_segment() const;
    SlurTieSegmentData *back_slur_segment();
    const SlurTieSegmentData *back_slur_segment() const;
    SlurTieSegmentData *slur_segment_at(loia::usize n);
    const SlurTieSegmentData *slur_segment_at(loia::usize n) const;

    void move_segment_to_system(loia::u32 seg_idx, System *s);
    loia::u32 get_next_layout_system_segment(System *system);
    void erase_slur_segments();
    void erase_detached_slur_segments();

    void reset_impl();

    inline DirectionV slur_direction() const { return slur_direction_; }

    inline void set_slur_direction(DirectionV d) { slur_direction_ = d; }

    inline SlurStyleType style_type() const { return style_type_; }

    inline void set_style_type(SlurStyleType type) { style_type_ = type; }

    inline AutoOnOff mask_slur_tie() const { return mask_slur_tie_; }

    inline void set_mask_slur_tie(AutoOnOff val) { mask_slur_tie_ = val; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;

    void fixup_segments(unsigned nsegs);

    double scaling_factor() const;
    double end_width() const;
    double mid_width() const;
    double dotted_width() const;

protected:

    DirectionV slur_direction_ = DirectionV::AUTO;

private:

    SlurStyleType style_type_ = SlurStyleType::UNDEFINED;
    AutoOnOff mask_slur_tie_ = AutoOnOff::AUTO;
};

inline SlurTie *to_slur_tie(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_slur_tie());
    return static_cast<SlurTie *>(e);
}

inline const SlurTie *to_slur_tie(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_slur_tie());
    return static_cast<const SlurTie *>(e);
}
} // namespace mu::engraving
