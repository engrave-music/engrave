module engrave.engraving.rw;

import loia;
import engrave;
import engrave.testing;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import engrave.engraving.dom;

extern "C++" {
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

using namespace mu::engraving;
using namespace mu::engraving::write;

EngravingConfiguration *WriteContext::configuration() const { return score_->configuration(); }

EID WriteContext::first_emitted_spanner_link(loia::u32 link_group_id, ElementType type, EID eid) {
    return link_group_id != 0 ? spanner_links.try_emplace(loia::Pair{link_group_id, type}, eid).first->second : eid;
}
} // extern "C++"
