module;
#include "engrave/base/macros/global.h"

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

using namespace engrave::score;

void engrave::score::apply_move_tremolo(Score *score, Fraction chord1_tick, Fraction chord2_tick, TremoloTwoChord *trem,
                                        track_idx_t track) {
    note_change(trem);

    // Find new tremolo chords
    Measure *m1 = score->tick2measure(chord1_tick);
    Measure *m2 = score->tick2measure(chord2_tick);
    IF_ASSERT_FAILED(m1 && m2) { return; }
    Chord *c1 = m1->find_chord(chord1_tick, track);
    Chord *c2 = m2->find_chord(chord2_tick, track);
    IF_ASSERT_FAILED(c1 && c2) { return; }

    // Move tremolo away from old chords
    trem->chord1()->set_tremolo_two_chord(nullptr);
    trem->chord2()->set_tremolo_two_chord(nullptr);

    // Delete old tremolo on c1 and c2, if present
    if (c1->tremolo_two_chord() && (c1->tremolo_two_chord() != trem)) {
        if (c2->tremolo_two_chord() == c1->tremolo_two_chord()) {
            c2->tremolo_two_chord()->set_chords(c1, c2);
        } else {
            c1->tremolo_two_chord()->set_chords(c1, nullptr);
        }
        TremoloTwoChord *old_tremolo = c1->tremolo_two_chord();
        c1->set_tremolo_two_chord(nullptr);
        delete old_tremolo;
    }
    if (c2->tremolo_two_chord() && (c2->tremolo_two_chord() != trem)) {
        c2->tremolo_two_chord()->set_chords(nullptr, c2);
        TremoloTwoChord *old_tremolo = c2->tremolo_two_chord();
        c2->set_tremolo_two_chord(nullptr);
        delete old_tremolo;
    }

    // The chord setters follow both anchors, so update them before attaching.
    trem->set_chords(c1, c2);
    c1->set_tremolo_two_chord(trem);
    c2->set_tremolo_two_chord(trem);
    trem->set_ownership_parent(c1);
    source_child_added(*c1, trem);

    // Tremolo would cross barline, so remove it
    if (m1 != m2) {
        score->remove_element_linked(trem);
        return;
    }
    // One of the notes crosses a barline, so remove the tremolo
    if (c1->ticks() != c2->ticks()) {
        score->remove_element_linked(trem);
    }
}
