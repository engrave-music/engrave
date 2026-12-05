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

#include "bagpembell.h"

#include <loia/string.h>
#include <loia/vec.h>

#include "log.h"
#include "types/typesconv.h"

using namespace mu;
using namespace mu::engraving;

// Staff line and pitch for every bagpipe note
const BagpipeNoteInfo BagpipeEmbellishment::bagpipe_noteinfo_list[] = {{"LG", 6, 65},  {"LA", 5, 67}, {"B", 4, 69},
                                                                       {"C", 3, 71},                                // actually C#
                                                                       {"D", 2, 72},   {"E", 1, 74},  {"F", 0, 76}, // actually F#
                                                                       {"HG", -1, 77}, {"HA", -2, 79}};

//---------------------------------------------------------
//   resolveNoteList
//     return notes as list of indices in BagpipeNoteInfoList
//---------------------------------------------------------

BagpipeNoteList BagpipeEmbellishment::resolve_note_list() const {
    BagpipeNoteList nl;

    loia::Vec<loia::String> notes = TConv::embellishment_notes(embel_type_);
    int note_info_size = sizeof(::mu::engraving::BagpipeEmbellishment::bagpipe_noteinfo_list) /
                         sizeof(*::mu::engraving::BagpipeEmbellishment::bagpipe_noteinfo_list);
    for (const loia::String &note : notes) {
        // search for note in BagpipeNoteInfoList
        for (int i = 0; i < note_info_size; ++i) {
            if (note == ::mu::engraving::BagpipeEmbellishment::bagpipe_noteinfo_list[i].name) {
                // found it, append to list
                nl.push_back(i);
                break;
            }
        }
    }

    return nl;
}

//---------------------------------------------------------
//   mag
//      return fixed magnification
//---------------------------------------------------------

double BagpipeEmbellishment::mag_impl() const { return 0.7; }
