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
#include <loia/vec.h>

#include "draw/painter.h"
#include "engraving/rendering/score/scorerenderer.h"

namespace mu::engraving {
struct EngravingItem;
struct Page;
struct Score;
} // namespace mu::engraving

namespace mu::engraving::rendering::score {
struct PaintSortEntry {
    const EngravingItem *item = nullptr;     // authored owner (or self)
    ElementType kind = ElementType::INVALID; // item->type() for normal DOM items, or artifact ElementType
    loia::u32 sub_index = 0;                 // index inside owner's LayoutData vector
    int z = 0;
    track_idx_t track = 0;
    PointF page_pos;
};

struct Paint {
    static void paint_score(muse::draw::Painter *painter, Score *score, const ScoreRenderer::ScorePaintOptions &opt);
    static void paint_items(muse::draw::Painter &painter, const loia::Vec<EngravingItem *> &items);
    static void paint_items(muse::draw::Painter &painter, loia::Vec<PaintSortEntry> &entries);
    static loia::Vec<PaintSortEntry> collect_paint_entries(Page *page, const RectF &rect);

    static SizeF page_size_inch(const Score *score);
};
} // namespace mu::engraving::rendering::score
