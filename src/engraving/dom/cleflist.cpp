module engrave.engraving.dom:impl_cleflist;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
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
import :staff;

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

using namespace mu;

namespace mu::engraving {
//---------------------------------------------------------
//   ClefTypeList::operator==
//---------------------------------------------------------

bool ClefTypeList::operator==(const ClefTypeList &t) const noexcept {
    return t.concert_clef == concert_clef && t.transposing_clef == transposing_clef;
}

//---------------------------------------------------------
//   clef
//---------------------------------------------------------

ClefTypeList ClefList::clef(int tick) const {
    if (empty()) {
        return ClefTypeList(ClefType::INVALID, ClefType::INVALID);
    }
    auto i = upper_bound(tick);
    if (i == begin()) {
        return ClefTypeList(ClefType::INVALID, ClefType::INVALID);
    }
    return (--i)->second;
}

//---------------------------------------------------------
//   setClef
//---------------------------------------------------------

void ClefList::set_clef(int tick, ClefTypeList ctl) {
    auto i = find(tick);
    if (i == end()) {
        emplace(tick, ctl);
    } else {
        i->second = ctl;
    }
}

//---------------------------------------------------------
//   nextClefTick
//
//    return the tick at which the clef after tick is located
//    return -1, if no such clef
//---------------------------------------------------------

int ClefList::next_clef_tick(int tick) const {
    if (empty()) {
        return -1;
    }
    auto i = upper_bound(tick + 1);
    if (i == end()) {
        return -1;
    }
    return i->first;
}

//---------------------------------------------------------
//   currentClefTick
//
//    return the tick position of the clef currently
//    in effect at tick
//---------------------------------------------------------

int ClefList::current_clef_tick(int tick) const {
    if (empty()) {
        return 0;
    }
    auto i = upper_bound(tick);
    if (i == begin()) {
        return 0;
    }
    --i;
    return i->first;
}
} // namespace mu::engraving
