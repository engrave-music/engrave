module engrave.render;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;
import :system;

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

using namespace engrave::score;
using namespace engrave::score::rendering::score;

static void reset_item_layout_data(const EngravingItem &item, LayoutContext &ctx) {
    if (!item.has_layout_data()) {
        return;
    }
    if (item.is_articulation_family()) {
        ctx.mut_ldata(to_articulation(&item))->reset();
    } else {
        ctx.mut_ldata(&item)->reset();
    }
    if (item.is_note()) {
        // A removed bend or cross-system slur no longer produces these overrides on the next pass.
        auto *ld = ctx.mut_ldata(to_note(&item));
        ld->visible.reset();
        ld->ghost.reset();
        ld->layout_line = ::engrave::score::invalid_line;
    }
}

static void reset_layout_data(const EngravingItem *item, LayoutContext &ctx) {
    if (!item) return;
    reset_item_layout_data(*item, ctx);
    if (item->has_layout_data()) {
        for_each_layout_payload_child(*item, *item->ldata(), [&](const EngravingItem *child) {
            if (child) reset_layout_data(child, ctx);
        });
    }
    for_each_owned_item_child(*item, [&](const EngravingItem *child) {
        if (child) reset_layout_data(child, ctx);
    });
}

void engrave::score::rendering::score::reset_score_layout_data(LayoutContext &ctx) {
    if (ctx.state().is_layout_all()) {
        ctx.mut_layout_data().for_each_output([&](const EngravingItem &item, ItemLayoutData &) { reset_item_layout_data(item, ctx); });
    } else {
        const MeasureBase *m = ctx.state().next_measure();
        while (m && m->tick() <= ctx.state().end_tick()) {
            reset_layout_data(m, ctx);
            m = m->next();
        }
    }
}
