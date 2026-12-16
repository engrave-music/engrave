module engrave.score.dom:impl_parenthesis;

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
import :chord_note;

/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2024 MuseScore Limited and others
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

Parenthesis::Parenthesis(DummyParentOr<EngravingItem> parent) : EngravingItem(ElementType::PARENTHESIS, parent, ElementFlag::NOTHING) {}

Parenthesis::Parenthesis(const Parenthesis &p) : EngravingItem(p) {
    direction_value = p.direction_value;
    if (is_checkpoint_copy_active()) {
        follow_parent_color_ = p.follow_parent_color_;
    }
}

PropertyValue Parenthesis::get_property_impl(Pid pid) const {
    switch (pid) {
        case Pid::HORIZONTAL_DIRECTION: return direction();
        default: return EngravingItem::get_property_impl(pid);
    }
}

bool Parenthesis::set_property_impl(Pid pid, const PropertyValue &v) {
    before_write();
    switch (pid) {
        case Pid::HORIZONTAL_DIRECTION: set_direction(v.value<DirectionH>()); break;
        default: return EngravingItem::set_property_impl(pid, v);
    }

    return true;
}

PropertyValue Parenthesis::property_default_impl(Pid pid) const {
    switch (pid) {
        case Pid::HORIZONTAL_DIRECTION: return DirectionH::LEFT;
        default: return EngravingItem::property_default_impl(pid);
    }
}

bool Parenthesis::follow_parent_cur_color() const { return follow_parent_color_; }

void Parenthesis::set_follow_parent_color(bool val) {
    before_write();
    follow_parent_color_ = val;
}

Color Parenthesis::cur_color_impl() const {
    if (follow_parent_color_ && layout_parent()) {
        return layout_parent()->cur_color();
    }

    return get_property(Pid::COLOR).value<Color>();
}
