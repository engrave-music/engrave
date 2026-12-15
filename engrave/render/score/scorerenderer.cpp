module engrave.engraving.rendering;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import engrave.engraving.dom;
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

void ScoreRenderer::layout_score(Score *score, const Fraction &st, const Fraction &et) const { ScoreLayout::layout_range(score, st, et); }

void ScoreRenderer::layout_headers_footers(Score *score) const {
    LayoutContext ctx(score);
    if (!ctx.conf().is_mode(LayoutMode::PAGE) && !ctx.conf().is_mode(LayoutMode::FLOAT)) {
        return;
    }

    ScorePageViewLayout::layout_headers_footers(ctx);
}

SizeF ScoreRenderer::page_size_inch(const Score *score) const { return Paint::page_size_inch(score); }

void ScoreRenderer::paint_score(Painter *painter, Score *score, const ScorePaintOptions &opt) const {
    Paint::paint_score(painter, score, opt);
}

void ScoreRenderer::do_layout_item(EngravingItem *item) {
    if (layout_hook) layout_hook(item);
    LayoutContext ctx(item->score());
    TLayout::layout_item(item, ctx);
}

void ScoreRenderer::layout_text1(TextBase *item, bool base) {
    if (layout_hook) layout_hook(item);
    LayoutContext ctx(item->score());
    if (base) {
        TextLayout::layout_base_text_base1(item, ctx);
    } else if (Harmony::classof(item)) {
        TLayout::layout_harmony(to_harmony(item), to_harmony(item)->mutldata(), ctx);
    } else {
        TextLayout::layout_base_text_base1(item, ctx);
    }
}

void ScoreRenderer::layout_beam1(Beam *item) {
    if (layout_hook) layout_hook(item);
    LayoutContext ctx(item->score());
    TLayout::layout_beam1(item, ctx);
}

void ScoreRenderer::layout_stem(Chord *item) {
    if (layout_hook) layout_hook(item);
    LayoutContext ctx(item->score());
    ChordLayout::layout_stem(item, ctx);
}

bool ScoreRenderer::score_has_timestamp_headers_footers(const Score *score) const {

    return HeaderFooterLayout::score_has_timestamp_headers_footers(score);
}
} // extern "C++"
