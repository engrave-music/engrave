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

#include <loia/vec.h>

#include "slur.h"

namespace mu::engraving {
struct HammerOnPullOff final : Slur {
private:
    DECLARE_CLASSOF(ElementType::HAMMER_ON_PULL_OFF)

public:
    friend struct Factory;

    HammerOnPullOff(DummyParentOr<EngravingItem> parent);
    HammerOnPullOff(const HammerOnPullOff &);

    void update_hopo_text(SlurTieSegmentData &seg);

private:
    struct HopoTextRegion {
        Chord *start_chord = nullptr;
        Chord *end_chord = nullptr;
        bool is_hammer_on = true;
        bool is_valid = true;
    };

    loia::Vec<HopoTextRegion> compute_hopo_text_regions(Chord *start_chord, Chord *end_chord) const;
    void resolve_start_end_notes(Note **start_note, Note **end_note, Chord *start_chord, Chord *end_chord, bool is_tab_staff) const;
};

inline HammerOnPullOff *to_hammer_on_pull_off(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_hammer_on_pull_off());
    return static_cast<HammerOnPullOff *>(e);
}

inline const HammerOnPullOff *to_hammer_on_pull_off(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_hammer_on_pull_off());
    return static_cast<const HammerOnPullOff *>(e);
}
} // namespace mu::engraving
