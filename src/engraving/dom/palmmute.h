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

#pragma once

#include "chordtextlinebase.h"

namespace mu::engraving {
struct PalmMute final : ChordTextLineBase {
private:
    DECLARE_CLASSOF(ElementType::PALM_MUTE)

public:
    PalmMute(DummyParentOr<EngravingItem> parent);

    PropertyValue property_default_impl(Pid property_id) const;

    void set_channel();

protected:
    friend struct PalmMuteLine;
};

inline PalmMute *to_palm_mute(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_palm_mute());
    return static_cast<PalmMute *>(e);
}

inline const PalmMute *to_palm_mute(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_palm_mute());
    return static_cast<const PalmMute *>(e);
}
} // namespace mu::engraving
