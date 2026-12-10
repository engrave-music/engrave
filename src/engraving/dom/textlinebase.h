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
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "../types/types.h"
#include "line.h"
#include "property.h"
#include "valuetext.h"

namespace mu::engraving {
struct EngravingItem;
struct TextLineBase;

struct TextLineBaseSegmentData : LineSegmentDataBase {
    loia::Optional<ValueTextData> begin_text;
    loia::Optional<ValueTextData> end_text;
    loia::Array<PointF, 6> points{};
    PolygonF joined_hairpin;
    PolygonF begin_arrow;
    PolygonF end_arrow;
    int npoints = 0;
    double line_length = 0.0;
    bool two_lines = false;
    bool draw_circled_tip = false;
    PointF circled_tip;
    double circled_tip_radius = 0.0;
    SnapNode snapped_before;
    SnapNode snapped_after;
};

struct TextLineBase : SLine {
private:

    M_PROPERTY(bool, line_visible, set_line_visible)
    M_PROPERTY2(HookType, begin_hook_type, set_begin_hook_type, HookType::NONE)
    M_PROPERTY2(HookType, end_hook_type, set_end_hook_type, HookType::NONE)
    M_PROPERTY(Spatium, begin_hook_height, set_begin_hook_height)
    M_PROPERTY(Spatium, end_hook_height, set_end_hook_height)
    M_PROPERTY(Spatium, begin_line_arrow_height, set_begin_line_arrow_height)
    M_PROPERTY(Spatium, begin_line_arrow_width, set_begin_line_arrow_width)
    M_PROPERTY(Spatium, begin_filled_arrow_height, set_begin_filled_arrow_height)
    M_PROPERTY(Spatium, begin_filled_arrow_width, set_begin_filled_arrow_width)
    M_PROPERTY(Spatium, end_line_arrow_height, set_end_line_arrow_height)
    M_PROPERTY(Spatium, end_line_arrow_width, set_end_line_arrow_width)
    M_PROPERTY(Spatium, end_filled_arrow_height, set_end_filled_arrow_height)
    M_PROPERTY(Spatium, end_filled_arrow_width, set_end_filled_arrow_width)
    M_PROPERTY(Spatium, gap_between_text_and_line, set_gap_between_text_and_line)

    M_PROPERTY2(TextPlace, begin_text_place, set_begin_text_place, TextPlace::AUTO)
    M_PROPERTY(loia::String, begin_text, set_begin_text)
    M_PROPERTY(Align, begin_text_align, set_begin_text_align)
    M_PROPERTY(AlignH, begin_text_position, set_begin_text_position)
    M_PROPERTY(loia::String, begin_font_family, set_begin_font_family)
    M_PROPERTY(double, begin_font_size, set_begin_font_size)
    M_PROPERTY(FontStyle, begin_font_style, set_begin_font_style)
    M_PROPERTY2(double, begin_text_musical_symbols_scale, set_begin_text_musical_symbols_scale, 1.0)
    M_PROPERTY2(double, begin_text_music_symbols_size, set_begin_text_music_symbols_size, 12.0)
    M_PROPERTY(PointF, begin_text_offset, set_begin_text_offset)

    M_PROPERTY2(TextPlace, continue_text_place, set_continue_text_place, TextPlace::AUTO)
    M_PROPERTY2(double, continue_text_musical_symbols_scale, set_continue_text_musical_symbols_scale, 1.0)
    M_PROPERTY2(double, continue_text_music_symbols_size, set_continue_text_music_symbols_size, 12.0)
    M_PROPERTY(loia::String, continue_text, set_continue_text)
    M_PROPERTY(Align, continue_text_align, set_continue_text_align)
    M_PROPERTY(AlignH, continue_text_position, set_continue_text_position)
    M_PROPERTY(loia::String, continue_font_family, set_continue_font_family)
    M_PROPERTY(double, continue_font_size, set_continue_font_size)
    M_PROPERTY(FontStyle, continue_font_style, set_continue_font_style)
    M_PROPERTY(PointF, continue_text_offset, set_continue_text_offset)

    M_PROPERTY2(TextPlace, end_text_place, set_end_text_place, TextPlace::AUTO)
    M_PROPERTY2(double, end_text_musical_symbols_scale, set_end_text_musical_symbols_scale, 1.0)
    M_PROPERTY2(double, end_text_music_symbols_size, set_end_text_music_symbols_size, 12.0)
    M_PROPERTY(loia::String, end_text, set_end_text)
    M_PROPERTY(Align, end_text_align, set_end_text_align)
    M_PROPERTY(AlignH, end_text_position, set_end_text_position)
    M_PROPERTY(loia::String, end_font_family, set_end_font_family)
    M_PROPERTY(double, end_font_size, set_end_font_size)
    M_PROPERTY(FontStyle, end_font_style, set_end_font_style)
    M_PROPERTY(PointF, end_text_offset, set_end_text_offset)
    M_PROPERTY(bool, text_size_spatium_dependent, set_text_size_spatium_dependent)

public:
    struct LayoutData : public SLine::LayoutData {
        loia::Vec<TextLineBaseSegmentData> segments;

        LayoutData() noexcept = default;
        LayoutData(LayoutData &&) noexcept = default;
        LayoutData &operator=(LayoutData &&) noexcept = default;
        ~LayoutData() noexcept;
    };
    DECLARE_LAYOUTDATA_METHODS(TextLineBase)

    TextLineBase(const ElementType &type, EngravingObject *parent, ElementFlags = ElementFlag::NOTHING);

    const loia::Vec<TextLineBaseSegmentData> &text_line_segments() const;
    TextLineBaseSegmentData *text_line_segment_at(loia::usize idx);
    const TextLineBaseSegmentData *text_line_segment_at(loia::usize idx) const;
    TextLineBaseSegmentData *front_text_line_segment();
    const TextLineBaseSegmentData *front_text_line_segment() const;
    TextLineBaseSegmentData *back_text_line_segment();
    const TextLineBaseSegmentData *back_text_line_segment() const;

    static RectF bounding_box_of_line(const PointF &p1, const PointF &p2, double lw2, bool is_dotted_line);

    void spatium_changed_impl(double /*oldValue*/, double /*newValue*/);

    PropertyValue get_property_impl(Pid id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;
    PropertyFlags property_flags_impl(Pid) const;
    void set_property_flags_impl(Pid, PropertyFlags);

    static const loia::Array<Pid, 45> &text_line_base_property_ids();

    void reset_impl();
};

inline TextLineBase *to_text_line_base(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_text_line_base());
    return static_cast<TextLineBase *>(e);
}

inline const TextLineBase *to_text_line_base(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_text_line_base());
    return static_cast<const TextLineBase *>(e);
}

inline bool is_system_text_line(const EngravingItem *element) { return element && element->is_text_line_base() && element->system_flag(); }
} // namespace mu::engraving
