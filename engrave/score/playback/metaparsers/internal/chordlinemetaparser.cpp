module;
#include "engrave/base/macros/global.h"

module engrave.engraving.playback;

import loia;
import muse.global;
import muse.draw;
import muse.mpe;
import engrave.engraving.types;
import engrave.engraving.dom;
import :metaparsers;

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

using namespace engrave::score;
using namespace engrave::base;
using namespace engrave::base::mpe;

void ChordLineMetaParser::do_parse(const EngravingItem *item, const RenderingContext &ctx, mpe::ArticulationMap &result) {
    IF_ASSERT_FAILED(item) { return; }

    if (!item->is_chord_line()) {
        return;
    }

    const ChordLine *chord_line = to_chord_line(item);

    ArticulationType type = chord_line_articulation_type(chord_line->chord_line_type());

    if (type == ArticulationType::UNDEFINED) {
        return;
    }

    const auto &pattern = (*ctx.profile)->pattern_ptr(type);
    if (!pattern || (*pattern)->empty()) {
        return;
    }

    append_articulation_data(mpe::ArticulationMeta(type, pattern, ctx.nominal_timestamp, ctx.nominal_duration), result);
}

ArticulationType ChordLineMetaParser::chord_line_articulation_type(const ChordLineType chord_line_type) {
    static const auto articulation_types =
        engrave::score::make_sorted_table<ChordLineType, ArticulationType>({{ChordLineType::DOIT, ArticulationType::DOIT},
                                                                            {ChordLineType::FALL, ArticulationType::FALL},
                                                                            {ChordLineType::PLOP, ArticulationType::PLOP},
                                                                            {ChordLineType::SCOOP, ArticulationType::SCOOP}});

    auto search = articulation_types.find(chord_line_type);

    if (search != articulation_types.cend()) {
        return search->second;
    }

    return ArticulationType::UNDEFINED;
}
