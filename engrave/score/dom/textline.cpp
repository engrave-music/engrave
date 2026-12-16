module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.editing;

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

namespace engrave::score {
static const ElementStyle text_line_style = ElementStyle::of(
    StyledProperty{Sid::TEXT_LINE_FONT_FACE, Pid::BEGIN_FONT_FACE}, StyledProperty{Sid::TEXT_LINE_FONT_FACE, Pid::CONTINUE_FONT_FACE},
    StyledProperty{Sid::TEXT_LINE_FONT_FACE, Pid::END_FONT_FACE}, StyledProperty{Sid::TEXT_LINE_FONT_SIZE, Pid::BEGIN_FONT_SIZE},
    StyledProperty{Sid::TEXT_LINE_FONT_SIZE, Pid::CONTINUE_FONT_SIZE}, StyledProperty{Sid::TEXT_LINE_FONT_SIZE, Pid::END_FONT_SIZE},
    StyledProperty{Sid::TEXT_LINE_FONT_STYLE, Pid::BEGIN_FONT_STYLE}, StyledProperty{Sid::TEXT_LINE_FONT_STYLE, Pid::CONTINUE_FONT_STYLE},
    StyledProperty{Sid::TEXT_LINE_FONT_STYLE, Pid::END_FONT_STYLE}, StyledProperty{Sid::TEXT_LINE_TEXT_ALIGN, Pid::BEGIN_TEXT_ALIGN},
    StyledProperty{Sid::TEXT_LINE_TEXT_ALIGN, Pid::CONTINUE_TEXT_ALIGN}, StyledProperty{Sid::TEXT_LINE_TEXT_ALIGN, Pid::END_TEXT_ALIGN},
    StyledProperty{Sid::TEXT_LINE_POSITION, Pid::BEGIN_TEXT_POSITION}, StyledProperty{Sid::TEXT_LINE_POSITION, Pid::CONTINUE_TEXT_POSITION},
    StyledProperty{Sid::TEXT_LINE_POSITION, Pid::END_TEXT_POSITION}, StyledProperty{Sid::TEXT_LINE_HOOK_HEIGHT, Pid::BEGIN_HOOK_HEIGHT},
    StyledProperty{Sid::TEXT_LINE_HOOK_HEIGHT, Pid::END_HOOK_HEIGHT}, StyledProperty{Sid::TEXT_LINE_LINE_WIDTH, Pid::LINE_WIDTH},
    StyledProperty{Sid::TEXT_LINE_DASH_LINE_LEN, Pid::DASH_LINE_LEN}, StyledProperty{Sid::TEXT_LINE_DASH_GAP_LEN, Pid::DASH_GAP_LEN},
    StyledProperty{Sid::TEXT_LINE_PLACEMENT, Pid::PLACEMENT}, StyledProperty{Sid::TEXT_LINE_LINE_STYLE, Pid::LINE_STYLE},
    StyledProperty{Sid::TEXT_LINE_FONT_SPATIUM_DEPENDENT, Pid::TEXT_SIZE_SPATIUM_DEPENDENT},
    StyledProperty{Sid::TEXT_LINE_END_LINE_ARROW_HEIGHT, Pid::END_LINE_ARROW_HEIGHT},
    StyledProperty{Sid::TEXT_LINE_END_LINE_ARROW_WIDTH, Pid::END_LINE_ARROW_WIDTH},
    StyledProperty{Sid::TEXT_LINE_BEGIN_LINE_ARROW_HEIGHT, Pid::BEGIN_LINE_ARROW_HEIGHT},
    StyledProperty{Sid::TEXT_LINE_BEGIN_LINE_ARROW_WIDTH, Pid::BEGIN_LINE_ARROW_WIDTH},
    StyledProperty{Sid::TEXT_LINE_END_FILLED_ARROW_HEIGHT, Pid::END_FILLED_ARROW_HEIGHT},
    StyledProperty{Sid::TEXT_LINE_END_FILLED_ARROW_WIDTH, Pid::END_FILLED_ARROW_WIDTH},
    StyledProperty{Sid::TEXT_LINE_BEGIN_FILLED_ARROW_HEIGHT, Pid::BEGIN_FILLED_ARROW_HEIGHT},
    StyledProperty{Sid::TEXT_LINE_BEGIN_FILLED_ARROW_WIDTH, Pid::BEGIN_FILLED_ARROW_WIDTH},
    StyledProperty{Sid::TEXT_LINE_MUSICAL_SYMBOL_SIZE, Pid::BEGIN_TEXT_MUSIC_SYMBOLS_SIZE},
    StyledProperty{Sid::TEXT_LINE_MUSICAL_SYMBOL_SIZE, Pid::CONTINUE_TEXT_MUSIC_SYMBOLS_SIZE},
    StyledProperty{Sid::TEXT_LINE_MUSICAL_SYMBOL_SIZE, Pid::END_TEXT_MUSIC_SYMBOLS_SIZE},
    StyledProperty{Sid::DUMMY_MUSICAL_SYMBOLS_SCALE, Pid::BEGIN_TEXT_MUSICAL_SYMBOLS_SCALE},
    StyledProperty{Sid::DUMMY_MUSICAL_SYMBOLS_SCALE, Pid::CONTINUE_TEXT_MUSICAL_SYMBOLS_SCALE},
    StyledProperty{Sid::DUMMY_MUSICAL_SYMBOLS_SCALE, Pid::END_TEXT_MUSICAL_SYMBOLS_SCALE});

//---------------------------------------------------------
//   systemTextLineStyle
//---------------------------------------------------------

static const ElementStyle system_text_line_style = ElementStyle::of(
    StyledProperty{Sid::SYSTEM_TEXT_LINE_FONT_FACE, Pid::BEGIN_FONT_FACE},
    StyledProperty{Sid::SYSTEM_TEXT_LINE_FONT_FACE, Pid::CONTINUE_FONT_FACE},
    StyledProperty{Sid::SYSTEM_TEXT_LINE_FONT_FACE, Pid::END_FONT_FACE},
    StyledProperty{Sid::SYSTEM_TEXT_LINE_FONT_SIZE, Pid::BEGIN_FONT_SIZE},
    StyledProperty{Sid::SYSTEM_TEXT_LINE_FONT_SIZE, Pid::CONTINUE_FONT_SIZE},
    StyledProperty{Sid::SYSTEM_TEXT_LINE_FONT_SIZE, Pid::END_FONT_SIZE},
    StyledProperty{Sid::SYSTEM_TEXT_LINE_FONT_STYLE, Pid::BEGIN_FONT_STYLE},
    StyledProperty{Sid::SYSTEM_TEXT_LINE_FONT_STYLE, Pid::CONTINUE_FONT_STYLE},
    StyledProperty{Sid::SYSTEM_TEXT_LINE_FONT_STYLE, Pid::END_FONT_STYLE},
    StyledProperty{Sid::SYSTEM_TEXT_LINE_TEXT_ALIGN, Pid::BEGIN_TEXT_ALIGN},
    StyledProperty{Sid::SYSTEM_TEXT_LINE_TEXT_ALIGN, Pid::CONTINUE_TEXT_ALIGN},
    StyledProperty{Sid::SYSTEM_TEXT_LINE_TEXT_ALIGN, Pid::END_TEXT_ALIGN},
    StyledProperty{Sid::SYSTEM_TEXT_LINE_HOOK_HEIGHT, Pid::BEGIN_HOOK_HEIGHT},
    StyledProperty{Sid::SYSTEM_TEXT_LINE_HOOK_HEIGHT, Pid::END_HOOK_HEIGHT},
    StyledProperty{Sid::SYSTEM_TEXT_LINE_LINE_WIDTH, Pid::LINE_WIDTH},
    StyledProperty{Sid::SYSTEM_TEXT_LINE_DASH_LINE_LEN, Pid::DASH_LINE_LEN},
    StyledProperty{Sid::SYSTEM_TEXT_LINE_DASH_GAP_LEN, Pid::DASH_GAP_LEN}, StyledProperty{Sid::SYSTEM_TEXT_LINE_PLACEMENT, Pid::PLACEMENT},
    StyledProperty{Sid::SYSTEM_TEXT_LINE_LINE_STYLE, Pid::LINE_STYLE},
    StyledProperty{Sid::SYSTEM_TEXT_LINE_MUSICAL_SYMBOL_SIZE, Pid::BEGIN_TEXT_MUSIC_SYMBOLS_SIZE},
    StyledProperty{Sid::SYSTEM_TEXT_LINE_MUSICAL_SYMBOL_SIZE, Pid::CONTINUE_TEXT_MUSIC_SYMBOLS_SIZE},
    StyledProperty{Sid::SYSTEM_TEXT_LINE_MUSICAL_SYMBOL_SIZE, Pid::END_TEXT_MUSIC_SYMBOLS_SIZE},
    StyledProperty{Sid::DUMMY_MUSICAL_SYMBOLS_SCALE, Pid::BEGIN_TEXT_MUSICAL_SYMBOLS_SCALE},
    StyledProperty{Sid::DUMMY_MUSICAL_SYMBOLS_SCALE, Pid::CONTINUE_TEXT_MUSICAL_SYMBOLS_SCALE},
    StyledProperty{Sid::DUMMY_MUSICAL_SYMBOLS_SCALE, Pid::END_TEXT_MUSICAL_SYMBOLS_SCALE},
    StyledProperty{Sid::SYSTEM_TEXT_LINE_FONT_SPATIUM_DEPENDENT, Pid::TEXT_SIZE_SPATIUM_DEPENDENT});

TextLine::TextLine(DummyParentOr<EngravingItem> parent, bool system) : TextLineBase(ElementType::TEXTLINE, parent) {
    set_system_flag(system);

    init_style();

    set_begin_text("");
    set_continue_text("");
    set_end_text("");
    set_begin_text_offset(PointF(0, 0));
    set_continue_text_offset(PointF(0, 0));
    set_end_text_offset(PointF(0, 0));
    set_line_visible(true);

    set_begin_hook_type(HookType::NONE);
    set_end_hook_type(HookType::NONE);
    set_begin_hook_height(1.5_sp);
    set_end_hook_height(1.5_sp);
    set_gap_between_text_and_line(0.5_sp);

    set_begin_filled_arrow_height(1.0_sp);
    set_begin_filled_arrow_width(0.85_sp);
    set_end_filled_arrow_height(1.0_sp);
    set_end_filled_arrow_width(0.85_sp);

    set_begin_line_arrow_height(1.0_sp);
    set_begin_line_arrow_width(0.5_sp);
    set_end_line_arrow_height(1.0_sp);
    set_end_line_arrow_width(0.5_sp);

    reset_property(Pid::BEGIN_TEXT_PLACE);
    reset_property(Pid::CONTINUE_TEXT_PLACE);
    reset_property(Pid::END_TEXT_PLACE);
}

TextLine::TextLine(const TextLine &tl) : TextLineBase(tl) {}

//---------------------------------------------------------
//   initStyle
//---------------------------------------------------------

void TextLine::init_style() { init_element_style(&style_for_system(system_flag())); }

const ElementStyle &TextLine::style_for_system(bool system) {
    return system ? ::engrave::score::system_text_line_style : ::engrave::score::text_line_style;
}

PropertyValue TextLine::property_default_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::BEGIN_TEXT:
        case Pid::CONTINUE_TEXT:
        case Pid::END_TEXT: return "";
        case Pid::LINE_VISIBLE: return true;
        case Pid::BEGIN_TEXT_OFFSET:
        case Pid::CONTINUE_TEXT_OFFSET:
        case Pid::END_TEXT_OFFSET: return PointF(0, 0);
        case Pid::BEGIN_HOOK_TYPE:
        case Pid::END_HOOK_TYPE: return HookType::NONE;
        case Pid::BEGIN_TEXT_PLACE:
        case Pid::CONTINUE_TEXT_PLACE:
        case Pid::END_TEXT_PLACE: return TextPlace::LEFT;
        case Pid::TEXT_STYLE: return system_flag() ? TextStyleType::SYSTEM_TEXTLINE : TextStyleType::TEXTLINE;
        default: return TextLineBase::property_default_impl(property_id);
    }
}

//---------------------------------------------------------
//   setProperty
//---------------------------------------------------------

bool TextLine::set_property_impl(Pid id, const engrave::score::PropertyValue &v) {
    before_write();
    switch (id) {
        case Pid::PLAY: break;
        case Pid::PLACEMENT: set_placement(v.value<PlacementV>()); break;
        default: return TextLineBase::set_property_impl(id, v);
    }
    trigger_layout();
    return true;
}

//---------------------------------------------------------
//   getProperty
//---------------------------------------------------------

PropertyValue TextLine::get_property_impl(Pid id) const {
    switch (id) {
        case Pid::PLAY: return PropertyValue();
        default: break;
    }
    return TextLineBase::get_property_impl(id);
}

//---------------------------------------------------------
//   undoChangeProperty
//---------------------------------------------------------

void TextLine::change_property_impl(Pid id, const engrave::score::PropertyValue &v, PropertyFlags ps) {
    before_write();
    if (id == Pid::SYSTEM_FLAG) {
        mutate_text_line_property(*this, v);
        return;
    }
    TextLineBase::change_property_impl(id, v, ps);
}
} // namespace engrave::score
