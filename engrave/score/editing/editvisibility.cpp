module engrave.score.editing;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;

/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

using namespace engrave::score;

void EditVisibility::change_chord_child_visible(Chord *chord, AuthoredChildKey key, bool visible) {
    const auto *entry = chord->authored_overrides.find(key, Pid::VISIBLE);
    if ((entry ? entry->value.to_bool() : true) == visible) return;
    chord->master_score()->mutation_session()->mutate_authored(*chord, key, Pid::VISIBLE, visible);
}

void EditVisibility::change_dots_visible(EngravingItem *owner, int count, bool visible) {
    const auto &table = *authored_override_table(owner);
    for (loia::u32 i = 0; i < loia::u32(count); ++i) {
        const AuthoredChildKey key{AuthoredChildRole::DOT, i};
        const auto *entry = table.find(key, Pid::VISIBLE);
        if ((entry ? entry->value.to_bool() : owner->visible()) != visible)
            owner->master_score()->mutation_session()->mutate_authored(*owner, key, Pid::VISIBLE, visible);
    }
}
