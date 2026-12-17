module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

module engrave.score.dom;

import loia;
import engrave;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.render;
import engrave.score.editing;
import engrave.io.mscx;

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

using namespace engrave::base::draw;
using namespace engrave::score;
using namespace engrave::score::rendering::score;

namespace engrave::score {
static const char *fallback_symbol_font = "Bravura";
static const char *fallback_symboltext_font = "Bravura Text";

const loia::String TextBase::undefined_font_family = loia::String("Undefined");
const double TextBase::undefined_font_size = -1.0;

bool CharFormat::operator==(const CharFormat &cf) const {
    return cf.style() == style() && cf.valign() == valign() && cf.font_size() == font_size() && cf.font_family() == font_family() &&
           cf.text_color() == text_color();
}

void TextBase::init_base_format() {
    PropertyValue family = property_default_as<TextBase>(Pid::FONT_FACE);
    base_format_.set_font_family(family.value<loia::String>());

    PropertyValue size = property_default_as<TextBase>(Pid::FONT_SIZE);
    base_format_.set_font_size(size.to_real());

    PropertyValue style = property_default_as<TextBase>(Pid::FONT_STYLE);
    base_format_.set_style(static_cast<FontStyle>(style.to_int()));

    PropertyValue vertical_align = property_default_as<TextBase>(Pid::TEXT_SCRIPT_ALIGN);
    base_format_.set_valign(static_cast<VerticalAlignment>(vertical_align.to_int()));
}

CharFormat TextBase::fragments_format() const {
    if (text_.is_plain()) {
        return base_format_;
    }

    // Formatting belongs to logical source runs, not measured/wrapped lines.
    LayoutData source;
    create_blocks(&source, true);
    if (source.blocks.empty()) {
        return base_format_;
    }

    const TextFragment *tf = source.text_block(0).fragment(0);
    CharFormat result_format = tf ? tf->format : CharFormat();

    bool all_blocks_empty = true;
    for (const TextBlock &block : source.blocks) {
        if (block.fragments().empty()) {
            continue;
        }
        all_blocks_empty = false;

        for (const TextFragment &fragment : block.fragments()) {
            // Bitwise AND keeps each style flag true only when every fragment has it.
            result_format.set_style(
                static_cast<FontStyle>(static_cast<int>(result_format.style()) & static_cast<int>(fragment.format.style())));

            if (result_format.font_family() == "ScoreText") {
                result_format.set_font_family(fragment.format.font_family());
            }
            if (fragment.format.font_family() != "ScoreText" && result_format.font_family() != fragment.format.font_family()) {
                result_format.set_font_family(TextBase::undefined_font_family);
            }

            if (result_format.font_size() != fragment.format.font_size()) {
                result_format.set_font_size(TextBase::undefined_font_size);
            }

            if (result_format.valign() != fragment.format.valign()) {
                result_format.set_valign(VerticalAlignment::ALIGN_UNDEFINED);
            }
        }
    }

    if (!all_blocks_empty) {
        return result_format;
    }

    CharFormat default_format;
    default_format.set_style(FontStyle(property_default(Pid::FONT_STYLE).value<int>()));
    default_format.set_font_family(property_default(Pid::FONT_FACE).value<loia::String>());
    default_format.set_font_size(property_default(Pid::FONT_SIZE).to_double());
    default_format.set_valign(VerticalAlignment(property_default(Pid::TEXT_SCRIPT_ALIGN).to_int()));

    return default_format;
}

void TextBase::set_format(FormatId id, const FormatValue &val) {
    before_write();
    set_output_format(id, val);
    trigger_layout();
}

TextFragment::TextFragment(const loia::String &s) { text = s; }

TextFragment::TextFragment(const CharFormat &f, const loia::String &s) : format(f), text(s) {}

TextFragment TextFragment::split(int column) {
    TextFragment f;
    f.format = format;
    if (column <= 0) {
        return f;
    }

    const loia::usize idx = engrave::base::text_ops::offset_for_codepoint(text, static_cast<loia::usize>(column));
    if (idx > 0 && idx < text.size()) {
        f.text = loia::String(engrave::base::text_ops::mid(text, idx));
        text = loia::String(engrave::base::text_ops::left(text, idx));
    }
    return f;
}

int TextFragment::columns() const { return static_cast<int>(engrave::base::text_ops::codepoint_count(text)); }

//   operator ==

bool TextFragment::operator==(const TextFragment &f) const noexcept { return format == f.format && text == f.text; }

Font TextFragment::font(const ValueTextFontParams &params) const {
    Font font;

    double m = calculated_font_size(params);

    loia::String family;
    Font::Type font_type = Font::Type::UNKNOWN;
    if (format.font_family() == "ScoreText") {
        const Score *sc = params.score;
        if (params.has_symbol_scale) {
            const loia::String &font_name = sc->engraving_fonts()->font_by_name(sc->style().style_st(Sid::MUSICAL_SYMBOL_FONT))->family();
            family = engrave::base::text_ops::from_utf8(font_name);
            font_type = Font::Type::MUSIC_SYMBOL;

            m = StyleDef::default_smufl_point_size();
            m *= params.symbol_scale;
            if (params.size_spatium_dependent) {
                m *= params.spatium_scaling;
            }

            if (sc->style().style_b(Sid::DYNAMICS_OVERRIDE_FONT)) {
                const loia::String &font_name2 = sc->engraving_fonts()->font_by_name(sc->style().style_st(Sid::DYNAMICS_FONT))->family();
                family = engrave::base::text_ops::from_utf8(font_name2);
            }

            m *= params.mag;
        } else {
            family = sc->style().style_st(Sid::MUSICAL_TEXT_FONT);
            font_type = Font::Type::MUSIC_SYMBOL_TEXT;
            m = params.symbol_size;
            if (params.size_spatium_dependent) {
                m *= params.spatium_scaling;
            }
            m *= params.mag;
        }
        // check if all symbols are available
        font.set_family(family, font_type);
        FontMetrics fm(font);

        resolve_fallback(font_type, fm, family);
    } else {
        family = format.font_family();
        font_type = Font::Type::UNKNOWN;
        font.set_bold(format.bold());
        font.set_italic(format.italic());
        font.set_underline(format.underline());
        font.set_strike(format.strike());
    }

    font.set_family(family, font_type);
    LOIA_DEBUG_ASSERT(m > 0.0);

    font.set_point_size_f(m);
    return font;
}

Font TextFragment::font(const TextBase *t) const {
    ValueTextFontParams params;
    params.score = t->score();
    params.spatium_scaling = t->spatium_scaling();
    params.mag = t->mag();
    params.has_symbol_scale = t->has_symbol_scale();
    params.size_spatium_dependent = t->size_is_spatium_dependent();
    if (params.has_symbol_scale) {
        params.symbol_scale = t->get_property(Pid::MUSICAL_SYMBOLS_SCALE).to_double();
    } else {
        params.symbol_size = t->get_property(Pid::MUSIC_SYMBOL_SIZE).to_double();
    }
    return font(params);
}

double TextFragment::calculated_font_size(const ValueTextFontParams &params) const {
    double size = format.font_size();

    if (params.size_spatium_dependent) {
        size *= params.spatium_scaling;
    }
    if (format.valign() != VerticalAlignment::ALIGN_NORMAL) {
        size *= ::engrave::score::subscript_size;
    }

    LOIA_DEBUG_ASSERT(size > 0.0);
    return size * params.mag;
}

double TextFragment::calculated_font_size(const TextBase *t) const {
    ValueTextFontParams params;
    params.spatium_scaling = t->spatium_scaling();
    params.mag = t->mag();
    params.size_spatium_dependent = t->size_is_spatium_dependent();
    return calculated_font_size(params);
}

void TextFragment::resolve_fallback(engrave::base::draw::Font::Type font_type, const engrave::base::draw::FontMetrics &fm,
                                    loia::String &family) const {
    loia::Vec<char32_t> missing_chars;
    for (const auto step : loia::utf8::codepoints(text.view())) {
        if (!fm.in_font(step.cp)) {
            missing_chars.push_back(step.cp);
        }
    }

    static loia::String fallback_symbol_font_family = engrave::base::text_ops::from_utf8(fallback_symbol_font);
    static loia::String fallback_symbol_text_font_family = engrave::base::text_ops::from_utf8(fallback_symboltext_font);
    static FontMetrics fallback_symbol_fm(Font(fallback_symbol_font_family, Font::Type::MUSIC_SYMBOL));
    static FontMetrics fallback_symbol_text_fm(Font(fallback_symbol_text_font_family, Font::Type::MUSIC_SYMBOL_TEXT));

    if (font_type == Font::Type::MUSIC_SYMBOL) {
        for (char32_t missing_char : missing_chars) {
            if (fallback_symbol_fm.in_font(missing_char)) {
                family = fallback_symbol_font_family;
                return;
            }
        }
    } else {
        for (char32_t missing_char : missing_chars) {
            if (fallback_symbol_text_fm.in_font(missing_char)) {
                family = fallback_symbol_text_font_family;
                return;
            }
        }
    }
}

double TextBlock::xpos(loia::usize column, const TextBase *t) const {
    loia::usize col = 0;
    for (const TextFragment &f : fragments_) {
        if (column == col) {
            return f.pos.x();
        }
        const loia::usize frag_cols = engrave::base::text_ops::codepoint_count(f.text);
        if (column <= col + frag_cols) {
            FontMetrics fm(f.font(t));
            const loia::usize idx = engrave::base::text_ops::offset_for_codepoint(f.text, column - col);
            return f.pos.x() + fm.width(engrave::base::text_ops::left(f.text, idx));
        }
        col += frag_cols;
    }
    return shape_.bbox().x();
}

const TextFragment *TextBlock::fragment(int column) const {
    if (fragments_.empty() || column < 0) {
        return nullptr;
    }
    int col = 0;
    for (const TextFragment &f : fragments_) {
        const int frag_cols = static_cast<int>(engrave::base::text_ops::codepoint_count(f.text));
        if (column < col + frag_cols) {
            return &f;
        }
        col += frag_cols;
    }
    if (column == col) {
        return &fragments_.back();
    }
    return nullptr;
}

loia::usize TextBlock::columns() const {
    loia::usize col = 0;
    for (const TextFragment &f : fragments_) {
        col += engrave::base::text_ops::codepoint_count(f.text);
    }
    return col;
}

void TextBlock::insert(loia::usize column, const CharFormat &format, const loia::String &s) {
    int rcol, ridx;
    remove_empty_fragment(); // since we are going to write text, we don't need an empty fragment to hold format info. if such exists, delete it
    auto i = fragment(static_cast<int>(column), &rcol, &ridx);
    if (i != fragments_.end()) {
        if (!(i->format == format)) {
            if (rcol == 0) {
                fragments_.insert(i, TextFragment(format, s));
            } else {
                TextFragment f2 = i->split(rcol);
                i = fragments_.insert(i + 1, TextFragment(format, s));
                fragments_.insert(i + 1, loia::move(f2));
            }
        } else {
            engrave::base::text_ops::insert_at(i->text, static_cast<loia::usize>(ridx), s);
        }
    } else {
        append(format, s);
    }
}

void TextBlock::append(const CharFormat &format, const loia::String &s) {
    if (!fragments_.empty() && fragments_.back().format == format) {
        fragments_.back().text.append(s);
    } else {
        fragments_.emplace_back(format, s);
    }
}

// Preserve per-line formatting (most importantly font size) on empty lines.
void TextBlock::insert_empty_fragment_if_needed(const CharFormat &format) {
    if (fragments_.size() == 0 || fragments_.front().text.empty()) {
        fragments_.insert(fragments_.begin(), TextFragment(format, ""));
    }
}

void TextBlock::remove_empty_fragment() {
    if (fragments_.size() > 0 && fragments_.front().text.empty()) {
        fragments_.pop_back();
    }
}

//    inputs:
//      column is the column relative to the start of the TextBlock.
//    outputs:
//      rcol will be the column relative to the start of the TextFragment that the input column is in.
//      ridx is the code unit offset from the start of that TextFragment.
//

TextFragments::iterator TextBlock::fragment(int column, int *rcol, int *ridx) {
    int col = 0;
    for (auto it = fragments_.begin(); it != fragments_.end(); ++it) {
        *rcol = 0;
        *ridx = 0;
        for (const auto step : loia::utf8::codepoints(it->text.view())) {
            if (col == column) {
                *ridx = static_cast<int>(step.pos);
                return it;
            }
            ++col;
            ++*rcol;
        }
        *ridx = static_cast<int>(it->text.size());
    }
    return fragments_.end();
}

void TextBlock::change_format(FormatId id, const FormatValue &data, int start, int n) {
    int col = 0;
    for (auto i = fragments_.begin(); i != fragments_.end(); ++i) {
        int columns = i->columns();
        if (start + n <= col) {
            if (columns == 0) {
                // still apply the format change. Otherwise we have deviating formats for e. g. empty lines
                // otherwise we have Issue #19571
                i->change_format(id, data);
            }
            break;
        }
        if (start >= col + columns) {
            col += i->columns();
            continue;
        }
        int end_col = col + columns;

        if ((start <= col) && (start < end_col) && ((start + n) < end_col)) {
            // left
            TextFragment f = i->split(start + n - col);
            i->change_format(id, data);
            i = fragments_.insert(i + 1, loia::move(f));
        } else if (start > col && ((start + n) < end_col)) {
            // middle
            TextFragment lf = i->split(start + n - col);
            TextFragment mf = i->split(start - col);
            mf.change_format(id, data);
            i = fragments_.insert(i + 1, loia::move(mf));
            i = fragments_.insert(i + 1, loia::move(lf));
        } else if (start > col) {
            // right
            TextFragment f = i->split(start - col);
            f.change_format(id, data);
            i = fragments_.insert(i + 1, loia::move(f));
        } else {
            if (id == FormatId::FONT_FAMILY && i->format.font_family() == "ScoreText") {
                void(0); // do nothing, we need to leave that as is
            } else {
                // complete fragment
                i->change_format(id, data);
            }
        }
        col = end_col;
    }
}

FormatValue CharFormat::format_value(FormatId id) const {
    switch (id) {
        case FormatId::BOLD: return bold();
        case FormatId::ITALIC: return italic();
        case FormatId::UNDERLINE: return underline();
        case FormatId::STRIKE: return strike();
        case FormatId::VALIGN: return static_cast<int>(valign());
        case FormatId::FONT_SIZE: return font_size();
        case FormatId::FONT_FAMILY: return font_family();
    }

    return FormatValue();
}

void CharFormat::set_format_value(FormatId id, const FormatValue &val) {
    switch (id) {
        case FormatId::BOLD: set_bold(loia::get<bool>(val)); break;
        case FormatId::ITALIC: set_italic(loia::get<bool>(val)); break;
        case FormatId::UNDERLINE: set_underline(loia::get<bool>(val)); break;
        case FormatId::STRIKE: set_strike(loia::get<bool>(val)); break;
        case FormatId::VALIGN: valign_ = static_cast<VerticalAlignment>(loia::get<int>(val)); break;
        case FormatId::FONT_SIZE: font_size_ = loia::get<double>(val); break;
        case FormatId::FONT_FAMILY: font_family_ = loia::get<loia::String>(val); break;
    }
}

void TextFragment::change_format(FormatId id, const FormatValue &data) { format.set_format_value(id, data); }

// Temporary source runs encode symbol IDs in supplementary private-use scalars.
// They are serialized back to <sym> names, never measured or published as glyphs.
static constexpr char32_t source_symbol_base = 0xF0000;
static_assert(static_cast<char32_t>(SymId::LAST_SYM) < 0xFFFE);

TextBase::TextBase(const ElementType &type, EngravingObject *parent, TextStyleType tid, ElementFlags f) : EngravingItem(type, parent, f) {
    text_line_spacing_ = 1.0;
    text_style_type_ = tid;
    bg_color_ = Color::transparent;
    frame_color_ = Color::black;
    align_ = {AlignH::LEFT, AlignV::TOP};
    frame_type_ = FrameType::NO_FRAME;
    frame_width_ = 0.1_sp;
    padding_width_ = 0.2_sp;
    frame_round_ = 0_sp;

    init_base_format();
}

TextBase::TextBase(const ElementType &type, EngravingObject *parent, ElementFlags f) : TextBase(type, parent, TextStyleType::DEFAULT, f) {}

TextBase::TextBase(const TextBase &st) : TextBase(st.type(), st) {}

TextBase::TextBase(ElementType type, const TextBase &st) : EngravingItem(type, st) {
    base_format_ = st.base_format_;
    text_ = st.text_;
    layout_to_parent_width_ = st.layout_to_parent_width_;

    text_style_type_ = st.text_style_type_;
    text_line_spacing_ = st.text_line_spacing_;
    bg_color_ = st.bg_color_;
    frame_color_ = st.frame_color_;
    align_ = st.align_;
    frame_type_ = st.frame_type_;
    frame_width_ = st.frame_width_;
    padding_width_ = st.padding_width_;
    frame_round_ = st.frame_round_;
    position_ = st.position_;
    symbol_size_ = st.symbol_size_;
    symbol_scale_ = st.symbol_scale_;

    voice_assignment_ = st.voice_assignment_;
    direction_ = st.direction_;
    center_between_staves_ = st.center_between_staves_;
    anchor_to_end_of_previous_ = st.anchor_to_end_of_previous_;
    if (is_tx_snapshot_active()) {
        is_text_linked_to_master_value = st.is_text_linked_to_master_value;
        text_angle_ = st.text_angle_;
    }
}

TextBase::~TextBase() = default;

StyledText::StyledText(loia::StrView plain) { append_text(plain); }

StyledText::StyledText(const StyledText &other) : plain_(other.plain_) {
    if (other.rich_) rich_ = loia::make_box<RichData>(**other.rich_);
}

StyledText &StyledText::operator=(const StyledText &other) {
    if (this != &other) *this = StyledText(other);
    return *this;
}

bool StyledText::operator==(const StyledText &other) const {
    if (is_plain() != other.is_plain()) return false;
    return is_plain() ? plain_ == other.plain_ : **rich_ == **other.rich_;
}

StyledText::RichData &StyledText::promote() {
    if (!rich_) {
        rich_ = loia::make_box<RichData>();
        if (!plain_.empty()) (*rich_)->runs.push_back(TextRun{loia::move(plain_)});
    }
    return **rich_;
}

void StyledText::push(TextRun run) {
    auto &data = promote();
    run.style = static_cast<loia::u32>(data.styles.size());
    data.runs.push_back(loia::move(run));
}

void StyledText::append_text(loia::StrView text) {
    while (!text.empty()) {
        const auto line = text.find('\n');
        const auto part = text.substr(0, line.value_or(text.size()));
        if (!part.empty()) {
            if (!rich_) {
                plain_.append(part);
            } else {
                auto &data = **rich_;
                if (!data.runs.empty() && data.runs.back().kind == TextRunKind::TEXT &&
                    (data.spellings.empty() || data.spellings.back().run + 1 != data.runs.size())) {
                    data.runs.back().text.append(part);
                } else
                    push(TextRun{loia::String(part)});
            }
        }
        if (!line) break;
        push(TextRun{{}, SymId::NO_SYM, TextRunKind::BREAK});
        text.remove_prefix(*line + 1);
    }
}

void StyledText::append_symbol(SymId id) {
    if (id != SymId::NO_SYM) push(TextRun{{}, id, TextRunKind::SYMBOL});
}

void StyledText::replace_with_symbols(loia::usize index, loia::usize start, loia::usize count, loia::Span<const SymId> symbols) {
    auto &data = promote();
    auto &runs = data.runs;
    const auto style = runs[index].style;
    const auto text = loia::move(runs[index].text);
    loia::Vec<TextRun> replacement;
    if (start) replacement.push_back({loia::String(text.view().substr(0, start)), SymId::NO_SYM, TextRunKind::TEXT, style});
    for (SymId symbol : symbols) replacement.push_back({{}, symbol, TextRunKind::SYMBOL, style});
    if (start + count < text.size())
        replacement.push_back({loia::String(text.view().substr(start + count)), SymId::NO_SYM, TextRunKind::TEXT, style});
    runs.erase(runs.begin() + index);
    for (loia::usize i = 0; i < replacement.size(); ++i) runs.insert(runs.begin() + index + i, loia::move(replacement[i]));
    // A replaced entity no longer spells the edited run. Keep later references
    // attached to their original content as the run indices shift.
    for (loia::usize i = data.spellings.size(); i > 0; --i) {
        auto &entry = data.spellings[i - 1];
        if (entry.run < index) break;
        if (entry.run == index) {
            data.spellings.erase(data.spellings.begin() + i - 1);
            break;
        }
        entry.run = entry.run - 1 + replacement.size();
    }
}

void StyledText::append(const StyledText &other) {
    if (this == &other) return append(StyledText(other));
    if (other.is_plain()) return append_text(other.plain_view());
    auto &data = promote();
    const auto start = data.runs.size();
    const auto offset = static_cast<loia::u32>(data.styles.size());
    for (const auto &style : (*other.rich_)->styles) data.styles.push_back(style);
    for (auto run : other.runs()) {
        run.style += offset;
        data.runs.push_back(loia::move(run));
    }
    for (const auto &entry : (*other.rich_)->spellings) data.spellings.push_back({start + entry.run, entry.source});
}

const TextRunStyle &StyledText::style(const TextRun &run) const {
    static const TextRunStyle inherited;
    return run.style ? (*rich_)->styles[run.style - 1] : inherited;
}

CharFormat TextRunStyle::resolve(const CharFormat &base) const {
    auto fmt = base;
    fmt.set_style(static_cast<FontStyle>((int(base.style()) & ~int(specified)) | int(enabled)));
    if (script != VerticalAlignment::ALIGN_UNDEFINED) fmt.set_valign(script);
    if (size) fmt.set_font_size(*size);
    if (face) fmt.set_font_family(*face);
    if (color) fmt.set_text_color(*color);
    return fmt;
}

static loia::String decode_reference(loia::StrView token) {
    if (token == "lt") return "<";
    if (token == "gt") return ">";
    if (token == "amp") return "&";
    if (token == "quot") return "\"";
    if (token == "apos") return "'";
    if (!token.starts_with('#')) return {};
    token.remove_prefix(1);
    const bool hex = token.starts_with('x') || token.starts_with('X');
    if (hex) token.remove_prefix(1);
    loia::u32 cp = 0;
    for (char ch : token) {
        cp *= hex ? 16u : 10u;
        if (ch >= '0' && ch <= '9')
            cp += ch - '0';
        else if (hex && ch >= 'a' && ch <= 'f')
            cp += 10 + ch - 'a';
        else if (hex && ch >= 'A' && ch <= 'F')
            cp += 10 + ch - 'A';
        else
            return {};
        if (cp > 0x10FFFFu) return {};
    }
    if (!cp || (cp >= 0xD800 && cp <= 0xDFFF)) return {};
    return engrave::base::text_ops::from_ucs4(cp);
}

struct StyleNesting {
    loia::Array<loia::usize, 4> depth{};
    loia::Vec<VerticalAlignment> scripts;
};

static bool apply_style_tag(loia::StrView tag, TextRunStyle &style, StyleNesting &nesting) {
    const bool close = tag.starts_with('/');
    if (close) tag.remove_prefix(1);
    FontStyle flag = FontStyle::NORMAL;
    if (tag == "b")
        flag = FontStyle::BOLD;
    else if (tag == "i")
        flag = FontStyle::ITALIC;
    else if (tag == "u")
        flag = FontStyle::UNDERLINE;
    else if (tag == "s")
        flag = FontStyle::STRIKE;
    else if (tag == "sup" || tag == "sub") {
        if (!close)
            nesting.scripts.push_back(tag == "sup" ? VerticalAlignment::ALIGN_SUPER_SCRIPT : VerticalAlignment::ALIGN_SUB_SCRIPT);
        else if (!nesting.scripts.empty())
            nesting.scripts.pop_back();
        style.script = nesting.scripts.empty() ? VerticalAlignment::ALIGN_NORMAL : nesting.scripts.back();
        return true;
    } else if (!close && tag.starts_with("font ")) {
        auto attribute = [&](loia::StrView key) -> loia::Optional<loia::StrView> {
            const auto pos = tag.find(key);
            if (!pos) return loia::nullopt;
            const auto tail = tag.substr(*pos + key.size());
            const auto end = tail.find('"');
            if (!end) return loia::nullopt;
            return tail.substr(0, *end);
        };
        if (auto v = attribute(" size=\"")) style.size = engrave::base::text_ops::to_double(*v);
        if (auto v = attribute(" face=\"")) style.face = TextBase::un_escape(loia::String(*v));
        if (auto v = attribute(" color=\"")) style.color = Color::from_string(*v);
        return true;
    } else
        return false;
    style.specified = style.specified + flag;
    auto &depth = nesting.depth[tag == "b" ? 0 : tag == "i" ? 1 : tag == "u" ? 2 : 3];
    if (!close)
        ++depth;
    else if (depth)
        --depth;
    style.enabled = depth ? style.enabled + flag : style.enabled - flag;
    return true;
}

StyledText parse_rich_text_xml(loia::StrView source) {
    if (!source.find_first_of("<&>\"")) return StyledText(source);
    StyledText result;
    TextRunStyle style;
    StyleNesting nesting;
    while (!source.empty()) {
        const auto pos = source.find_first_of("<&>\"").value_or(source.size());
        result.append_text(source.substr(0, pos));
        source.remove_prefix(pos);
        if (source.empty()) break;
        if (source.starts_with('<')) {
            const auto end = source.find('>');
            if (!end) {
                result.push(TextRun{loia::String(source), SymId::NO_SYM, TextRunKind::OPAQUE});
                break;
            }
            const auto raw = source.substr(0, *end + 1);
            const auto tag = source.substr(1, *end - 1);
            source.remove_prefix(*end + 1);
            if (tag == "sym") {
                const auto next = source.find('<');
                if (next && source.substr(*next).starts_with("</sym>")) {
                    const auto name = source.substr(0, *next);
                    const auto id = SymNames::sym_id_by_name(name);
                    TextRun run{{}, id, TextRunKind::SYMBOL};
                    if (id == SymId::NO_SYM || SymNames::name_for_sym_id(id) != name) run.text = loia::String(name);
                    result.push(loia::move(run));
                    source.remove_prefix(*next + 6);
                    continue;
                }
            }
            if (apply_style_tag(tag, style, nesting)) {
                result.promote().styles.push_back(style);
                result.push(TextRun{loia::String(tag), SymId::NO_SYM, TextRunKind::FORMAT});
            } else {
                result.push(TextRun{loia::String(raw), SymId::NO_SYM, TextRunKind::OPAQUE});
            }
            continue;
        }
        const auto count = source.starts_with('&') ? source.find(';').value_or(source.size() - 1) + 1 : 1;
        const auto spelling = source.substr(0, count);
        loia::String decoded = spelling.starts_with('&') ?
                                   (spelling.ends_with(';') ? decode_reference(spelling.substr(1, count - 2)) : loia::String()) :
                                   loia::String(spelling);
        if (engrave::base::text_ops::xml_escape(decoded.view()) != spelling) {
            auto &data = result.promote();
            data.spellings.push_back({data.runs.size(), loia::String(spelling)});
            if (decoded == "\n")
                result.push(TextRun{{}, SymId::NO_SYM, TextRunKind::BREAK});
            else
                result.push(TextRun{loia::move(decoded)});
        } else {
            result.append_text(decoded.view());
        }
        source.remove_prefix(count);
    }
    return result;
}

loia::String serialize_rich_text_xml(const StyledText &text) {
    if (text.is_plain()) return engrave::base::text_ops::xml_escape(text.plain_view());
    loia::String out;
    const auto &spellings = (*text.rich_)->spellings;
    loia::usize next = 0;
    const auto runs = text.runs();
    for (loia::usize i = 0; i < runs.size(); ++i) {
        if (next < spellings.size() && spellings[next].run == i) {
            out += spellings[next++].source;
            continue;
        }
        const auto &run = runs[i];
        switch (run.kind) {
            case TextRunKind::TEXT: out += engrave::base::text_ops::xml_escape(run.text.view()); break;
            case TextRunKind::BREAK: out += '\n'; break;
            case TextRunKind::FORMAT: out += "<" + run.text + ">"; break;
            case TextRunKind::OPAQUE: out += run.text; break;
            case TextRunKind::SYMBOL:
                out += "<sym>";
                if (!run.text.empty())
                    out += run.text;
                else if (run.symbol != SymId::NO_SYM)
                    out += SymNames::name_for_sym_id(run.symbol);
                out += "</sym>";
                break;
        }
    }
    return out;
}

static char32_t symbol_code(const Score *score, SymId id, bool source_only) {
    if (source_only || !score) return source_symbol_base + static_cast<char32_t>(id);
    if (id == SymId::SPACE) return U' ';
    const auto font = score->engraving_font();
    return font->is_valid(id) ? font->sym_code(id) : score->engraving_fonts()->fallback_font()->sym_code(id);
}

loia::usize StyledText::size_hint() const {
    loia::usize size = plain_.size();
    for (const auto &run : runs()) size += run.text.size() + 1;
    return size;
}

static loia::String normalize_tabs(loia::String value) {
    if (value.contains('\t')) engrave::base::text_ops::replace_in_place(value, "\t", " ");
    return value;
}

loia::String StyledText::plain_text(const Score *score, bool source_only) const {
    if (is_plain()) return normalize_tabs(plain_);
    loia::String out;
    for (const auto &run : runs()) {
        if (run.kind == TextRunKind::TEXT)
            out += run.text;
        else if (run.kind == TextRunKind::BREAK)
            out += '\n';
        else if (run.symbol != SymId::NO_SYM)
            loia::utf8::append(out, symbol_code(score, run.symbol, source_only));
    }
    return normalize_tabs(loia::move(out));
}

void StyledText::create_blocks(const Score *score, const CharFormat &base, loia::Vec<TextBlock> &blocks, bool source_only) const {
    blocks.clear();
    blocks.emplace_back();
    if (is_plain()) {
        if (!plain_.empty()) blocks.back().append(base, normalize_tabs(plain_));
        return;
    }
    for (const auto &run : runs()) {
        if (run.kind == TextRunKind::FORMAT || run.kind == TextRunKind::OPAQUE) continue;
        auto format = style(run).resolve(base);
        auto &block = blocks.back();
        if (run.kind == TextRunKind::BREAK) {
            if (block.fragments().empty()) block.insert_empty_fragment_if_needed(format);
            block.set_eol(true);
            blocks.emplace_back().insert_empty_fragment_if_needed(format);
        } else if (run.kind == TextRunKind::TEXT && !run.text.empty()) {
            block.remove_empty_fragment();
            block.append(format, normalize_tabs(run.text));
        } else if (run.symbol != SymId::NO_SYM) {
            block.remove_empty_fragment();
            format.set_font_family("ScoreText");
            block.append(format, engrave::base::text_ops::from_ucs4(symbol_code(score, run.symbol, source_only)));
        }
    }
}

void layout_text_frame(const Font &base_font, FrameType frame_type, Spatium frame_width, Spatium padding_width, double spatium_value,
                       loia::usize rows, const RectF &content_bbox, RectF &frame_out, RectF &bbox_out) {
    if (content_bbox.width() <= 1.0 || content_bbox.height() < 1.0) {
        FontMetrics fm(base_font);
        double ch = fm.ascent();
        double cw = fm.width('n');
        frame_out = RectF(0.0, -ch, cw, ch);
    } else {
        frame_out = content_bbox;
    }

    if (frame_type == FrameType::RECTANGLE) {
        if (frame_out.height() > frame_out.width() && rows == 1) {
            double w = frame_out.height() - frame_out.width();
            frame_out.adjust(-w * .5, 0.0, w * .5, 0.0);
        }
    } else if (frame_type == FrameType::CIRCLE) {
        if (frame_out.width() > frame_out.height()) {
            frame_out.set_top(frame_out.y() + (frame_out.width() - frame_out.height()) * -.5);
            frame_out.set_height(frame_out.width());
        } else {
            frame_out.set_left(frame_out.x() + (frame_out.height() - frame_out.width()) * -.5);
            frame_out.set_width(frame_out.height());
        }
    }
    double w = (padding_width + frame_width * .5f).val() * spatium_value;
    frame_out.adjust(-w, -w, w, w);
    w = 0.5 * frame_width.val() * spatium_value;
    bbox_out = frame_out.adjusted(-w, -w, w, w);
}

//    create layout from text
void TextBase::create_blocks() { create_blocks(mutldata()); }

void TextBase::create_blocks(LayoutData *ldata, bool source_only, const StyledText *display_text) const {
    const auto &source = display_text ? *display_text : text_;
    source.create_blocks(score(), base_format_, ldata->blocks, source_only);
    ldata->layout_invalid = false;
}

void TextBase::layout_frame() { layout_frame(mutldata()); }

void TextBase::layout_frame(LayoutData *ldata) const {
    RectF bbox;
    layout_text_frame(font(), frame_type_, frame_width_, padding_width_, spatium(), ldata->rows(), ldata->bbox(), ldata->frame, bbox);
    ldata->set_bbox(bbox);
}

double TextBase::line_spacing() const { return font_metrics().line_spacing(); }

double TextBase::line_height() const { return font_metrics().height(); }

double TextBase::base_line_impl() const { return font_metrics().ascent(); }

FontStyle TextBase::font_style() const {
    if (is_harmony()) {
        return static_cast<const Harmony *>(this)->font_style_impl();
    }
    return base_format_.style();
}

loia::String TextBase::family() const {
    if (is_harmony()) {
        return static_cast<const Harmony *>(this)->family_impl();
    }
    return base_format_.font_family();
}

double TextBase::size() const {
    if (is_harmony()) {
        return static_cast<const Harmony *>(this)->size_impl();
    }
    return base_format_.font_size();
}

void TextBase::set_font_style(const FontStyle &val) {
    before_write();
    if (is_harmony()) {
        static_cast<Harmony *>(this)->set_font_style_impl(val);
        return;
    }
    set_format(FormatId::BOLD, val & FontStyle::BOLD);
    set_format(FormatId::ITALIC, val & FontStyle::ITALIC);
    set_format(FormatId::UNDERLINE, val & FontStyle::UNDERLINE);
    set_format(FormatId::STRIKE, val & FontStyle::STRIKE);
}

void TextBase::set_family(const loia::String &val) {
    before_write();
    if (is_harmony()) {
        static_cast<Harmony *>(this)->set_family_impl(val);
        return;
    }
    set_format(FormatId::FONT_FAMILY, val);
}

void TextBase::set_size(const double &val) {
    before_write();
    if (is_harmony()) {
        static_cast<Harmony *>(this)->set_size_impl(val);
        return;
    }
    set_format(FormatId::FONT_SIZE, val);
}

void TextBase::set_output_format(FormatId id, const FormatValue &value) {
    before_write();
    if (!empty()) {
        LayoutData blocks;
        create_blocks(&blocks, true);
        bool changed = false;
        for (auto &block : blocks.blocks) {
            for (const auto &fragment : block.fragments()) {
                if (id == FormatId::FONT_FAMILY && fragment.format.font_family() == "ScoreText") continue;
                changed |= fragment.format.format_value(id) != value;
            }
            block.change_format(id, value, 0, static_cast<int>(block.columns()));
        }
        base_format_.set_format_value(id, value);
        // Keep authored markup (including symbol/font boundaries) for a no-op.
        if (changed) {
            CharFormat defaults;
            defaults.set_font_family(property_default(Pid::FONT_FACE).value<loia::String>());
            defaults.set_font_size(property_default(Pid::FONT_SIZE).to_real());
            defaults.set_style(static_cast<FontStyle>(property_default(Pid::FONT_STYLE).to_int()));
            set_styled_text(formatted_text(blocks, loia::move(defaults)));
        }
    } else {
        base_format_.set_format_value(id, value);
    }
}

void TextBase::set_display_blocks(const LayoutData &source) {
    before_write();
    set_styled_text(formatted_text(source, base_format_));
}

// Rebuild source runs after an explicit format edit. The stack preserves
// nesting when one attribute ends before a more recently opened attribute.
StyledText TextBase::formatted_text(const LayoutData &source, CharFormat base, bool strip_style, bool strip_size, bool strip_face) const {
    StyledText result;
    TextRunStyle delta;
    auto emit = [&](loia::String name) {
        result.promote().styles.push_back(delta);
        result.push(TextRun{loia::move(name), SymId::NO_SYM, TextRunKind::FORMAT});
    };

    struct Tag {
        loia::StrView name;
        FontStyle flag = FontStyle::NORMAL;
        VerticalAlignment script = VerticalAlignment::ALIGN_NORMAL;
    };

    constexpr Tag tags[] = {{"b", FontStyle::BOLD}, {"i", FontStyle::ITALIC}, {"u", FontStyle::UNDERLINE}, {"s", FontStyle::STRIKE}};
    loia::Vec<Tag> stack;
    auto push = [&](Tag tag) {
        if (tag.flag != FontStyle::NORMAL) {
            delta.specified = delta.specified + tag.flag;
            delta.enabled = delta.enabled + tag.flag;
        } else
            delta.script = tag.script;
        stack.push_back(tag);
        emit(loia::String(tag.name));
    };
    auto pop = [&] {
        auto tag = stack.back();
        stack.pop_back();
        if (tag.flag != FontStyle::NORMAL)
            delta.enabled = delta.enabled - tag.flag;
        else
            delta.script = VerticalAlignment::ALIGN_NORMAL;
        emit(loia::String("/") + tag.name);
        return tag;
    };
    auto close = [&](loia::StrView name) {
        loia::Vec<Tag> reopen;
        while (!stack.empty()) {
            const auto tag = pop();
            if (tag.name == name) break;
            reopen.push_back(tag);
        }
        for (const auto &tag : reopen) push(tag);
    };
    if (!strip_style) {
        FontStyle shared = base.style();
        for (const auto &block : source.blocks) {
            for (const auto &fragment : block.fragments()) shared = static_cast<FontStyle>(int(shared) & int(fragment.format.style()));
        }
        for (const auto &tag : tags)
            if ((base.style() & tag.flag) && !(shared & tag.flag)) push(tag);
    }
    for (const auto &block : source.blocks) {
        for (const auto &fragment : block.fragments()) {
            if ((strip_style || strip_size || strip_face) && fragment.text.empty()) continue;
            const auto &format = fragment.format;
            if (!strip_style) {
                for (const auto &tag : tags) {
                    if ((base.style() & tag.flag) == (format.style() & tag.flag)) continue;
                    if (format.style() & tag.flag)
                        push(tag);
                    else
                        close(tag.name);
                }
            }
            if (!strip_size && format.font_size() != base.font_size()) {
                delta.size = format.font_size();
                emit(engrave::base::text_ops::arg("font size=\"%1\"/", format.font_size()));
            }
            if (!strip_face && format.font_family() != base.font_family() &&
                (format.font_family() != "ScoreText" || strip_style || strip_size)) {
                delta.face = format.font_family();
                emit(engrave::base::text_ops::arg("font face=\"%1\"/", TextBase::escape(format.font_family())));
            }
            if (format.text_color().is_valid() && format.text_color() != base.text_color()) {
                delta.color = format.text_color();
                emit(engrave::base::text_ops::arg("font color=\"%1\"/", format.text_color().to_string()));
            }
            if (format.valign() != base.valign()) {
                if (base.valign() == VerticalAlignment::ALIGN_SUPER_SCRIPT) close("sup");
                if (base.valign() == VerticalAlignment::ALIGN_SUB_SCRIPT) close("sub");
                if (format.valign() == VerticalAlignment::ALIGN_SUPER_SCRIPT) push({"sup", FontStyle::NORMAL, format.valign()});
                if (format.valign() == VerticalAlignment::ALIGN_SUB_SCRIPT) push({"sub", FontStyle::NORMAL, format.valign()});
            }
            if (format.font_family() == "ScoreText") {
                for (const auto step : loia::utf8::codepoints(fragment.text.view())) {
                    if (step.cp >= source_symbol_base && step.cp <= source_symbol_base + static_cast<char32_t>(SymId::LAST_SYM))
                        result.append_symbol(static_cast<SymId>(step.cp - source_symbol_base));
                    else
                        result.append_text(engrave::base::text_ops::from_ucs4(step.cp));
                }
            } else
                result.append_text(fragment.text.view());
            base = format;
        }
        if (block.eol()) result.append_text("\n");
    }
    while (!stack.empty()) pop();
    return result;
}

// The rendered blocks of these items can contain generated display text.
static bool has_display_text(const TextBase &item) { return item.is_capo() || item.is_measure_number() || item.is_harp_pedal_diagram(); }

void TextBase::set_plain_text(PlainText text) {
    before_write();
    if (is_harmony()) {
        static_cast<Harmony *>(this)->set_plain_text_impl(text);
        return;
    }
    if (is_tempo_text()) {
        static_cast<TempoText *>(this)->set_plain_text_impl(text);
        return;
    }
    if (is_dynamic()) {
        static_cast<Dynamic *>(this)->set_plain_text_impl(text);
        return;
    }
    set_plain_text_impl(text);
}

void TextBase::set_plain_text_impl(PlainText text) {
    before_write();
    set_styled_text(StyledText(text.value));
}

engrave::Result<void> TextBase::set_rich_text(RichText text) {
    before_write();
    if (!engrave::base::is_valid_xml_fragment(text.value)) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "rich text must be a valid XML fragment"});
    }
    set_property(Pid::TEXT, PropertyValue(loia::String(text.value)));
    return {};
}

loia::String rich_to_plain(loia::StrView rich, const Score *score) {
    if (rich.empty()) return {};
    const auto parsed = parse_rich_text_xml(rich);
    if (parsed.is_plain()) return score ? parsed.plain_text(score) : loia::String(parsed.plain_view());
    loia::String out;
    for (const auto &run : parsed.runs()) {
        if (run.kind == TextRunKind::TEXT) out += run.text;
        if (run.kind == TextRunKind::BREAK) out += '\n';
        if (run.kind == TextRunKind::SYMBOL) {
            if (run.symbol == SymId::KEYBOARD_PEDAL_PED)
                out += "Ped.";
            else if (run.symbol == SymId::KEYBOARD_PEDAL_UP)
                out += "*";
            else if (run.symbol == SymId::KEYBOARD_PEDAL_PARENS_LEFT)
                out += "(";
            else if (run.symbol == SymId::KEYBOARD_PEDAL_PARENS_RIGHT)
                out += ")";
            else if (run.symbol == SymId::KEYBOARD_PEDAL_SOST)
                out += "Sost.";
            else if (run.symbol == SymId::KEYBOARD_PEDAL_S)
                out += "S";
            else if (run.symbol == SymId::KEYBOARD_PEDAL_P)
                out += "P";
            else if (run.symbol == SymId::KEYBOARD_PEDAL_E)
                out += "e";
            else if (run.symbol == SymId::KEYBOARD_PEDAL_D)
                out += "d";
            else if (run.symbol == SymId::KEYBOARD_PEDAL_DOT)
                out += ".";
            else if (score && run.symbol != SymId::NO_SYM)
                loia::utf8::append(out, symbol_code(score, run.symbol, false));
            else if (!score && !run.text.empty())
                out += run.text;
            else if (!score && run.symbol != SymId::NO_SYM)
                out += SymNames::name_for_sym_id(run.symbol);
        }
    }
    return score ? normalize_tabs(loia::move(out)) : loia::move(out);
}

void TextBase::set_xml_text(const loia::String &s) {
    before_write();
    set_styled_text(parse_rich_text_xml(s.view()));
}

void TextBase::set_styled_text(StyledText text) {
    before_write();
    if (is_mm_rest_range()) {
        const auto brackets = static_cast<MMRestRange *>(this)->bracket_type();
        if (brackets != MMRestRangeBracketType::NONE) {
            const bool square = brackets == MMRestRangeBracketType::BRACKETS;
            StyledText wrapped(square ? "[" : "(");
            wrapped.append(text);
            wrapped.append_text(square ? "]" : ")");
            text = loia::move(wrapped);
        }
    }
    text_ = loia::move(text);
    mutldata()->blocks.clear();
    mutldata()->layout_invalid = true;
}

void TextBase::check_custom_formatting() {
    // Record authored property flags once, at the import boundary.
    for (const auto &run : text_.runs()) {
        if (run.kind != TextRunKind::FORMAT) continue;
        const auto &style = text_.style(run);
        if (style.face && *style.face != property_default(Pid::FONT_FACE).value<loia::String>())
            set_property_flags(Pid::FONT_FACE, PropertyFlags::UNSTYLED);
        if (style.size) set_property_flags(Pid::FONT_SIZE, PropertyFlags::UNSTYLED);
        if (style.enabled != FontStyle::NORMAL) set_property_flags(Pid::FONT_STYLE, PropertyFlags::UNSTYLED);
    }
}

/*
 Return the text as a single list of TextFragment
 Used by the MusicXML formatted export to avoid parsing the xml text format
 */

loia::Vec<TextFragment> TextBase::fragment_list() const {
    loia::Vec<TextFragment> res;

    LayoutData source;
    const LayoutData *data = (has_display_text(*this) || LayoutReadBarrier::active()) ? nullptr : ldata();
    if (!data || data->layout_invalid) {
        create_blocks(&source, has_display_text(*this));
        data = &source;
    }
    for (const TextBlock &block : data->blocks) {
        for (const TextFragment &f : block.fragments()) {
            /* TODO TBD
            if (f.text.empty())                     // skip empty fragments, not to
                  continue;                           // insert extra HTML formatting
             */
            res.push_back(f);
        }
        if (block.eol() && !block.fragments().empty()) {
            // simply append a newline once to the final fragment of the block
            res.back().text += "\n";
        }
    }
    return res;
}

//    return plain text with symbols

loia::String TextBase::plain_text() const { return text_.plain_text(score(), has_display_text(*this)); }

loia::String TextBase::un_escape(loia::String s) {
    engrave::base::text_ops::replace_in_place(s, "&lt;", "<");
    engrave::base::text_ops::replace_in_place(s, "&gt;", ">");
    engrave::base::text_ops::replace_in_place(s, "&apos;", "'");
    engrave::base::text_ops::replace_in_place(s, "&quot;", "\"");
    engrave::base::text_ops::replace_in_place(s, "&amp;", "&");
    return s;
}

loia::String TextBase::escape(loia::String s) {
    engrave::base::text_ops::replace_in_place(s, "&", "&amp;");
    engrave::base::text_ops::replace_in_place(s, "<", "&lt;");
    engrave::base::text_ops::replace_in_place(s, ">", "&gt;");
    engrave::base::text_ops::replace_in_place(s, "'", "&apos;");
    engrave::base::text_ops::replace_in_place(s, "\"", "&quot;");
    return s;
}

Font TextBase::font() const {
    double m = size();
    if (size_is_spatium_dependent()) {
        m *= spatium() / default_spatium();
    }
    Font f(family(), Font::Type::UNKNOWN);
    f.set_point_size_f(m);
    f.set_bold(bold());
    f.set_italic(italic());
    if (underline()) {
        f.set_underline(underline());
    }
    if (strike()) {
        f.set_strike(strike());
    }

    return f;
}

FontMetrics TextBase::font_metrics() const { return FontMetrics(font()); }

bool TextBase::is_property_linked_to_master_impl(Pid id) const {
    if (property_group(id) == PropertyGroup::TEXT) {
        return is_text_linked_to_master();
    }

    return EngravingItem::is_property_linked_to_master_impl(id);
}

bool TextBase::is_unlinked_from_master_impl() const {
    const EngravingItem *parent = ownership_parent_item();
    if (parent && parent->is_unlinked_from_master()) {
        return true;
    }

    return !get_property(Pid::TEXT_LINKED_TO_MASTER).to_bool() || EngravingItem::is_unlinked_from_master_impl();
}

PropertyValue TextBase::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::TEXT_STYLE: return text_style_type();
        case Pid::FONT_FACE: return fragments_format().font_family();
        case Pid::FONT_SIZE: return fragments_format().font_size();
        case Pid::FONT_STYLE: return static_cast<int>(fragments_format().style());
        case Pid::TEXT_LINE_SPACING: return text_line_spacing();
        case Pid::FRAME_TYPE: return static_cast<int>(frame_type());
        case Pid::FRAME_WIDTH: return frame_width();
        case Pid::FRAME_PADDING: return padding_width();
        case Pid::FRAME_ROUND: return frame_round();
        case Pid::FRAME_FG_COLOR: return PropertyValue::from_value(frame_color());
        case Pid::FRAME_BG_COLOR: return PropertyValue::from_value(bg_color());
        case Pid::ALIGN: return PropertyValue::from_value(align());
        case Pid::POSITION: return PropertyValue::from_value(position());
        case Pid::TEXT_SCRIPT_ALIGN: return static_cast<int>(fragments_format().valign());
        case Pid::TEXT: return xml_text();
        case Pid::TEXT_LINKED_TO_MASTER: return is_text_linked_to_master();
        case Pid::DIRECTION: return direction();
        case Pid::CENTER_BETWEEN_STAVES: return center_between_staves();
        case Pid::VOICE_ASSIGNMENT: return voice_assignment();
        case Pid::MUSIC_SYMBOL_SIZE: return symbol_size();
        case Pid::MUSICAL_SYMBOLS_SCALE: return symbol_scale();
        default: return EngravingItem::get_property_impl(property_id);
    }
}

bool TextBase::set_property_impl(Pid pid, const PropertyValue &v) {
    before_write();
    bool rv = true;
    switch (pid) {
        case Pid::COLOR:
            if (color() == frame_color()) {
                set_frame_color(v.value<Color>());
            }
            EngravingItem::set_property_impl(pid, v);
            break;
        case Pid::TEXT_STYLE: init_text_style_type(v.value<TextStyleType>()); break;
        case Pid::FONT_FACE: set_family(v.value<loia::String>()); break;
        case Pid::FONT_SIZE: set_size(v.to_real()); break;
        case Pid::FONT_STYLE: set_font_style(FontStyle(v.to_int())); break;
        case Pid::TEXT_LINE_SPACING: set_text_line_spacing(v.to_real()); break;
        case Pid::FRAME_TYPE: set_frame_type(FrameType(v.to_int())); break;
        case Pid::FRAME_WIDTH: set_frame_width(v.value<Spatium>()); break;
        case Pid::FRAME_PADDING: set_padding_width(v.value<Spatium>()); break;
        case Pid::FRAME_ROUND: set_frame_round(v.value<Spatium>()); break;
        case Pid::FRAME_FG_COLOR: set_frame_color(v.value<Color>()); break;
        case Pid::FRAME_BG_COLOR: set_bg_color(v.value<Color>()); break;
        case Pid::TEXT: set_xml_text(v.value<loia::String>()); break;
        case Pid::ALIGN: set_align(v.value<Align>()); break;
        case Pid::POSITION: set_position(v.value<AlignH>()); break;
        case Pid::TEXT_SCRIPT_ALIGN: set_format(FormatId::VALIGN, v.to_int()); break;
        case Pid::TEXT_LINKED_TO_MASTER:
            if (is_text_linked_to_master() == v.to_bool()) {
                break;
            }
            if (!is_text_linked_to_master()) {
                relink_properties_to_master(PropertyGroup::TEXT);
            }
            set_text_linked_to_master(v.to_bool());
            break;
        case Pid::DIRECTION: set_direction(v.value<DirectionV>()); break;
        case Pid::CENTER_BETWEEN_STAVES: set_center_between_staves(v.value<AutoOnOff>()); break;
        case Pid::VOICE_ASSIGNMENT: set_voice_assignment(v.value<VoiceAssignment>()); break;
        case Pid::MUSIC_SYMBOL_SIZE: set_symbol_size(v.to_double()); break;
        case Pid::MUSICAL_SYMBOLS_SCALE: set_symbol_scale(v.to_double()); break;
        default: rv = EngravingItem::set_property_impl(pid, v); break;
    }

    trigger_layout();

    return rv;
}

namespace {
template <typename ResolveStyle>
PropertyValue text_base_property_default(const TextBase &self, Pid id, ResolveStyle &&resolve_style) {
    if (id == Pid::Z) {
        return self.EngravingItem::property_default_with_style(id, Sid::NOSTYLE);
    }

    if (self.composition()) {
        PropertyValue v = self.ownership_parent()->property_default(id);
        if (v.is_valid()) {
            return v;
        }
    }

    const Sid sid = resolve_style(id);
    if (sid != Sid::NOSTYLE) {
        return self.style_value(id, sid);
    }

    switch (id) {
        case Pid::TEXT_STYLE: return TextStyleType::DEFAULT;
        case Pid::TEXT: return loia::String();
        case Pid::TEXT_SCRIPT_ALIGN: return static_cast<int>(VerticalAlignment::ALIGN_NORMAL);
        case Pid::TEXT_LINKED_TO_MASTER: return true;
        case Pid::DIRECTION: return DirectionV::AUTO;
        case Pid::CENTER_BETWEEN_STAVES: return AutoOnOff::AUTO;
        case Pid::VOICE_ASSIGNMENT: return VoiceAssignment::ALL_VOICE_IN_INSTRUMENT;
        default:
            for (const auto &p : *text_style(TextStyleType::DEFAULT)) {
                if (p.pid == id) {
                    return self.style_value(id, p.sid);
                }
            }
    }

    return self.EngravingItem::property_default_with_style(id, sid);
}
} // namespace

PropertyValue TextBase::property_default_impl(Pid id) const {
    return text_base_property_default(*this, id, [this](Pid pid) { return get_property_style(pid); });
}

PropertyValue TextBase::property_default_with_style(Pid id, Sid sid) const {
    return text_base_property_default(*this, id, [sid](Pid) { return sid; });
}

int TextBase::get_property_flags_idx_impl(Pid id) const {
    int i = 0;
    for (const StyledProperty &p : *styled_properties()) {
        if (p.pid == id) {
            return i;
        }
        ++i;
    }
    for (const auto &p : *text_style(text_style_type())) {
        if (p.pid == id) {
            return i;
        }
        ++i;
    }
    return -1;
}

bool TextBase::position_relative_to_notehead_rest() const {
    const ElementType t = type();
    if (t == ElementType::HARMONY) {
        return !parent()->is_fret_diagram();
    }
    if (t == ElementType::TEXT) {
        return !(parent()->is_box() || parent()->is_system());
    }
    return element_type_traits(t).position_relative_to_notehead_rest;
}

PointF TextBase::default_pos_impl() const { return EngravingItem::default_pos_impl(); }

Sid TextBase::get_property_style_impl(Pid id) const {
    for (const StyledProperty &p : *styled_properties()) {
        if (p.pid == id) {
            return p.sid;
        }
    }
    for (const auto &p : *text_style(text_style_type())) {
        if (p.pid == id) {
            return p.sid;
        }
    }
    return Sid::NOSTYLE;
}

void TextBase::style_changed_impl() {
    if (!styled_properties()) {
        LOGD("no styled properties");
        return;
    }
    loia::usize i = 0;
    for (const StyledProperty &spp : *styled_properties()) {
        PropertyFlags f = property_flags_at(i);
        if (f == PropertyFlags::STYLED) {
            set_property(spp.pid, style_value(spp.pid, get_property_style(spp.pid)));
        }
        ++i;
    }
    for (const auto &spp : *text_style(text_style_type())) {
        PropertyFlags f = property_flags_at(i);
        if (f == PropertyFlags::STYLED) {
            set_property(spp.pid, style_value(spp.pid, get_property_style(spp.pid)));
        }
        ++i;
    }
}

void TextBase::init_text_element_style_with(const ElementStyle *ss, bool (*setter)(TextBase &, Pid, const PropertyValue &)) {
    const loia::usize n = (ss ? ss->size() : 0) + ::engrave::score::text_style_size;
    reset_property_flags_storage(ss, n, PropertyFlags::STYLED);
    for (const StyledProperty &p : *styled_properties()) {
        setter(*this, p.pid, style_value(p.pid, p.sid));
    }
    for (const auto &p : *text_style(text_style_type())) {
        setter(*this, p.pid, style_value(p.pid, p.sid));
    }
}

void TextBase::init_element_style_impl(const ElementStyle *ss) {
    init_text_element_style_with(ss, +[](TextBase &self, Pid pid, const PropertyValue &v) { return self.set_property(pid, v); });
}

void TextBase::init_text_style_type(TextStyleType tid, bool preserve_different) {
    if (!preserve_different) {
        init_text_style_type(tid);
        return;
    }

    const LayoutData *ldata = this->ldata();
    if (!ldata || ldata->layout_invalid) {
        create_blocks();
    }

    // Before setting the new style - check if any fragments contain custom formatting. If they do, preserve
    // the old values for face, size, and style...
    const bool had_custom_fragments = has_custom_formatting();

    set_text_style_type(tid);

    for (const auto &p : *text_style(tid)) {
        const bool is_fragment_style = p.pid == Pid::FONT_FACE || p.pid == Pid::FONT_SIZE || p.pid == Pid::FONT_STYLE;
        if (is_fragment_style && had_custom_fragments) {
            continue;
        }
        if (get_property(p.pid) == property_default(p.pid)) {
            set_property(p.pid, style_value(p.pid, p.sid));
        }
    }
}

void TextBase::init_text_style_type(TextStyleType tid) {
    set_text_style_type(tid);
    for (const auto &p : *text_style(tid)) {
        set_property(p.pid, style_value(p.pid, p.sid));
    }
}

bool TextBase::has_custom_formatting() const {
    const LayoutData *ldata = this->ldata();
    IF_ASSERT_FAILED(ldata) { return false; }

    CharFormat fmt;
    fmt.set_font_family(family());
    fmt.set_font_size(size());
    fmt.set_style(font_style());
    fmt.set_valign(VerticalAlignment::ALIGN_NORMAL);

    for (const TextBlock &block : ldata->blocks) {
        for (const TextFragment &f : block.fragments()) {
            if (f.text.empty()) { // skip empty fragments, not to
                continue;         // insert extra HTML formatting
            }
            const CharFormat &format = f.format;
            if (fmt.style() != format.style()) {
                return true;
            }
            if (format.font_size() != fmt.font_size()) {
                return true;
            }
            if (format.font_family() != fmt.font_family()) {
                return true;
            }

            VerticalAlignment va = format.valign();
            VerticalAlignment cva = fmt.valign();
            if (cva != va) {
                return true;
            }
        }
    }
    return false;
}

void TextBase::change_property_impl(Pid id, const PropertyValue &v, PropertyFlags ps) {
    before_write();
    if ((id == Pid::FONT_STYLE || id == Pid::FONT_SIZE || id == Pid::FONT_FACE) && ps == PropertyFlags::STYLED &&
        v == property_default(id)) {
        LayoutData source;
        create_blocks(&source, true);
        CharFormat base;
        base.set_font_family(family());
        base.set_font_size(size());
        base.set_style(font_style());
        mutate_styled_text(*this,
                           formatted_text(source, loia::move(base), id == Pid::FONT_STYLE, id == Pid::FONT_SIZE, id == Pid::FONT_FACE));
    }

    static constexpr Pid character_specific_property_vals[] = {Pid::FONT_STYLE, Pid::FONT_FACE, Pid::FONT_SIZE, Pid::TEXT_SCRIPT_ALIGN};
    static const PropertyIdSet character_specific_properties = PropertyIdSet::from_span(character_specific_property_vals);

    if (!engrave::base::contains(character_specific_properties, id)) {
        EngravingItem::change_property_impl(id, v, ps);
        return;
    }

    mutate_text_format(*this, id, v, ps);

    const auto linked_objects = link_list_for_property_propagation();
    for (EngravingObject *linked_object : linked_objects) {
        TextBase *linked_text = to_text_base(linked_object);
        if (linked_text == this) {
            continue;
        }

        PropertyPropagation property_propagate = property_propagation(linked_text, id);

        switch (property_propagate) {
            case PropertyPropagation::PROPAGATE: mutate_text_format(*linked_text, id, v, ps); break;
            case PropertyPropagation::UNLINK: unlink_property_from_master(id); break;
            default: break;
        }
    }

    // Shared display items are rebuilt from the changed source at layout.
    if (LayoutReadBarrier::active()) return;
    for (const EngravingItem *origin_item : origin_items()) {
        // This is a shared item: propagate to all origin items
        if (EngravingItem *mut = score_->resolve(ItemId{origin_item->dom_id()})) mutate_text_format(*to_text_base(mut), id, v, ps);
    }
    if (EngravingItem *shared_el = shared_item(); shared_el && shared_el->origin_items().front() == this) {
        // This is the first origin item of the shared item: propagate to shared item
        mutate_text_format(*to_text_base(shared_el), id, v, ps);
    }
}

bool engrave::score::TextBase::has_symbol_scale() const {
    bool has_symbol_scale = is_dynamic() || is_string_tunings() || is_play_tech_annotation() ||
                            (is_harp_pedal_diagram() && to_harp_pedal_diagram(this)->is_diagram());

    return has_symbol_scale;
}

double TextBase::spatium_scaling() const {
    double spatium_scaling;

    if (is_instrument_name()) {
        spatium_scaling = to_instrument_name(this)->largest_staff_spatium() / default_spatium();
    } else {
        spatium_scaling = spatium() / default_spatium();
    }

    return spatium_scaling;
}
} // namespace engrave::score
