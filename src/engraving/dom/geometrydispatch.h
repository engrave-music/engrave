/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

#include "../types/types.h"

namespace mu::engraving {
struct EngravingItem;

struct GeometryDispatch {
    static double mag(const EngravingItem &item);
    static void trigger_layout(const EngravingItem &item);
    static staff_idx_t v_staff_idx(const EngravingItem &item);
    static Fraction tick(const EngravingItem &item);
    static Fraction rtick(const EngravingItem &item);
    static EngravingItem *layout_parent(const EngravingItem &item);
    static PointF page_pos(const EngravingItem &item);
    static PointF canvas_pos(const EngravingItem &item);
    static PlacementV placement(const EngravingItem &item);
    static EngravingItem *element_base(const EngravingItem &item);
    static Color color(const EngravingItem &item);
    static Color cur_color(const EngravingItem &item);
    static bool collect_for_drawing(const EngravingItem &item);
    static double base_line(const EngravingItem &item);

private:
    struct Impl;
};
} // namespace mu::engraving
