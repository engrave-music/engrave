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
#include "paint.h"

#include <algorithm>

#include <loia/fmt.h>
#include <loia/hash_map.h>

#include "dom/engravingitem.h"
#include "dom/page.h"
#include "dom/score.h"
#include "draw/painter.h"
#include "log.h"
#include "tdraw.h"

using namespace muse::draw;
using namespace mu::engraving;
using namespace mu::engraving::rendering::score;

void Paint::paint_score(Painter *painter, Score *score, const ScoreRenderer::ScorePaintOptions &opt) {
    if (!score) {
        return;
    }

    const loia::Vec<Page *> &pages = score->pages();
    if (pages.empty()) {
        return;
    }

    //! NOTE This is DPI of paint device,  ex screen, image, printer and etc.
    //! Should be set, but if not set, we will use our default DPI.
    const int device_dpi = opt.device_dpi > 0 ? opt.device_dpi : mu::engraving::dpi;

    //! NOTE Depending on the view mode,
    //! if the view mode is PAGE, then this is one page size (ex A4),
    //! if someone a continuous mode, then this is the size of the entire score.
    SizeF page_size = page_size_inch(score);

    painter->set_antialiasing(true);
    painter->set_viewport(RectF(0.0, 0.0, std::lrint(page_size.width() * device_dpi), std::lrint(page_size.height() * device_dpi)));
    painter->set_window(RectF(0.0, 0.0, std::lrint(page_size.width() * engraving::dpi), std::lrint(page_size.height() * engraving::dpi)));

    int from_page = opt.from_page >= 0 ? opt.from_page : 0;
    int to_page = (opt.to_page >= 0 && opt.to_page < int(pages.size())) ? opt.to_page : (int(pages.size()) - 1);

    bool first_page = true;
    for (int pi = from_page; pi <= to_page; ++pi) {
        Page *page = pages[pi];

        PointF page_pos = page->pos();
        RectF page_rect = page->ldata()->bbox();
        RectF page_abs_rect = page_rect.translated(page_pos);

        if (!first_page && opt.on_new_page) {
            opt.on_new_page();
        }
        first_page = false;

        painter->begin_object(loia::format("page_{}", pi));

        if (painter->has_clipping()) {
            // Prevent elements from being drawn off the edge of the page (e.g. too many staves).
            painter->set_clip_rect(page_abs_rect);
        }

        if (opt.print_page_background) {
            painter->fill_rect(page_rect, Color::white);
        }

        bool disable_clipping = false;

        if (!painter->has_clipping()) {
            painter->set_clipping(true);
            painter->set_clip_rect(page_rect);
            disable_clipping = true;
        }

        loia::Vec<PaintSortEntry> entries = collect_paint_entries(page, page_rect);
        paint_items(*painter, entries);

        if (disable_clipping) {
            painter->set_clipping(false);
        }

        painter->end_object();
    }
}

SizeF Paint::page_size_inch(const Score *score) {
    if (!score) {
        return SizeF();
    }

    //! NOTE If now it is not PAGE view mode,
    //! then the page sizes will differ from the standard sizes (in PAGE view mode)
    if (score->npages() > 0) {
        const Page *page = score->pages().front();
        return SizeF(page->ldata()->bbox().width() / mu::engraving::dpi, page->ldata()->bbox().height() / mu::engraving::dpi);
    }

    return SizeF(score->style().style_d(Sid::PAGE_WIDTH), score->style().style_d(Sid::PAGE_HEIGHT));
}

namespace {
bool paint_entry_less(const PaintSortEntry &a, const PaintSortEntry &b) noexcept {
    if (a.z != b.z) return a.z < b.z;
    return a.track < b.track;
}

void append_item_and_layout_artifacts(const EngravingItem *item, const RectF &rect, loia::Vec<PaintSortEntry> &entries) {
    if (item->collect_for_drawing() && item->page_bounding_rect().intersects(rect) && item->display_visible() &&
        !item->ldata()->is_skip_draw()) {
        entries.push_back(PaintSortEntry{
            .item = item,
            .kind = item->type(),
            .sub_index = 0,
            .z = item->z(),
            .track = item->track(),
            .page_pos = item->page_pos(),
        });
    }

    switch (item->type()) {
        default: break;
    }
}
} // namespace

loia::Vec<PaintSortEntry> Paint::collect_paint_entries(Page *page, const RectF &rect) {
    loia::Vec<PaintSortEntry> entries;
    if (!page) {
        return entries;
    }
    loia::HashSet<const EngravingItem *> seen;
    page->scan_elements([&](EngravingItem *item) {
        if (!seen.insert(item).second) {
            return;
        }
        append_item_and_layout_artifacts(item, rect, entries);
    });
    return entries;
}

void Paint::paint_items(Painter &painter, loia::Vec<PaintSortEntry> &entries) {
    // Preserve deterministic DOM scan order when (z, track) tie.
    std::stable_sort(entries.begin(), entries.end(), paint_entry_less);

    for (const PaintSortEntry &entry : entries) {
        painter.translate(entry.page_pos);
        if (entry.kind == entry.item->type()) {
            TDraw::draw_item(entry.item, &painter);
        } else {
            TDraw::draw_layout_artifact(entry.kind, entry.item, entry.sub_index, &painter);
        }
        painter.translate(-entry.page_pos);
    }
}

void Paint::paint_items(Painter &painter, const loia::Vec<EngravingItem *> &items) {
    loia::Vec<PaintSortEntry> entries;
    entries.reserve(items.size());

    for (const EngravingItem *item : items) {
        if (!item->display_visible()) {
            continue;
        }
        if (item->ldata()->is_skip_draw()) {
            continue;
        }
        entries.push_back(PaintSortEntry{
            .item = item,
            .kind = item->type(),
            .sub_index = 0,
            .z = item->z(),
            .track = item->track(),
            .page_pos = item->page_pos(),
        });
    }

    paint_items(painter, entries);
}
