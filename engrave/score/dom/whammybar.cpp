module engrave.engraving.dom:impl_whammybar;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :infra_style;
import :infra_rhythm;
import :infra_harmony;
import :infra_staff;
import :object;
import :item_bases;
import :lines;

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

using namespace mu;
using namespace mu::engraving;

namespace mu::engraving {
static const ElementStyle whammy_bar_style = ElementStyle::of(
    StyledProperty{Sid::WHAMMY_BAR_FONT_FACE, Pid::BEGIN_FONT_FACE}, StyledProperty{Sid::WHAMMY_BAR_FONT_FACE, Pid::CONTINUE_FONT_FACE},
    StyledProperty{Sid::WHAMMY_BAR_FONT_FACE, Pid::END_FONT_FACE}, StyledProperty{Sid::WHAMMY_BAR_FONT_SIZE, Pid::BEGIN_FONT_SIZE},
    StyledProperty{Sid::WHAMMY_BAR_FONT_SIZE, Pid::CONTINUE_FONT_SIZE}, StyledProperty{Sid::WHAMMY_BAR_FONT_SIZE, Pid::END_FONT_SIZE},
    StyledProperty{Sid::WHAMMY_BAR_FONT_STYLE, Pid::BEGIN_FONT_STYLE}, StyledProperty{Sid::WHAMMY_BAR_FONT_STYLE, Pid::CONTINUE_FONT_STYLE},
    StyledProperty{Sid::WHAMMY_BAR_FONT_STYLE, Pid::END_FONT_STYLE}, StyledProperty{Sid::WHAMMY_BAR_TEXT_ALIGN, Pid::BEGIN_TEXT_ALIGN},
    StyledProperty{Sid::WHAMMY_BAR_TEXT_ALIGN, Pid::CONTINUE_TEXT_ALIGN}, StyledProperty{Sid::WHAMMY_BAR_TEXT_ALIGN, Pid::END_TEXT_ALIGN},
    StyledProperty{Sid::WHAMMY_BAR_POSITION, Pid::BEGIN_TEXT_POSITION},
    StyledProperty{Sid::WHAMMY_BAR_POSITION, Pid::CONTINUE_TEXT_POSITION}, StyledProperty{Sid::WHAMMY_BAR_POSITION, Pid::END_TEXT_POSITION},
    StyledProperty{Sid::WHAMMY_BAR_HOOK_HEIGHT, Pid::BEGIN_HOOK_HEIGHT}, StyledProperty{Sid::WHAMMY_BAR_HOOK_HEIGHT, Pid::END_HOOK_HEIGHT},
    StyledProperty{Sid::WHAMMY_BAR_LINE_STYLE, Pid::LINE_STYLE}, StyledProperty{Sid::WHAMMY_BAR_DASH_LINE_LEN, Pid::DASH_LINE_LEN},
    StyledProperty{Sid::WHAMMY_BAR_DASH_GAP_LEN, Pid::DASH_GAP_LEN},
    StyledProperty{Sid::WHAMMY_BAR_FONT_SPATIUM_DEPENDENT, Pid::TEXT_SIZE_SPATIUM_DEPENDENT},
    StyledProperty{Sid::WHAMMY_BAR_END_HOOK_TYPE, Pid::END_HOOK_TYPE}, StyledProperty{Sid::WHAMMY_BAR_LINE_WIDTH, Pid::LINE_WIDTH},
    StyledProperty{Sid::WHAMMY_BAR_TEXT, Pid::BEGIN_TEXT}, StyledProperty{Sid::WHAMMY_BAR_PLACEMENT, Pid::PLACEMENT},

    StyledProperty{Sid::WHAMMY_BAR_MUSICAL_SYMBOL_SIZE, Pid::BEGIN_TEXT_MUSIC_SYMBOLS_SIZE},
    StyledProperty{Sid::WHAMMY_BAR_MUSICAL_SYMBOL_SIZE, Pid::CONTINUE_TEXT_MUSIC_SYMBOLS_SIZE},
    StyledProperty{Sid::WHAMMY_BAR_MUSICAL_SYMBOL_SIZE, Pid::END_TEXT_MUSIC_SYMBOLS_SIZE},
    StyledProperty{Sid::DUMMY_MUSICAL_SYMBOLS_SCALE, Pid::BEGIN_TEXT_MUSICAL_SYMBOLS_SCALE},
    StyledProperty{Sid::DUMMY_MUSICAL_SYMBOLS_SCALE, Pid::CONTINUE_TEXT_MUSICAL_SYMBOLS_SCALE},
    StyledProperty{Sid::DUMMY_MUSICAL_SYMBOLS_SCALE, Pid::END_TEXT_MUSICAL_SYMBOLS_SCALE});

WhammyBar::WhammyBar(DummyParentOr<EngravingItem> parent) : ChordTextLineBase(ElementType::WHAMMY_BAR, parent) {
    init_element_style(&::mu::engraving::whammy_bar_style);
    reset_property(Pid::LINE_VISIBLE);

    reset_property(Pid::BEGIN_TEXT_PLACE);
    reset_property(Pid::BEGIN_TEXT);
    reset_property(Pid::CONTINUE_TEXT_PLACE);
    reset_property(Pid::CONTINUE_TEXT);
    reset_property(Pid::END_TEXT_PLACE);
    reset_property(Pid::END_TEXT);
}

PropertyValue WhammyBar::property_default_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::LINE_WIDTH: return style().style_v(Sid::WHAMMY_BAR_LINE_WIDTH);

        case Pid::LINE_STYLE: return style().style_v(Sid::WHAMMY_BAR_LINE_STYLE);

        case Pid::LINE_VISIBLE: return true;

        case Pid::CONTINUE_TEXT_OFFSET:
        case Pid::END_TEXT_OFFSET: return PropertyValue::from_value(PointF(0, 0));

        case Pid::BEGIN_FONT_STYLE: return style().style_v(Sid::WHAMMY_BAR_FONT_STYLE);

        case Pid::BEGIN_TEXT:
        case Pid::CONTINUE_TEXT: return style().style_v(Sid::WHAMMY_BAR_TEXT).value<loia::String>(); // TODO: fix the style

        case Pid::END_TEXT: return "";

        case Pid::BEGIN_HOOK_TYPE: return HookType::NONE;

        case Pid::BEGIN_TEXT_PLACE:
        case Pid::CONTINUE_TEXT_PLACE:
        case Pid::END_TEXT_PLACE: return TextPlace::AUTO;

        case Pid::TEXT_STYLE: return TextStyleType::WHAMMY_BAR;

        case Pid::BEGIN_FILLED_ARROW_HEIGHT: // No arrow endings for whammy bar
        case Pid::BEGIN_FILLED_ARROW_WIDTH:
        case Pid::END_FILLED_ARROW_HEIGHT:
        case Pid::END_FILLED_ARROW_WIDTH:
        case Pid::BEGIN_LINE_ARROW_HEIGHT:
        case Pid::BEGIN_LINE_ARROW_WIDTH:
        case Pid::END_LINE_ARROW_HEIGHT:
        case Pid::END_LINE_ARROW_WIDTH: return Spatium(0.0);

        default: return TextLineBase::property_default_impl(property_id);
    }
}

//---------------------------------------------------------
//   getPropertyStyle
//---------------------------------------------------------

Sid WhammyBar::get_property_style_impl(Pid id) const {
    switch (id) {
        case Pid::PLACEMENT: return Sid::WHAMMY_BAR_PLACEMENT;
        case Pid::BEGIN_FONT_FACE: return Sid::WHAMMY_BAR_FONT_FACE;
        case Pid::BEGIN_FONT_SIZE:
        case Pid::CONTINUE_FONT_SIZE:
        case Pid::END_FONT_SIZE: return Sid::WHAMMY_BAR_FONT_SIZE;
        case Pid::BEGIN_FONT_STYLE:
        case Pid::CONTINUE_FONT_STYLE:
        case Pid::END_FONT_STYLE: return Sid::WHAMMY_BAR_FONT_STYLE;
        case Pid::BEGIN_TEXT_ALIGN:
        case Pid::CONTINUE_TEXT_ALIGN:
        case Pid::END_TEXT_ALIGN: return Sid::WHAMMY_BAR_TEXT_ALIGN;
        case Pid::BEGIN_HOOK_HEIGHT:
        case Pid::END_HOOK_HEIGHT: return Sid::WHAMMY_BAR_HOOK_HEIGHT;
        default: break;
    }
    return TextLineBase::get_property_style_impl(id);
}
} // namespace mu::engraving
