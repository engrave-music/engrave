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

#include "soundflag.h"

#include <climits>

#include "linkedobjects.h"
#include "mscore.h"
#include "score.h"

using namespace mu::engraving;

SoundFlag::SoundFlag(DummyParentOr<EngravingItem> parent) : EngravingItem(ElementType::SOUND_FLAG, parent) {
    //! draw on top of all elements
    set_z(INT_MAX);
}

SoundFlag *SoundFlag::clone() const { return new SoundFlag(*this); }

PropertyValue SoundFlag::get_property(Pid id) const {
    switch (id) {
        case Pid::PLAY: return play_;
        case Pid::VISIBLE:
        case Pid::AUTOPLACE:
        case Pid::SMALL: return PropertyValue();
        case Pid::APPLY_TO_ALL_STAVES: return apply_to_all_staves_;
        default: return EngravingItem::get_property(id);
    }
}

bool SoundFlag::set_property(Pid id, const PropertyValue &value) {
    switch (id) {
        case Pid::PLAY: play_ = value.to_bool(); return true;
        case Pid::VISIBLE:
        case Pid::AUTOPLACE:
        case Pid::SMALL: return false;
        case Pid::APPLY_TO_ALL_STAVES: apply_to_all_staves_ = value.to_bool(); return true;
        default: return EngravingItem::set_property(id, value);
    }
}

PropertyValue SoundFlag::property_default(Pid id) const {
    switch (id) {
        case Pid::PLAY: return true;
        case Pid::VISIBLE:
        case Pid::AUTOPLACE:
        case Pid::SMALL: return PropertyValue();
        case Pid::APPLY_TO_ALL_STAVES: return true;
        default: return EngravingItem::property_default(id);
    }
}

const SoundFlag::PresetCodes &SoundFlag::sound_presets() const { return sound_presets_; }

void SoundFlag::set_sound_presets(const PresetCodes &sound_presets) { sound_presets_ = sound_presets; }

const SoundFlag::PlayingTechniqueCode &SoundFlag::playing_technique() const { return playing_technique_; }

void SoundFlag::set_playing_technique(const PlayingTechniqueCode &technique) { playing_technique_ = technique; }

bool SoundFlag::play() const { return play_; }

void mu::engraving::SoundFlag::set_play(bool play) { play_ = play; }

bool SoundFlag::apply_to_all_staves() const { return apply_to_all_staves_; }

void SoundFlag::set_apply_to_all_staves(bool apply) { apply_to_all_staves_ = apply; }

void SoundFlag::clear() {
    if (sound_presets_.empty() && playing_technique_.empty()) {
        return;
    }

    sound_presets_.clear();
    playing_technique_.clear();

    trigger_layout();
}
