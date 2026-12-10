/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

#include <loia/types.h>

#include "../types/types.h"
#include "draw/types/color.h"
#include "draw/types/geometry.h"

namespace mu::engraving {
struct NoteDotData {
    PointF pos;    // base layout position (without authored offset)
    PointF offset; // authored Pid::OFFSET override (in physical units)
    RectF bbox;    // sym_bbox(AUGMENTATION_DOT) scaled by dot mag_s
    double mag = 1.0;
    Color color;
    int z = 11300;
    track_idx_t track = muse::nidx;
    loia::u32 authored_ordinal = 0; // preserves Jianpu residual dot index
    bool visible = true;
    bool autoplace = true;

    inline PointF effective_pos() const noexcept { return pos + offset; }

    inline bool add_to_skyline() const noexcept { return visible && autoplace; }
};
} // namespace mu::engraving
