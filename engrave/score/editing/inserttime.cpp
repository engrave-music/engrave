module engrave.engraving.editing;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import engrave.engraving.dom;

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

void engrave::score::apply_time_insertion(Score &score, Fraction tick, Fraction length, bool unmanaged) {
    if (unmanaged) {
        for (Score *linked : score.score_list()) {
            const auto &source = linked->unmanaged_spanners();
            loia::Vec<Spanner *> spanners;
            spanners.reserve(source.size());
            for (Spanner *spanner : source) spanners.push_back(spanner);
            for (Spanner *spanner : spanners) spanner->insert_time_unmanaged(tick, length);
        }
        return;
    }
    score.master_score()->update_repeat_list(false);
    score.insert_time(tick, length, score.repeat_segment_info_list(/*expandRepeats*/ true));
}
