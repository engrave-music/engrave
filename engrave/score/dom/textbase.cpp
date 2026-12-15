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
    return cf.style() == style() && cf.valign() == valign() && cf.font_size() == font_size() && cf.font_family() == font_family();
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
    const loia::String source_text = xml_text();
    if (!source_text.empty() && !source_text.contains("<") && !source_text.contains("&")) {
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

static loia::String to_symbol_xml(char32_t c, const TextBase *t) {
    SymId sym_id = t->score()->engraving_font()->from_code(c);
    if (sym_id == SymId::NO_SYM) {
        sym_id = t->score()->engraving_fonts()->fallback_font()->from_code(c);
    }
    return "<sym>" + engrave::base::text_ops::from_ascii(SymNames::name_for_sym_id(sym_id)) + "</sym>";
}

static loia::String symbol_fragment_xml(const TextFragment &fragment, const TextBase *text, bool source_only) {
    loia::String result;
    if (source_only) {
        for (const auto step : loia::utf8::codepoints(fragment.text.view())) {
            const char32_t code = step.cp;
            if (code >= source_symbol_base && code <= source_symbol_base + static_cast<char32_t>(SymId::LAST_SYM)) {
                result += "<sym>" +
                          engrave::base::text_ops::from_ascii(SymNames::name_for_sym_id(static_cast<SymId>(code - source_symbol_base))) +
                          "</sym>";
            } else {
                result += XmlWriter::xml_string(engrave::base::text_ops::from_ucs4(code));
            }
        }
    } else {
        for (const auto step : loia::utf8::codepoints(fragment.text.view())) {
            result += to_symbol_xml(step.cp, text);
        }
    }
    return result;
}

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
    text_invalid_ = st.text_invalid_;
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
    if (is_checkpoint_copy_active()) {
        is_text_linked_to_master_value = st.is_text_linked_to_master_value;
        text_angle_ = st.text_angle_;
    }
}

TextBase::~TextBase() = default;

static loia::StrView parse_string_property(loia::StrView s) {
    const auto quote = s.find('"');
    return quote ? s.substr(0, *quote) : s;
}

static double parse_num_property(loia::StrView s) { return engrave::base::text_ops::to_double(parse_string_property(s)); }

static bool prepare_char_format(const loia::String &token, CharFormat &format, const loia::String *log_source = nullptr) {
    if (token == "b") {
        format.set_bold(true);
        return true;
    } else if (token == "/b") {
        format.set_bold(false);
    } else if (token == "i") {
        format.set_italic(true);
        return true;
    } else if (token == "/i") {
        format.set_italic(false);
    } else if (token == "u") {
        format.set_underline(true);
        return true;
    } else if (token == "/u") {
        format.set_underline(false);
    } else if (token == "s") {
        format.set_strike(true);
        return true;
    } else if (token == "/s") {
        format.set_strike(false);
    } else if (token == "sub") {
        format.set_valign(VerticalAlignment::ALIGN_SUB_SCRIPT);
    } else if (token == "/sub") {
        format.set_valign(VerticalAlignment::ALIGN_NORMAL);
    } else if (token == "sup") {
        format.set_valign(VerticalAlignment::ALIGN_SUPER_SCRIPT);
    } else if (token == "/sup") {
        format.set_valign(VerticalAlignment::ALIGN_NORMAL);
    } else if (token.starts_with("font ")) {
        loia::StrView remainder = engrave::base::text_ops::mid(token, 5);
        if (remainder.starts_with("size=\"")) {
            format.set_font_size(parse_num_property(engrave::base::text_ops::mid(remainder, 6)));
            return true;
        } else if (remainder.starts_with("face=\"")) {
            loia::String face(parse_string_property(engrave::base::text_ops::mid(remainder, 6)));
            face = TextBase::un_escape(face);
            format.set_font_family(face);
            return true;
        } else {
            LOGD("cannot parse html property <%s> in text <%s>", token.c_str(), log_source ? log_source->c_str() : "");
        }
    }
    return false;
}

void parse_xml_text_to_blocks(const Score *score, const loia::String &source, const CharFormat &base_format, loia::Vec<TextBlock> &blocks,
                              bool source_only) {
    blocks.clear();
    blocks.emplace_back();
    CharFormat format = base_format;
    auto append_character = [&](char32_t code) {
        auto &block = blocks.back();
        block.remove_empty_fragment();
        block.append(format, engrave::base::text_ops::from_ucs4(code == U'\t' ? U' ' : code));
    };

    int state = 0;
    loia::String token;
    loia::String sym;
    bool sym_state = false;
    for (const auto step : loia::utf8::codepoints(source.view())) {
        const char32_t c = step.cp;
        if (state == 0) {
            if (c == U'<') {
                state = 1;
                token.clear();
            } else if (c == U'&') {
                state = 2;
                token.clear();
            } else if (c == U'\n') {
                auto &block = blocks.back();
                if (block.fragments().empty()) {
                    block.insert_empty_fragment_if_needed(format);
                }
                block.set_eol(true);
                blocks.emplace_back().insert_empty_fragment_if_needed(format);
            } else {
                if (sym_state) {
                    engrave::base::text_ops::append_char(sym, c);
                } else {
                    append_character(step.cp);
                }
            }
        } else if (state == 1) {
            if (c == U'>') {
                state = 0;
                prepare_char_format(token, format, &source);
                if (token == "sym") {
                    sym_state = true;
                    sym.clear();
                } else if (token == "/sym") {
                    sym_state = false;
                    SymId id = SymNames::sym_id_by_name(sym);
                    if (id != SymId::NO_SYM) {
                        CharFormat fmt = format;

                        char32_t code = source_symbol_base + static_cast<char32_t>(id);
                        if (!source_only && score) {
                            const auto score_font = score->engraving_font();
                            code = U' ';
                            if (id != SymId::SPACE) {
                                code = score_font->is_valid(id) ? score_font->sym_code(id) :
                                                                  score->engraving_fonts()->fallback_font()->sym_code(id);
                            }
                        }
                        format.set_font_family("ScoreText");
                        append_character(code);
                        format = fmt;
                    } else {
                        LOGD("unknown symbol <%s>", sym.c_str());
                    }
                }
            } else {
                engrave::base::text_ops::append_char(token, c);
            }
        } else if (state == 2) {
            if (c == U';') {
                state = 0;
                if (token == "lt") {
                    append_character('<');
                } else if (token == "gt") {
                    append_character('>');
                } else if (token == "amp") {
                    append_character('&');
                } else if (token == "quot") {
                    append_character('"');
                } else if (token == "apos") {
                    append_character('\'');
                } else if (token.size() >= 2 && token[0] == '#') {
                    const loia::StrView ref = token.view();
                    const bool hex = ref[1] == 'x' || ref[1] == 'X';
                    const loia::usize start = hex ? 2 : 1;
                    loia::u32 cp = 0;
                    bool ok = start < ref.size();
                    for (loia::usize i = start; ok && i < ref.size(); ++i) {
                        const char ch = ref[i];
                        loia::u32 digit = 0;
                        if (ch >= '0' && ch <= '9')
                            digit = static_cast<loia::u32>(ch - '0');
                        else if (hex && ch >= 'a' && ch <= 'f')
                            digit = static_cast<loia::u32>(10 + (ch - 'a'));
                        else if (hex && ch >= 'A' && ch <= 'F')
                            digit = static_cast<loia::u32>(10 + (ch - 'A'));
                        else
                            ok = false;
                        cp = cp * (hex ? 16u : 10u) + digit;
                        if (cp > 0x10FFFFu) ok = false;
                    }
                    if (ok && cp != 0 && (cp < 0xD800u || cp > 0xDFFFu)) {
                        append_character(static_cast<char32_t>(cp));
                    }
                }
            } else {
                engrave::base::text_ops::append_char(token, c);
            }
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

void TextBase::create_blocks(LayoutData *ldata, bool source_only, const loia::String *display_text) const {
    // Capture markup before clearing blocks in case text_invalid_ reads ldata().
    const loia::String source = display_text ? *display_text : xml_text();
    parse_xml_text_to_blocks(score(), source, base_format_, ldata->blocks, source_only);
    ldata->layout_invalid = false;
}

//   prepareFormat - used when reading from XML and when pasting from clipboard
bool TextBase::prepare_format(const loia::String &token, CharFormat &format) const { return prepare_char_format(token, format, &text_); }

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
    if (is_harmony()) {
        static_cast<Harmony *>(this)->set_family_impl(val);
        return;
    }
    set_format(FormatId::FONT_FAMILY, val);
}

void TextBase::set_size(const double &val) {
    if (is_harmony()) {
        static_cast<Harmony *>(this)->set_size_impl(val);
        return;
    }
    set_format(FormatId::FONT_SIZE, val);
}

void TextBase::set_output_format(FormatId id, const FormatValue &value) {
    if (!xml_text().empty()) {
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
        if (changed) set_xml_text(gen_text(&blocks, true));
    } else {
        base_format_.set_format_value(id, value);
    }
}

struct XmlNesting {
private:

    loia::Vec<loia::String> stack_;
    loia::String *s_value;

public:
    XmlNesting(loia::String *s) : s_value(s) {}

    bool empty() const noexcept { return stack_.empty(); }

    void push_token(const loia::String &t) {
        *s_value += "<";
        *s_value += t;
        *s_value += ">";
        stack_.push_back(t);
    }

    void push_b() { push_token("b"); }

    void push_i() { push_token("i"); }

    void push_u() { push_token("u"); }

    void push_s() { push_token("s"); }

    loia::String pop_token() {
        loia::String s = loia::move(stack_.back());
        stack_.pop_back();
        *s_value += "</";
        *s_value += s;
        *s_value += ">";
        return s;
    }

    void pop_token(const char *t) {
        loia::Vec<loia::String> ps;
        for (;;) {
            loia::String s = pop_token();
            if (s == t) {
                break;
            }
            ps.push_back(s);
        }
        for (const loia::String &s : ps) {
            push_token(s);
        }
    }

    void pop_b() { pop_token("b"); }

    void pop_i() { pop_token("i"); }

    void pop_u() { pop_token("u"); }

    void pop_s() { pop_token("s"); }
};

loia::String TextBase::gen_text(const LayoutData *ldata, bool source_only) const {
    if (!ldata) {
        return loia::String();
    }

    loia::String text;
    XmlNesting xml_nesting(&text);

    CharFormat fmt;
    fmt.set_font_family(property_default(Pid::FONT_FACE).value<loia::String>());
    fmt.set_font_size(property_default(Pid::FONT_SIZE).to_real());
    fmt.set_style(static_cast<FontStyle>(property_default(Pid::FONT_STYLE).to_int()));

    // Prepare the initial style tags (if any).
    // We only need those if there is any fragment in the blocks with a different style than the default one.
    bool bold_value = false;
    bool italic_value = false;
    bool underline_value = false;
    bool strike_value = false;
    for (const TextBlock &block : ldata->blocks) {
        for (const TextFragment &f : block.fragments()) {
            if (!f.format.bold() && fmt.bold()) {
                bold_value = true;
            }
            if (!f.format.italic() && fmt.italic()) {
                italic_value = true;
            }
            if (!f.format.underline() && fmt.underline()) {
                underline_value = true;
            }
            if (!f.format.strike() && fmt.strike()) {
                strike_value = true;
            }
        }
    }
    if (bold_value) {
        xml_nesting.push_b();
    }
    if (italic_value) {
        xml_nesting.push_i();
    }
    if (underline_value) {
        xml_nesting.push_u();
    }
    if (strike_value) {
        xml_nesting.push_s();
    }

    // And here for the actual formatting of the text.
    for (const TextBlock &block : ldata->blocks) {
        for (const TextFragment &f : block.fragments()) {
            // don't skip, empty text fragments hold information for empty lines
            //    if (f.text.isEmpty())                   // skip empty fragments, not to
            //        continue;                           // insert extra HTML formatting

            // Push or Pop XML tags according to the current format changes
            const CharFormat &format = f.format;
            if (fmt.bold() != format.bold()) {
                if (format.bold()) {
                    xml_nesting.push_b();
                } else {
                    xml_nesting.pop_b();
                }
            }
            if (fmt.italic() != format.italic()) {
                if (format.italic()) {
                    xml_nesting.push_i();
                } else {
                    xml_nesting.pop_i();
                }
            }
            if (fmt.underline() != format.underline()) {
                if (format.underline()) {
                    xml_nesting.push_u();
                } else {
                    xml_nesting.pop_u();
                }
            }
            if (fmt.strike() != format.strike()) {
                if (format.strike()) {
                    xml_nesting.push_s();
                } else {
                    xml_nesting.pop_s();
                }
            }

            if (format.font_size() != fmt.font_size()) {
                text += engrave::base::text_ops::arg("<font size=\"%1\"/>", format.font_size());
            }
            if (format.font_family() != "ScoreText" && format.font_family() != fmt.font_family()) {
                text += engrave::base::text_ops::arg("<font face=\"%1\"/>", TextBase::escape(format.font_family()));
            }

            VerticalAlignment va = format.valign();
            VerticalAlignment cva = fmt.valign();
            if (cva != va) {
                switch (va) {
                    case VerticalAlignment::ALIGN_NORMAL:
                        xml_nesting.pop_token(cva == VerticalAlignment::ALIGN_SUPER_SCRIPT ? "sup" : "sub");
                        break;
                    case VerticalAlignment::ALIGN_SUPER_SCRIPT: xml_nesting.push_token("sup"); break;
                    case VerticalAlignment::ALIGN_SUB_SCRIPT: xml_nesting.push_token("sub"); break;
                    case VerticalAlignment::ALIGN_UNDEFINED: break;
                }
            }
            if (format.font_family() == "ScoreText") {
                text += symbol_fragment_xml(f, this, source_only);
            } else {
                text += XmlWriter::xml_string(f.text);
            }
            fmt = format;
        }
        if (block.eol()) {
            text += '\n';
        }
    }
    while (!xml_nesting.empty()) {
        xml_nesting.pop_token();
    }

    return text;
}

void TextBase::gen_text() {
    if (is_capo()) return;
    text_ = gen_text(ldata());
    text_invalid_ = false;
}

void TextBase::set_plain_text(PlainText text) {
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

void TextBase::set_plain_text_impl(PlainText text) { set_xml_text(plain_to_xml_text(text.value)); }

engrave::Result<void> TextBase::set_rich_text(RichText text) {
    if (!engrave::base::is_valid_xml_fragment(text.value)) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "rich text must be a valid XML fragment"});
    }
    set_property(Pid::TEXT, PropertyValue(loia::String(text.value)));
    return {};
}

loia::String rich_to_plain(loia::StrView rich, const Score *score) {
    if (rich.empty()) return {};
    loia::String text(rich);
    if (text.contains("<sym>")) {
        // Spell out pedal glyphs so they read cleanly even without an engraving font.
        engrave::base::text_ops::replace_in_place(text, "<sym>keyboardPedalPed</sym>", "Ped.");
        engrave::base::text_ops::replace_in_place(text, "<sym>keyboardPedalUp</sym>", "*");
    }
    if (!text.contains('<') && !text.contains('&')) return text;
    if (!score) {
        // Without a score font, strip tags and decode XML entities in a single pass.
        loia::String out;
        out.reserve(text.size());
        int state = 0;
        loia::String entity;
        for (const auto step : loia::utf8::codepoints(text.view())) {
            const char32_t c = step.cp;
            if (state == 0) {
                if (c == U'<') {
                    state = 1;
                } else if (c == U'&') {
                    state = 2;
                    entity.clear();
                } else {
                    loia::utf8::append(out, c);
                }
            } else if (state == 1) {
                if (c == U'>') state = 0;
            } else if (state == 2) {
                if (c == U';') {
                    state = 0;
                    if (entity == "lt") {
                        out.push_back('<');
                    } else if (entity == "gt") {
                        out.push_back('>');
                    } else if (entity == "amp") {
                        out.push_back('&');
                    } else if (entity == "quot") {
                        out.push_back('"');
                    } else if (entity == "apos") {
                        out.push_back('\'');
                    } else if (entity.size() >= 2 && entity[0] == '#') {
                        const loia::StrView ref = entity.view();
                        const bool hex = ref[1] == 'x' || ref[1] == 'X';
                        const loia::usize start = hex ? 2 : 1;
                        loia::u32 cp = 0;
                        bool ok = start < ref.size();
                        for (loia::usize i = start; ok && i < ref.size(); ++i) {
                            const char ch = ref[i];
                            loia::u32 digit = 0;
                            if (ch >= '0' && ch <= '9')
                                digit = static_cast<loia::u32>(ch - '0');
                            else if (hex && ch >= 'a' && ch <= 'f')
                                digit = static_cast<loia::u32>(10 + (ch - 'a'));
                            else if (hex && ch >= 'A' && ch <= 'F')
                                digit = static_cast<loia::u32>(10 + (ch - 'A'));
                            else
                                ok = false;
                            cp = cp * (hex ? 16u : 10u) + digit;
                            if (cp > 0x10FFFFu) ok = false;
                        }
                        if (ok && cp != 0 && (cp < 0xD800u || cp > 0xDFFFu)) {
                            loia::utf8::append(out, static_cast<char32_t>(cp));
                        }
                    }
                } else {
                    engrave::base::text_ops::append_char(entity, c);
                }
            }
        }
        return out;
    }
    loia::Vec<TextBlock> blocks;
    parse_xml_text_to_blocks(score, text, CharFormat{}, blocks, false);
    loia::String out;
    for (const TextBlock &block : blocks) {
        for (const TextFragment &f : block.fragments()) {
            out += f.text;
        }
        if (block.eol()) {
            out += '\n';
        }
    }
    return out;
}

void TextBase::set_xml_text(const loia::String &s) {
    if (is_mm_rest_range()) {
        static_cast<MMRestRange *>(this)->set_xml_text_impl(s);
        return;
    }
    set_xml_text_impl(s);
}

void TextBase::set_xml_text_impl(const loia::String &s) {
    text_ = s;
    text_invalid_ = false;
    mutldata()->blocks.clear();
    mutldata()->layout_invalid = true;
}

void TextBase::check_custom_formatting(const loia::String &s) {
    // Import records source formatting flags; parsing/reading never changes them.
    static constexpr loia::StrView face_tag = "<font face=\"";
    for (auto pos = s.find(face_tag); pos; pos = s.find(face_tag, *pos + face_tag.size())) {
        if (un_escape(loia::String(parse_string_property(engrave::base::text_ops::mid(s, *pos + face_tag.size())))) !=
            property_default(Pid::FONT_FACE).value<loia::String>()) {
            set_property_flags(Pid::FONT_FACE, PropertyFlags::UNSTYLED);
            break;
        }
    }
    if (s.contains("<font size")) {
        set_property_flags(Pid::FONT_SIZE, PropertyFlags::UNSTYLED);
    }
    if (s.contains("<b>") || s.contains("<i>") || s.contains("<u>") || s.contains("<s>")) {
        set_property_flags(Pid::FONT_STYLE, PropertyFlags::UNSTYLED);
    }
}

/*
 Return the text as a single list of TextFragment
 Used by the MusicXML formatted export to avoid parsing the xml text format
 */

loia::Vec<TextFragment> TextBase::fragment_list() const {
    loia::Vec<TextFragment> res;

    const TextBase *text = this;
    OwnedPtr<TextBase> tmp_text;
    LayoutData source;
    const LayoutData *ldata = this->ldata();
    if (is_capo()) {
        create_blocks(&source, true);
        ldata = &source;
    } else if (!ldata || ldata->layout_invalid) {
        // Create temporary text object to avoid side effects
        // of createLayout() call.
        tmp_text.reset(to_text_base(this->clone()));
        tmp_text->create_blocks();
        text = tmp_text.get();
    }

    const LayoutData *tmlldata = is_capo() ? &source : text->ldata();
    for (const TextBlock &block : tmlldata->blocks) {
        for (const TextFragment &f : block.fragments()) {
            /* TODO TBD
            if (f.text.empty())                     // skip empty fragments, not to
                  continue;                           // insert extra HTML formatting
             */
            res.push_back(f);
            if (block.eol()) {
                // simply append a newline
                res.back().text += "\n";
            }
        }
    }
    return res;
}

//    return plain text with symbols

loia::String TextBase::plain_text() const {
    loia::String s;

    const TextBase *text = this;
    OwnedPtr<TextBase> tmp_text;
    LayoutData source;
    const LayoutData *ldata = this->ldata();
    if (is_capo()) {
        create_blocks(&source, true);
        ldata = &source;
    } else if (!ldata || ldata->layout_invalid) {
        // Create temporary text object to avoid side effects
        // of createLayout() call.
        tmp_text.reset(to_text_base(this->clone()));
        tmp_text->create_blocks();
        text = tmp_text.get();
    }

    const LayoutData *tmlldata = is_capo() ? &source : text->ldata();
    for (const TextBlock &block : tmlldata->blocks) {
        for (const TextFragment &f : block.fragments()) {
            s += f.text;
        }
        if (block.eol()) {
            s += '\n';
        }
    }
    return s;
}

loia::String TextBase::xml_text() const {
    loia::String generated;
    const auto &source = xml_text(generated);
    if (&source == &generated) return generated;
    return source;
}

const loia::String &TextBase::xml_text(loia::String &generated) const {
    if (is_capo() || !text_invalid_ || !has_layout_data()) {
        return text_;
    }

    generated = gen_text(ldata());
    return generated;
}

loia::String TextBase::un_escape(loia::String s) {
    engrave::base::text_ops::replace_in_place(s, "&lt;", "<");
    engrave::base::text_ops::replace_in_place(s, "&gt;", ">");
    engrave::base::text_ops::replace_in_place(s, "&amp;", "&");
    engrave::base::text_ops::replace_in_place(s, "&apos;", "'");
    engrave::base::text_ops::replace_in_place(s, "&quot;", "\"");
    return s;
}

loia::String TextBase::escape(loia::String s) {
    engrave::base::text_ops::replace_in_place(s, "<", "&lt;");
    engrave::base::text_ops::replace_in_place(s, ">", "&gt;");
    engrave::base::text_ops::replace_in_place(s, "&", "&amp;");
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
    EngravingItem *parent = ownership_parent_item();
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
    if (text_invalid_ && has_layout_data() && ldata()->is_valid()) {
        gen_text();
    }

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

//    remove some custom text formatting and return
//    result as xml string

loia::String TextBase::strip_text(bool remove_style, bool remove_size, bool remove_face) const {
    LayoutData source;
    create_blocks(&source, true);
    const LayoutData *ldata = &source;

    loia::String txt;
    bool bold_value = false;
    bool italic_value = false;
    bool underline_value = false;
    bool strike_value = false;

    for (const TextBlock &block : ldata->blocks) {
        for (const TextFragment &f : block.fragments()) {
            if (!f.format.bold() && bold()) {
                bold_value = true;
            }
            if (!f.format.italic() && italic()) {
                italic_value = true;
            }
            if (!f.format.underline() && underline()) {
                underline_value = true;
            }
            if (!f.format.strike() && strike()) {
                strike_value = true;
            }
        }
    }
    CharFormat fmt;
    fmt.set_font_family(family());
    fmt.set_font_size(size());
    fmt.set_style(font_style());
    fmt.set_valign(VerticalAlignment::ALIGN_NORMAL);

    XmlNesting xml_nesting(&txt);
    if (!remove_style) {
        if (bold_value) {
            xml_nesting.push_b();
        }
        if (italic_value) {
            xml_nesting.push_i();
        }
        if (underline_value) {
            xml_nesting.push_u();
        }
        if (strike_value) {
            xml_nesting.push_s();
        }
    }

    for (const TextBlock &block : ldata->blocks) {
        for (const TextFragment &f : block.fragments()) {
            if (f.text.empty()) { // skip empty fragments, not to
                continue;         // insert extra HTML formatting
            }
            const CharFormat &format = f.format;
            if (!remove_style) {
                if (fmt.bold() != format.bold()) {
                    if (format.bold()) {
                        xml_nesting.push_b();
                    } else {
                        xml_nesting.pop_b();
                    }
                }
                if (fmt.italic() != format.italic()) {
                    if (format.italic()) {
                        xml_nesting.push_i();
                    } else {
                        xml_nesting.pop_i();
                    }
                }
                if (fmt.underline() != format.underline()) {
                    if (format.underline()) {
                        xml_nesting.push_u();
                    } else {
                        xml_nesting.pop_u();
                    }
                }
                if (fmt.strike() != format.strike()) {
                    if (format.strike()) {
                        xml_nesting.push_s();
                    } else {
                        xml_nesting.pop_s();
                    }
                }
            }

            if (!remove_size && (format.font_size() != fmt.font_size())) {
                txt += engrave::base::text_ops::arg("<font size=\"%1\"/>", format.font_size());
            }
            if (!remove_face && (format.font_family() != fmt.font_family())) {
                txt += engrave::base::text_ops::arg("<font face=\"%1\"/>", TextBase::escape(format.font_family()));
            }

            VerticalAlignment va = format.valign();
            VerticalAlignment cva = fmt.valign();
            if (cva != va) {
                switch (va) {
                    case VerticalAlignment::ALIGN_NORMAL:
                        xml_nesting.pop_token(cva == VerticalAlignment::ALIGN_SUPER_SCRIPT ? "sup" : "sub");
                        break;
                    case VerticalAlignment::ALIGN_SUPER_SCRIPT: xml_nesting.push_token("sup"); break;
                    case VerticalAlignment::ALIGN_SUB_SCRIPT: xml_nesting.push_token("sub"); break;
                    case VerticalAlignment::ALIGN_UNDEFINED: break;
                }
            }
            if (format.font_family() == "ScoreText") {
                txt += symbol_fragment_xml(f, this, true);
            } else {
                txt += XmlWriter::xml_string(f.text);
            }
            fmt = format;
        }
        if (block.eol()) {
            txt += '\n';
        }
    }
    while (!xml_nesting.empty()) {
        xml_nesting.pop_token();
    }
    return txt;
}

void TextBase::change_property_impl(Pid id, const PropertyValue &v, PropertyFlags ps) {
    if (ps == PropertyFlags::STYLED && v == property_default(id)) {
        // this is a reset
        // remove some custom formatting
        if (id == Pid::FONT_STYLE) {
            change_property(Pid::TEXT, strip_text(true, false, false), property_flags(id));
        } else if (id == Pid::FONT_SIZE) {
            change_property(Pid::TEXT, strip_text(false, true, false), property_flags(id));
        } else if (id == Pid::FONT_FACE) {
            change_property(Pid::TEXT, strip_text(false, false, true), property_flags(id));
        }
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

    for (EngravingItem *origin_item : origin_items()) {
        // This is a shared item: propagate to all origin items
        mutate_text_format(*to_text_base(origin_item), id, v, ps);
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
