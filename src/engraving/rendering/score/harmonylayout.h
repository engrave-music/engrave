/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

#include <loia/string.h>
#include <loia/vec.h>

#include "dom/harmony.h"
#include "layoutcontext.h"

namespace mu::engraving {
struct Segment;
struct System;
} // namespace mu::engraving

namespace mu::engraving::rendering::score {
struct HarmonyLayout {
    static void layout_harmony(Harmony *item, Harmony::LayoutData *ldata, const LayoutContext &ctx);

private:

    struct HarmonyRenderCtx {
        PointF pos = PointF(0.0, 0.0);
        HarmonyRenderItems render_item_list;

        // Reset every single chord
        bool h_align = true;

        // Reset every render() call
        loia::Vec<PointF> stack;
        double scale = 1.0;

        inline double x() const { return pos.x(); }

        inline double y() const { return pos.y(); }

        inline void setx(double v) { pos.set_x(v); }

        inline void movex(double v) { pos.set_x(pos.x() + v); }

        inline void sety(double v) { pos.set_y(v); }

        inline void movey(double v) { pos.set_y(pos.y() + v); }
    };

    static PointF calculate_bounding_rect(const Harmony *item, Harmony::LayoutData *ldata, const LayoutContext &ctx);
    static void layout_modifier_parentheses(const Harmony *item, Harmony::LayoutData *ldata, const LayoutContext &ctx);

    static void render(Harmony *item, Harmony::LayoutData *ldata, const LayoutContext &ctx);
    static void render_display_action(Harmony *item, Harmony::LayoutData *ldata, const Harmony::DisplayAction &action,
                                      HarmonyRenderCtx &harmony_ctx, const LayoutContext &ctx);
    static void render_action_set(Harmony *item, Harmony::LayoutData *ldata, const Harmony::DisplayAction &action,
                                  HarmonyRenderCtx &harmony_ctx, const LayoutContext &ctx);
    static void render_action_move(Harmony *item, const RenderActionMove &a, HarmonyRenderCtx &harmony_ctx);
    static void render_action_move_x_height(Harmony *item, const RenderActionMoveXHeight &a, HarmonyRenderCtx &harmony_ctx);
    static void render_action_push(HarmonyRenderCtx &harmony_ctx);
    static void render_action_pop(const RenderActionPop &a, HarmonyRenderCtx &harmony_ctx);
    static void render_action_paren(Harmony *item, const RenderActionParen &a, HarmonyRenderCtx &harmony_ctx);

    static void kern_characters(const Harmony *item, const loia::String &text, HarmonyRenderCtx &harmony_ctx, const LayoutContext &ctx);
};
} // namespace mu::engraving::rendering::score
