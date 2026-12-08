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

#include <loia/algo.h>
#include <loia/btree.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "../dom/beam.h"
#include "../dom/chord.h"
#include "../dom/factory.h"
#include "../dom/measure.h"
#include "../dom/measurerepeat.h"
#include "../dom/note.h"
#include "../dom/rest.h"
#include "../dom/score.h"
#include "../dom/segment.h"
#include "../dom/sig.h"
#include "../dom/staff.h"
#include "../dom/tie.h"
#include "../dom/tuplet.h"
#include "../dom/utils.h"
#include "engraving/dom/dummyparent.h"
#include "log.h"

namespace mu::engraving {

//    create one Rest at tick with duration d
//    create segment if necessary

Rest *Score::add_rest(const Fraction &tick, track_idx_t track, TDuration d, Tuplet *tuplet) {
    Measure *measure = tick2measure(tick);
    Rest *rest = Factory::create_rest(this->dummy(), d);
    if (d.type() == DurationType::V_MEASURE) {
        rest->set_ticks(measure->stretched_len(staff(track2staff(track))));
    } else {
        rest->set_ticks(d.fraction());
    }
    rest->set_track(track);
    rest->set_tuplet(tuplet);
    add_cr(rest, measure, tick);
    return rest;
}

Rest *Score::add_rest(Segment *s, track_idx_t track, TDuration d, Tuplet *tuplet) {
    Rest *rest = Factory::create_rest(s, d);
    if (d.type() == DurationType::V_MEASURE) {
        rest->set_ticks(s->measure()->stretched_len(staff(track / ::mu::engraving::voices)));
    } else {
        rest->set_ticks(d.fraction());
    }
    rest->set_track(track);
    rest->set_tuplet(tuplet);
    add_cr(rest, tick2measure(s->tick()), s->tick());
    return rest;
}

//    Create one Chord at tick with duration d
//    - create segment if necessary.
//    - Use chord "oc" as prototype;
//    - if "genTie" then tie to chord "oc"

Chord *Score::add_chord(const Fraction &tick, TDuration d, Chord *oc, bool gen_tie, Tuplet *tuplet) {
    Measure *measure = tick2measure(tick);
    if (measure->end_tick() <= tick) {
        LOGD("Score::addChord(): end of score?");
        return 0;
    }

    Chord *chord = Factory::create_chord(this->dummy());
    chord->set_tuplet(tuplet);
    chord->set_track(oc->track());
    chord->set_duration_type(d);
    chord->set_ticks(d.fraction());
    chord->set_stem_direction(oc->stem_direction());

    for (Note *n : oc->notes()) {
        Note *nn = Factory::create_note(chord);
        nn->set_pitch(n->pitch());
        nn->set_tpc1(n->tpc1());
        nn->set_tpc2(n->tpc2());
        chord->add(nn);
    }
    add_cr(chord, measure, tick);

    //
    // now as both chords are in place
    // (have segments as parent) we can add ties:
    //
    if (gen_tie) {
        loia::usize n = oc->notes().size();
        for (loia::usize i = 0; i < n; ++i) {
            Note *n1 = oc->notes()[i];
            Note *n2 = chord->notes()[i];
            Tie *tie = Factory::create_tie(n1);
            tie->set_start_note(n1);
            tie->set_end_note(n2);
            tie->set_tick(tie->start_note()->tick());
            tie->set_tick2(tie->end_note()->tick());
            tie->set_track(n1->track());
            add_element_linked(tie);
        }
    }

    return chord;
}

ChordRest *Score::add_clone(ChordRest *cr, const Fraction &tick, const TDuration &d) {
    ChordRest *newcr;
    // change a MeasureRepeat into a Rest
    if (cr->is_measure_repeat()) {
        newcr = Factory::copy_rest(*to_rest(cr));
    } else {
        newcr = to_chord_rest(cr->clone());
    }
    newcr->mutldata()->set_pos_x(0.0);
    newcr->set_duration_type(d);
    newcr->set_ticks(d.is_measure() ? cr->measure()->stretched_len(cr->staff()) : d.fraction());
    newcr->set_tuplet(cr->tuplet());
    if (newcr->is_chord()) {
        const loia::Vec<Chord *> graces = to_chord(newcr)->grace_notes().to_vec();
        to_chord(newcr)->remove_all_grace_notes();
        muse::delete_all(graces);
    }

    add_cr(newcr, cr->measure(), tick);
    return newcr;
}

//    sets rests and returns the first one
//    "l" is in local (stretched) time

Rest *Score::set_rest(const Fraction &input_tick, track_idx_t track, const Fraction &input_l, bool use_dots, Tuplet *tuplet,
                      bool use_full_measure_rest) {
    loia::Vec<Rest *> rests = set_rests(input_tick, track, input_l, use_dots, tuplet, use_full_measure_rest);
    return rests.empty() ? nullptr : rests.front();
}

//    create one or more rests to fill "l"
//    "l" is in local (stretched) time

loia::Vec<Rest *> Score::set_rests(const Fraction &input_tick, track_idx_t track, const Fraction &input_l, bool use_dots, Tuplet *tuplet,
                                   bool use_full_measure_rest) {
    Fraction l = input_l;
    Fraction tick = input_tick;
    Measure *measure = tick2measure(tick);
    loia::Vec<Rest *> rests;
    Staff *staff = Score::staff(track / ::mu::engraving::voices);

    while (!l.is_zero()) {
        //
        // divide into measures
        //
        Fraction f;
        if (tuplet) {
            f = tuplet->base_len().fraction() * tuplet->ratio().numerator();
            for (DurationElement *de : tuplet->elements()) {
                if (de->tick() >= tick) {
                    break;
                }
                f -= de->ticks();
            }
            //
            // restrict to tuplet len
            //
            if (f < l) {
                l = f;
            }
        } else {
            if (measure->tick() < tick) {
                f = measure->end_tick() - tick;
            } else {
                f = measure->ticks();
            }
            f *= staff->time_stretch(tick);
        }

        if (f > l) {
            f = l;
        }

        // Don't fill a full measure with rests on a non-zero voice, *unless* it has links in voice zero
        bool full_measure = tick == measure->tick() && f == measure->stretched_len(staff);
        bool empty_non_zero_voice = track2voice(track) != 0 && !measure->has_voice(track);
        if (empty_non_zero_voice && full_measure && !staff->track_has_links_in_voice_zero(track)) {
            l -= f;
            measure = measure->next_measure();
            if (!measure) {
                break;
            }
            tick = measure->tick();
            continue;
        }

        if ((measure->timesig() == measure->ticks()) // not in pickup measure
            && full_measure && !tuplet && use_full_measure_rest) {
            Rest *rest = add_rest(tick, track, TDuration(DurationType::V_MEASURE), tuplet);
            tick += rest->actual_ticks();
            rests.push_back(rest);
        } else {
            //
            // compute list of durations which will fit l
            //
            loia::Vec<TDuration> d_list;
            if (tuplet || f == Fraction(0, 1)) {
                d_list = to_duration_list(l, use_dots);
                loia::reverse(d_list.begin(), d_list.end());
            } else {
                Fraction time_stretch = staff->time_stretch(tick);
                d_list = to_rhythmic_duration_list(f, true, (tick - measure->tick()) * time_stretch, sigmap()->timesig(tick).nominal(),
                                                   measure, use_dots ? 1 : 0, time_stretch);
            }
            if (d_list.empty()) {
                return rests;
            }

            Rest *rest = 0;
            for (const TDuration &d : d_list) {
                rest = add_rest(tick, track, d, tuplet);
                // If we're filling an empty non-zero voice make these gaps
                rest->set_gap(empty_non_zero_voice && !full_measure);
                rests.push_back(rest);
                tick += rest->actual_ticks();
            }
        }
        l -= f;

        measure = measure->next_measure();
        if (!measure) {
            break;
        }
        tick = measure->tick();
    }
    return rests;
}

//    remove chord or rest
//    remove associated segment if empty
//    remove beam
//    remove slurs

void Score::remove_chord_rest(ChordRest *cr, bool clear_segment) {
    loia::BTreeSet<Segment *> segments;
    for (EngravingObject *e : cr->link_list()) {
        if (cr->is_chord()) {
            auto starting_spanners = to_chord(e)->starting_spanners();
            for (Spanner *spanner : starting_spanners) {
                if (spanner->is_trill() || spanner->is_slur()) {
                    remove_element_tracked(spanner);
                }
            }
        }
        Segment *s = clear_segment ? to_chord_rest(e)->segment() : nullptr;
        remove_element_tracked(static_cast<EngravingItem *>(e));
        if (clear_segment && s) {
            if (segments.find(s) == segments.end()) {
                segments.insert(s);
            }
        }
    }
    for (Segment *s : segments) {
        if (s->empty()) {
            remove_element_tracked(s);
        }
    }
    if (cr->beam()) {
        Beam *beam = cr->beam();
        if (beam->generated()) {
            remove_element(beam);
            delete beam;
        } else {
            remove_element_linked(beam);
        }
    }
}

void Score::change_chord_rest_len(ChordRest *cr, const TDuration &d) {
    cr->change_property(Pid::DURATION_TYPE_WITH_DOTS, d.type_with_dots());
    cr->change_property(Pid::DURATION, d.fraction());
}

} // namespace mu::engraving
