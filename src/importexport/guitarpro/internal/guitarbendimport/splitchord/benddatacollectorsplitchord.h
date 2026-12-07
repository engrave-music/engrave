/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

#include <loia/btree.h>
#include <loia/hash_map.h>
#include <loia/vec.h>

#include "benddatacontextsplitchord.h"
#include <engraving/types/pitchvalue.h>
#include <engraving/types/types.h>

namespace mu::engraving {
struct Note;
struct Chord;
} // namespace mu::engraving

namespace mu::iex::guitarpro {
struct BendDataCollectorSplitChord {

    void store_bend_data(const mu::engraving::Note *note, const mu::engraving::PitchValues &pitch_values);
    BendDataContextSplitChord collect_bend_data_context();

private:
    struct ChordBends {
        loia::Vec<ImportedBendInfo> bends;
        loia::HashMap<const mu::engraving::Note *, loia::usize> index_by_note;
    };

    loia::BTreeMap<mu::engraving::track_idx_t, loia::BTreeMap<mu::engraving::Fraction, ChordBends>> bend_info_for_note_;

    void fill_bends_durations(BendDataContextSplitChord &bend_data_ctx);
    void fill_bend_data(BendDataContextSplitChord &bend_data_ctx);
};
} // namespace mu::iex::guitarpro
