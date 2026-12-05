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

#include <cstdint>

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
    uint32_t authored_ordinal = 0;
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

    PointF pos2() const noexcept { return p2 + offset2; }

    PointF effective_pos() const noexcept { return pos + offset; }

    staff_idx_t staff_idx() const noexcept { return track2staff(track); }

    bool is_single_type() const noexcept { return segment_type == SpannerSegmentType::SINGLE; }

    bool is_begin_type() const noexcept { return segment_type == SpannerSegmentType::BEGIN; }

    bool is_single_begin_type() const noexcept { return is_single_type() || is_begin_type(); }

    bool is_single_end_type() const noexcept { return is_single_type() || is_end_type(); }

    bool is_middle_type() const noexcept { return segment_type == SpannerSegmentType::MIDDLE; }

    bool is_end_type() const noexcept { return segment_type == SpannerSegmentType::END; }

    bool add_to_skyline() const noexcept { return visible && autoplace && !skip_draw; }

    double mag_s(const Score *score) const noexcept;
    PointF page_pos() const;
};

struct SymbolLineSegmentData : LineSegmentDataBase {
    SymIdList symbols;
};

void fill_symbol_line(SymbolLineSegmentData &seg, const Score *score, SymId start, SymId fill);
void fill_symbol_line(SymbolLineSegmentData &seg, const Score *score, SymId start, SymId fill, SymId end);

///    Base class for segmented line segments (OttavaSegment, HairpinSegment, ...)
///
///    This class describes one segment of an segmented
///    line object. Line objects can span multiple staves.
///    For every staff a segment is created.

struct LineSegment : SpannerSegment {
protected:

    LineSegment(const ElementType &type, SLine *sp, ElementFlags f = ElementFlag::NOTHING);

public:

    LineSegment(const LineSegment &);

    SLine *line() const { return (SLine *) spanner(); }

    void spatium_changed_impl(double, double);
    void local_spatium_changed_impl(double, double);

    friend struct SLine;

    EngravingObject *property_delegate_impl(Pid) const;

    Spatium line_width() const;

    double absolute_from_spatium_impl(const Spatium &sp) const;

protected:
    LineSegment(ElementType type, const LineSegment &);
};

///    virtual base class for Hairpin, Trill and TextLine

struct SLine : Spanner {

public:
    SLine(const ElementType &type, EngravingObject *parent, ElementFlags = ElementFlag::NOTHING);
    SLine(const SLine &);

protected:
    SLine(ElementType type, const SLine &);

public:

    LineSegment *create_line_segment();
    void set_len(double l);

    bool diagonal() const { return diagonal_; }

    void set_diagonal(bool v) { diagonal_ = v; }

    Spatium line_width() const { return line_width_; }

    Color line_color() const { return line_color_; }

    LineType line_style() const { return line_style_; }

    void set_line_width(const Spatium &v) { line_width_ = v; }

    void set_line_color(const Color &v) { line_color_ = v; }

    void set_line_style(LineType v) { line_style_ = v; }

    double dash_line_len() const { return dash_line_len_; }

    void set_dash_line_len(double val) { dash_line_len_ = val; }

    double dash_gap_len() const { return dash_gap_len_; }

    void set_dash_gap_len(double val) { dash_gap_len_ = val; }

    LineSegment *front_segment() { return to_line_segment(Spanner::front_segment()); }

    const LineSegment *front_segment() const { return to_line_segment(Spanner::front_segment()); }

    LineSegment *back_segment() { return to_line_segment(Spanner::back_segment()); }

    const LineSegment *back_segment() const { return to_line_segment(Spanner::back_segment()); }

    LineSegment *segment_at(int n) { return to_line_segment(Spanner::segment_at(n)); }

    const LineSegment *segment_at(int n) const { return to_line_segment(Spanner::segment_at(n)); }

    size_t value_line_segment_count() const;
    LineSegmentDataBase *value_line_segment_at(size_t idx);
    const LineSegmentDataBase *value_line_segment_at(size_t idx) const;
    LineSegmentDataBase *front_value_line_segment();
    const LineSegmentDataBase *front_value_line_segment() const;
    LineSegmentDataBase *back_value_line_segment();
    const LineSegmentDataBase *back_value_line_segment() const;
    void move_value_line_segment_to_system(uint32_t seg_idx, System *s);
    uint32_t get_next_value_line_segment(System *system);
    void fixup_value_line_segments(uint32_t target_number);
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

    friend struct LineSegment;

    Spatium line_width_;
    Color line_color_;
    LineType line_style_ = LineType::SOLID;
    double dash_line_len_ = 5.0;
    double dash_gap_len_ = 5.0;
    bool diagonal_ = false;
};
} // namespace mu::engraving
