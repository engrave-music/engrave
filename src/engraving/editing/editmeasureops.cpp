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

#include <loia/hash_map.h>
#include <loia/vec.h>

#include "../dom/barline.h"
#include "../dom/box.h"
#include "../dom/chord.h"
#include "../dom/factory.h"
#include "../dom/key.h"
#include "../dom/keysig.h"
#include "../dom/masterscore.h"
#include "../dom/measure.h"
#include "../dom/note.h"
#include "../dom/part.h"
#include "../dom/playcounttext.h"
#include "../dom/score.h"
#include "../dom/segment.h"
#include "../dom/staff.h"
#include "../dom/tie.h"
#include "../dom/timesig.h"
#include "../dom/utils.h"
#include "editmeasures.h"
#include "editpagelocks.h"
#include "editsystemlocks.h"
#include "engraving/dom/dummyparent.h"
#include "inserttime.h"
#include "log.h"
#include "transpose.h"

namespace mu::engraving {

void Score::delete_measures(MeasureBase *mb_start, MeasureBase *mb_end, bool preserve_ties) {
    if (mb_end->is_measure()) {
        Measure *mb_end_measure = to_measure(mb_end);
        if (mb_end_measure->is_mm_rest()) {
            mb_end = mb_end_measure->mm_rest_last();
        }
    }

    if (!preserve_ties) {
        // we're not preserving slurs and ties where they are, so the endpoints need to be either
        // moved or the slur has to be deleted
        reconnect_slurs(mb_start, mb_end);
    }

    // get the last deleted timesig & keysig in order to restore after deletion
    loia::HashMap<staff_idx_t, TimeSig *> last_deleted_time_sigs;

    for (MeasureBase *mb = mb_end;; mb = mb->prev()) {
        if (mb->is_measure()) {
            Measure *m = to_measure(mb);
            Segment *sts = m->find_segment(SegmentType::TIME_SIG, m->tick());

            if (sts) {
                for (staff_idx_t staff_idx = 0; staff_idx < nstaves(); ++staff_idx) {
                    if (!muse::contains(last_deleted_time_sigs, staff_idx)) {
                        if (TimeSig *ts = to_time_sig(sts->element(staff_idx * ::mu::engraving::voices))) {
                            last_deleted_time_sigs.insert({staff_idx, ts});
                        }
                    }
                }
            }

            if (last_deleted_time_sigs.size() == nstaves()) {
                break;
            }
        }
        if (mb == mb_start) {
            break;
        }
    }

    loia::Vec<KeySigEvent> last_deleted_key_sig_events;

    for (Staff *staff : score()->staves()) {
        KeySigEvent kse = staff->key_sig_event(mb_end->tick());
        last_deleted_key_sig_events.push_back(kse);
    }

    Fraction start_tick = mb_start->tick();
    Fraction end_tick = mb_end->tick();

    for (Score *score : score_list()) {
        Measure *start_measure = score->tick2measure(start_tick);
        Measure *end_measure = score->tick2measure(end_tick);

        score->undo_remove_measures(start_measure, end_measure, preserve_ties);

        // adjust views
        Measure *focus_on = start_measure->prev_measure() ? start_measure->prev_measure() : score->first_measure();

        // insert correct timesig after deletion
        Measure *m_before_sel = start_measure->prev_measure();
        Measure *m_after_sel = m_before_sel ? m_before_sel->next_measure() : score->first_measure();
        if (m_after_sel) {
            Segment *s = m_after_sel->find_segment(SegmentType::TIME_SIG, m_after_sel->tick());

            for (staff_idx_t staff_idx = 0; staff_idx < score->nstaves(); ++staff_idx) {
                if (s && s->element(staff_idx * ::mu::engraving::voices)) {
                    continue;
                }

                TimeSig *last_deleted_for_this_staff = muse::value(last_deleted_time_sigs, staff_idx, nullptr);
                if (!last_deleted_for_this_staff) {
                    continue;
                }

                if (m_before_sel) {
                    const Staff *staff = this->staff(staff_idx);
                    if (!staff) {
                        continue;
                    }

                    const TimeSig *time_sig = staff->time_sig(m_before_sel->tick());
                    if (!time_sig || time_sig->sig() == last_deleted_for_this_staff->sig()) {
                        continue;
                    }
                }

                if (!s) {
                    s = m_after_sel->undo_get_segment(SegmentType::TIME_SIG, m_after_sel->tick());
                }

                TimeSig *nts = Factory::create_time_sig(s);
                nts->set_track(staff_idx * ::mu::engraving::voices);
                nts->set_from(last_deleted_for_this_staff);
                nts->set_stretch(nts->sig() / m_after_sel->timesig());
                score->undo_add_element(nts);
            }
        }

        // insert correct keysig if necessary
        if (m_after_sel && !m_before_sel) {
            Segment *s = m_after_sel->undo_get_segment(SegmentType::KEY_SIG, m_after_sel->tick());

            bool user_customized_key_sig = false;
            for (EngravingItem *e : s->elist()) {
                if (e && e->is_key_sig() && !to_key_sig(e)->generated()) {
                    user_customized_key_sig = true;
                    break;
                }
            }
            if (user_customized_key_sig) {
                continue;
            }

            bool concert_pitch = score->style().style_b(Sid::CONCERT_PITCH);
            for (Staff *staff : score->staves()) {
                Part *part = staff->part();
                Instrument *instrument = part->instrument(Fraction(0, 1));
                KeySigEvent nkse;
                staff_idx_t staff_idx = staff->idx();

                if (instrument->use_drumset()) {
                    nkse.set_concert_key(Key::C);
                    nkse.set_custom(true);
                    nkse.set_mode(KeyMode::NONE);
                } else {
                    nkse = last_deleted_key_sig_events[staff_idx];
                    if (!concert_pitch && !nkse.is_atonal()) {
                        Interval v = instrument->transpose();
                        v.flip();
                        nkse.set_key(Transpose::transpose_key(nkse.concert_key(), v, part->prefer_sharp_flat()));
                    }
                }

                KeySig *nks = (KeySig *) s->element(staff2track(staff_idx));
                if (!nks) {
                    nks = Factory::create_key_sig(s);
                    nks->set_track(staff_idx * ::mu::engraving::voices);
                    nks->set_key_sig_event(nkse);
                    score->undo_add_element(nks);
                } else {
                    nks->set_generated(false);
                    nks->set_key_sig_event(nkse);
                    staff->set_key(m_after_sel->tick(), nkse);
                }
            }
        }
    }

    undo_insert_time(mb_start->tick(), -(mb_end->end_tick() - mb_start->tick()));
}

//    if inserting Measure, act on master score
//    (and add to all linked scores)
//    if inserting Box, add to local score only

MeasureBase *Score::insert_measure(ElementType type, MeasureBase *before_measure, const InsertMeasureOptions &options) {
    MeasureBase *local_insert_measure_base = nullptr;
    if (type == ElementType::MEASURE) {
        if (MeasureBase *master_insert_measure = master_score()->insert_measure(before_measure, options)) {
            local_insert_measure_base = tick2measure(master_insert_measure->tick());
        }
    } else {
        local_insert_measure_base = insert_box(type, before_measure, options);
    }

    return local_insert_measure_base;
}

MeasureBase *Score::insert_box(ElementType type, MeasureBase *before_measure, const InsertMeasureOptions &options) {
    const bool is_frame = type == ElementType::FBOX || type == ElementType::HBOX || type == ElementType::TBOX || type == ElementType::VBOX;
    if (!is_frame) {
        return nullptr;
    }

    return this->insert_box(to_measure_base(Factory::create_item(type, dummy())), before_measure, options);
}

MeasureBase *Score::insert_box(MeasureBase *box, MeasureBase *before_measure, const InsertMeasureOptions &options) {
    IF_ASSERT_FAILED(box) { return nullptr; }

    ElementType type = box->type();
    const bool is_frame = type == ElementType::FBOX || type == ElementType::HBOX || type == ElementType::TBOX || type == ElementType::VBOX;
    if (!is_frame) {
        return nullptr;
    }

    if (box->score() != this) {
        box->set_score(this);
    }

    Fraction tick;
    bool is_title_frame = type == ElementType::VBOX && before_measure && before_measure == before_measure->score()->first();
    if (before_measure) {
        if (before_measure->is_measure()) {
            Measure *m = to_measure(before_measure);
            if (m->is_mm_rest()) {
                before_measure = m->mm_rest_first();
            }
            for (size_t staff_idx = 0; staff_idx < nstaves(); ++staff_idx) {
                if (m->is_measure_repeat_group_with_prev_m(staff_idx)) {
                    if (auto *master = master_score()) master->cmd_state().set_error(MsError::CANNOT_SPLIT_MEASURE_REPEAT);
                    return nullptr;
                }
            }
        } else {
            before_measure = before_measure->top(); // don't try to insert in front of nested frame
        }
        tick = before_measure->tick();
    } else {
        tick = last() ? last()->end_tick() : Fraction(0, 1);
    }

    box->set_tick(tick);
    box->set_next(before_measure);
    box->set_prev(before_measure ? before_measure->prev() : last());
    box->set_size_is_spatium_dependent(!is_title_frame);

    if (type == ElementType::FBOX) {
        to_f_box(box)->init();
    }

    apply_measures(box, box, true);

    if (options.clone_box_to_all_parts) {
        box->manage_exclusion_from_parts(/*exclude =*/false);
    }

    return box;
}

void Score::restore_initial_key_sig_and_time_sig() {
    bool concert_pitch = style().style_b(Sid::CONCERT_PITCH);
    static constexpr Fraction start_tick = Fraction(0, 1);

    Measure *first_meas = first_measure();
    for (Staff *staff : staves_) {
        Key concert_key = Key::C;
        Key transposed_key = concert_key;
        const Part *part = staff->part();
        const Instrument *instrument = part->instrument();
        int transpose = -instrument->transpose().chromatic;
        if (!concert_pitch) {
            transposed_key = Transpose::transpose_key(transposed_key, transpose, part->prefer_sharp_flat());
        }

        Segment *key_segment = first_meas->undo_get_segment(SegmentType::KEY_SIG, start_tick);

        KeySigEvent key_sig_event;
        key_sig_event.set_concert_key(concert_key);
        key_sig_event.set_key(transposed_key);
        // use atonal KS for drums
        if (instrument->use_drumset()) {
            key_sig_event.set_custom(true);
            key_sig_event.set_mode(KeyMode::NONE);
        }

        KeySig *new_key_sig = Factory::create_key_sig(key_segment);
        new_key_sig->set_track(staff->idx() * ::mu::engraving::voices);
        key_segment->add(new_key_sig);
        new_key_sig->set_key_sig_event(key_sig_event);
        undo_add_element(new_key_sig);

        staff->set_key(Fraction(0, 1), key_sig_event);

        Segment *time_segment = first_meas->undo_get_segment(SegmentType::TIME_SIG, start_tick);
        TimeSig *new_time_sig = Factory::create_time_sig(time_segment);
        new_time_sig->set_track(staff->idx() * ::mu::engraving::voices);
        new_time_sig->set_sig(Fraction(4, 4));
        time_segment->add(new_time_sig);
        undo_add_element(new_time_sig);
    }

    first_meas->set_timesig(Fraction(4, 4));
    first_meas->set_ticks(Fraction(4, 4));
}

void Score::undo_update_play_count_text(Measure *m) {
    if (!m) {
        return;
    }
    const MStyle &style_value = style();
    const bool show_text = style_value.style_b(Sid::REPEAT_PLAY_COUNT_SHOW);
    const bool single_repeats = style_value.style_b(Sid::REPEAT_PLAY_COUNT_SHOW_SINGLE_REPEATS);
    const int play_count = m->repeat_count();
    const bool show_play_count = show_text && (play_count == 2 ? single_repeats : true) && m->repeat_end();

    Segment *end_bar_seg = m->last(SegmentType::BAR_LINE_TYPES);
    BarLine *top_bl = end_bar_seg ? to_bar_line(end_bar_seg->element(0)) : nullptr;
    if (!top_bl) {
        return;
    }

    PlayCountText *top_play_count_text = to_play_count_text(end_bar_seg->find_annotation(ElementType::PLAY_COUNT_TEXT, 0, 0));
    if (show_play_count) {
        if (!top_play_count_text) {
            top_play_count_text = Factory::create_play_count_text(end_bar_seg);
            top_play_count_text->set_track(0);
            undo_add_element(top_play_count_text);
        }
    } else {
        undo_remove_element(top_play_count_text);
        return;
    }
}

static bool ends_authored_system(const MeasureBase &measure) {
    return measure.line_break() || measure.page_break() || measure.section_break() || (measure.next() && !measure.next()->is_measure());
}

void Score::undo_change_bar_line_type(BarLine *bl, BarLineType bar_type, bool all_staves, bool replace) {
    if (bar_type == bl->bar_line_type()) {
        return;
    }

    Measure *m = bl->measure();
    if (!m) {
        return;
    }

    bool keep_start_repeat = false;

    if (bar_type == BarLineType::START_REPEAT && bl->segment()->segment_type() != SegmentType::BEGIN_BAR_LINE) {
        m = m->next_measure();
        if (!m) { // we were in last measure
            return;
        }
    } else if (bl->bar_line_type() == BarLineType::START_REPEAT) {
        const Measure *prev = m->prev_measure();
        if (!prev || ends_authored_system(*prev)) {
            if (bar_type != BarLineType::END_REPEAT) {
                for (Score *lscore : m->score()->score_list()) {
                    Measure *lmeasure = lscore->tick2measure(m->tick());
                    if (lmeasure) {
                        lmeasure->undo_change_property(Pid::REPEAT_START, false);
                    }
                }
            }
            return;
        }

        m = m->prev_measure_mm();
        if (!m) {
            return;
        }

        bl = const_cast<BarLine *>(m->end_bar_line());
        if (!bl) {
            return;
        }

        if (bar_type == BarLineType::END_REPEAT) {
            keep_start_repeat = true;
        }
    }

    // when setting barline type on mmrest, set for underlying measure (and linked staves)
    // createMMRest will then set for the mmrest directly
    Measure *m2 = m->is_mm_rest() ? m->mm_rest_last() : m;

    switch (bar_type) {
        case BarLineType::END:
        case BarLineType::NORMAL:
        case BarLineType::DOUBLE:
        case BarLineType::BROKEN:
        case BarLineType::DOTTED:
        case BarLineType::REVERSE_END:
        case BarLineType::HEAVY:
        case BarLineType::DOUBLE_HEAVY: {
            if (ends_authored_system(*m2)) {
                keep_start_repeat = true;
            }

            Segment *segment = bl->segment();
            SegmentType segment_type = segment->segment_type();

            if (segment_type == SegmentType::END_BAR_LINE) {
                bool generated = false;
                if (bl->bar_line_type() == bar_type) {
                    generated = bl->generated(); // no change: keep current status
                } else if (!bl->generated() && (bar_type == BarLineType::NORMAL)) {
                    generated = true; // currently non-generated, changing to normal: assume generated
                }
                if (all_staves) {
                    // use all staves of master score; we will take care of parts in loop through linked staves below
                    Score *m_score = bl->master_score();
                    if (m_score->style().style_b(Sid::CREATE_MULTI_MEASURE_RESTS)) {
                        m2 = m_score->tick2measure_mm(m2->tick());
                        if (!m2) {
                            return;
                        }
                        segment = m2->undo_get_segment(segment->segment_type(), segment->tick());
                        m2 = m2->is_mm_rest() ? m2->mm_rest_last() : m2;
                        if (!m2) {
                            return;
                        }
                    } else {
                        m2 = m_score->tick2measure(m2->tick());
                        if (!m2) {
                            return;
                        }
                        segment = m2->undo_get_segment(segment->segment_type(), segment->tick());
                    }
                }
                const loia::Vec<EngravingItem *> &elist = all_staves ? segment->elist() : loia::Vec<EngravingItem *>::of(bl);
                for (EngravingItem *e : elist) {
                    if (!e || !e->staff() || !e->is_bar_line()) {
                        continue;
                    }

                    // handle linked staves/parts:
                    // barlines themselves are not necessarily linked,
                    // so use staffList to find linked staves
                    BarLine *sbl = to_bar_line(e);
                    for (Staff *lstaff : sbl->staff()->staff_list()) {
                        Score *lscore = lstaff->score();
                        track_idx_t ltrack = lstaff->idx() * ::mu::engraving::voices;

                        // handle mmrests:
                        // set the barline on the underlying measure
                        // this will copied to the mmrest during layout, in createMMRest
                        Measure *lmeasure = lscore->tick2measure(m2->tick());
                        if (!lmeasure) {
                            continue;
                        }

                        lmeasure->undo_change_property(Pid::REPEAT_END, false);

                        Measure *next_measure = lmeasure->next_measure();
                        if (next_measure && !keep_start_repeat) {
                            next_measure->undo_change_property(Pid::REPEAT_START, false);
                        }
                        Segment *lsegment = lmeasure->undo_get_segment_r(SegmentType::END_BAR_LINE, lmeasure->ticks());
                        BarLine *lbl = to_bar_line(lsegment->element(ltrack));
                        if (!lbl) {
                            lbl = Factory::create_bar_line(lsegment);
                            lbl->set_track(ltrack);
                            lbl->set_span_staff(lstaff->bar_line_span());
                            lbl->set_span_from(lstaff->bar_line_from());
                            lbl->set_span_to(lstaff->bar_line_to());
                            lbl->set_bar_line_type(bar_type);
                            lbl->set_generated(generated);
                            lscore->add_element(lbl);
                            if (!generated) {
                                lbl->link_to(sbl);
                            }
                        } else {
                            lscore->apply_property_change(lbl, Pid::GENERATED, generated, PropertyFlags::NOSTYLE);
                            lscore->apply_property_change(lbl, Pid::BARLINE_TYPE, PropertyValue::from_value(bar_type),
                                                          PropertyFlags::NOSTYLE);
                            // set generated flag before and after so it sticks on type change and also works on undo/redo
                            lscore->apply_property_change(lbl, Pid::GENERATED, generated, PropertyFlags::NOSTYLE);
                            if (lbl != sbl && !generated && !lbl->links()) {
                                lscore->apply_link(lbl, sbl);
                            } else if (lbl != sbl && generated && lbl->is_linked(sbl)) {
                                lscore->apply_unlink(lbl);
                                while (EngravingItem *linked_on_covering_mm_rest = sbl->find_linked_in_score(lscore)) {
                                    // Edge case: an additional link of this barline exists on the covering mmRest of lbl's measure
                                    lscore->apply_unlink(linked_on_covering_mm_rest);
                                    lscore->do_undo_remove_element(linked_on_covering_mm_rest);
                                }
                            }
                        }
                    }
                }
            } else if (segment_type == SegmentType::BEGIN_BAR_LINE) {
                for (Score *lscore : m2->score()->score_list()) {
                    Measure *lmeasure = lscore->tick2measure(m2->tick());
                    Segment *segment1 = lmeasure->undo_get_segment_r(SegmentType::BEGIN_BAR_LINE, Fraction(0, 1));
                    for (EngravingItem *e : segment1->elist()) {
                        if (e) {
                            lscore->apply_property_change(e, Pid::GENERATED, false, PropertyFlags::NOSTYLE);
                            lscore->apply_property_change(e, Pid::BARLINE_TYPE, PropertyValue::from_value(bar_type),
                                                          PropertyFlags::NOSTYLE);
                            // set generated flag before and after so it sticks on type change and also works on undo/redo
                            lscore->apply_property_change(e, Pid::GENERATED, false, PropertyFlags::NOSTYLE);
                        }
                    }
                }
            }
        } break;
        case BarLineType::START_REPEAT: {
            for (size_t staff_idx = 0; staff_idx < m2->score()->nstaves(); ++staff_idx) {
                if (m2->is_measure_repeat_group_with_prev_m(staff_idx)) {
                    if (auto *master = m2->score()->master_score()) master->cmd_state().set_error(MsError::CANNOT_SPLIT_MEASURE_REPEAT);
                    return;
                }
            }
            for (Score *lscore : m2->score()->score_list()) {
                Measure *lmeasure = lscore->tick2measure(m2->tick());
                if (lmeasure) {
                    lmeasure->undo_change_property(Pid::REPEAT_START, true);
                    lmeasure = lmeasure->prev_measure();
                    if (lmeasure && replace) {
                        lmeasure->undo_change_property(Pid::REPEAT_END, false);
                    }
                }
            }
        } break;
        case BarLineType::END_REPEAT: {
            for (size_t staff_idx = 0; staff_idx < m2->score()->nstaves(); ++staff_idx) {
                if (m2->is_measure_repeat_group_with_next_m(staff_idx)) {
                    if (auto *master = m2->score()->master_score()) master->cmd_state().set_error(MsError::CANNOT_SPLIT_MEASURE_REPEAT);
                    return;
                }
            }
            for (Score *lscore : m2->score()->score_list()) {
                Measure *lmeasure = lscore->tick2measure(m2->tick());
                if (lmeasure) {
                    lmeasure->undo_change_property(Pid::REPEAT_END, true);
                    lmeasure = lmeasure->next_measure();
                    if (lmeasure && replace) {
                        lmeasure->undo_change_property(Pid::REPEAT_START, false);
                    }
                }
            }
        } break;
        case BarLineType::END_START_REPEAT: {
            for (size_t staff_idx = 0; staff_idx < m2->score()->nstaves(); ++staff_idx) {
                if (m2->is_measure_repeat_group_with_next_m(staff_idx)) {
                    if (auto *master = m2->score()->master_score()) master->cmd_state().set_error(MsError::CANNOT_SPLIT_MEASURE_REPEAT);
                    return;
                }
            }
            for (Score *lscore : m2->score()->score_list()) {
                Measure *lmeasure = lscore->tick2measure(m2->tick());
                if (lmeasure) {
                    lmeasure->undo_change_property(Pid::REPEAT_END, true);
                    lmeasure = lmeasure->next_measure();
                    if (lmeasure) {
                        lmeasure->undo_change_property(Pid::REPEAT_START, true);
                    }
                }
            }
        } break;
    }

    undo_update_play_count_text(m);
}

//   acts on the linked scores as well

void Score::undo_insert_time(const Fraction &tick, const Fraction &len) {
    if (len.is_zero()) {
        return;
    }

    loia::Vec<Spanner *> spanners_to_adjust;
    for (const auto &i : spanner_.map()) {
        Spanner *s = i.second;
        if (s->tick2() < tick) {
            continue;
        }
        bool append = false;
        if (len > Fraction(0, 1)) {
            if (tick > s->tick() && tick < s->tick2()) {
                append = true;
            } else if (tick <= s->tick()) {
                append = true;
            }
        } else {
            Fraction tick2 = tick - len;
            if (s->tick() >= tick2) {
                append = true;
            } else if (s->tick() >= tick && s->tick2() <= tick2) {
                append = true;
            } else if ((s->tick() <= tick) && (s->tick2() >= tick2)) {
                Fraction t2 = s->tick2() + len;
                if (t2 > s->tick()) {
                    append = true;
                }
            } else if (s->tick() > tick && s->tick2() > tick2) {
                append = true;
            } else if (s->tick() < tick && s->tick2() < tick2) {
                append = true;
            }
        }
        for (const Spanner *ss : spanners_to_adjust) {
            if (muse::contains(ss->link_list(), static_cast<EngravingObject *>(s))) {
                append = false;
                break;
            }
        }
        if (append) {
            spanners_to_adjust.push_back(s);
        }
    }
    for (Spanner *s : spanners_to_adjust) {
        if (len > Fraction(0, 1)) {
            if (tick == s->tick() && s->is_volta()) {
                s->undo_change_property(Pid::SPANNER_TICKS, s->ticks() + len);
            } else if (tick > s->tick() && tick < s->tick2()) {
                //
                //  case a:
                //  +----spanner--------+
                //    +---add---
                //
                s->undo_change_property(Pid::SPANNER_TICKS, s->ticks() + len);
            } else if (tick <= s->tick()) {
                //
                //  case b:
                //       +----spanner--------
                //  +---add---
                // and
                //            +----spanner--------
                //  +---add---+
                EngravingItem *start_element = s->start_element();
                EngravingItem *end_element = s->end_element();
                undo_change_spanner_elements(s, nullptr, nullptr);
                s->undo_change_property(Pid::SPANNER_TICK, s->tick() + len);
                undo_change_spanner_elements(s, start_element, end_element);
            }
        } else {
            Fraction tick2 = tick - len;
            if (s->tick() >= tick2) {
                //
                //  case A:
                //  +----remove---+ +---spanner---+
                //
                Fraction t = s->tick() + len;
                if (t < Fraction(0, 1)) {
                    t = Fraction(0, 1);
                }
                EngravingItem *start_element = s->start_element();
                EngravingItem *end_element = s->end_element();
                undo_change_spanner_elements(s, nullptr, nullptr);
                s->undo_change_property(Pid::SPANNER_TICK, t);
                undo_change_spanner_elements(s, start_element, end_element);
            } else if (s->tick() >= tick && s->tick2() <= tick2) {
                //
                //  case B:
                //    +---spanner---+
                //  +----remove--------+
                //
                undo_remove_element(s);
            } else if ((s->tick() <= tick) && (s->tick2() >= tick2)) {
                //
                //  case C:
                //  +----spanner--------+
                //    +---remove---+
                //
                Fraction t2 = s->tick2() + len;
                if (t2 > s->tick()) {
                    s->undo_change_property(Pid::SPANNER_TICKS, s->ticks() + len);
                }
            } else if (s->tick() > tick && s->tick2() > tick2) {
                //
                //  case D:
                //       +----spanner--------+
                //  +---remove---+
                //
                Fraction d1 = s->tick() - tick;
                Fraction d2 = tick2 - s->tick();
                Fraction le = s->ticks() - d2;
                if (le.is_zero()) {
                    undo_remove_element(s);
                } else {
                    s->undo_change_property(Pid::SPANNER_TICK, s->tick() - d1);
                    s->undo_change_property(Pid::SPANNER_TICKS, le);
                }
            } else if (s->tick() < tick && s->tick2() < tick2) {
                //
                //  case E:
                //       +----spanner--------+
                //                     +---remove---+
                //
                Fraction d = s->tick2() - tick;
                Fraction le = s->ticks() - d;
                if (le.is_zero()) {
                    undo_remove_element(s);
                } else {
                    s->undo_change_property(Pid::SPANNER_TICKS, le);
                }
            }
        }
    }

    apply_time_insertion(this, tick, len, true);
}

void Score::undo_remove_measures(Measure *m1, Measure *m2, bool preserve_ties, bool move_staff_type_changes) {
    assert(m1 && m2);

    const Fraction start_tick = m1->tick();
    const Fraction end_tick = m2->end_tick();
    loia::Vec<Spanner *> spanners_to_remove;
    loia::HashSet<Spanner *> scheduled_spanners;
    auto schedule_removal = [&](Spanner *sp) {
        if (scheduled_spanners.insert(sp).second) {
            spanners_to_remove.push_back(sp);
        }
    };

    //
    //  handle ties which start before m1 and end in (m1-m2)
    //
    auto collect_boundary_spanners_for_chord = [&](Chord *c) {
        for (Note *n : c->notes()) {
            // Remove ties crossing measure range boundaries
            Tie *t = n->tie_back_non_partial();
            if (t && t->start_note() && (t->start_note()->chord()->tick() < start_tick)) {
                if (preserve_ties) {
                    t->set_end_note(0);
                } else {
                    undo_remove_element(t);
                }
            }
            t = n->tie_for_non_partial();
            if (t && t->end_note() && (t->end_note()->chord()->tick() >= end_tick)) {
                undo_remove_element(t);
            }

            // Do the same for other note-anchored spanners (e.g. glissandi).
            // Delay actual removing to avoid modifying lists inside loops over them.
            // Glissandi, bends and note lines are in no spanner map, so nothing else removes one that lies
            // inside the range: left on its note, it would outlive the measures with dangling endpoints.
            auto in_no_spanner_map = [](const Spanner *sp) { return sp->is_glissando() || sp->is_guitar_bend() || sp->is_note_line(); };
            for (Spanner *sb : n->spanner_back()) {
                const Measure *sm = sb->find_start_measure();
                if (in_no_spanner_map(sb) || sb->tick() < start_tick || !sm || sm->tick() < start_tick || sm->tick() >= end_tick) {
                    schedule_removal(sb);
                }
            }
            for (Spanner *sf : n->spanner_for()) {
                const Measure *em = sf->find_end_measure();
                if (in_no_spanner_map(sf) || sf->tick2() >= end_tick || !em || em->tick() < start_tick || em->tick() >= end_tick) {
                    schedule_removal(sf);
                }
            }
        }
    };

    for (Measure *m = m1; m && m != m2->next_measure(); m = m->next_measure()) {
        for (Segment *s = m->first(); s; s = s->next()) {
            if (!s->is_chord_rest_type()) {
                continue;
            }

            // Make sure annotations are removed once, even if this segment contains linked copies of the same annotation
            // (the linked copy would be removed by undoRemoveElement)
            while (!s->annotations().empty()) {
                EngravingItem *annotation = s->annotations().front();
                IF_ASSERT_FAILED(annotation) { continue; }
                undo_remove_element(annotation);
            }

            for (track_idx_t track = 0; track < ntracks(); ++track) {
                EngravingItem *e = s->element(track);
                if (!e || !e->is_chord()) {
                    continue;
                }
                Chord *c = to_chord(e);
                for (Chord *gc : c->grace_notes()) {
                    collect_boundary_spanners_for_chord(gc);
                }
                collect_boundary_spanners_for_chord(c);
            }
        }
    }

    loia::HashSet<const EngravingObject *> removed;
    for (Spanner *s : spanners_to_remove) {
        // A copy on a linked staff of this score has gone with the first of its links removed.
        if (removed.contains(s)) {
            continue;
        }
        for (const EngravingObject *link : s->link_list()) {
            removed.insert(link);
        }
        undo_remove_element(s);
    }

    // delete staffTypeChanges in removed measures
    if (move_staff_type_changes) {
        for (Measure *m = m1; m && m != m2->next_measure(); m = m->next_measure()) {
            for (size_t i = m->el().size(); i > 0; --i) {
                EngravingItem *el = m->el()[i - 1];
                if (el && el->is_staff_type_change()) {
                    delete_item(el);
                }
            }
        }
    }

    EditSystemLocks::remove_system_locks_on_remove_measures(this, m1, m2);
    EditPageLocks::remove_page_locks_on_remove_measures(this, m1, m2);

    apply_measures(m1, m2, false, move_staff_type_changes);
}

void Score::undo_change_measure_repeat_count(Measure *m, int new_count, staff_idx_t staff_idx) {
    for (Staff *st : staff(staff_idx)->staff_list()) {
        Score *linked_score = st->score();
        staff_idx_t linked_staff_idx = st->idx();
        Measure *linked_measure = linked_score->tick2measure(m->tick());

        int curr_count = linked_measure->measure_repeat_count(linked_staff_idx);
        if (curr_count != new_count) {
            linked_score->apply_measure_repeat_count(linked_measure, new_count, linked_staff_idx);
        }
    }
}

} // namespace mu::engraving
