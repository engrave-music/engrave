module engrave.score.dom:impl_noteline;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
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

namespace engrave::score {
static const ElementStyle note_line_style = ElementStyle::of(
    StyledProperty{Sid::NOTE_LINE_PLACEMENT, Pid::PLACEMENT}, StyledProperty{Sid::NOTE_LINE_FONT_FACE, Pid::BEGIN_FONT_FACE},
    StyledProperty{Sid::NOTE_LINE_FONT_FACE, Pid::CONTINUE_FONT_FACE}, StyledProperty{Sid::NOTE_LINE_FONT_FACE, Pid::END_FONT_FACE},
    StyledProperty{Sid::NOTE_LINE_FONT_SIZE, Pid::BEGIN_FONT_SIZE}, StyledProperty{Sid::NOTE_LINE_FONT_SIZE, Pid::CONTINUE_FONT_SIZE},
    StyledProperty{Sid::NOTE_LINE_FONT_SIZE, Pid::END_FONT_SIZE}, StyledProperty{Sid::NOTE_LINE_FONT_STYLE, Pid::BEGIN_FONT_STYLE},
    StyledProperty{Sid::NOTE_LINE_FONT_STYLE, Pid::CONTINUE_FONT_STYLE}, StyledProperty{Sid::NOTE_LINE_FONT_STYLE, Pid::END_FONT_STYLE},
    StyledProperty{Sid::NOTE_LINE_ALIGN, Pid::BEGIN_TEXT_ALIGN}, StyledProperty{Sid::NOTE_LINE_ALIGN, Pid::CONTINUE_TEXT_ALIGN},
    StyledProperty{Sid::NOTE_LINE_ALIGN, Pid::END_TEXT_ALIGN}, StyledProperty{Sid::NOTE_LINE_POSITION, Pid::BEGIN_TEXT_POSITION},
    StyledProperty{Sid::NOTE_LINE_POSITION, Pid::CONTINUE_TEXT_POSITION}, StyledProperty{Sid::NOTE_LINE_POSITION, Pid::END_TEXT_POSITION},
    StyledProperty{Sid::NOTE_LINE_FONT_SPATIUM_DEPENDENT, Pid::TEXT_SIZE_SPATIUM_DEPENDENT},
    StyledProperty{Sid::NOTE_LINE_WIDTH, Pid::LINE_WIDTH}, StyledProperty{Sid::NOTE_LINE_STYLE, Pid::LINE_STYLE},
    StyledProperty{Sid::NOTE_LINE_DASH_LINE_LEN, Pid::DASH_LINE_LEN}, StyledProperty{Sid::NOTE_LINE_DASH_GAP_LEN, Pid::DASH_GAP_LEN},
    StyledProperty{Sid::NOTE_LINE_END_LINE_ARROW_HEIGHT, Pid::END_LINE_ARROW_HEIGHT},
    StyledProperty{Sid::NOTE_LINE_END_LINE_ARROW_WIDTH, Pid::END_LINE_ARROW_WIDTH},
    StyledProperty{Sid::NOTE_LINE_BEGIN_LINE_ARROW_HEIGHT, Pid::BEGIN_LINE_ARROW_HEIGHT},
    StyledProperty{Sid::NOTE_LINE_BEGIN_LINE_ARROW_WIDTH, Pid::BEGIN_LINE_ARROW_WIDTH},
    StyledProperty{Sid::NOTE_LINE_END_FILLED_ARROW_HEIGHT, Pid::END_FILLED_ARROW_HEIGHT},
    StyledProperty{Sid::NOTE_LINE_END_FILLED_ARROW_WIDTH, Pid::END_FILLED_ARROW_WIDTH},
    StyledProperty{Sid::NOTE_LINE_BEGIN_FILLED_ARROW_HEIGHT, Pid::BEGIN_FILLED_ARROW_HEIGHT},
    StyledProperty{Sid::NOTE_LINE_BEGIN_FILLED_ARROW_WIDTH, Pid::BEGIN_FILLED_ARROW_WIDTH},
    StyledProperty{Sid::NOTE_LINE_MUSICAL_SYMBOL_SIZE, Pid::BEGIN_TEXT_MUSIC_SYMBOLS_SIZE},
    StyledProperty{Sid::NOTE_LINE_MUSICAL_SYMBOL_SIZE, Pid::CONTINUE_TEXT_MUSIC_SYMBOLS_SIZE},
    StyledProperty{Sid::NOTE_LINE_MUSICAL_SYMBOL_SIZE, Pid::END_TEXT_MUSIC_SYMBOLS_SIZE},
    StyledProperty{Sid::DUMMY_MUSICAL_SYMBOLS_SCALE, Pid::BEGIN_TEXT_MUSICAL_SYMBOLS_SCALE},
    StyledProperty{Sid::DUMMY_MUSICAL_SYMBOLS_SCALE, Pid::CONTINUE_TEXT_MUSICAL_SYMBOLS_SCALE},
    StyledProperty{Sid::DUMMY_MUSICAL_SYMBOLS_SCALE, Pid::END_TEXT_MUSICAL_SYMBOLS_SCALE});

NoteLine::NoteLine(EngravingObject *parent) : TextLineBase(ElementType::NOTELINE, parent, ElementFlag::NOTHING) {
    init_element_style(&::engrave::score::note_line_style);

    static const loia::Array<Pid, 18> properties_to_initialise{Pid::BEGIN_TEXT,
                                                               Pid::CONTINUE_TEXT,
                                                               Pid::END_TEXT,
                                                               Pid::LINE_VISIBLE,
                                                               Pid::BEGIN_TEXT_OFFSET,
                                                               Pid::CONTINUE_TEXT_OFFSET,
                                                               Pid::END_TEXT_OFFSET,
                                                               Pid::BEGIN_HOOK_TYPE,
                                                               Pid::END_HOOK_TYPE,
                                                               Pid::BEGIN_TEXT_PLACE,
                                                               Pid::CONTINUE_TEXT_PLACE,
                                                               Pid::END_TEXT_PLACE,
                                                               Pid::BEGIN_HOOK_HEIGHT,
                                                               Pid::END_HOOK_HEIGHT,
                                                               Pid::DIAGONAL,
                                                               Pid::NOTELINE_PLACEMENT,
                                                               Pid::GAP_BETWEEN_TEXT_AND_LINE,
                                                               Pid::SYSTEM_FLAG};

    for (const Pid &pid : properties_to_initialise) {
        reset_property(pid);
    }
}

NoteLine::NoteLine(const NoteLine &nl) : TextLineBase(nl), line_end_placement_(nl.line_end_placement_) {}

PropertyValue NoteLine::property_default_impl(Pid property_id) const {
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
        case Pid::BEGIN_HOOK_HEIGHT:
        case Pid::END_HOOK_HEIGHT: return 1.5_sp;
        case Pid::PLACEMENT: return PlacementV::ABOVE;
        case Pid::DIAGONAL: return true;
        case Pid::NOTELINE_PLACEMENT: return NoteLineEndPlacement::OFFSET_ENDS;
        case Pid::GAP_BETWEEN_TEXT_AND_LINE: return 0.5_sp;
        case Pid::SYSTEM_FLAG: return false;
        case Pid::TEXT_STYLE: return TextStyleType::NOTELINE;
        default: return TextLineBase::property_default_impl(property_id);
    }
}

PropertyValue NoteLine::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::PLAY: return PropertyValue();
        case Pid::PLACEMENT: return PlacementV::ABOVE;
        case Pid::NOTELINE_PLACEMENT: return line_end_placement_;
        default: return TextLineBase::get_property_impl(property_id);
    }
}

bool NoteLine::set_property_impl(Pid property_id, const PropertyValue &val) {
    before_write();
    switch (property_id) {
        case Pid::PLAY: break;
        case Pid::NOTELINE_PLACEMENT: set_line_end_placement(val.value<NoteLineEndPlacement>()); break;
        default: return TextLineBase::set_property_impl(property_id, val);
    }

    return true;
}

void NoteLine::reset_impl() {
    before_write();
    reset_property_linked(Pid::NOTELINE_PLACEMENT);
    TextLineBase::reset_impl();
}
} // namespace engrave::score
