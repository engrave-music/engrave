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

#include "editmeasures.h"

#include <loia/types.h>
#include <loia/vec.h>

#include "../dom/chord.h"
#include "../dom/chordrest.h"
#include "../dom/clef.h"
#include "../dom/engravingitem.h"
#include "../dom/instrchange.h"
#include "../dom/key.h"
#include "../dom/keysig.h"
#include "../dom/measure.h"
#include "../dom/note.h"
#include "../dom/page.h"
#include "../dom/part.h"
#include "../dom/repeatlist.h"
#include "../dom/score.h"
#include "../dom/segment.h"
#include "../dom/spanner.h"
#include "../dom/staff.h"
#include "../dom/stafftypechange.h"
#include "../dom/system.h"
#include "../dom/tie.h"
#include "../dom/utils.h"
#include "dom/masterscore.h"
#include "log.h"
#include "rendering/score/layoutdatastore.h"

using namespace muse;
using namespace mu::engraving;

//    remember clefs at the end of previous measure

static loia::Vec<Clef *> get_courtesy_clefs(Score *score, MeasureBase *prev_mb) {
    loia::Vec<Clef *> start_clefs;
    if (prev_mb && prev_mb->is_measure()) {
        Measure *prev_measure = to_measure(prev_mb);
        const Segment *clef_seg = prev_measure->find_segment_r(SegmentType::CLEF | SegmentType::HEADER_CLEF, prev_measure->ticks());
        if (clef_seg) {
            for (loia::usize st = 0; st < score->nstaves(); ++st) {
                EngravingItem *clef = clef_seg->element(staff2track(static_cast<int>(st)));
                if (clef && clef->is_clef()) {
                    start_clefs.push_back(to_clef(clef));
                }
            }
        }
    }
    return start_clefs;
}

void mu::engraving::insert_measure_chain(Score *score, MeasureBase *before, loia::Span<MeasureBase *const> chain, bool move_stc_value) {
    if (chain.empty()) return;
    MeasureBase *fm = chain.front();
    MeasureBase *lm = chain.back();
    if (!score) score = fm->score();

    loia::Vec<Clef *> clefs;
    loia::Vec<Clef *> prev_measure_clefs;
    loia::Vec<KeySig *> keys;
    Segment *ls = nullptr;
    loia::Vec<RepeatSegmentInfo> old_segments;
    if (fm->is_measure()) {
        // Snapshot before the structural edit below invalidates it
        score->master_score()->update_repeat_list(false);
        old_segments = score->repeat_segment_info_list(/*expandRepeats*/ true);

        score->invalidate_repeat_list();
        ls = lm->is_measure() ? to_measure(lm)->last() : nullptr;
        for (MeasureBase *mb : chain) {
            if (!mb->is_measure()) continue;
            for (Segment *s = to_measure(mb)->first(); s && s != ls; s = s->next()) {
                if (!(s->segment_type() & (SegmentType::CLEF | SegmentType::HEADER_CLEF | SegmentType::KEY_SIG))) {
                    continue;
                }
                for (track_idx_t track = 0; track < score->ntracks(); track += ::mu::engraving::voices) {
                    EngravingItem *e = s->element(track);
                    if (!e || e->generated()) {
                        continue;
                    }
                    if (e->is_clef()) {
                        clefs.push_back(to_clef(e));
                    } else if (e->is_key_sig()) {
                        keys.push_back(to_key_sig(e));
                    }
                }
            }
        }
        MeasureBase *prev_mb = before ? before->prev() : score->last();
        prev_measure_clefs = get_courtesy_clefs(score, prev_mb);
    }
    score->measures()->insert_before(before, chain);

    if (fm->is_measure()) {
        score->update_ticks_and_time_sig_map();
        score->insert_time(fm->tick(), lm->end_tick() - fm->tick(), old_segments);

        for (MeasureBase *mb : chain) {
            if (!mb->is_measure()) continue;
            for (Segment *s = to_measure(mb)->first(); s && s != ls; s = s->next()) {
                for (EngravingItem *e : s->annotations()) {
                    if (e->is_instrument_change()) {
                        e->part()->set_instrument_at(*to_instrument_change(e)->instrument(), s->tick());
                    }
                }
            }
        }
        for (Clef *clef : prev_measure_clefs) {
            clef->staff()->set_clef(clef);
        }
        for (Clef *clef : clefs) {
            clef->staff()->set_clef(clef);
        }
        for (KeySig *key : keys) {
            key->staff()->set_key(key->segment()->tick(), key->key_sig_event());
        }
    }

    score->set_layout_all();

    // move subsequent StaffTypeChanges
    Fraction tick_start = fm->tick();
    Fraction tick_end = lm->end_tick();
    if (move_stc_value && tick_end > tick_start) {
        for (Staff *staff : score->staves()) {
            // loop backwards until the insert point
            auto st_range = staff->staff_type_range(score->last_measure()->tick());
            int move_tick = st_range.first;

            while (move_tick >= tick_start.ticks() && move_tick > 0) {
                Fraction tick = Fraction::from_ticks(move_tick);
                Fraction tick_new = tick + tick_end - tick_start;

                // measures were inserted already so icon is at differnt place, as staffTypeChange itslef
                Measure *measure = score->tick2measure(tick_new);
                bool st_icon = false;

                staff->move_staff_type(tick, tick_new);

                for (EngravingItem *el : measure->el()) {
                    if (el && el->is_staff_type_change() && el->track() == staff->idx() * ::mu::engraving::voices) {
                        StaffTypeChange *stc = to_staff_type_change(el);
                        stc->set_staff_type(staff->staff_type(tick_new), false);
                        st_icon = true;
                        break;
                    }
                }

                if (!st_icon) {
                    LOGD() << "StaffTypeChange icon is missing in measure " << measure->measure_number();
                }

                st_range = staff->staff_type_range(tick);
                move_tick = st_range.first;
            }
        }
    }

    //
    // connect ties
    //

    if (!fm->is_measure() || !fm->prev_measure()) {
        return;
    }
    Measure *m = fm->prev_measure();
    for (Segment *seg = m->first(); seg; seg = seg->next()) {
        for (track_idx_t track = 0; track < score->ntracks(); ++track) {
            EngravingItem *e = seg->element(track);
            if (!e || !e->is_chord()) {
                continue;
            }
            Chord *chord = to_chord(e);
            for (Note *n : chord->notes()) {
                Tie *tie = n->tie_for_non_partial();
                if (!tie) {
                    continue;
                }
                if (!tie->end_note() || tie->end_note()->chord()->segment()->measure() != m) {
                    Note *nn = search_tie_note(n);
                    if (nn) {
                        tie->set_end_note(nn);
                        nn->set_tie_back(tie);
                    }
                }
            }
        }
    }
}

void mu::engraving::remove_measure_chain(MeasureBase *fm, MeasureBase *lm, bool move_stc_value) {
    Score *score = fm->score();

    Fraction tick1 = fm->tick();
    Fraction tick2 = lm->end_tick();

    // Snapshot before the structural edit below invalidates it
    loia::Vec<RepeatSegmentInfo> old_segments;
    if (fm->is_measure()) {
        score->master_score()->update_repeat_list(false);
        old_segments = score->repeat_segment_info_list(/*expandRepeats*/ true);
    }

    if (fm->is_measure() && lm->is_measure()) {
        // remove beams from chordrests in affected area, they will be rebuilt later but we need
        // to avoid situations where notes from deleted measures remain in beams
        // when undoing, we need to check the previous measure as well as there could be notes in there
        // that need to have their beams recalculated (esp. when adding time signature)
        MeasureBase *prev = fm->prev();
        Segment *first = to_measure(prev && prev->is_measure() ? prev : fm)->first();
        for (Segment *s = first; s && s != to_measure(lm)->last(); s = s->next1()) {
            if (!s) {
                break;
            }
            if (!s->is_chord_rest_type()) {
                continue;
            }

            for (track_idx_t track = 0; track < score->ntracks(); ++track) {
                EngravingItem *e = s->element(track);
                if (e && e->is_chord_rest()) {
                    to_chord_rest(e)->remove_delete_beam(false);
                }
            }
        }
    }

    for (MeasureBase *mb = lm;; mb = mb->prev()) {
        System *system = mb->system();
        if (system) {
            system->remove_measure(mb);
        }
        if (mb == fm) {
            break;
        }
    }

    // move subsequent StaffTypeChanges
    if (move_stc_value) {
        for (Staff *staff : score->staves()) {
            Fraction tick_start = tick1;
            Fraction tick_end = tick2;

            // loop trhu, until the last one
            auto st_range = staff->staff_type_range(tick_end);
            int move_tick = st_range.first == tick_end.ticks() ? st_range.first : st_range.second;

            while (move_tick != -1) {
                Fraction tick = Fraction::from_ticks(move_tick);
                Fraction new_tick = tick + tick_start - tick_end;

                Measure *measure = score->tick2measure(tick);
                bool st_icon = false;

                staff->move_staff_type(tick, new_tick);

                for (EngravingItem *el : measure->el()) {
                    if (el && el->is_staff_type_change() && el->track() == staff->idx() * ::mu::engraving::voices) {
                        StaffTypeChange *stc = to_staff_type_change(el);
                        stc->set_staff_type(staff->staff_type(new_tick), false);
                        st_icon = true;
                        break;
                    }
                }

                if (!st_icon) {
                    LOGD() << "StaffTypeChange icon is missing in measure " << measure->measure_number();
                }

                st_range = staff->staff_type_range(tick);
                move_tick = st_range.second;
            }
        }
    }

    MeasureBase *prev_mb = fm->prev();
    score->measures()->remove(fm, lm);

    if (fm->is_measure()) {
        score->update_ticks_and_time_sig_map();
        score->invalidate_repeat_list();

        // check if there is a clef at the end of last measure
        // remove clef from staff cleflist

        if (lm->is_measure()) {
            Measure *m = to_measure(lm);
            Segment *s = m->find_segment(SegmentType::CLEF, tick2);
            if (s) {
                for (EngravingItem *e : s->elist()) {
                    Clef *clef = to_clef(e);
                    if (clef) {
                        score->staff(clef->staff_idx())->remove_clef(clef);
                    }
                }
            }
        }

        // remember clefs at the end of previous measure
        const auto clefs = get_courtesy_clefs(score, prev_mb);

        score->insert_time(tick1, -(tick2 - tick1), old_segments);

        // Restore clefs that were backed up. Events for them could be lost
        // as a result of the recent insertTime() call.
        for (Clef *clef : clefs) {
            clef->staff()->set_clef(clef);
        }

        const auto &unmanaged = score->unmanaged_spanners();
        loia::Vec<Spanner *> spanners_copy;
        spanners_copy.reserve(unmanaged.size());
        for (Spanner *sp : unmanaged) {
            spanners_copy.push_back(sp);
        }
        for (Spanner *sp : spanners_copy) {
            if ((sp->tick() >= tick1 && sp->tick() < tick2) || (sp->tick2() >= tick1 && sp->tick2() < tick2)) {
                sp->remove_unmanaged();
            }
        }
    }

    score->layout_data_store()->clear();

    score->set_layout_all();
}

void mu::engraving::apply_change_mmrest(Measure *m, Measure *mmrest) { m->set_mm_rest(mmrest); }

void mu::engraving::apply_measure_repeat_count(Measure *measure, int count, staff_idx_t staff) {
    measure->set_measure_repeat_count(count, staff);
}
