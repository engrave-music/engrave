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

Slur *Score::add_slur(ChordRest *first_chord_rest, ChordRest *second_chord_rest, const Slur *slur_template) {
    if (!second_chord_rest) {
        ChordRestNavigateOptions options;
        options.disable_over_repeats = true;
        second_chord_rest = Navigation::next_chord_rest(first_chord_rest, options);

        if (!second_chord_rest || !second_chord_rest->is_chord()) {
            if (slur_template && slur_template->is_hammer_on_pull_off() && first_chord_rest->is_chord()) {
                Note *end_note = GuitarBend::create_end_note(to_chord(first_chord_rest)->up_note());
                if (end_note) {
                    second_chord_rest = end_note->chord();
                }
            }
            if (!second_chord_rest) {
                second_chord_rest = first_chord_rest;
            }
        } else if (second_chord_rest->is_chord()) {
            bool first_chord_rest_is_tied_to_second =
                first_chord_rest->is_chord() && to_chord(first_chord_rest)->all_notes_tied_to_next() &&
                to_chord(first_chord_rest)->up_note()->tie_for()->end_note()->parent() == second_chord_rest;

            // Follow chain of tied notes and slur until the last
            if (first_chord_rest_is_tied_to_second || !first_chord_rest->is_grace()) {
                while (to_chord(second_chord_rest)->all_notes_tied_to_next()) {
                    second_chord_rest = to_chord(second_chord_rest)->up_note()->tie_for()->end_note()->chord();
                }
            }

            // If the first chord rest is also tied to this chain, slur to the next non-tied note
            if (first_chord_rest_is_tied_to_second) {
                ChordRest *next_candidate = Navigation::next_chord_rest(second_chord_rest, options);
                if (next_candidate) {
                    second_chord_rest = next_candidate;
                }
            }
        }
    }

    Slur *slur = slur_template ? slur_template->clone() : Factory::create_slur(score()->dummy());
    slur->set_score(first_chord_rest->score());
    slur->set_tick(first_chord_rest->tick());
    slur->set_tick2(second_chord_rest->tick());
    slur->set_track(first_chord_rest->track());
    if (second_chord_rest->staff()->part() == first_chord_rest->staff()->part() &&
        !second_chord_rest->staff()->is_linked(first_chord_rest->staff())) {
        slur->set_track2(second_chord_rest->track());
    } else {
        slur->set_track2(first_chord_rest->track());
    }
    slur->set_start_element(first_chord_rest);
    slur->set_end_element(second_chord_rest);

    first_chord_rest->score()->add_element_linked(slur);
    if (first_chord_rest == second_chord_rest && !(slur->is_outgoing() || slur->is_incoming())) {
        slur->master_score()->mutation_session()->mutate_authored(*slur, {AuthoredChildRole::SPANNER_SEGMENT, 0}, Pid::SLUR_UOFF4,
                                                                  PointF(3.0 * first_chord_rest->style().spatium(), 0.0),
                                                                  PropertyFlags::NOSTYLE);
    }

    return slur;
}

void Score::reconnect_slurs(MeasureBase *mb_start, MeasureBase *mb_end) {
    // Reconnect or remove slurs that intersect with these deleted measures
    Fraction s_tick = mb_start->tick();
    Fraction e_tick = mb_end->tick();
    for (auto overlapping_slur : spanner_map().find_overlapping(s_tick.ticks(), e_tick.ticks())) {
        Spanner *sp = overlapping_slur.value;
        if (!sp->is_slur()) {
            continue;
        }
        ChordRest *cr1 = sp->start_cr();
        ChordRest *cr2 = sp->end_cr();
        if (!cr1 || !cr2) {
            // this is an invalid slur
            continue;
        }
        MeasureBase *m = mb_start;
        bool adjust1 = false;
        bool adjust2 = false;
        Measure *measure1 = cr1->measure();
        Measure *measure2 = cr2->measure();
        do {
            adjust1 = adjust1 ? true : measure1 == m;
            adjust2 = adjust2 ? true : measure2 == m;
            if (m == mb_end) {
                break;
            } else {
                m = m->next();
            }
        } while (m && !(adjust1 && adjust2));
        if (adjust1 && adjust2) {
            // if both endpoints of this slur are inside this deleted range, remove the slur.
            remove_element_linked(sp);
            continue;
        } else if (adjust1) {
            // endpoint 1 is in deleted range. move endpoint forward to first non-deleted CR after range
            Measure *m_next = mb_end->next() && mb_end->next()->is_measure() ? to_measure(mb_end->next()) : nullptr;
            if (!m_next) {
                remove_element_linked(sp);
                continue;
            }
            ChordRest *first_available_cr = nullptr;
            // search for last cr in this voice
            Segment *seg = m_next->first(SegmentType::CHORD_REST);
            track_idx_t sp_track = sp->track();
            ChordRest *sp_end_cr = sp->end_cr();
            Fraction sp_end_cr_tick = sp_end_cr->tick();
            while (seg) {
                first_available_cr = seg->cr(sp_track);
                if (!first_available_cr || !first_available_cr->is_chord()) {
                    seg = seg->next(SegmentType::CHORD_REST);
                    continue;
                }
                auto graces_before = to_chord(first_available_cr)->grace_notes_before();
                if (first_available_cr->tick() > sp_end_cr_tick) {
                    // we would create a negative-length slur. remove it entirely.
                    remove_element_linked(sp);
                    break;
                } else if (sp_end_cr == first_available_cr) {
                    // this would be a zero-length slur, but a possibility exists that this cr has grace after
                    if (graces_before.empty()) {
                        remove_element_linked(sp);
                        break;
                    }
                }
                if (!graces_before.empty()) {
                    first_available_cr = graces_before.front();
                }
                Spanner *new_sp = to_spanner(sp->clone());
                new_sp->set_start_element(first_available_cr);
                new_sp->set_tick(first_available_cr->tick());
                change_element(sp, new_sp);
                break;
            }
        } else if (adjust2) {
            // endpoint 2 is in deleted range. move endpoint backward to last non-deleted CR before range
            Measure *m_prev = mb_start->prev() && mb_start->prev()->is_measure() ? to_measure(mb_start->prev()) : nullptr;
            if (!m_prev) {
                remove_element_linked(sp);
                continue;
            }
            ChordRest *first_available_cr = nullptr;
            // search for last cr in this voice
            Segment *seg = m_prev->last();
            if (seg->segment_type() != SegmentType::CHORD_REST) {
                seg = seg->prev(SegmentType::CHORD_REST);
            }
            ChordRest *sp_start_cr = sp->start_cr();
            Fraction sp_start_cr_tick = sp_start_cr->tick();
            while (seg) {
                first_available_cr = seg->cr(sp->track2());
                if (!first_available_cr || !first_available_cr->is_chord()) {
                    seg = seg->prev(SegmentType::CHORD_REST);
                    continue;
                }
                auto graces_after = to_chord(first_available_cr)->grace_notes_after();
                if (first_available_cr->tick() < sp_start_cr_tick) {
                    // we would create a negative-length slur. remove it entirely.
                    remove_element_linked(sp);
                    break;
                } else if (sp_start_cr == to_chord_rest(first_available_cr)) {
                    // this would be a zero-length slur, but a possibility exists that this cr has grace after
                    if (graces_after.empty()) {
                        remove_element_linked(sp);
                        break;
                    }
                }
                if (!graces_after.empty()) {
                    first_available_cr = graces_after.back();
                }
                Spanner *new_sp = to_spanner(sp->clone());
                new_sp->set_end_element(first_available_cr);
                new_sp->set_tick2(first_available_cr->tick());
                change_element(sp, new_sp);
                break;
            }
        } else {
            // both of the endpoints are outside of the deleted range. there is no reason to change or delete anything
        }
    }
}

//    check if spanners are still valid as anchors may
//    have changed or be removed.
//    Spanners need to have a start anchor. Slurs need a
//    start and end anchor.

void Score::check_spanner(const Fraction &start_tick, const Fraction &end_tick, bool remove_orphans) {
    loia::Vec<Spanner *> spanners_to_remove;
    loia::Vec<Spanner *> spanners_to_shorten;
    auto spanners = spanner_.find_overlapping(start_tick.ticks(), end_tick.ticks());

    // DEBUG: check all spanner
    //        there may be spanners outside of score bc. some measures were deleted

    Fraction last_tick = last_measure()->end_tick();

    for (const auto &i : spanner_.map()) {
        Spanner *s = i.second;

        if (s->is_slur()) {
            Segment *seg = tick2segment_mm(s->tick(), false, SegmentType::CHORD_REST);
            if (!seg || !seg->element(s->track())) {
                spanners_to_remove.push_back(s);
            } else {
                seg = tick2segment_mm(s->tick2(), false, SegmentType::CHORD_REST);
                if (!seg || !seg->element(s->track2())) {
                    spanners_to_remove.push_back(s);
                }
            }
        } else {
            // remove spanner if there is no start element
            s->compute_start_element();
            if (!s->start_element()) {
                spanners_to_remove.push_back(s);
                LOGD("checkSpanner::remove (3)");
            } else {
                if (s->tick2() > last_tick) {
                    spanners_to_shorten.push_back(s);
                } else {
                    s->compute_end_element();
                }
            }
        }
    }
    if (remove_orphans) {
        for (auto s : spanners_to_remove) { // actually remove scheduled spanners
            remove_element_tracked(s);
        }
    }
    for (Spanner *s : spanners_to_shorten) { // shorten spanners that extended past end of score
        mutate_local_spanner_span(*s, last_tick - s->tick());
        s->compute_end_element();
    }
}

void Score::change_spanner_elements(Spanner *spanner, EngravingItem *start_element, EngravingItem *end_element) {
    EngravingItem *old_start_element = spanner->start_element();
    EngravingItem *old_end_element = spanner->end_element();
    track_idx_t start_delta_track = start_element && old_start_element ? start_element->track() - old_start_element->track() : 0;
    track_idx_t end_delta_track = end_element && old_end_element ? end_element->track() - old_end_element->track() : 0;
    // scan all spanners linked to this one
    for (EngravingObject *el : spanner->link_list()) {
        Spanner *sp = to_spanner(el);
        EngravingItem *new_start_element = nullptr;
        EngravingItem *new_end_element = nullptr;
        // if not the current spanner, but one linked to it, determine its new start and end elements
        // as modifications 'parallel' to the modifications of the current spanner's start and end elements
        if (sp != spanner) {
            if (start_element) {
                // determine the track where to expect the 'parallel' start element
                track_idx_t new_track = sp->start_element() ? sp->start_element()->track() + start_delta_track : sp->track();
                // look in elements linked to new start element for an element with
                // same score as linked spanner and appropriate track
                for (EngravingObject *ee : start_element->link_list()) {
                    EngravingItem *e = to_engraving_item(ee);
                    if (e->score() == sp->score() && e->track() == new_track) {
                        new_start_element = e;
                        break;
                    }
                }
            }
            // similarly to determine the 'parallel' end element
            if (end_element) {
                track_idx_t new_track = sp->end_element() ? sp->end_element()->track() + end_delta_track : sp->track2();
                for (EngravingObject *ee : end_element->link_list()) {
                    EngravingItem *e = to_engraving_item(ee);
                    if (e->score() == sp->score() && e->track() == new_track) {
                        new_end_element = e;
                        break;
                    }
                }
            }
        }
        // if current spanner, just use stored start and end elements
        else {
            new_start_element = start_element;
            new_end_element = end_element;
        }
        apply_change_spanner_elements(sp, new_start_element, new_end_element);

        if (sp->is_tie()) {
            sp->score()->master_score()->update_repeat_list(false);
            to_tie(sp)->update_possible_jump_points();
        }
    }
}

void Score::remove_stale_tie_jump_point(Tie *tie, bool undo) {
    auto remove_tie = [&](Tie *tie) {
        if (undo) {
            if (mutation_session()->is_active()) {
                remove_element_linked(tie);
                return;
            }
            mutation_session()->begin();
            remove_element_linked(tie);
            mutation_session()->end();
        } else {
            remove_element(tie);
        }
    };

    loia::Vec<Tie *> old_ties;
    if (!tie->tie_jump_points()) {
        return;
    }
    for (auto &point : *tie->tie_jump_points()) {
        TieJumpPoint *jump_point = point.get();
        if (jump_point->following_note()) {
            continue;
        }
        old_ties.push_back(jump_point->end_tie());
    }

    // Update jump points for linked ties
    for (EngravingObject *linked_tie : tie->link_list()) {
        if (!linked_tie || !linked_tie->is_tie()) {
            continue;
        }
        to_tie(linked_tie)->update_possible_jump_points();
    }

    for (Tie *old_tie : old_ties) {
        auto find_end_tie = [&old_tie](const auto &jump_point) { return jump_point->end_tie() == old_tie; };
        if (!old_tie) {
            continue;
        }

        if (loia::find_if((*tie->tie_jump_points()).begin(), (*tie->tie_jump_points()).end(), find_end_tie) !=
            (*tie->tie_jump_points()).end()) {
            continue;
        }
        remove_tie(old_tie);
    }

    if (tie->is_partial_tie() && tie->all_jump_points_inactive() && tie->start_note() && tie->start_note()->tie_for() == tie) {
        remove_tie(tie);
    }
}

void Score::reset_partial_slur(Slur *slur, bool undo) {
    const bool owns_session = undo && !mutation_session()->is_active();

    const ChordRest *start_cr = slur ? slur->start_cr() : nullptr;
    // Slurs can only have the same start & end element when they are partial.
    // If they are no longer partial, we should remove them
    const bool should_remove = slur->start_element() == slur->end_element();
    IF_ASSERT_FAILED(start_cr) { LOGE() << "Slur is corrupted"; }
    else if (!start_cr->has_preceding_jump_item() && slur->is_incoming()) {
        if (should_remove) {
            if (undo) {
                if (owns_session) mutation_session()->begin();
                remove_element_linked(slur);
                if (owns_session) mutation_session()->end();
            } else {
                remove_element(slur);
            }
            return;
        } else {
            if (undo) {
                if (owns_session) mutation_session()->begin();
                slur->change_incoming(false);
                if (owns_session) mutation_session()->end();
            } else {
                slur->set_incoming(false);
            }
        }
    }

    const ChordRest *end_cr = slur ? slur->end_cr() : nullptr;
    IF_ASSERT_FAILED(end_cr) { LOGE() << "Slur is corrupted"; }
    else if (!end_cr->has_following_jump_item() && slur->is_outgoing()) {
        if (should_remove) {
            if (undo) {
                if (owns_session) mutation_session()->begin();
                remove_element_linked(slur);
                if (owns_session) mutation_session()->end();
            } else {
                remove_element(slur);
            }
        } else {
            if (undo) {
                if (owns_session) mutation_session()->begin();
                slur->change_outgoing(false);
                if (owns_session) mutation_session()->end();
            } else {
                slur->set_outgoing(false);
            }
        }
    }

    if (!owns_session) {
        return;
    }
}

void Score::remove_stale_tie_jump_points(bool undo) {
    loia::usize tracks = nstaves() * ::engrave::score::voices;
    Measure *m = first_measure();
    if (!m) {
        return;
    }

    // Copy, invalid slurs could be removed
    loia::Vec<SpannerId> spanner_ids;
    spanner_ids.reserve(spanner_.size());
    for (const auto &[_, spanner] : spanner_) {
        spanner_ids.emplace_back(spanner->dom_id());
    }
    for (SpannerId id : spanner_ids) {
        Spanner *sp = resolve(id);
        if (!sp || !sp->is_slur()) {
            continue;
        }
        reset_partial_slur(to_slur(sp), undo);
    }

    loia::BTreeSet<PartialTie *> incoming_partial_ties;
    SegmentType st = SegmentType::CHORD_REST;
    for (Segment *s = m->first(st); s; s = s->next1(st)) {
        for (track_idx_t i = 0; i < tracks; ++i) {
            EngravingItem *e = s->element(i);
            if (e == 0 || !e->is_chord_rest()) {
                continue;
            }

            if (!to_chord_rest(e)->has_following_jump_item()) {
                // Remove invalid lyrics dashes
                for (Lyrics *lyrics : to_chord_rest(e)->lyrics()) {
                    LyricsLine *separator = lyrics->separator();
                    if ((lyrics->syllabic() == LyricsSyllabic::BEGIN || lyrics->syllabic() == LyricsSyllabic::MIDDLE) && separator &&
                        !separator->next_lyrics() && !separator->is_end_melisma()) {
                        lyrics->set_need_remove_invalid_segments();
                    }
                }
            }

            if (!e->is_chord()) {
                continue;
            }

            Chord *c = to_chord(e);
            for (Note *n : c->notes()) {
                if (n->incoming_partial_tie()) {
                    incoming_partial_ties.emplace(n->incoming_partial_tie());
                }
                if (!n->tie_for()) {
                    continue;
                }

                remove_stale_tie_jump_point(n->tie_for(), undo);
            }
        }
    }

    for (PartialTie *incoming_pt : incoming_partial_ties) {
        if (incoming_pt->jump_point() || incoming_pt->note()->tie_back() != incoming_pt) {
            continue;
        }
        if (undo) {
            if (mutation_session()->is_active()) {
                remove_element_linked(incoming_pt);
                continue;
            }
            mutation_session()->begin();
            remove_element_linked(incoming_pt);
            mutation_session()->end();
        } else {
            remove_element(incoming_pt);
        }
    }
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
            Note *grace_note = has_ghost_grace ?
                                   NoteInput::add_note_to_chord(this, graces_before.back(), note->note_val()) :
                                   EditChord::set_grace_note(chord, note->pitch(), NoteType::APPOGGIATURA, Constants::division / 2);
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

} // namespace engrave::score
