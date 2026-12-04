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

#include <loia/vec.h>

#include "../dom/accidental.h"
#include "../dom/barline.h"
#include "../dom/box.h"
#include "../dom/bracket.h"
#include "../dom/chord.h"
#include "../dom/clef.h"
#include "../dom/dynamic.h"
#include "../dom/expression.h"
#include "../dom/factory.h"
#include "../dom/fingering.h"
#include "../dom/fret.h"
#include "../dom/guitarbend.h"
#include "../dom/hammeronpulloff.h"
#include "../dom/harmony.h"
#include "../dom/harppedaldiagram.h"
#include "../dom/instrchange.h"
#include "../dom/instrumentname.h"
#include "../dom/key.h"
#include "../dom/keysig.h"
#include "../dom/lyrics.h"
#include "../dom/masterscore.h"
#include "../dom/measure.h"
#include "../dom/measurerepeat.h"
#include "../dom/note.h"
#include "../dom/part.h"
#include "../dom/playcounttext.h"
#include "../dom/rehearsalmark.h"
#include "../dom/rest.h"
#include "../dom/score.h"
#include "../dom/segment.h"
#include "../dom/sig.h"
#include "../dom/staff.h"
#include "../dom/stafftext.h"
#include "../dom/sticking.h"
#include "../dom/systemtext.h"
#include "../dom/tapping.h"
#include "../dom/tempotext.h"
#include "../dom/text.h"
#include "../dom/tie.h"
#include "../dom/timesig.h"
#include "../dom/tuplet.h"
#include "../dom/utils.h"
#include "editchord.h"
#include "editkeysig.h"
#include "editnote.h"
#include "editrehearsalmark.h"
#include "editstaffbrackets.h"
#include "edittimesig.h"
#include "engraving/dom/dummyparent.h"
#include "global/flatmap.h"
#include "log.h"
#include "mutationsession.h"
#include "transpose.h"

namespace mu::engraving {

static ChordRest *chord_or_rest(EngravingItem *el) {
    if (el) {
        if (el->is_note()) {
            return to_note(el)->chord();
        } else if (el->is_rest_family()) {
            return to_rest(el);
        } else if (el->is_chord()) {
            return to_chord(el);
        }
    }

    return nullptr;
}

/// The segment that holds the annotations of `chordRest`. For a multimeasure rest,
/// that is the corresponding segment of the first underlying measure.
static Segment *annotation_segment(const ChordRest *chord_rest) {
    const Measure *measure = chord_rest->measure();
    if (measure && measure->is_mm_rest()) {
        return measure->mm_rest_first()->find_segment_r(SegmentType::CHORD_REST, Fraction(0, 1));
    }

    return chord_rest->segment();
}

TextBase *Score::add_text(TextStyleType type, EngravingItem *destination_element) {
    TextBase *text_box = nullptr;

    switch (type) {
        case TextStyleType::TITLE:
        case TextStyleType::SUBTITLE:
        case TextStyleType::COMPOSER:
        case TextStyleType::LYRICIST:
        case TextStyleType::INSTRUMENT_EXCERPT: {
            MeasureBase *frame = nullptr;

            if (destination_element && destination_element->is_v_box()) {
                frame = to_measure_base(destination_element);
            } else {
                frame = first();
                if (!frame || !frame->is_box()) {
                    frame = insert_box(ElementType::VBOX, frame);
                }
            }

            text_box = Factory::create_text(frame, type);
            undo_add_element(text_box);
            break;
        }
        case TextStyleType::FRAME: {
            if (!destination_element) {
                break;
            }
            text_box = Factory::create_text(destination_element, type);
            undo_add_element(text_box);
            break;
        }
        case TextStyleType::REHEARSAL_MARK: {
            ChordRest *chord_rest = chord_or_rest(destination_element);
            if (!chord_rest) {
                break;
            }
            text_box = Factory::create_rehearsal_mark(annotation_segment(chord_rest));
            text_box->set_track(chord_rest->track());
            RehearsalMark *r = to_rehearsal_mark(text_box);
            text_box->set_xml_text(EditRehearsalMark::create_rehearsal_mark_text(this, r));
            undo_add_element(text_box);
            break;
        }
        case TextStyleType::STAFF: {
            ChordRest *chord_rest = chord_or_rest(destination_element);
            if (!chord_rest) {
                break;
            }
            text_box = Factory::create_staff_text(annotation_segment(chord_rest), TextStyleType::STAFF);
            text_box->set_track(chord_rest->track());
            undo_add_element(text_box);
            break;
        }
        case TextStyleType::SYSTEM: {
            ChordRest *chord_rest = chord_or_rest(destination_element);
            if (!chord_rest) {
                break;
            }
            text_box = Factory::create_system_text(annotation_segment(chord_rest), TextStyleType::SYSTEM);
            text_box->set_track(chord_rest->track());
            undo_add_element(text_box);
            break;
        }
        case TextStyleType::DYNAMICS: {
            ChordRest *chord_rest = chord_or_rest(destination_element);
            if (!chord_rest) {
                break;
            }
            text_box = Factory::create_dynamic(annotation_segment(chord_rest));
            text_box->set_track(chord_rest->track());
            undo_add_element(text_box);
            break;
        }
        case TextStyleType::EXPRESSION: {
            ChordRest *chord_rest = chord_or_rest(destination_element);
            if (!chord_rest) {
                break;
            }
            text_box = Factory::create_expression(annotation_segment(chord_rest));
            text_box->set_track(chord_rest->track());
            undo_add_element(text_box);
            break;
        }
        case TextStyleType::INSTRUMENT_CHANGE: {
            ChordRest *chord_rest = chord_or_rest(destination_element);
            if (!chord_rest) {
                break;
            }
            text_box = Factory::create_instrument_change(annotation_segment(chord_rest));
            text_box->set_track(chord_rest->track());
            undo_add_element(text_box);
            break;
        }
        case TextStyleType::STICKING: {
            ChordRest *chord_rest = chord_or_rest(destination_element);
            if (!chord_rest) {
                break;
            }
            text_box = Factory::create_sticking(annotation_segment(chord_rest));
            text_box->set_track(chord_rest->track());
            undo_add_element(text_box);
            break;
        }
        case TextStyleType::FINGERING:
        case TextStyleType::LH_GUITAR_FINGERING:
        case TextStyleType::RH_GUITAR_FINGERING:
        case TextStyleType::STRING_NUMBER: {
            if (!destination_element || !destination_element->is_note()) {
                break;
            }

            const Staff *staff = destination_element->staff();
            bool is_tablature = staff->is_tab_staff(destination_element->tick());
            bool tab_fingering = staff->staff_type(destination_element->tick())->show_tab_fingering();
            if (is_tablature && !tab_fingering) {
                break;
            }

            text_box = Factory::create_fingering(to_note(destination_element), type);
            text_box->set_track(destination_element->track());
            undo_add_element(text_box);
            break;
        }
        case TextStyleType::HARMONY_A:
        case TextStyleType::HARMONY_ROMAN:
        case TextStyleType::HARMONY_NASHVILLE: {
            track_idx_t track = muse::nidx;
            EngravingItem *new_parent = nullptr;
            if (destination_element && destination_element->is_fret_diagram()) {
                FretDiagram *fret_diagram = to_fret_diagram(destination_element);
                track = fret_diagram->track();
                new_parent = fret_diagram->harmony() ? to_engraving_item(fret_diagram->segment()) : to_engraving_item(fret_diagram);
            } else {
                ChordRest *chord_rest = chord_or_rest(destination_element);
                if (chord_rest) {
                    track = chord_rest->track();
                    new_parent = chord_rest->segment();
                }
            }

            if (track == muse::nidx || !new_parent) {
                break;
            }

            Harmony *harmony = Factory::create_harmony(new_parent);
            harmony->set_track(track);

            static const muse::FlatMap<TextStyleType, HarmonyType> harmony_types = {
                {TextStyleType::HARMONY_A, HarmonyType::STANDARD},
                {TextStyleType::HARMONY_ROMAN, HarmonyType::ROMAN},
                {TextStyleType::HARMONY_NASHVILLE, HarmonyType::NASHVILLE}};
            harmony->set_harmony_type(harmony_types.at(type));

            text_box = harmony;
            undo_add_element(text_box);
            break;
        }
        case TextStyleType::LYRICS_ODD: {
            if (!destination_element ||
                (!destination_element->is_note() && !destination_element->is_lyrics() && !destination_element->is_rest())) {
                break;
            }
            ChordRest *chord_rest = nullptr;
            if (destination_element->is_note()) {
                chord_rest = to_note(destination_element)->chord();
                if (chord_rest->is_grace()) {
                    chord_rest = to_chord_rest(chord_rest->ownership_parent());
                }
            } else if (destination_element->is_lyrics()) {
                chord_rest = to_lyrics(destination_element)->chord_rest();
            } else if (destination_element->is_rest()) {
                chord_rest = to_chord_rest(destination_element);
            } else {
                break;
            }

            int no = static_cast<int>(chord_rest->lyrics().size());
            const auto &spanners = spanner_map().find_overlapping(chord_rest->tick().ticks(), chord_rest->end_tick().ticks());
            for (auto &spanner : spanners) {
                if (!spanner.value->is_partial_lyrics_line() || spanner.start != chord_rest->tick().ticks()) {
                    continue;
                }
                const PartialLyricsLine *line = to_partial_lyrics_line(spanner.value);

                no = std::max(no, line->verse() + 1);
            }

            // Also check how many partial lines there are
            Lyrics *lyrics = Factory::create_lyrics(chord_rest);
            lyrics->set_track(chord_rest->track());
            lyrics->set_property(Pid::VERSE, no);

            text_box = lyrics;
            undo_add_element(text_box);
            break;
        }
        case TextStyleType::TEMPO: {
            ChordRest *chord_rest = chord_or_rest(destination_element);
            if (!chord_rest) {
                break;
            }

            SigEvent event = sigmap()->timesig(chord_rest->tick());
            Fraction f = event.nominal();
            loia::String text("<sym>metNoteQuarterUp</sym> = 80");
            switch (f.denominator()) {
                case 1: text = "<sym>metNoteWhole</sym> = 80"; break;
                case 2: text = "<sym>metNoteHalfUp</sym> = 80"; break;
                case 4: text = "<sym>metNoteQuarterUp</sym> = 80"; break;
                case 8:
                    if (f.numerator() % 3 == 0) {
                        text = "<sym>metNoteQuarterUp</sym><sym>space</sym><sym>metAugmentationDot</sym> = 80";
                    } else {
                        text = "<sym>metNote8thUp</sym> = 80";
                    }
                    break;
                case 16:
                    if (f.numerator() % 3 == 0) {
                        text = "<sym>metNote8thUp</sym><sym>space</sym><sym>metAugmentationDot</sym> = 80";
                    } else {
                        text = "<sym>metNote16thUp</sym> = 80";
                    }
                    break;
                case 32:
                    if (f.numerator() % 3 == 0) {
                        text = "<sym>metNote16thUp</sym><sym>space</sym><sym>metAugmentationDot</sym> = 80";
                    } else {
                        text = "<sym>metNote32ndUp</sym> = 80";
                    }
                    break;
                case 64:
                    if (f.numerator() % 3 == 0) {
                        text = "<sym>metNote32ndUp</sym><sym>space</sym><sym>metAugmentationDot</sym> = 80";
                    } else {
                        text = "<sym>metNote64thUp</sym> = 80";
                    }
                    break;
                case 128:
                    if (f.numerator() % 3 == 0) {
                        text = "<sym>metNote64ndUp</sym><sym>space</sym><sym>metAugmentationDot</sym> = 80";
                    } else {
                        text = "<sym>metNote128thUp</sym> = 80";
                    }
                    break;
                default: break;
            }

            TempoText *tempo_text = Factory::create_tempo_text(chord_rest->segment());
            tempo_text->set_track(0);
            tempo_text->set_xml_text(text);
            tempo_text->set_follow_text(true);
            tempo_text->update_tempo();

            text_box = tempo_text;
            undo_add_element(text_box);
            break;
        }
        case TextStyleType::HARP_PEDAL_DIAGRAM:
        case TextStyleType::HARP_PEDAL_TEXT_DIAGRAM: {
            ChordRest *chord_rest = chord_or_rest(destination_element);
            if (!chord_rest) {
                break;
            }
            text_box = Factory::create_harp_pedal_diagram(annotation_segment(chord_rest));
            text_box->set_track(chord_rest->track());
            undo_add_element(text_box);
            break;
        }
        default: break;
    }

    return text_box;
}

void Score::delete_item(EngravingItem *el) {
    if (!el) {
        return;
    }

    if (el->generated()) {
        switch (el->type()) {
            // These types can be removed, even if generated
            case ElementType::BAR_LINE:
            case ElementType::BRACKET:
            case ElementType::CLEF:
            case ElementType::INSTRUMENT_NAME:
            case ElementType::KEYSIG:
            case ElementType::MEASURE_NUMBER:
            case ElementType::HAMMER_ON_PULL_OFF_TEXT:
            case ElementType::PLAY_COUNT_TEXT:
            case ElementType::LYRICSLINE_SEGMENT: break;
            // All other types cannot be removed if generated
            default: return;
        }
    }
    //      LOGD("%s", el->typeName());

    switch (el->type()) {
        case ElementType::INSTRUMENT_NAME: {
            Part *part = el->part();
            InstrumentName *in = to_instrument_name(el);
            if (in->instrument_name_type() == InstrumentNameType::LONG) {
                mutate_part_label(Fraction(0, 1), part, loia::String(), true);
            } else if (in->instrument_name_type() == InstrumentNameType::SHORT) {
                mutate_part_label(Fraction(0, 1), part, loia::String(), false);
            }
        } break;

        case ElementType::TIMESIG: {
            // timesig might already be removed
            TimeSig *ts = to_time_sig(el);
            Segment *s = ts->segment();
            Measure *m = s->measure();
            Segment *ns = m->find_segment(s->segment_type(), s->tick());
            if (!ns || (ns->element(ts->track()) != ts)) {
                LOGD("deleteItem: not found");
                break;
            }
            EditTimeSig::remove_time_sig(this, ts);
        } break;

        case ElementType::KEYSIG: {
            KeySig *k = to_key_sig(el);
            Segment *next_cr_seg = k->segment()->next1(SegmentType::CHORD_REST);
            const TrackRange track_range = el->part()->track_range();
            bool ic = next_cr_seg &&
                      next_cr_seg->find_annotation(ElementType::INSTRUMENT_CHANGE, track_range.start_track, track_range.end_track - 1);
            undo_remove_element(k);
            if (ic) {
                KeySigEvent ke = k->key_sig_event();
                ke.set_for_instrument_change(true);
                Key c_key = k->staff()->key_sig_event(k->tick()).concert_key();
                Key t_key = c_key;
                if (!style().style_b(Sid::CONCERT_PITCH)) {
                    Interval v = k->part()->instrument(k->tick())->transpose();
                    v.flip();
                    t_key = Transpose::transpose_key(c_key, v, k->part()->prefer_sharp_flat());
                }
                ke.set_concert_key(c_key);
                ke.set_key(t_key);
                EditKeySig::undo_change_key_sig(this, k->staff(), k->tick(), ke);
            }
            for (size_t i = 0; i < k->part()->nstaves(); i++) {
                for (Staff *staff : k->part()->staff(i)->staff_list()) {
                    KeySigEvent e = staff->key_sig_event(k->tick());
                    staff->score()->update_instrument_change_transpositions(e, staff, k->tick());
                }
            }
        } break;

        case ElementType::NOTE: {
            Chord *chord = to_chord(el->ownership_parent());
            if (chord->notes().size() > 1) {
                undo_remove_element(el);
                break;
            }
            // else fall through
            el = chord;
        }
            // fall through

        case ElementType::CHORD: {
            Chord *chord = to_chord(el);
            remove_chord_rest(chord, false);

            // replace with rest
            if (chord->note_type() == NoteType::NORMAL) {
                Segment *segment = chord->segment();
                Rest *rest = Factory::create_rest(segment, chord->duration_type());
                rest->set_ticks(chord->ticks());
                rest->set_track(el->track());

                undo_add_cr(rest, segment->measure(), segment->tick());

                Tuplet *tuplet = chord->tuplet();
                if (tuplet) {
                    const auto tl = tuplet->link_list();
                    for (EngravingObject *e : rest->link_list()) {
                        DurationElement *de = to_duration_element(e);
                        for (EngravingObject *ee : tl) {
                            Tuplet *t = to_tuplet(ee);
                            if (t->score() == de->score() && t->track() == de->track()) {
                                de->set_tuplet(t);
                                t->add(de);
                                break;
                            }
                        }
                    }
                }
            } else {
                // remove segment if empty
                Segment *seg = chord->segment();
                if (seg->empty()) {
                    undo_remove_element(seg);
                }
            }
        } break;

        case ElementType::MEASURE_REPEAT: {
            MeasureRepeat *mr = to_measure_repeat(el);
            remove_chord_rest(mr, false);
            Segment *segment = mr->segment();
            Rest *rest = Factory::create_rest(segment);
            rest->set_duration_type(DurationType::V_MEASURE);
            rest->set_ticks(mr->measure()->stretched_len(mr->staff()));
            rest->set_track(mr->track());
            undo_add_cr(rest, segment->measure(), segment->tick());

            // tell measures they're not part of measure repeat group anymore
            Measure *m = mr->first_measure_of_group();
            for (int i = 1; i <= mr->num_measures(); ++i) {
                undo_change_measure_repeat_count(m, 0, mr->staff_idx());
                // don't remove grouping if within measure repeat group on another staff
                bool other_staves_still_need_group = false;
                for (size_t staff_idx = 0; staff_idx < nstaves(); ++staff_idx) {
                    if (m->is_measure_repeat_group_with_next_m(staff_idx) && staff_idx != mr->staff_idx()) {
                        other_staves_still_need_group = true;
                        break;
                    }
                }
                if (!other_staves_still_need_group) {
                    m->undo_set_no_break(false);
                }
                m = m->next_measure();
            }
        }
        // fall through
        case ElementType::MMREST:
        case ElementType::REST:
            //
            // only allow for voices != 0
            //    e.g. voice 0 rests cannot be removed
            //
            {
                Rest *rest = to_rest(el);
                if (rest->tuplet() && rest->tuplet()->elements().empty()) {
                    undo_remove_element(rest->tuplet());
                }
                if ((el->voice() != 0) && !rest->tuplet()) {
                    rest->undo_change_property(Pid::GAP, true);
                    rest->undo_change_property(Pid::BEAM_MODE, BeamMode::AUTO);
                    for (EngravingObject *r : el->link_list()) {
                        Rest *rr = to_rest(r);
                        if (rr->track() % ::mu::engraving::voices) {
                            rr->undo_change_property(Pid::GAP, true);
                        }
                    }

                    // delete them really when only gap rests are in the actual measure.
                    Measure *m = to_rest(el)->measure();
                    track_idx_t track = el->track();
                    if (m->is_only_gap_rests(track) && !el->staff()->track_has_links_in_voice_zero(track)) {
                        static const SegmentType st{SegmentType::CHORD_REST};
                        for (const Segment *s = m->first(st); s; s = s->next(st)) {
                            EngravingItem *del = s->element(track);
                            if (s->segment_type() != st || !del) {
                                continue;
                            }
                            if (to_rest(del)->is_gap()) {
                                undo_remove_element(del);
                            }
                        }
                        check_spanner(m->tick(), m->end_tick());
                    } else {
                        // check if the other rest could be combined
                        Segment *s = to_rest(el)->segment();

                        loia::Vec<Rest *> rests;
                        // find previous segment with cr in this track
                        EngravingItem *pe = 0;
                        for (Segment *ps = s->prev(SegmentType::CHORD_REST); ps; ps = ps->prev(SegmentType::CHORD_REST)) {
                            EngravingItem *elm = ps->element(track);
                            if (elm && elm->is_rest() && to_rest(elm)->is_gap()) {
                                pe = el;
                                rests.push_back(to_rest(elm));
                            } else if (elm) {
                                break;
                            }
                        }
                        // find next segment with cr in this track
                        Segment *ns;
                        EngravingItem *ne = 0;
                        for (ns = s->next(SegmentType::CHORD_REST); ns; ns = ns->next(SegmentType::CHORD_REST)) {
                            EngravingItem *elm = ns->element(track);
                            if (elm && elm->is_rest() && to_rest(elm)->is_gap()) {
                                ne = elm;
                                rests.push_back(to_rest(elm));
                            } else if (elm) {
                                break;
                            }
                        }

                        Fraction stick = pe ? pe->tick() : s->tick();
                        Fraction ticks = {0, 1};

                        if (ne) {
                            ticks = ne->tick() - stick + to_rest(ne)->actual_ticks();
                        } else if (ns) {
                            ticks = ns->tick() - stick;
                        } else {
                            ticks = m->end_tick() - stick;
                        }

                        if (ticks != m->ticks() && ticks != s->ticks()) {
                            undo_remove_element(rest);
                            for (Rest *r : rests) {
                                undo_remove_element(r);
                            }

                            Fraction f = ticks * el->staff()->time_stretch(el->tick());

                            loia::Vec<TDuration> d_list = to_duration_list(f, true);
                            if (d_list.empty()) {
                                break;
                            }

                            Fraction cur_tick = stick;
                            for (const TDuration &d : d_list) {
                                Rest *rr = Factory::create_rest(this->dummy());
                                rr->set_ticks(d.fraction());
                                rr->set_duration_type(d);
                                rr->set_track(track);
                                rr->set_gap(true);
                                undo_add_cr(rr, m, cur_tick);
                                cur_tick += rr->actual_ticks();
                            }
                        }
                    }
                }
            }
            break;

        case ElementType::ACCIDENTAL:
            if (el->ownership_parent()->is_note()) {
                EditNote::change_accidental(this, to_note(el->ownership_parent()), AccidentalType::NONE);
            } else {
                undo_remove_element(el);
            }
            break;

        case ElementType::BAR_LINE: {
            BarLine *bl = to_bar_line(el);
            Segment *s = bl->segment();
            Measure *m = s->measure();
            if (s->is_begin_bar_line_type() || s->is_bar_line_type()) {
                undo_remove_element(el);
            } else {
                if (bl->bar_line_type() == BarLineType::START_REPEAT) {
                    Measure *m2 = m->is_mm_rest() ? m->mm_rest_first() : m;
                    for (Score *lscore : score()->score_list()) {
                        Measure *lmeasure = lscore->tick2measure(m2->tick());
                        if (lmeasure) {
                            lmeasure->undo_change_property(Pid::REPEAT_START, false);
                            lmeasure->undo_change_property(Pid::REPEAT_COUNT, 2);
                        }
                    }
                    if (!bl->generated()) {
                        undo_remove_element(el);
                    }
                } else if (bl->bar_line_type() == BarLineType::END_REPEAT) {
                    Measure *m2 = m->is_mm_rest() ? m->mm_rest_last() : m;
                    for (Score *lscore : score()->score_list()) {
                        Measure *lmeasure = lscore->tick2measure(m2->tick());
                        if (lmeasure) {
                            lmeasure->undo_change_property(Pid::REPEAT_END, false);
                            lmeasure->undo_change_property(Pid::REPEAT_COUNT, 2);
                        }
                    }
                    if (!bl->generated()) {
                        undo_remove_element(el);
                    }
                } else {
                    bl->undo_change_property(Pid::BARLINE_TYPE, PropertyValue::from_value(BarLineType::NORMAL));
                }
            }
        } break;

        case ElementType::TUPLET: cmd_delete_tuplet(to_tuplet(el), true); break;

        case ElementType::MEASURE: {
            Measure *m = to_measure(el);
            undo_remove_measures(m, m);
            undo_insert_time(m->tick(), -(m->end_tick() - m->tick()));
        } break;

        case ElementType::BRACKET: EditStaffBrackets::undo_remove_bracket(this, to_bracket(el)); break;
        case ElementType::CLEF: {
            Clef *clef = to_clef(el);
            Measure *m = clef->measure();
            if (clef->generated()) {
                // find the real clef if this is a cautionary one
                if (m && m->prev_measure()) {
                    Fraction tick = m->tick();
                    m = m->prev_measure();
                    Segment *s = m->find_segment(SegmentType::CLEF, tick);
                    if (s && s->element(clef->track())) {
                        clef = to_clef(s->element(clef->track()));
                    }
                }
            }
            undo_remove_element(clef);
        } break;

        case ElementType::MEASURE_NUMBER: {
            Measure *mea = to_measure(el->ownership_parent());
            switch (mea->measure_number_mode()) {
                // If the user tries to remove an automatically generated measure number,
                // we should force the measure not to show any measure number
                case MeasureNumberMode::AUTO:
                    mea->undo_change_property(Pid::MEASURE_NUMBER_MODE, static_cast<int>(MeasureNumberMode::HIDE));
                    break;

                // If the user tries to remove a measure number that he added manually,
                // then we should set the MeasureNumberMode to AUTO only if will not show if set to auto.
                // If after setting the MeasureNumberMode to AUTO, the measure number still shows,
                // We need to force the measure to hide its measure number.
                case MeasureNumberMode::SHOW:
                    if (mea->show_measure_number_in_auto_mode()) {
                        mea->undo_change_property(Pid::MEASURE_NUMBER_MODE, static_cast<int>(MeasureNumberMode::HIDE));
                    } else {
                        mea->undo_change_property(Pid::MEASURE_NUMBER_MODE, static_cast<int>(MeasureNumberMode::AUTO));
                    }
                    break;
                case MeasureNumberMode::HIDE: break;
            }
        } break;
        case ElementType::LYRICSLINE_SEGMENT: {
            el = to_lyrics_line_segment(el)->lyrics_line();
            Lyrics *lyrics = to_lyrics_line(el)->lyrics();
            undo_remove_element(el);
            lyrics->undo_reset_property(Pid::LYRIC_TICKS);
            lyrics->undo_reset_property(Pid::SYLLABIC);

            break;
        }
        case ElementType::OTTAVA_SEGMENT:
        case ElementType::HAIRPIN_SEGMENT:
        case ElementType::TRILL_SEGMENT:
        case ElementType::VIBRATO_SEGMENT:
        case ElementType::TEXTLINE_SEGMENT:
        case ElementType::VOLTA_SEGMENT:
        case ElementType::SLUR_SEGMENT:
        case ElementType::TIE_SEGMENT:
        case ElementType::LAISSEZ_VIB_SEGMENT:
        case ElementType::PARTIAL_TIE_SEGMENT:
        case ElementType::PARTIAL_LYRICSLINE_SEGMENT:
        case ElementType::PEDAL_SEGMENT:
        case ElementType::GLISSANDO_SEGMENT:
        case ElementType::NOTELINE_SEGMENT:
        case ElementType::LET_RING_SEGMENT:
        case ElementType::GRADUAL_TEMPO_CHANGE_SEGMENT:
        case ElementType::PALM_MUTE_SEGMENT:
        case ElementType::WHAMMY_BAR_SEGMENT:
        case ElementType::RASGUEADO_SEGMENT:
        case ElementType::HARMONIC_MARK_SEGMENT:
        case ElementType::PICK_SCRAPE_SEGMENT:
        case ElementType::GUITAR_BEND_SEGMENT:
        case ElementType::HAMMER_ON_PULL_OFF_SEGMENT: {
            el = to_spanner_segment(el)->spanner();
            if (el->is_tie()) {
                Tie *tie = to_tie(el);
                if (tie->tie_jump_points()) {
                    tie->undo_remove_ties_from_jump_points();
                }
                if (tie->jump_point()) {
                    tie->update_start_tie_on_removal();
                }
            }
            undo_remove_element(el);

            if (el->is_guitar_bend()) {
                GuitarBend *bend = to_guitar_bend(el);
                if (bend->bend_type() == GuitarBendType::PRE_BEND || bend->bend_type() == GuitarBendType::PRE_DIVE) {
                    delete_item(bend->start_note());
                }
            }
        } break;

        case ElementType::TAPPING_HALF_SLUR_SEGMENT: {
            TappingHalfSlur *half_slur = to_tapping_half_slur(to_tapping_half_slur_segment(el)->spanner());
            Tapping *tapping = to_tapping(half_slur->parent());
            undo_remove_element(tapping);
            break;
        }

        case ElementType::HAMMER_ON_PULL_OFF_TEXT: undo_remove_hopo_text(to_hammer_on_pull_off_text(el)); break;

        case ElementType::STEM_SLASH: // cannot delete this elements
        case ElementType::HOOK:
        case ElementType::GUITAR_BEND_TEXT:
        case ElementType::GUITAR_BEND_HOLD_SEGMENT: LOGD("cannot remove %s", el->type_name()); break;

        case ElementType::TEXT:
            if ((el->ownership_parent() && el->ownership_parent()->is_t_box()) || el->is_t_box()) {
                el->undo_change_property(Pid::TEXT, loia::String());
            } else {
                undo_remove_element(el);
            }
            break;
        case ElementType::PLAY_COUNT_TEXT: {
            PlayCountText *pct = to_play_count_text(el);
            pct->barline()->undo_change_property(Pid::PLAY_COUNT_TEXT_SETTING, AutoCustomHide::HIDE);
        } break;
        case ElementType::INSTRUMENT_CHANGE: {
            InstrumentChange *ic = static_cast<InstrumentChange *>(el);
            Fraction tick_start = ic->segment()->tick();
            Part *part = ic->part();
            Interval old_v = part->staff(0)->transpose(tick_start);
            undo_remove_element(el);
            if (tick_start != Fraction(0, 1)) {
                for (KeySig *key_sig : ic->key_sigs()) {
                    delete_item(key_sig);
                }
            }
            for (Clef *clef : ic->clefs()) {
                delete_item(clef);
            }
            if (part->staff(0)->transpose(tick_start) != old_v) {
                auto i = part->instruments().upper_bound(tick_start.ticks());
                Fraction tick_end;
                if (i == part->instruments().end()) {
                    tick_end = Fraction(-1, 1);
                } else {
                    tick_end = Fraction::from_ticks(i->first);
                }
                Transpose::transposition_changed(this, part, old_v, tick_start, tick_end);
            }
        } break;
        case ElementType::PARENTHESIS: {
            Parenthesis *paren = to_parenthesis(el);
            if (el->parent() && el->parent()->is_chord()) {
                Chord *chord = to_chord(el->parent());
                const auto *paren_info = chord->layout_parenthesis_group(paren);
                IF_ASSERT_FAILED(paren_info) {
                    LOGD() << "deleteItem: This parenthesis does not belong to this chord";
                    return;
                }
                for (Note *note : paren_info->info.notes()) {
                    note->undo_change_property(Pid::HIDE_GENERATED_PARENTHESES, true);
                    note->undo_change_property(Pid::HAS_PARENTHESES, ParenthesesMode::NONE);
                }
                EditChord::remove_chord_parentheses(chord, paren_info->info.notes());
            } else {
                undo_remove_element(el);
            }
        } break;
        default: undo_remove_element(el); break;
    }
}

FBox *Score::find_fret_box() const {
    for (MeasureBase *measure = first(); measure; measure = measure->next()) {
        if (measure->is_f_box()) {
            return to_f_box(measure);
        }
    }

    return nullptr;
}

void Score::rebuild_fret_box() {
    FBox *fret_box = find_fret_box();
    if (!fret_box) {
        return;
    }

    fret_box->set_needs_rebuild(true);
    fret_box->trigger_layout();
}

} // namespace mu::engraving
