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

#include "editclef.h"

#include "../dom/chord.h"
#include "../dom/chordrest.h"
#include "../dom/clef.h"
#include "../dom/factory.h"
#include "../dom/instrument.h"
#include "../dom/measure.h"
#include "../dom/note.h"
#include "../dom/part.h"
#include "../dom/score.h"
#include "../dom/segment.h"
#include "../dom/staff.h"
#include "engraving/dom/dummyparent.h"
#include "log.h"

using namespace mu::engraving;

// compute line position of noteheads after clef change
static void update_note_lines(Segment *segment, track_idx_t track) {
    Staff *staff = segment->score()->staff(track / ::mu::engraving::voices);
    if (staff->is_drum_staff(segment->tick()) || staff->is_tab_staff(segment->tick())) {
        return;
    }
    for (Segment *s = segment->next1(); s; s = s->next1()) {
        if ((s->segment_type() & (SegmentType::CLEF | SegmentType::HEADER_CLEF)) && s->element(track) && !s->element(track)->generated()) {
            break;
        }
        if (!s->is_chord_rest_type()) {
            continue;
        }
        for (track_idx_t t = track; t < track + ::mu::engraving::voices; ++t) {
            EngravingItem *e = s->element(t);
            if (e && e->is_chord()) {
                Chord *chord = to_chord(e);
                for (Note *n : chord->notes()) {
                    n->update_line();
                }
                chord->sort_notes();
                for (Chord *gc : chord->grace_notes()) {
                    for (Note *gn : gc->notes()) {
                        gn->update_line();
                    }
                    gc->sort_notes();
                }
            }
        }
    }
}

void mu::engraving::apply_change_clef_type(Clef *clef, ClefType concert_clef, ClefType transposing_clef) {

    note_change(clef);

    clef->set_concert_clef(concert_clef);
    clef->set_transposing_clef(transposing_clef);

    clef->staff()->set_clef(clef);
    Segment *segment = clef->segment();
    update_note_lines(segment, clef->track());
    clef->trigger_layout_all(); // TODO: reduce layout to clef range
}

//    change clef if e is a clef
//    create a clef before element e

void EditClef::change_clef(Score *score, Staff *ostaff, EngravingItem *e, ClefType ct, bool for_instrument_change, Clef *clef_to_relink) {
    IF_ASSERT_FAILED(ostaff && e) { return; }

    bool move_clef = false;
    SegmentType st = SegmentType::CLEF;
    if (e->is_measure()) {
        if (to_measure(e)->prev_measure()) {
            move_clef = true;
        } else {
            st = SegmentType::HEADER_CLEF;
        }
    } else if (e->is_clef()) {
        Clef *clef = to_clef(e);
        if (clef->segment()->is_header_clef_type()) {
            if (clef->measure()->prev_measure()) {
                move_clef = true;
            } else {
                st = SegmentType::HEADER_CLEF;
            }
        } else if (clef->rtick() == clef->measure()->ticks()) {
            move_clef = true;
        }
    } else if (e->rtick() == Fraction(0, 1)) {
        Measure *cur_measure = e->find_measure();
        Measure *prev_measure = cur_measure ? cur_measure->prev_measure() : nullptr;
        if (prev_measure && !prev_measure->section_break()) {
            move_clef = true;
        }
    }

    bool concert_pitch = score->style().style_b(Sid::CONCERT_PITCH);
    Clef *gclef = 0;
    Fraction tick = e->tick();
    Fraction rtick = e->rtick();
    bool is_small = (st == SegmentType::CLEF);
    for (Staff *staff : ostaff->staff_list()) {
        if (clef_to_relink && ostaff == staff) {
            continue;
        }

        Score *staff_score = staff->score();
        Measure *measure = staff_score->tick2measure(tick);

        if (!measure) {
            LOGW("measure for tick %d not found!", tick.ticks());
            continue;
        }

        Segment *dest_seg;
        Fraction rt;
        if (move_clef) { // if at start of measure and there is a previous measure
            measure = measure->prev_measure();
            rt = measure->ticks();
        } else {
            rt = rtick;
        }
        dest_seg = measure->ensure_segment_r(st, rt);

        staff_idx_t staff_idx = staff->idx();
        track_idx_t track = staff_idx * ::mu::engraving::voices;
        Clef *clef = to_clef(dest_seg->element(track));

        StaffType *staff_type = staff->staff_type(e->tick());
        StaffGroup staff_group = staff_type->group();
        const StaffGroup clef_staff_group = ClefInfo::staff_group(ct);
        // A Jianpu staff keeps the pitched clef that defines its notes' lines.
        const bool compatible_jianpu_clef = staff_group == StaffGroup::JIANPU && clef_staff_group == StaffGroup::STANDARD;
        if (clef_staff_group != staff_group && !compatible_jianpu_clef && !for_instrument_change) {
            continue;
        }

        if (clef) {
            //
            // for transposing instruments, differentiate
            // clef type for concertPitch
            //
            Instrument *i = staff->part()->instrument(tick);
            ClefType cp, tp;
            if (i->transpose().is_zero()) {
                cp = ct;
                tp = ct;
            } else {
                if (concert_pitch) {
                    cp = ct;
                    tp = clef->transposing_clef();
                } else {
                    cp = clef->concert_clef();
                    tp = ct;
                }
            }
            clef->set_generated(false);
            apply_change_clef_type(clef, cp, tp);
            Clef *o_clef = clef->other_clef();
            if (o_clef && !(o_clef->generated())) {
                apply_change_clef_type(o_clef, cp, tp);
            }
            // change the clef in the mmRest if any
            if (measure->has_mm_rest()) {
                Measure *mm_measure = measure->mm_rest();
                Segment *mm_dest_seg = mm_measure->find_segment(SegmentType::CLEF, tick);
                if (mm_dest_seg) {
                    Clef *mm_clef = to_clef(mm_dest_seg->element(clef->track()));
                    if (mm_clef) {
                        apply_change_clef_type(mm_clef, cp, tp);
                    }
                }
            }
        } else {
            if (gclef) {
                clef = to_clef(gclef->linked_clone());
                clef->set_score(staff_score);
                clef->set_ownership_parent(dest_seg);
            } else {
                clef = Factory::create_clef(dest_seg);
                clef->set_clef_type(ct);
                gclef = clef;
            }
            clef->set_track(track);
            staff_score->add_element_tracked(clef);
        }
        if (for_instrument_change) {
            clef->set_for_instrument_change(true);
        }
        clef->set_small(is_small);

        if (clef_to_relink && clef_to_relink != clef && !clef->is_linked(clef_to_relink)) {
            if (!clef->has_links()) {
                clef->link_to(clef_to_relink);
            } else if (!clef_to_relink->has_links()) {
                clef_to_relink->link_to(clef);
            } else {
                clef->score()->link_pool()->merge_groups(clef->link_group_id(), clef_to_relink->link_group_id());
            }
        }
    }
}
