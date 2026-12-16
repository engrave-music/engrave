module engrave.render;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;
import :text;
import :system;
import :paint;

extern "C++" {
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

using namespace engrave::base::draw;
using namespace engrave::score;
using namespace engrave::score::rendering::score;

void ScoreRenderer::layout_score(const Score &source, LayoutDataStore &store, const Fraction &st, const Fraction &et) const {
    auto &layout_state = store.layout_state;
    Fraction start = st;
    Fraction end = et;
    if (layout_state.dirty) {
        start = loia::min(start, layout_state.start);
        end = (end < Fraction(0, 1) || layout_state.end < Fraction(0, 1)) ? Fraction(-1, 1) : loia::max(end, layout_state.end);
    }

    auto spanners = source.spanner_map().find_overlapping(start.ticks(), end.ticks());
    for (auto interval : spanners) {
        const Spanner *spanner = interval.value;
        if (!spanner->staff()->visible()) {
            continue;
        }
        start = loia::min(start, spanner->tick());
        end = loia::max(end, spanner->tick2());
    }

    const auto &style = source.style();
    auto *font = source.engraving_fonts()->font_by_name(style.value(Sid::MUSICAL_SYMBOL_FONT).value<loia::String>());
    layout_state.font = font;
    layout_state.note_head_width = font->width(SymId::NOTEHEAD_BLACK, style.spatium() / style.default_spatium());

    if (start <= Fraction(0, 1) && (end < Fraction(0, 1) || end == Fraction::max()))
        ++layout_state.whole_count;
    else
        ++layout_state.range_count;
    // If rendering throws, preserve the requested range for a later retry.
    layout_state.dirty = true;
    layout_state.start = start;
    layout_state.end = end;
    ScoreLayout::layout_range(source, store, start, end);
    layout_state.last_start = start;
    layout_state.last_end = end;
    layout_state.dirty = false;
}

void ScoreRenderer::layout_headers_footers(const Score &source, LayoutDataStore &store) const {
    LayoutContext ctx(source, store);
    if (!ctx.conf().is_mode(LayoutMode::PAGE) && !ctx.conf().is_mode(LayoutMode::FLOAT)) {
        return;
    }

    ScorePageViewLayout::layout_headers_footers(ctx);
}

SizeF ScoreRenderer::page_size_inch(const Score *score) const { return Paint::page_size_inch(score); }

void ScoreRenderer::paint_score(Painter *painter, const Score *score, const ScorePaintOptions &opt) const {
    Paint::paint_score(painter, score, opt);
}

void ScoreRenderer::do_layout_item(EngravingItem *item) {
    if (layout_hook) layout_hook(item);
    LayoutContext ctx(*item->score(), *item->score()->layout_data_store());
    TLayout::layout_item(item, ctx);
}

void ScoreRenderer::layout_text1(const TextBase *item, LayoutDataStore &store, bool base) {
    if (layout_hook) layout_hook(item);
    LayoutContext ctx(*item->score(), store);
    if (base) {
        TextLayout::layout_base_text_base1(item, ctx);
    } else if (Harmony::classof(item)) {
        TLayout::layout_harmony(to_harmony(item), ctx.mut_ldata(to_harmony(item)), ctx);
    } else {
        TextLayout::layout_base_text_base1(item, ctx);
    }
}

void ScoreRenderer::layout_beam1(Beam *item) { layout_beam1(item, *item->score()->layout_data_store()); }

void ScoreRenderer::layout_beam1(const Beam *item, LayoutDataStore &store) {
    if (layout_hook) layout_hook(item);
    LayoutContext ctx(*item->score(), store);
    TLayout::layout_beam1(item, ctx);
}

void ScoreRenderer::layout_stem(Chord *item) { layout_stem(item, *item->score()->layout_data_store()); }

void ScoreRenderer::layout_stem(const Chord *item, LayoutDataStore &store) {
    if (layout_hook) layout_hook(item);
    LayoutContext ctx(*item->score(), store);
    ChordLayout::layout_stem(item, ctx);
}

bool ScoreRenderer::score_has_timestamp_headers_footers(const Score *score) const {

    return HeaderFooterLayout::score_has_timestamp_headers_footers(score);
}
} // extern "C++"
