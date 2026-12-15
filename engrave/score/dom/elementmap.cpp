module engrave.engraving.dom:impl_elementmap;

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

namespace engrave::score {
EngravingItem *ElementMap::find_new(EngravingItem *o) const { return engrave::base::value(*this, o, nullptr); }

void ElementMap::add(EngravingItem *o, EngravingItem *n) { insert_or_assign(o, n); }

//---------------------------------------------------------
//   findNew
//---------------------------------------------------------

Tuplet *TupletMap::find_new(Tuplet *o) {
    for (const Tuplet2 &t2 : map_) {
        if (t2.o == o) {
            return t2.n;
        }
    }
    return 0;
}
} // namespace engrave::score
