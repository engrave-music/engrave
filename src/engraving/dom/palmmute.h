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

#ifndef MU_ENGRAVING_PALM_MUTE_H
#define MU_ENGRAVING_PALM_MUTE_H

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
} // namespace mu::engraving
#endif
