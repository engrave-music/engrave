module engrave.score.dom:impl_beambase;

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
import :beam;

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

BeamBase::BeamBase(const ElementType &type, EngravingObject *parent, ElementFlags flags) : EngravingItem(type, parent, flags) {}

BeamBase::BeamBase(const BeamBase &b) : EngravingItem(b) {
    cross_staff_move_value = b.cross_staff_move_value;
    direction_ = b.direction_;
    manual_beam_position_[0] = b.manual_beam_position_[0];
    manual_beam_position_[1] = b.manual_beam_position_[1];
}

void BeamBase::change_property_impl(Pid id, const PropertyValue &v, PropertyFlags ps) {
    before_write();
    if (id == Pid::BEAM_CROSS_STAFF_MOVE) {
        if (!accept_cross_staff_move(v.to_int())) {
            return;
        }
        reset_property_linked(Pid::USER_MODIFIED);
        reset_property_linked(Pid::BEAM_POS);
    }
    EngravingItem::change_property_impl(id, v, ps);
}

PropertyValue BeamBase::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::BEAM_CROSS_STAFF_MOVE: return cross_staff_move();
        case Pid::STEM_DIRECTION: return direction();
        case Pid::USER_MODIFIED: return has_manual_beam_position();
        default: return EngravingItem::get_property_impl(property_id);
    }
}

bool BeamBase::set_property_impl(Pid property_id, const PropertyValue &v) {
    before_write();
    switch (property_id) {
        case Pid::BEAM_CROSS_STAFF_MOVE: set_cross_staff_move(v.to_int()); break;
        case Pid::STEM_DIRECTION: set_direction(v.value<DirectionV>()); break;
        case Pid::USER_MODIFIED: set_manual_beam_position(v.to_bool()); break;
        default:
            if (!EngravingItem::set_property_impl(property_id, v)) {
                return false;
            }
            break;
    }

    trigger_layout();
    set_generated(false);
    return true;
}

PropertyValue BeamBase::property_default_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::BEAM_CROSS_STAFF_MOVE: return 0;
        case Pid::STEM_DIRECTION: return DirectionV::AUTO;
        case Pid::USER_MODIFIED: return false;
        default: return EngravingItem::property_default_impl(property_id);
    }
}

int BeamBase::cross_staff_idx() const {
    const auto *ld = ldata();
    return default_cross_staff_idx() +
           (is_layout_data_current() ? ld->effective_cross_staff_move.value_or(cross_staff_move_value) : cross_staff_move_value);
}

int BeamBase::default_cross_staff_idx() const {
    double average = 0.5 * (static_cast<double>(min_cr_move()) + static_cast<double>(max_cr_move()));
    return loia::ceil(average);
}

bool BeamBase::accept_cross_staff_move(int move) const {
    const auto [min_move, max_move] =
        is_beam() ? static_cast<const Beam *>(this)->source_staff_move_bounds() : loia::Pair{min_cr_move(), max_cr_move()};
    const int default_idx = loia::ceil(0.5 * (static_cast<double>(min_move) + static_cast<double>(max_move)));
    const int new_cross_staff_idx = default_idx + move;
    return new_cross_staff_idx >= min_move && new_cross_staff_idx <= max_move + 1;
}

bool BeamBase::has_manual_beam_position() const {
    int idx = direction_idx();
    if (const auto *table = authored_override_table(this)) {
        const auto &entries = table->entries();
        return loia::any_of(entries.begin(), entries.end(), [idx](const auto &entry) {
            return entry.child.role == AuthoredChildRole::BEAM_FRAGMENT && entry.child.direction == idx && entry.pid == Pid::BEAM_POS;
        });
    }
    return manual_beam_position_[idx];
}

void BeamBase::set_manual_beam_position(bool val) {
    before_write();
    int idx = direction_idx();
    if (is_beam()) {
        auto *beam = static_cast<Beam *>(this);
        if (val) {
            if (!has_manual_beam_position()) beam->set_beam_pos(PairF(0.0, 0.0));
        } else {
            beam->authored_overrides.edit_entries().erase_if(
                [idx](const auto &entry) { return entry.child.role == AuthoredChildRole::BEAM_FRAGMENT && entry.child.direction == idx; });
        }
        return;
    }
    if (auto *table = authored_override_table(this)) {
        const AuthoredChildKey key{AuthoredChildRole::BEAM_FRAGMENT, 0, static_cast<loia::u8>(idx)};
        if (val && !table->find(key, Pid::BEAM_POS))
            table->set({key, Pid::BEAM_POS, PropertyValue::from_value(PairF(0.0, 0.0)), PropertyFlags::NOSTYLE});
        else if (!val)
            table->erase(key, Pid::BEAM_POS);
        return;
    }
    manual_beam_position_[idx] = val;
}

int BeamBase::max_cr_move() const {
    return is_beam() ? static_cast<const Beam *>(this)->max_cr_move_impl() : static_cast<const TremoloTwoChord *>(this)->max_cr_move_impl();
}

int BeamBase::min_cr_move() const {
    return is_beam() ? static_cast<const Beam *>(this)->min_cr_move_impl() : static_cast<const TremoloTwoChord *>(this)->min_cr_move_impl();
}

void BeamBase::set_direction(DirectionV v) {
    before_write();
    is_beam() ? static_cast<Beam *>(this)->set_direction_impl(v) : static_cast<TremoloTwoChord *>(this)->set_direction_impl(v);
}

void BeamBase::clear_beam_segments() {
    before_write();
    is_beam() ? static_cast<Beam *>(this)->clear_beam_segments_impl() : static_cast<TremoloTwoChord *>(this)->clear_beam_segments_impl();
}

void BeamBase::clear_beam_segments_impl() {
    before_write();
    if (!has_layout_data()) return;
    mutldata()->beam_segments.clear();
}
