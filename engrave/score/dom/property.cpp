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
module;
#include "engrave/base/macros/global.h"

module engrave.score.types.property;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.dom;

namespace engrave::score {

loia::String property_to_string(Pid id, const PropertyValue &value, bool mscx) {
    if (!value.is_valid()) {
        return loia::String();
    }

    switch (id) {
        case Pid::SYSTEM_BRACKET: // system bracket type
            return engrave::base::text_ops::from_ascii(TConv::to_xml(BracketType(value.to_int())));
        case Pid::ACCIDENTAL_TYPE: return engrave::base::text_ops::from_ascii(Accidental::subtype2name(AccidentalType(value.to_int())));
        case Pid::OTTAVA_TYPE: return engrave::base::text_ops::from_ascii(Ottava::ottava_type_name(OttavaType(value.to_int())));
        case Pid::TREMOLO_TYPE: return engrave::base::text_ops::from_ascii(TConv::to_xml(TremoloType(value.to_int())));
        case Pid::TRILL_TYPE: return engrave::base::text_ops::from_ascii(TConv::to_xml(TrillType(value.to_int())));
        case Pid::VIBRATO_TYPE: return engrave::base::text_ops::from_ascii(TConv::to_xml(VibratoType(value.to_int())));
        default: break;
    }

    switch (property_type(id)) {
        case PType::DURATION_TYPE_WITH_DOTS: ASSERT_X("unknown: TDURATION"); break;
        case PType::TEMPO: ASSERT_X("unknown: TEMPO"); break;
        case PType::GROUPS: ASSERT_X("unknown: GROUPS"); break;
        default: {
            break;
        }
    }

    if (!mscx) {
        // String representation for properties that are written
        // to MSCX in other way (e.g. as XML tag properties).
        switch (value.type()) {
            case PType::POINT: {
                const PointF p(value.value<PointF>());
                return engrave::base::text_ops::arg("%1;%2", engrave::base::text_ops::number(p.x()),
                                                    engrave::base::text_ops::number(p.y()));
            }
            case PType::SIZE: {
                const SizeF s(value.value<SizeF>());
                return engrave::base::text_ops::arg("%1x%2", engrave::base::text_ops::number(s.width()),
                                                    engrave::base::text_ops::number(s.height()));
            }
            case PType::STRING: {
                return value.value<loia::String>();
            }
            default: break;
        }
    }

    return loia::String();
}

} // namespace engrave::score
