module engrave.engraving.dom:impl_keylist;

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
//   key
//
//    locates the key sig currently in effect at tick
//---------------------------------------------------------

KeySigEvent KeyList::key(int tick) const {
    KeySigEvent ke;
    ke.set_concert_key(Key::C);

    if (empty()) {
        return ke;
    }
    auto i = upper_bound(tick);
    if (i == begin()) {
        return ke;
    }
    return (--i)->second;
}

//---------------------------------------------------------
//   setKey
//---------------------------------------------------------

void KeyList::set_key(int tick, KeySigEvent k) {
    auto i = find(tick);
    if (i == end()) {
        emplace(tick, k);
    } else {
        i->second = k;
    }
}

//---------------------------------------------------------
//   nextKeyTick
//
//    return the tick at which the key sig after tick is located
//    return -1, if no such a key sig
//---------------------------------------------------------

int KeyList::next_key_tick(int tick) const {
    if (empty()) {
        return -1;
    }
    auto i = upper_bound(tick + 1);
    return i == end() ? -1 : i->first;
}

//---------------------------------------------------------
//   prevKey
//
//    returns the key before the current key for tick
//---------------------------------------------------------

KeySigEvent KeyList::prev_key(int tick) const {
    KeySigEvent kc;
    kc.set_concert_key(Key::C);

    if (empty()) {
        return kc;
    }
    auto i = upper_bound(tick);
    if (i == begin()) {
        return kc;
    }
    --i;
    if (i == begin()) {
        return kc;
    }
    return (--i)->second;
}

//---------------------------------------------------------
//   currentKeyTick
//
//    return the tick position of the key currently
//    in effect at tick
//---------------------------------------------------------

int KeyList::current_key_tick(int tick) const {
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
