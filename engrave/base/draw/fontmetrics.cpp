/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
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

module engrave.draw;

import loia;
import engrave.base;

using namespace engrave::base;
using namespace engrave::base::draw;

namespace {
FontEngine *s_provider = nullptr;
} // namespace

void FontMetrics::set_provider(FontEngine *provider) { s_provider = provider; }

FontEngine *FontMetrics::font_provider() { return s_provider; }

FontMetrics::FontMetrics(const Font &font) : font_(font) {}

double FontMetrics::line_spacing() const { return font_provider()->line_spacing(font_); }

double FontMetrics::x_height() const { return font_provider()->x_height(font_); }

double FontMetrics::height() const { return font_provider()->height(font_); }

double FontMetrics::cap_height() const { return font_provider()->cap_height(font_); }

double FontMetrics::ascent() const { return font_provider()->ascent(font_); }

double FontMetrics::descent() const { return font_provider()->descent(font_); }

double FontMetrics::underline_pos() const { return font_provider()->underline_pos(font_); }

double FontMetrics::line_width() const { return font_provider()->line_width(font_); }

double FontMetrics::strike_out_pos() const { return font_provider()->strike_out_pos(font_); }

double FontMetrics::width(loia::StrView string) const { return horizontal_advance(string); }

double FontMetrics::width(char32_t ch) const {
    // Shaped like a one-character string (fallback faces included), which the
    // nominal-advance char32_t overload is not; a Unicode scalar skips the UTF-8
    // round trip, anything else is encoded as the string path encodes it.
    if (ch <= 0x10FFFF && (ch < 0xD800 || ch > 0xDFFF))
        return font_provider()->horizontal_advance(font_, loia::Span<const char32_t>(&ch, 1));
    return horizontal_advance(text_ops::from_ucs4(ch));
}

double FontMetrics::horizontal_advance(loia::StrView string) const { return font_provider()->horizontal_advance(font_, string); }

double FontMetrics::horizontal_advance(char32_t ucs4) const { return font_provider()->horizontal_advance(font_, ucs4); }

RectF FontMetrics::bounding_rect(loia::StrView string) const { return font_provider()->bounding_rect(font_, string); }

RectF FontMetrics::bounding_rect(char32_t ucs4) const { return font_provider()->bounding_rect(font_, ucs4); }

RectF FontMetrics::tight_bounding_rect(loia::StrView string) const { return font_provider()->tight_bounding_rect(font_, string); }

RectF FontMetrics::tight_bounding_rect(char32_t ch) const { return font_provider()->tight_bounding_rect(font_, text_ops::from_ucs4(ch)); }

bool FontMetrics::in_font(char32_t ucs4) const { return font_provider()->in_font(font_, ucs4); }

// Static

double FontMetrics::width(const Font &f, loia::StrView string) { return FontMetrics(f).width(string); }

RectF FontMetrics::bounding_rect(const Font &f, loia::StrView string) { return FontMetrics(f).bounding_rect(string); }

RectF FontMetrics::tight_bounding_rect(const Font &f, loia::StrView string) { return FontMetrics(f).tight_bounding_rect(string); }

double FontMetrics::ascent(const Font &f) { return FontMetrics(f).ascent(); }

double FontMetrics::cap_height(const Font &f) { return FontMetrics(f).cap_height(); }
