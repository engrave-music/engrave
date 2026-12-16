module;
#include "engrave/base/macros/global.h"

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

using namespace engrave::score;

static const ElementStyle staff_style = ElementStyle::of(StyledProperty{Sid::STAFF_TEXT_PLACEMENT, Pid::PLACEMENT},
                                                         StyledProperty{Sid::STAFF_TEXT_MIN_DISTANCE, Pid::MIN_DISTANCE});

StaffText::StaffText(DummyParentOr<Segment> parent, TextStyleType tid)
    : StaffTextBase(ElementType::STAFF_TEXT, parent, tid, ElementFlag::ON_STAFF) {
    init_element_style(&::staff_style);
    reset_property(Pid::MUSIC_SYMBOL_SIZE);
}

StaffText::StaffText(const StaffText &t) : StaffTextBase(t) {
    if (is_tx_snapshot_active()) {
        sound_flag_ = t.sound_flag_;
        return;
    }
    if (SoundFlag *sf = t.sound_flag()) {
        set_sound_flag(sf->clone());
    }
}

StaffText::~StaffText() {
    SoundFlag *sf = resolve(sound_flag_);
    sound_flag_ = {};
    delete sf;
}

EngravingItem *StaffText::linked_clone_impl() {
    StaffText *clone = static_cast<StaffText *>(StaffTextBase::linked_clone_impl());

    if (SoundFlag *clone_sf = clone->sound_flag(), *self_sf = sound_flag(); clone_sf && self_sf) {
        mutate_link_objects(clone_sf, self_sf);
    }

    return clone;
}

PropertyValue StaffText::property_default_impl(Pid id) const {
    switch (id) {
        case Pid::TEXT_STYLE: return TextStyleType::STAFF;
        default: return StaffTextBase::property_default_impl(id);
    }
}

void StaffText::scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const {
    if (SoundFlag *sf = sound_flag()) {
        sf->scan_elements(func);
    }

    StaffTextBase::scan_elements_impl(func);
}

void StaffText::add_impl(EngravingItem *e) {
    before_write();
    e->set_ownership_parent(this);
    e->set_track(track());

    switch (e->type()) {
        case ElementType::SOUND_FLAG:
            set_sound_flag(to_sound_flag(e));
            source_child_added(*this, e);
            e->added();
            return;
        default: break;
    }

    StaffTextBase::add_impl(e);
}

void StaffText::remove_impl(EngravingItem *e) {
    before_write();
    switch (e->type()) {
        case ElementType::SOUND_FLAG: {
            if (sound_flag() == e) {
                set_sound_flag(nullptr);
                source_child_removed(*this, e);
                e->removed();
                return;
            } else {
                LOGD("StaffText::remove: %s %p there is already another sound flag", e->type_name(), e);
            }
            break;
        }
        default: break;
    }

    StaffTextBase::remove_impl(e);
}

void StaffText::set_track_impl(track_idx_t idx) {
    before_write();
    StaffTextBase::set_track_impl(idx);

    if (SoundFlag *sf = sound_flag()) {
        sf->set_track(idx);
    }
}

bool StaffText::has_sound_flag() const { return sound_flag() != nullptr; }

SoundFlag *StaffText::sound_flag() const { return resolve(sound_flag_); }

void StaffText::set_sound_flag(SoundFlag *flag) {
    before_write();
    if (sound_flag() == flag) {
        return;
    }

    sound_flag_ = EngravingObject::dom_handle(flag);

    if (flag) {
        flag->set_ownership_parent(this);
        flag->set_track(track());
    }

    trigger_layout();
}
