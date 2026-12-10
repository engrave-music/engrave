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

#pragma once

#include <loia/string.h>
#include <loia/vec.h>

#include "engravingitem.h"

namespace mu::engraving {
struct SoundFlag final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::SOUND_FLAG)

public:
    explicit SoundFlag(DummyParentOr<EngravingItem> parent);

    PropertyValue get_property_impl(Pid id) const;
    bool set_property_impl(Pid id, const PropertyValue &value);
    PropertyValue property_default_impl(Pid id) const;

    using PresetCodes = loia::Vec<loia::String>;
    using PlayingTechniqueCode = loia::String;

    const PresetCodes &sound_presets() const;
    void set_sound_presets(const PresetCodes &sound_presets);

    const PlayingTechniqueCode &playing_technique() const;
    void set_playing_technique(const PlayingTechniqueCode &technique);

    bool play() const;
    void set_play(bool play);

    bool apply_to_all_staves() const;
    void set_apply_to_all_staves(bool apply);

private:
    PresetCodes sound_presets_;
    PlayingTechniqueCode playing_technique_;

    bool play_ = true;
    bool apply_to_all_staves_ = true;
};

inline SoundFlag *to_sound_flag(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_sound_flag());
    return static_cast<SoundFlag *>(e);
}

inline const SoundFlag *to_sound_flag(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_sound_flag());
    return static_cast<const SoundFlag *>(e);
}
} // namespace mu::engraving
