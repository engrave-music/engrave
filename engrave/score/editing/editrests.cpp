module;
#include "engrave/base/macros/global.h"

module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.editing;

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

namespace engrave::score {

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
        rest->set_ticks(s->measure()->stretched_len(staff(track / ::engrave::score::voices)));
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
        newcr = Factory::copy_rest(cr->score(), *to_rest(cr));
    } else {
        newcr = to_chord_rest(cr->clone());
    }
    newcr->set_duration_type(d);
    newcr->set_ticks(d.is_measure() ? cr->measure()->stretched_len(cr->staff()) : d.fraction());
    newcr->set_tuplet(cr->tuplet());
    newcr->delete_all_lyrics();
    if (newcr->is_chord()) {
        const loia::Vec<Chord *> graces = to_chord(newcr)->grace_notes().to_vec();
        to_chord(newcr)->remove_all_grace_notes();
        engrave::base::delete_all(graces);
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
    Staff *staff = Score::staff(track / ::engrave::score::voices);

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
    if (Beam *beam = cr->authored_beam()) {
        if (beam->generated()) {
            remove_element(beam);
            delete beam;
        } else {
            remove_element_linked(beam);
        }
    }
}

void Score::change_chord_rest_len(ChordRest *cr, const TDuration &d) {
    mutate_chordrest_duration_type(*cr, d.type_with_dots());
    mutate_chordrest_duration(*cr, d.fraction());
}

//    fills gaps in voice with rests,
//    from previous cr (or beginning of measure) to next cr (or end of measure)

void Score::expand_voice(Segment *s, track_idx_t track) {
    if (!s || track == engrave::base::nidx) {
        LOGD("expand voice: no segment or invalid track");
        return;
    }
    if (s->element(track)) {
        return;
    }

    // find previous segment with cr in this track
    Measure *m = s->measure();
    const auto on_track = [track](const Segment &seg) { return seg.element(track) != nullptr; };
    auto *ps = m->segments_view(SegmentType::CHORD_REST).until(s->seg_index()).where(on_track).last();
    if (ps) {
        ChordRest *cr = to_chord_rest(ps->element(track));
        Fraction tick = cr->end_tick();
        if (tick > s->tick()) {
            // previous cr extends past current segment
            LOGD("expandVoice: cannot insert element here");
            return;
        }
        if (cr->is_chord()) {
            // previous cr ends on or before current segment
            // for chords, move ps to just after cr ends
            // so we can fill any gap that might exist
            // but don't move ps if previous cr is a rest
            // this will be combined with any new rests needed to fill up to s->tick() below
            ps = ps->measure()->ensure_segment(SegmentType::CHORD_REST, tick);
        }
    }
    //
    // fill up to s->tick() with rests
    //
    Fraction stick = ps ? ps->tick() : m->tick();

    const Staff *curr_staff = staff(track2staff(track));
    IF_ASSERT_FAILED(curr_staff) { return; }
    const Fraction stretch = curr_staff->time_stretch(stick);

    Fraction ticks = s->tick() - stick;
    if (ticks.is_not_zero()) {
        set_rest(stick, track, ticks * stretch, false, 0);
    }

    //
    // fill from s->tick() until next chord/rest in measure
    //
    const auto *ns = m->segments_view(SegmentType::CHORD_REST).from(s->seg_index() + 1).where(on_track).first();
    ticks = ns ? (ns->tick() - s->tick()) : (m->ticks() - s->rtick());
    if (ticks == m->ticks()) {
        add_rest(s, track, TDuration(DurationType::V_MEASURE), 0);
    } else {
        set_rest(s->tick(), track, ticks * stretch, false, 0);
    }
}

//    cr  - start of gap
//    gap - gap len in local (stretched) time

loia::Vec<Fraction> Score::split_gap_to_measure_boundaries(ChordRest *cr, Fraction gap) {
    loia::Vec<Fraction> flist;

    Tuplet *tuplet = cr->tuplet();
    if (tuplet) {
        Fraction rest = tuplet->elements_duration();
        for (DurationElement *de : tuplet->elements()) {
            if (de == cr) {
                break;
            }
            rest -= de->ticks();
        }
        if (rest < gap) {
            LOGD("does not fit in tuplet");
        } else {
            flist.push_back(gap);
        }
        return flist;
    }

    Segment *s = cr->segment();
    while (gap > Fraction(0, 1)) {
        Measure *m = s->measure();
        Fraction time_stretch = cr->staff()->time_stretch(s->tick());
        Fraction rest = (m->ticks() - s->rtick()) * time_stretch;
        if (rest >= gap) {
            flist.push_back(gap);
            return flist;
        }
        flist.push_back(rest);
        gap -= rest;
        if (m->next_measure() != 0) {
            m = m->next_measure();
        }
        s = m->first(SegmentType::CHORD_REST);
    }
    return flist;
}

//    - dstF is in local (stretched) time

void Score::change_c_rlen(ChordRest *cr, const Fraction &dst_f, bool fill_with_rest) {
    if (cr->is_measure_repeat()) {
        // it is not clear what should this
        // operation mean for measure repeats.
        return;
    }
    Fraction src_f(cr->ticks());
    if (src_f == dst_f) {
        if (cr->is_full_measure_rest()) {
            change_chord_rest_len(cr, dst_f);
        }
        return;
    }

    track_idx_t track = cr->track();
    Tuplet *tuplet = cr->tuplet();

    if (src_f > dst_f) {
        //
        // make shorter and fill with rest
        //
        if (cr->is_chord()) {
            //
            // remove ties and tremolo between 2 notes
            //
            Chord *c = to_chord(cr);
            if (c->tremolo_two_chord()) {
                remove_element_linked(c->tremolo_two_chord());
            }
            for (Note *n : c->notes()) {
                if (Tie *tie = n->tie_for()) {
                    if (tie->tie_jump_points()) {
                        tie->remove_ties_from_jump_points();
                    }
                    remove_element_linked(tie);
                }
                for (Spanner *sp : n->spanner_for()) {
                    if (sp->is_glissando() || sp->is_guitar_bend()) {
                        remove_element_linked(sp);
                    }
                }
            }
        }
        Fraction time_stretch = cr->staff()->time_stretch(cr->tick());
        loia::Vec<TDuration> d_list = to_duration_list(dst_f, true);
        if (d_list.empty()) {
            LOGD("Could not make durations for: %d/%d", dst_f.numerator(), dst_f.denominator());
            return;
        }
        change_chord_rest_len(cr, d_list[0]);
        Fraction tick2 = cr->end_tick();
        if (cr->is_chord()) {
            Chord *oc = to_chord(cr);
            for (unsigned i = 1; i < d_list.size(); ++i) {
                oc = add_chord(tick2, d_list[i], oc, true, tuplet);
                if (!oc) break;
                tick2 += oc->actual_ticks();
            }
            if (d_list.size() > 1) connect_ties();
        } else {
            for (unsigned i = 1; i < d_list.size(); ++i) {
                TDuration d = d_list[i];
                set_rest(tick2, track, d.fraction(), (d.dots() > 0), tuplet);
                tick2 += actual_ticks(d.ticks(), tuplet, time_stretch);
            }
        }
        if (fill_with_rest) {
            set_rest(tick2, track, src_f - dst_f, false, tuplet);
        }

        return;
    }

    //
    // make longer
    //
    // split required len into Measures
    loia::Vec<Fraction> flist = split_gap_to_measure_boundaries(cr, dst_f);
    if (flist.empty()) {
        return;
    }

    Fraction tick = cr->tick();
    Fraction f = dst_f;
    ChordRest *cr1 = cr;
    Chord *oc = 0;
    Segment *s = cr->segment();

    bool first = true;
    for (const Fraction &f2 : flist) {
        const auto d_list = to_duration_list(f2, true);
        if (d_list.empty()) return;
        if (!cr1) {
            expand_voice(s, track);
            cr1 = to_chord_rest(s->element(track));
        }

        f -= f2;
        const auto stop = cr1->tick() + elapsed_duration({f2}, tuplet, *cr1->staff(), cr1->tick()).value;
        clear_track_span(*cr1->segment(), cr1->track(), stop, tuplet, first ? cr1 : nullptr);

        if (cr->is_rest()) {
            Fraction time_stretch = cr1->staff()->time_stretch(cr1->tick());
            if (first) {
                change_chord_rest_len(cr, d_list[0]);
                Fraction tick2 = cr->tick();
                for (unsigned i = 1; i < d_list.size(); ++i) {
                    tick2 += actual_ticks(d_list[i - 1].ticks(), tuplet, time_stretch);
                    TDuration d = d_list[i];
                    set_rest(tick2, track, d.fraction(), (d.dots() > 0), tuplet);
                }
            } else {
                set_rest(tick, track, f2, false, tuplet);
            }
            if (first) {
                first = false;
            }
            tick += actual_ticks(f2, tuplet, time_stretch);
        } else {
            Measure *measure = tick2measure(tick);
            Fraction etick = measure->tick();

            if (((tick - etick).ticks() % d_list[0].ticks().ticks()) == 0) {
                for (TDuration du : d_list) {
                    Chord *cc = nullptr;
                    if (oc) {
                        cc = oc;
                        oc = add_chord(tick, du, cc, true, tuplet);
                    } else {
                        cc = to_chord(cr);
                        change_chord_rest_len(cr, du);
                        oc = cc;
                    }
                    if (oc && first) {
                        first = false;
                    }
                    if (oc) {
                        tick += oc->actual_ticks();
                    }
                }
            } else {
                for (loia::usize i = d_list.size(); i > 0; --i) { // loop probably needs to be in this reverse order
                    Chord *cc;
                    if (oc) {
                        cc = oc;
                        oc = add_chord(tick, d_list[i - 1], cc, true, tuplet);
                    } else {
                        cc = to_chord(cr);
                        change_chord_rest_len(cr, d_list[i - 1]);
                        oc = cc;
                    }
                    if (first) {
                        first = false;
                    }
                    tick += oc->actual_ticks();
                }
            }
        }
        const Measure *m = cr1->measure();
        if (m->next_measure() == 0) {
            if (f.is_not_zero()) {
                append_measures(1);
            }
        }
        const Measure *m1 = m->next_measure();
        if (m1 == 0) {
            break;
        }
        s = m1->first(SegmentType::CHORD_REST);
        cr1 = to_chord_rest(s->element(track));
    }
    connect_ties();
}

} // namespace engrave::score
