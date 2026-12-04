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
#include "dumplayoutdata.h"

#include "dom/score.h"

using namespace mu::engraving;
using namespace mu::engraving::rendering::score;

static void dump_layout_data(const EngravingObject *obj, loia::String &out) {
    for (EngravingObject *ch : obj->children()) {
        if (ch->is_engraving_item()) {
            to_engraving_item(ch)->ldata()->dump(out);
        }

        dump_layout_data(ch, out);
    }
}

loia::String DumpLayoutData::dump(const Score *s) {
    loia::String out;
    // Start from the score, which owns the pages, the systems and the measures; the
    // root item only leads to the dummy.
    dump_layout_data(s, out);
    return out;
}
