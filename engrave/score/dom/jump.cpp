module engrave.score.dom:impl_jump;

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
import :score;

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

using namespace engrave::score;

namespace engrave::score {
static const ElementStyle jump_style = ElementStyle::of(StyledProperty{Sid::REPEAT_RIGHT_PLACEMENT, Pid::PLACEMENT},
                                                        StyledProperty{Sid::REPEAT_MIN_DISTANCE, Pid::MIN_DISTANCE});

const loia::Vec<JumpTypeTableItem> jump_type_table =
    loia::Vec<JumpTypeTableItem>::of(JumpTypeTableItem{JumpType::DC, "D.C.", "start", "end", ""},
                                     JumpTypeTableItem{JumpType::DC_AL_FINE, "D.C. al Fine", "start", "fine", ""},
                                     JumpTypeTableItem{JumpType::DC_AL_CODA, "D.C. al Coda", "start", "coda", "codab"},
                                     JumpTypeTableItem{JumpType::DS_AL_CODA, "D.S. al Coda", "segno", "coda", "codab"},
                                     JumpTypeTableItem{JumpType::DS_AL_FINE, "D.S. al Fine", "segno", "fine", ""},
                                     JumpTypeTableItem{JumpType::DS, "D.S.", "segno", "end", ""},

                                     JumpTypeTableItem{JumpType::DC_AL_DBLCODA, "D.C. al Doppia Coda", "start", "varcoda", "codab"},
                                     JumpTypeTableItem{JumpType::DS_AL_DBLCODA, "D.S. al Doppia Coda", "segno", "varcoda", "codab"},
                                     JumpTypeTableItem{JumpType::DSS, "Dal Doppio Segno", "varsegno", "end", ""},
                                     JumpTypeTableItem{JumpType::DSS_AL_CODA, "D.D.S. al Coda", "varsegno", "coda", "codab"},
                                     JumpTypeTableItem{JumpType::DSS_AL_DBLCODA, "D.D.S. al Doppia Coda", "varsegno", "varcoda", "codab"},
                                     JumpTypeTableItem{JumpType::DSS_AL_FINE, "D.D.S. al Fine", "varsegno", "fine", ""});

Jump::Jump(DummyParentOr<Measure> parent)
    : TextBase(ElementType::JUMP, parent, TextStyleType::REPEAT_RIGHT, ElementFlag::SYSTEM | ElementFlag::ON_STAFF) {
    init_element_style(&::engrave::score::jump_style);
    play_repeats_ = false;
}

void Jump::set_jump_type(JumpType t) {
    before_write();
    for (const JumpTypeTableItem &p : ::engrave::score::jump_type_table) {
        if (p.type == t) {
            set_plain_text(PlainText{p.text});
            set_jump_to(loia::String(p.jump_to));
            set_play_until(loia::String(p.play_until));
            set_continue_at(loia::String(p.continue_at));
            init_text_style_type(TextStyleType::REPEAT_RIGHT);
            break;
        }
    }
}

JumpType Jump::jump_type() const {
    for (const JumpTypeTableItem &t : ::engrave::score::jump_type_table) {
        if (jump_to_ == t.jump_to && play_until_ == t.play_until && continue_at_ == t.continue_at) {
            return t.type;
        }
    }
    return JumpType::USER;
}

PropertyValue Jump::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::JUMP_TO: return jump_to();
        case Pid::PLAY_UNTIL: return play_until();
        case Pid::CONTINUE_AT: return continue_at();
        case Pid::PLAY_REPEATS: return play_repeats();
        default: break;
    }
    return TextBase::get_property_impl(property_id);
}

bool Jump::set_property_impl(Pid property_id, const PropertyValue &v) {
    before_write();
    switch (property_id) {
        case Pid::JUMP_TO: set_jump_to(v.value<loia::String>()); break;
        case Pid::PLAY_UNTIL: set_play_until(v.value<loia::String>()); break;
        case Pid::CONTINUE_AT: set_continue_at(v.value<loia::String>()); break;
        case Pid::PLAY_REPEATS: set_play_repeats(v.to_bool()); break;
        default:
            if (!TextBase::set_property_impl(property_id, v)) {
                return false;
            }
            break;
    }
    trigger_layout();
    score()->invalidate_repeat_list();
    return true;
}

PropertyValue Jump::property_default_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::JUMP_TO:
        case Pid::PLAY_UNTIL:
        case Pid::CONTINUE_AT: return loia::String();
        case Pid::PLAY_REPEATS: return false;
        case Pid::PLACEMENT: return PlacementV::ABOVE;
        default: break;
    }
    return TextBase::property_default_impl(property_id);
}
} // namespace engrave::score
