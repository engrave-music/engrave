/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "../infrastructure/shape.h"
#include "../types/types.h"
#include "draw/types/color.h"
#include "draw/types/font.h"
#include "draw/types/geometry.h"
#include "textbase.h"

namespace mu::engraving {
struct EngravingItem;
struct Score;

struct ValueTextFontParams {
    const Score *score = nullptr;
    double spatium_scaling = 1.0;
    double mag = 1.0;
    double symbol_scale = 1.0;
    double symbol_size = 18.0;
    bool has_symbol_scale = false;
    bool size_spatium_dependent = true;
};

struct ValueTextData {
    loia::String xml_text;
    loia::Vec<TextBlock> blocks;
    Shape shape;
    RectF bbox;
    RectF frame;
    PointF pos;
    PointF offset;
    Color color;
    Align align;
    AlignH position = AlignH::LEFT;
    loia::String family;
    double font_size = 10.0;
    FontStyle font_style = FontStyle::NORMAL;
    VerticalAlignment valign = VerticalAlignment::ALIGN_NORMAL;
    double symbol_scale = 1.0;
    double symbol_size = 18.0;
    double mag = 1.0;
    double line_spacing_factor = 1.0;
    double text_angle = 0.0;
    FrameType frame_type = FrameType::NO_FRAME;
    Spatium frame_width = 0.0_sp;
    Spatium frame_padding = 0.0_sp;
    Spatium frame_round = 0.0_sp;
    Color frame_fg_color;
    Color frame_bg_color;
    PlacementV placement = PlacementV::ABOVE;
    TextStyleType text_style_type = TextStyleType::DEFAULT;
    ElementType element_type = ElementType::TEXT;
    bool has_symbol_scale = false;
    bool size_spatium_dependent = true;
    bool visible = true;
    bool autoplace = true;
    int z = -1;
    track_idx_t track = muse::nidx;

    inline PointF effective_pos() const noexcept { return pos + offset; }

    inline bool has_frame() const noexcept { return frame_type != FrameType::NO_FRAME; }

    inline bool circle() const noexcept { return frame_type == FrameType::CIRCLE; }

    inline bool rectangle() const noexcept { return frame_type == FrameType::RECTANGLE; }

    inline bool empty() const noexcept { return xml_text.empty(); }

    inline bool place_above() const noexcept { return placement == PlacementV::ABOVE; }

    inline bool place_below() const noexcept { return placement == PlacementV::BELOW; }

    inline bool add_to_skyline() const noexcept { return visible && autoplace; }

    CharFormat base_format() const;
    ValueTextFontParams font_params(const EngravingItem *ctx_owner) const;
    muse::draw::Font base_font(const EngravingItem *ctx_owner) const;
    double resolved_spatium(const EngravingItem *ctx_owner) const;
};

void parse_xml_text_to_blocks(const Score *score, const loia::String &source, const CharFormat &base_format, loia::Vec<TextBlock> &blocks,
                              bool source_only = false);

void layout_text_frame(const muse::draw::Font &base_font, FrameType frame_type, Spatium frame_width, Spatium padding_width,
                       double spatium_value, loia::usize rows, const RectF &content_bbox, RectF &frame_out, RectF &bbox_out);

} // namespace mu::engraving
