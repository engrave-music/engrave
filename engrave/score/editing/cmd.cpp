module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.editing;
import engrave.io.mscx;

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

/**
 \file
 Handling of several GUI commands.
*/

using namespace engrave::base::io;
using namespace engrave::score;

namespace engrave::score {
void CmdState::reset() {
    changes.clear();
    mutation_count = 0;
    excerpts_changed = false;
    instruments_changed = false;
    layout_flags = LayoutFlag::NO_FLAGS;
    update_mode_ = UpdateMode::DO_NOTHING;
    start_tick_ = Fraction(-1, 1);
    end_tick_ = Fraction(-1, 1);

    start_staff_ = engrave::base::nidx;
    end_staff_ = engrave::base::nidx;
    el_ = nullptr;
    one_element_ = true;
    mb_ = nullptr;
    one_measure_base_ = true;
}

void CmdState::set_tick(const Fraction &t) {

    if (start_tick_ == Fraction(-1, 1) || t < start_tick_) {
        start_tick_ = t;
    }
    if (end_tick_ == Fraction(-1, 1) || t > end_tick_) {
        end_tick_ = t;
    }
    set_update_mode(UpdateMode::LAYOUT);
}

void CmdState::set_staff(staff_idx_t st) {
    if (st == engrave::base::nidx) {
        return;
    }

    if (start_staff_ == engrave::base::nidx || st < start_staff_) {
        start_staff_ = st;
    }
    if (end_staff_ == engrave::base::nidx || st > end_staff_) {
        end_staff_ = st;
    }
}

void CmdState::set_measure_base(const MeasureBase *mb) {
    if (!mb || mb_ == mb) {
        return;
    }

    one_measure_base_ = !mb_;
    mb_ = mb;
}

void CmdState::set_element(const EngravingItem *e) {
    if (!e || el_ == e) {
        return;
    }

    one_element_ = !el_;
    el_ = e;

    if (one_measure_base_) {
        set_measure_base(e->find_measure_base());
    }
}

void CmdState::unset_element(const EngravingItem *e) {
    changes.changed_objects.erase(e);
    if (el_ == e) {
        el_ = nullptr;
    }
    if (mb_ == e) {
        mb_ = nullptr;
    }
}

void CmdState::assign_update_mode(UpdateMode m) { update_mode_ = m; }

void CmdState::set_update_mode(UpdateMode m) {
    if (int(m) > int(update_mode_)) {
        assign_update_mode(m);
    }
}

//    layout & update

void Score::update() { master_score()->update(); }

void MasterScore::update(bool reset_cmd_state, NormalizeMode mode) {
    if (updates_locked_) {
        return;
    }

    if (MutationSession *ms = mutation_session()) {
        ms->flush_layout();
    }
    normalize_document(*this, {.mode = mode});

    if (cmd_state_.layout_range()) invalidate_layouts(cmd_state_.start_tick(), cmd_state_.end_tick());

    if (need_update_ticks_and_time_sig_map()) {
        update_ticks_and_time_sig_map(false);
    }

    if (reset_cmd_state) {
        cmd_state_.reset();
    }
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

Note *Score::set_grace_note(Chord *ch, int pitch, NoteType type, int len, loia::usize index) {
    TDuration duration;
    duration.set_val(len);
    return set_grace_note(ch, pitch, type, duration, index);
}

// The index is in storage order. The after-grace view traverses that order in reverse.
Note *Score::set_grace_note(Chord *ch, int pitch, NoteType type, const TDuration &duration, loia::usize index) {
    Chord *chord = Factory::create_chord(this->dummy());
    Note *note = Factory::create_note(chord);

    // allow grace notes to be added to other grace notes
    // by really adding to parent chord
    if (ch->note_type() != NoteType::NORMAL) {
        ch = to_chord(ch->ownership_parent());
    }

    chord->set_track(ch->track());
    chord->set_ownership_parent(ch);
    chord->add(note);

    // find corresponding note within chord and use its tpc information
    // if no note with same pitch found, derive tpc from pitch / key
    if (Note *n = ch->find_note(pitch)) {
        note->set_nval(n->note_val(), ch->tick());
    } else {
        note->set_pitch(pitch);
        note->set_tpc_from_pitch();
    }

    chord->set_duration_type(duration);
    chord->set_ticks(duration.fraction());
    chord->set_note_type(type);
    chord->set_grace_index(index);
    chord->set_show_stem_slash_in_advance();

    add_element_linked(chord);
    return note;
}

GuitarBend *Score::add_guitar_bend(GuitarBendType type, Note *note, Note *end_note) {
    if (note->is_pre_bend_or_dive_start()) {
        if (type == GuitarBendType::BEND && note->staff_type()->is_tab_staff()) {
            GuitarBend *pre_bend = note->bend_for();
            Note *main_note = pre_bend ? pre_bend->end_note() : nullptr;
            if (main_note) {
                return add_guitar_bend(type, main_note, nullptr);
            }
        }
        return nullptr;
    }

    if (note->is_grace_bend_start() && type != GuitarBendType::PRE_BEND) {
        return nullptr;
    }

    if (GuitarBend *bend_back = note->bend_back();
        bend_back && !bend_back->is_dive() && (type == GuitarBendType::PRE_BEND || type == GuitarBendType::GRACE_NOTE_BEND)) {
        return nullptr;
    }

    if (GuitarBend *bend_for = note->bend_for();
        bend_for && !bend_for->is_dive() && (type == GuitarBendType::BEND || type == GuitarBendType::SLIGHT_BEND)) {
        return nullptr;
    }

    if (type == GuitarBendType::DIP) {
        for (Note *n : note->chord()->notes()) {
            if (GuitarBend *bend_for = n->bend_for(); bend_for && bend_for->bend_type() == GuitarBendType::DIP) {
                return nullptr; // Only one dip per chord
            }
        }
    }

    Chord *chord = note->chord();
    bool is_dive = static_cast<int>(type) >= static_cast<int>(GuitarBendType::DIVE) &&
                   static_cast<int>(type) <= static_cast<int>(GuitarBendType::SCOOP);

    if (type == GuitarBendType::BEND || type == GuitarBendType::DIVE) {
        for (Spanner *sp : note->spanner_for()) {
            if ((sp->is_guitar_bend() && to_guitar_bend(sp)->is_dive() == is_dive) || sp->is_glissando()) {
                return nullptr;
            }
        }

        if (!end_note) {
            end_note = SLine::guess_final_note(note);
        }

        bool suitable_end_note = end_note;
        if (end_note) {
            for (Spanner *sp : end_note->spanner_back()) {
                if (sp->is_tie() || sp->is_glissando() || (sp->is_guitar_bend() && to_guitar_bend(sp)->is_dive() == is_dive)) {
                    suitable_end_note = false;
                    break;
                }
            }
        }

        if (!suitable_end_note) {
            end_note = GuitarBend::create_end_note(note, type);
        }

        if (!end_note) {
            return nullptr;
        }
    }

    GuitarBend *bend = Factory::create_guitar_bend(score()->dummy());
    bend->set_tick(chord->tick());
    bend->set_track(chord->track());

    if (type == GuitarBendType::BEND || type == GuitarBendType::DIVE) {
        bend->set_bend_type(chord->is_grace() && type == GuitarBendType::BEND ? GuitarBendType::GRACE_NOTE_BEND : type);
        bend->set_start_element(note);
        bend->set_tick2(end_note->tick());
        bend->set_track2(end_note->track());
        bend->set_end_element(end_note);
        bend->set_ownership_parent(note);
        if (type == GuitarBendType::BEND) {
            GuitarBend::fix_notes_fretting_for_standard_bend(note, end_note);
        }
    } else {
        bend->set_bend_type(type);
        bend->set_tick2(chord->tick());
        bend->set_track2(chord->track());

        if (type == GuitarBendType::PRE_BEND || type == GuitarBendType::GRACE_NOTE_BEND || type == GuitarBendType::PRE_DIVE) {
            const auto graces_before = chord->grace_notes_before();

            // Add to existing grace chord only if it already has a bend/dive ghost.
            const bool has_ghost_grace =
                !graces_before.empty() &&
                loia::any_of(graces_before.back()->notes().begin(), graces_before.back()->notes().end(),
                             [](const Note *n) { return n->is_pre_bend_or_dive_start() || n->is_grace_bend_start(); });
            Note *grace_note = has_ghost_grace ? NoteInput::add_note_to_chord(this, graces_before.back(), note->note_val()) :
                                                 set_grace_note(chord, note->pitch(), NoteType::APPOGGIATURA, Constants::division / 2);
            grace_note->transpose_diatonic(type == GuitarBendType::PRE_DIVE ? 1 : -1, true, false);
            GuitarBend::fix_notes_fretting_for_grace_bend(grace_note, note);

            Chord *grace_chord = grace_note->chord();
            for (EngravingObject *item : grace_chord->link_list()) {
                Chord *linked_grace = to_chord(item);
                linked_grace->set_no_stem(true);
                linked_grace->set_beam_mode(BeamMode::NONE);
            }

            // Add bend
            bend->set_ownership_parent(grace_note);
            bend->set_start_element(grace_note);
            bend->set_end_element(note);
        } else if (type == GuitarBendType::SLIGHT_BEND || type == GuitarBendType::DIP || type == GuitarBendType::SCOOP) {
            bend->set_ownership_parent(note);
            bend->set_start_element(note);
            // Slight bends don't end on another note
            bend->set_end_element(note);
        }
    }

    Chord *start_chord = bend->start_note()->chord();
    if (start_chord->is_grace()) {
        for (EngravingObject *item : start_chord->link_list()) {
            Chord *linked_grace = to_chord(item);
            if (linked_grace->staff_type()->is_tab_staff()) {
                linked_grace->set_no_stem(true);
                linked_grace->set_beam_mode(BeamMode::NONE);
            }
        }
    }

    score()->add_element_linked(bend);

    if (GuitarBend *overlapping = bend->overlapping_bend_or_dive()) {
        int half_bend_amount = loia::floor(overlapping->bend_amount_in_quarter_tones() / 2);
        if (bend->is_dive()) {
            mutate_bend_amount(*bend, half_bend_amount);
        } else {
            mutate_bend_amount(*overlapping, half_bend_amount);
        }
    }

    return bend;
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

void Score::change_c_rlen(ChordRest *cr, const TDuration &d) {
    Fraction dst_f;
    if (d.type() == DurationType::V_MEASURE) {
        dst_f = cr->measure()->stretched_len(cr->staff());
    } else {
        dst_f = d.fraction();
    }
    change_c_rlen(cr, dst_f);
}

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
