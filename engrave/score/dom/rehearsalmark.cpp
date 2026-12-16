module engrave.score.dom:impl_rehearsalmark;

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
import :measure;
import :text;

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
//---------------------------------------------------------
//   rehearsalMarkStyle
//---------------------------------------------------------

static const ElementStyle rehearsal_mark_style = ElementStyle::of(StyledProperty{Sid::REHEARSAL_MARK_PLACEMENT, Pid::PLACEMENT},
                                                                  StyledProperty{Sid::REHEARSAL_MARK_MIN_DISTANCE, Pid::MIN_DISTANCE});

static const ElementStyle main_rehearsal_mark_style =
    ElementStyle::of(StyledProperty{Sid::REHEARSAL_MARK_FRAME_TYPE, Pid::FRAME_TYPE},
                     StyledProperty{Sid::REHEARSAL_MARK_FONT_SIZE, Pid::FONT_SIZE}, StyledProperty{Sid::REHEARSAL_MARK_ALIGN, Pid::ALIGN});

static const ElementStyle additional_rehearsal_mark_style =
    ElementStyle::of(StyledProperty{Sid::TEMPO_FRAME_TYPE, Pid::FRAME_TYPE}, StyledProperty{Sid::TEMPO_FONT_SIZE, Pid::FONT_SIZE},
                     StyledProperty{Sid::TEMPO_ALIGN, Pid::ALIGN});

//---------------------------------------------------------
//   RehearsalMark
//---------------------------------------------------------

RehearsalMark::RehearsalMark(DummyParentOr<Segment> parent)
    : TextBase(ElementType::REHEARSAL_MARK, parent, TextStyleType::REHEARSAL_MARK, ElementFlag::ON_STAFF) {
    init_element_style(&::engrave::score::rehearsal_mark_style);
    set_system_flag(true);
}

//---------------------------------------------------------
//   setType
//---------------------------------------------------------

void RehearsalMark::set_type(RehearsalMark::Type type) {
    before_write();
    if (type == type_) {
        return;
    }
    type_ = type;
    apply_type_style();
}

void RehearsalMark::apply_type_style() {
    const auto &elem_style_map =
        (type_ == Type::MAIN ? ::engrave::score::main_rehearsal_mark_style : ::engrave::score::additional_rehearsal_mark_style);
    for (const auto &elem : elem_style_map) {
        if (property_flags(elem.pid) == PropertyFlags::STYLED) {
            set_property(elem.pid, style().style_v(elem.sid));
        }
    }
}

void RehearsalMark::style_changed_impl() {
    TextBase::style_changed_impl();
    apply_type_style();
}

//---------------------------------------------------------
//   propertyDefault
//---------------------------------------------------------

engrave::score::PropertyValue RehearsalMark::property_default_impl(Pid id) const {
    switch (id) {
        case Pid::TEXT_STYLE: return TextStyleType::REHEARSAL_MARK;
        case Pid::PLACEMENT: return style().style_v(Sid::REHEARSAL_MARK_PLACEMENT);
        default: return TextBase::property_default_impl(id);
    }
}
} // namespace engrave::score
