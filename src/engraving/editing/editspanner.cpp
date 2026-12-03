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

#include "editspanner.h"

#include "../dom/chord.h"
#include "../dom/engravingitem.h"
#include "../dom/measure.h"
#include "../dom/note.h"
#include "../dom/score.h"
#include "../dom/segment.h"
#include "../dom/spanner.h"
#include "../dom/textlinebase.h"
#include "../dom/tie.h"
#include "log.h"

using namespace mu::engraving;

void mu::engraving::apply_change_spanner_elements(Spanner *spanner, EngravingItem *start_element, EngravingItem *end_element) {
    note_change(spanner);

    EngravingItem *old_start_element = spanner->start_element();
    EngravingItem *old_end_element = spanner->end_element();
    bool is_partial_spanner = spanner->is_partial_tie() || spanner->is_laissez_vib();
    if (spanner->anchor() == Spanner::Anchor::NOTE) {
        // be sure new spanner elements are of the right type
        if (!is_partial_spanner && (!start_element || !start_element->is_note() || !end_element || !end_element->is_note())) {
            return;
        }
        Note *old_start_note = to_note(old_start_element);
        Note *old_end_note = to_note(old_end_element);
        Note *new_start_note = to_note(start_element);
        Note *new_end_note = to_note(end_element);
        // update spanner's start and end notes
        if ((new_start_note && new_end_note) || (is_partial_spanner && (new_start_note || new_end_note))) {
            spanner->set_note_span(new_start_note, new_end_note);
            if (spanner->is_tie()) {
                Tie *tie = to_tie(spanner);
                if (old_start_note && new_start_note) {
                    old_start_note->set_tie_for(nullptr);
                    new_start_note->set_tie_for(tie);
                }
                if (old_end_note && new_end_note) {
                    old_end_note->set_tie_back(nullptr);
                    new_end_note->set_tie_back(tie);
                }
            } else {
                old_start_note->remove_spanner_for(spanner);
                old_end_note->remove_spanner_back(spanner);
                new_start_note->add_spanner_for(spanner);
                new_end_note->add_spanner_back(spanner);
            }
        }
    } else {
        spanner->set_start_element(start_element);
        spanner->set_end_element(end_element);
    }
    spanner->trigger_layout();
}

void mu::engraving::apply_change_start_end_spanner(Spanner *spanner, EngravingItem *start, EngravingItem *end) {
    note_change(spanner);

    spanner->set_start_element(start);
    spanner->set_end_element(end);
}
