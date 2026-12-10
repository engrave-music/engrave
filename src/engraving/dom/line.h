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

#include <loia/types.h>

#include "../infrastructure/shape.h"
#include "draw/types/color.h"
#include "mscore.h"
#include "spanner.h"

namespace mu::engraving {
struct SLine;
struct System;

struct LineSegmentDataBase {
    System *system = nullptr;
    SpannerSegmentType segment_type = SpannerSegmentType::SINGLE;
    loia::u32 authored_ordinal = 0;
    PointF pos;
    PointF offset;
    PointF p2;
    PointF offset2;
    Shape shape;
    RectF bbox;
    double mag = 1.0;
    Color color;
    Spatium min_distance = 0.5_sp;
    PlacementV placement = PlacementV::ABOVE;
    track_idx_t track = muse::nidx;
    int z = 0;
    bool visible = true;
    bool autoplace = true;
    bool skip_draw = false;
    bool system_flag = false;
    bool size_spatium_dependent = true;
    bool on_staff = true;

    inline PointF pos2() const noexcept { return p2 + offset2; }

    inline PointF effective_pos() const noexcept { return pos + offset; }

    inline staff_idx_t staff_idx() const noexcept { return track2staff(track); }

    inline bool is_single_type() const noexcept { return segment_type == SpannerSegmentType::SINGLE; }

    inline bool is_begin_type() const noexcept { return segment_type == SpannerSegmentType::BEGIN; }

    inline bool is_single_begin_type() const noexcept { return is_single_type() || is_begin_type(); }

    inline bool is_single_end_type() const noexcept { return is_single_type() || is_end_type(); }

    inline bool is_middle_type() const noexcept { return segment_type == SpannerSegmentType::MIDDLE; }

    inline bool is_end_type() const noexcept { return segment_type == SpannerSegmentType::END; }

    inline bool add_to_skyline() const noexcept { return visible && autoplace && !skip_draw; }

    double mag_s(const Score *score) const noexcept;
    staff_idx_t effective_staff_idx(const SLine *owner) const;
    PointF page_pos(const SLine *owner = nullptr) const;
};

struct SymbolLineSegmentData : LineSegmentDataBase {
    SymIdList symbols;
};

void fill_symbol_line(SymbolLineSegmentData &seg, const Score *score, SymId start, SymId fill);
void fill_symbol_line(SymbolLineSegmentData &seg, const Score *score, SymId start, SymId fill, SymId end);

///    Base class for Hairpin, Trill and TextLine

struct SLine : Spanner {

public:
    SLine(const ElementType &type, EngravingObject *parent, ElementFlags = ElementFlag::NOTHING);
    SLine(const SLine &);

protected:
    SLine(ElementType type, const SLine &);

public:

    void set_len(double l);

    inline bool diagonal() const { return diagonal_; }

    inline void set_diagonal(bool v) { diagonal_ = v; }

    inline Spatium line_width() const { return line_width_; }

    inline Color line_color() const { return line_color_; }

    inline LineType line_style() const { return line_style_; }

    inline void set_line_width(const Spatium &v) { line_width_ = v; }

    inline void set_line_color(const Color &v) { line_color_ = v; }

    inline void set_line_style(LineType v) { line_style_ = v; }

    inline double dash_line_len() const { return dash_line_len_; }

    inline void set_dash_line_len(double val) { dash_line_len_ = val; }

    inline double dash_gap_len() const { return dash_gap_len_; }

    inline void set_dash_gap_len(double val) { dash_gap_len_ = val; }

    loia::usize value_line_segment_count() const;
    LineSegmentDataBase *value_line_segment_at(loia::usize idx);
    const LineSegmentDataBase *value_line_segment_at(loia::usize idx) const;
    loia::usize raw_value_line_segment_count() const;
    LineSegmentDataBase *raw_value_line_segment_at(loia::usize idx);
    const LineSegmentDataBase *raw_value_line_segment_at(loia::usize idx) const;
    LineSegmentDataBase *front_value_line_segment();
    const LineSegmentDataBase *front_value_line_segment() const;
    LineSegmentDataBase *back_value_line_segment();
    const LineSegmentDataBase *back_value_line_segment() const;
    void move_value_line_segment_to_system(loia::u32 seg_idx, System *s);
    loia::u32 get_next_value_line_segment(System *system);
    void fixup_value_line_segments(loia::u32 target_number);
    void erase_value_line_segments();
    void erase_detached_value_line_segments();
    void sort_value_line_segments_by_system();

    PropertyValue get_property_impl(Pid id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;

    PointF line_pos(Grip grip, System **system) const;
    PointF line_pos_impl(Grip grip, System **system) const;

    void move_start(Fraction tick_diff);
    void move_end(Fraction tick_diff);

    static Note *guess_final_note(Note *start_note);

private:
    Spatium line_width_;
    Color line_color_;
    LineType line_style_ = LineType::SOLID;
    double dash_line_len_ = 5.0;
    double dash_gap_len_ = 5.0;
    bool diagonal_ = false;
};

inline SLine *to_s_line(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_s_line());
    return static_cast<SLine *>(e);
}

inline const SLine *to_s_line(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_s_line());
    return static_cast<const SLine *>(e);
}
} // namespace mu::engraving
