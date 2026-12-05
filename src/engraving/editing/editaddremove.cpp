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

#include <loia/flat_set.h>
#include <loia/vec.h>

#include "../dom/articulation.h"
#include "../dom/barline.h"
#include "../dom/box.h"
#include "../dom/breath.h"
#include "../dom/chord.h"
#include "../dom/chordline.h"
#include "../dom/clef.h"
#include "../dom/excerpt.h"
#include "../dom/factory.h"
#include "../dom/fret.h"
#include "../dom/guitarbend.h"
#include "../dom/hammeronpulloff.h"
#include "../dom/harmony.h"
#include "../dom/instrchange.h"
#include "../dom/key.h"
#include "../dom/keylist.h"
#include "../dom/keysig.h"
#include "../dom/layoutbreak.h"
#include "../dom/linkedobjects.h"
#include "../dom/lyrics.h"
#include "../dom/masterscore.h"
#include "../dom/measure.h"
#include "../dom/measurerepeat.h"
#include "../dom/note.h"
#include "../dom/part.h"
#include "../dom/rest.h"
#include "../dom/score.h"
#include "../dom/segment.h"
#include "../dom/staff.h"
#include "../dom/stringtunings.h"
#include "../dom/text.h"
#include "../dom/textlinebase.h"
#include "../dom/tie.h"
#include "../dom/tremolotwochord.h"
#include "../dom/tuplet.h"
#include "../dom/utils.h"
#include "addremoveelement.h"
#include "editkeysig.h"
#include "engraving/dom/dummyparent.h"
#include "log.h"
#include "mutationsession.h"
#include "transpose.h"

namespace mu::engraving {

void Score::change_style_val(Sid idx, const PropertyValue &v) {
    const StyleValue value{idx, v};
    mutate_style_values(*this, {&value, 1});
}

void Score::change_parent(EngravingItem *element, EngravingItem *parent, staff_idx_t staff_idx, bool change_links_parents) {
    if (!element || !parent) {
        return;
    }

    if (element->ownership_parent() == parent && staff_idx == element->staff_idx()) {
        return;
    }

    Staff *dest_staff = staff(staff_idx);
    bool recreate_item_needed = false;

    const auto links = element->link_list();
    for (EngravingObject *obj : links) {
        EngravingItem *item = to_engraving_item(obj);
        Score *linked_score = item->score();
        Staff *linked_origin = item->staff();
        Staff *linked_dest = linked_score != this && dest_staff != element->staff() ?
                                 dest_staff->find_linked_in_score(linked_score) :
                                 linked_origin; // don't allow staff-change of linked elements within the same score
        if (!linked_dest && element->system_flag()) {
            linked_dest = linked_score->staff(0);
        }

        if (!linked_score || (!change_links_parents && item != element)) {
            continue;
        }
        if (item == element) {
            // Master score
            mutate_reparent_element(element, parent, staff_idx);
        } else if (linked_origin && linked_dest) {
            // Part - origin and destination staves are in this part
            EngravingItem *linked_parent;
            if (parent->is_segment()) {
                // Get parent segment in linked score
                Segment *old_seg = to_segment(parent);
                Measure *old_meas = old_seg->measure();
                Measure *new_meas = linked_score->tick2measure(old_meas->tick());
                linked_parent = new_meas->tick2segment(old_seg->tick(), old_seg->segment_type());
                if (!linked_parent && old_seg->is_type(SegmentType::DURATION)) {
                    // A ChordRest segment that exists in the score may not exist in the part.
                    // In that case we create a TimeTick segment as new parent for the linked item.
                    linked_parent = new_meas->get_segment(SegmentType::TIME_TICK, old_seg->tick());
                }
            } else {
                linked_parent = parent->find_linked_in_staff(linked_dest);
            }
            IF_ASSERT_FAILED(linked_parent) { continue; }
            mutate_reparent_element(item, linked_parent, linked_score->staff_idx(linked_dest));
        } else if (linked_origin && !linked_dest) {
            // Part - move is to a different staff
            // Remove original item
            linked_score->remove_element_linked(item, false);
            recreate_item_needed = true;
        }
    }

    if (recreate_item_needed) {
        // Need to create item in some parts
        const auto dest_staff_links = dest_staff->link_list();
        for (EngravingObject *obj : dest_staff_links) {
            Staff *linked_dest = to_staff(obj);
            Score *linked_score = linked_dest->score();
            if (linked_dest != dest_staff && !element->find_linked_in_score(linked_score)) {
                // Item should be in this score and isn't already
                EngravingItem *new_item = element->linked_clone();
                EngravingItem *linked_parent;

                if (parent->is_segment()) {
                    // Get parent segment in linked score
                    Segment *old_seg = to_segment(parent);
                    Measure *m = linked_score->tick2measure(old_seg->tick());
                    linked_parent = m->tick2segment(old_seg->tick(), old_seg->segment_type());
                } else {
                    linked_parent = parent->find_linked_in_score(linked_score);
                }

                new_item->set_ownership_parent(linked_parent);
                new_item->set_track(linked_score->staff_idx(linked_dest) * ::mu::engraving::voices);
                new_item->set_offset(PointF());
                linked_parent->add_element_linked(new_item, false);
            }
        }
    }
}

void Score::change_element(EngravingItem *old_element, EngravingItem *new_element) {
    if (!old_element) {
        add_element_linked(new_element);
    } else {
        const auto links = old_element->link_list();
        for (EngravingObject *obj : links) {
            EngravingItem *item = to_engraving_item(obj);
            if (item == old_element) {
                mutate_replace_element(old_element, new_element);
            } else {
                if (item->score()) {
                    EngravingItem *new_clone = new_element->clone();
                    mutate_replace_element(item, new_clone);
                }
            }
        }
    }
}

void Score::update_instrument_change_transpositions(KeySigEvent &key, Staff *staff, const Fraction &tick) {
    DO_ASSERT(staff->score() == this);
    if (!key.for_instrument_change()) {
        KeyList *kl = staff->key_list();
        int next_tick = kl->next_key_tick(tick.ticks());

        while (next_tick != -1) {
            KeySigEvent e = kl->key(next_tick);
            if (e.for_instrument_change()) {
                if (key.is_atonal() && !e.is_atonal()) {
                    e.set_mode(KeyMode::NONE);
                    e.set_concert_key(Key::C);
                } else {
                    e.set_mode(key.mode());
                    Interval transpose_interval = staff->part()->instrument(Fraction::from_ticks(next_tick))->transpose();
                    transpose_interval.flip();
                    Key ckey = key.concert_key();
                    Key nkey = Transpose::transpose_key(ckey, transpose_interval, staff->part()->prefer_sharp_flat());
                    e.set_concert_key(ckey);
                    e.set_key(nkey);
                }
                Measure *m = tick2measure(Fraction::from_ticks(next_tick));
                Segment *s = m ? m->tick2segment(Fraction::from_ticks(next_tick), SegmentType::KEY_SIG) : nullptr;
                track_idx_t track = staff->idx() * ::mu::engraving::voices;
                KeySig *key_sig = nullptr;
                EngravingItem *key_sig_elem = s ? s->element(track) : nullptr;
                if (key_sig_elem && key_sig_elem->is_key_sig()) {
                    key_sig = to_key_sig(key_sig_elem);
                }
                if (key_sig) {
                    apply_change_key_sig(key_sig, e, key_sig->show_courtesy());
                }
                next_tick = kl->next_key_tick(next_tick);
            } else {
                next_tick = -1;
            }
        }
    }
}

static Chord *find_linked_chord(Chord *c, Staff *nstaff) {
    Excerpt *se = c->score()->excerpt();
    Excerpt *de = nstaff->score()->excerpt();
    track_idx_t strack = c->track();

    if (se) {
        strack = muse::key(se->tracks_mapping(), strack);
    }
    track_idx_t dtrack = nstaff->idx() * ::mu::engraving::voices + strack % ::mu::engraving::voices;

    if (de) {
        loia::Vec<track_idx_t> l = muse::values(de->tracks_mapping(), strack);
        if (l.empty()) {
            // simply return the first linked chord whose staff is equal to nstaff
            for (EngravingObject *ee : c->link_list()) {
                Chord *ch = to_chord(ee);
                if (ch->staff() == nstaff) {
                    return ch;
                }
            }
            return nullptr;
        }
        for (track_idx_t i : l) {
            if (nstaff->idx() * ::mu::engraving::voices <= i && (nstaff->idx() + 1) * ::mu::engraving::voices > i) {
                dtrack = i;
                break;
            }
        }
    }

    Segment *s = c->segment();
    Measure *nm = nstaff->score()->tick2measure(s->tick());
    Segment *ns = nm->find_segment(s->segment_type(), s->tick());
    EngravingItem *ne = ns ? ns->element(dtrack) : nullptr;
    if (!ne || !ne->is_chord()) {
        return nullptr;
    }
    Chord *nc = to_chord(ne);
    if (c->is_grace()) {
        Chord *pc = to_chord(c->ownership_parent());
        size_t index = 0;
        for (Chord *gc : pc->grace_notes()) {
            if (c == gc) {
                break;
            }
            index++;
        }
        if (index < nc->grace_notes().size()) {
            nc = nc->grace_notes()[index];
        }
    }
    return nc;
}

void Score::remove_part_tracked(Part *part, size_t part_idx) { mutate_part_membership(part, part_idx, false); }

void Score::insert_part_tracked(Part *part, size_t target_part_index) { mutate_part_membership(part, target_part_index, true); }

//    idx - index of staff in part

void Score::remove_staff_tracked(Staff *staff) {
    const staff_idx_t staff_index = staff->idx();
    assert(staff_index != muse::nidx);

    loia::Vec<Spanner *> spanners_to_remove;

    for (auto it = spanner_.cbegin(); it != spanner_.cend(); ++it) {
        Spanner *spanner = it->second;

        if (allow_remove_when_removing_staves(spanner, staff_index)) {
            spanners_to_remove.push_back(spanner);
        }
    }

    for (Spanner *spanner : unmanaged_spanner_) {
        if (allow_remove_when_removing_staves(spanner, staff_index)) {
            spanners_to_remove.push_back(spanner);
        }
    }

    for (Spanner *spanner : spanners_to_remove) {
        spanner->unlink_tracked();
        remove_element_tracked(spanner);
    }

    //
    //    adjust measures
    //
    for (Measure *m = staff->score()->first_measure(); m; m = m->next_measure()) {
        m->cmd_remove_staves(staff_index, staff_index + 1);
        if (m->has_mm_rest()) {
            m->mm_rest()->cmd_remove_staves(staff_index, staff_index + 1);
        }
    }

    staff->unlink_tracked();

    mutate_staff_membership(staff, muse::nidx, false);
}

//    idx - index of staff in part

void Score::insert_staff_tracked(Staff *staff, staff_idx_t ridx, bool create_rests) {
    mutate_staff_membership(staff, ridx, true);
    staff_idx_t idx = staff_idx(staff->part()) + ridx;
    for (Measure *m = first_measure(); m; m = m->next_measure()) {
        m->cmd_add_staves(idx, idx + 1, create_rests);
        if (m->has_mm_rest()) {
            m->mm_rest()->cmd_add_staves(idx, idx + 1, false);
        }
    }
    // when newly adding an instrument,
    // this was already set when we created the staff
    // we don't have any better info at this point
    // and it doesn't work to adjust bracket & barlines until all staves are added
    // TODO: adjust brackets only when appropriate
    //adjustBracketsIns(idx, idx+1);
}

static void propagate_section_break(LayoutBreak *lb, MeasureBase *target_mb) {
    if (!target_mb || target_mb->section_break()) return;
    auto *score = target_mb->score();
    loia::Vec<EngravingItem *> conflicts;
    for (auto *item : target_mb->el()) {
        if (item->is_layout_break() && !breaks_coexist(to_layout_break(item)->layout_break_type(), LayoutBreakType::SECTION)) {
            conflicts.push_back(item);
        }
    }
    for (auto *item : conflicts) score->remove_element_linked(item, false);
    auto *e = lb->linked_clone();
    e->set_score(score);
    e->set_ownership_parent(target_mb);
    score->add_element_tracked(e);
}

void Score::add_element_linked(EngravingItem *element, bool add_to_linked_staves, bool ctrl_modifier, EngravingItem *element_to_relink) {
    Staff *ostaff = element->staff();
    track_idx_t strack = element->track();

    ElementType et = element->type();

    //
    // some elements are replicated for all parts regardless of
    // linking:
    //

    bool is_system_line = is_system_text_line(element);

    if ((et == ElementType::REHEARSAL_MARK) || (et == ElementType::SYSTEM_TEXT) || (et == ElementType::TRIPLET_FEEL) ||
        (et == ElementType::JUMP) || (et == ElementType::MARKER) || (et == ElementType::TEMPO_TEXT) ||
        (et == ElementType::PLAY_COUNT_TEXT) || is_system_line) {
        loia::Vec<Staff *> staff_list;

        if (!add_to_linked_staves) {
            staff_list.push_back(element->staff());
        } else if (ctrl_modifier && is_system_line) {
            staff_list = ostaff->staff_list();
            element->set_system_flag(false);
        } else {
            for (Score *s : score_list()) {
                staff_list.push_back(s->staff(0)); // system objects always appear on the top staff
                for (Staff *staff : s->system_object_staves()) {
                    IF_ASSERT_FAILED(staff->idx() != muse::nidx) { continue; }

                    staff_list.push_back(staff);
                }
            }
        }

        if (element_to_relink) {
            muse::remove(staff_list, ostaff);
        }

        const Score *origin = element->score();
        const auto voice = element->voice();
        const auto track_delta = is_system_line ? to_spanner(element)->effective_track2() - strack : 0;
        bool original_added = false;
        for (Staff *staff : staff_list) {
            if (!staff) {
                continue;
            }

            Score *score = staff->score();
            staff_idx_t staff_idx = staff->idx();
            size_t ntrack = staff_idx * ::mu::engraving::voices;
            EngravingItem *ne;

            // The original must attach to the originating score, even when another score was visited first.
            if (!element_to_relink && !original_added && score == origin && (!is_system_line || !ctrl_modifier || staff == ostaff)) {
                ne = element;
                original_added = true;
            } else {
                // add linked clones to the other staves
                ne = element->linked_clone();
                ne->set_score(score);
            }

            if (is_system_line) {
                Spanner *nsp = to_spanner(ne);
                nsp->set_track(ntrack + voice);
                nsp->set_track2(nsp->track() + track_delta);
                nsp->compute_start_element();
                nsp->compute_end_element();
                add_element_tracked(nsp);
            } else if (et == ElementType::MARKER || et == ElementType::JUMP) {
                Measure *om = to_measure(element->ownership_parent());
                Measure *m = score->tick2measure(om->tick());
                ne->set_track(ntrack);
                ne->set_ownership_parent(m);
                add_element_tracked(ne);
            } else if (et == ElementType::MEASURE_NUMBER) {
                to_measure(element->ownership_parent())
                    ->change_property(Pid::MEASURE_NUMBER_MODE, static_cast<int>(MeasureNumberMode::SHOW));
            } else if (et == ElementType::PLAY_COUNT_TEXT) {
                Segment *segment = to_segment(element->ownership_parent());
                Fraction tick = segment->tick();
                Measure *m = score->tick2measure(tick - Fraction::eps());
                Segment *seg = m->ensure_segment(SegmentType::END_BAR_LINE, tick);
                ne->set_track(ntrack);
                ne->set_ownership_parent(seg);
                add_element_tracked(ne);
            } else {
                Segment *segment = to_segment(element->ownership_parent());
                Fraction tick = segment->tick();
                Measure *m = score->tick2measure(tick);
                Segment *seg = m->ensure_segment(SegmentType::CHORD_REST, tick);
                ne->set_track(ntrack);
                ne->set_ownership_parent(seg);
                add_element_tracked(ne);
            }
        }

        return;
    }

    if (et == ElementType::FINGERING || (et == ElementType::IMAGE && !element->ownership_parent()->is_segment()) ||
        (et == ElementType::SYMBOL && !element->ownership_parent()->is_segment()) || et == ElementType::NOTE || et == ElementType::TEXT ||
        et == ElementType::GLISSANDO || et == ElementType::GUITAR_BEND || et == ElementType::NOTELINE || et == ElementType::BEND ||
        (et == ElementType::CHORD && to_chord(element)->is_grace()) || et == ElementType::LAISSEZ_VIB || et == ElementType::PARTIAL_TIE ||
        et == ElementType::PARENTHESIS) {
        const EngravingObject *parent = element->ownership_parent();
        const LinkedObjects *links = parent ? parent->links() : nullptr;

        // don't link part name
        if (et == ElementType::TEXT) {
            Text *t = to_text(element);
            if (t->text_style_type() == TextStyleType::INSTRUMENT_EXCERPT) {
                links = 0;
            }
        }
        if (links == 0 || !add_to_linked_staves) {
            add_element_tracked(element);
            return;
        }
        for (EngravingObject *ee : *links) {
            EngravingItem *e = static_cast<EngravingItem *>(ee);
            EngravingItem *ne;
            if (e == parent) {
                ne = element;
            } else {
                if (element->is_glissando() || element->is_guitar_bend() ||
                    element->is_note_line()) { // and other spanners with Anchor::NOTE
                    Note *new_end = Spanner::end_element_from_spanner(to_spanner(element), e);
                    if (new_end) {
                        ne = element->linked_clone();
                        to_spanner(ne)->set_note_span(to_note(e), new_end);
                        if (element->is_guitar_bend() && element->staff_type()->is_tab_staff()) {
                            to_guitar_bend(ne)->end_note()->set_visible(true);
                        }
                    } else { //couldn't find suitable start note
                        continue;
                    }
                } else if (element->is_fingering()) {
                    bool tab_fingering = e->staff()->staff_type(e->tick())->show_tab_fingering();
                    if (e->staff()->is_tab_staff(e->tick()) && !tab_fingering) {
                        continue;
                    }
                    ne = element->linked_clone();
                } else {
                    ne = element->linked_clone();
                }
            }
            ne->set_score(e->score());
            ne->set_ownership_parent(e);
            if (ne->is_parenthesis() && !ne->generated() && !ne->eid().is_valid()) ne->assign_new_eid();
            add_element_tracked(ne);
        }
        return;
    }

    if (et == ElementType::LAYOUT_BREAK) {
        LayoutBreak *lb = to_layout_break(element);
        if (lb->layout_break_type() == LayoutBreakType::SECTION) {
            add_element_tracked(lb);
            MeasureBase *m = lb->measure();
            if (m->is_box()) {
                // for frames, use linked frames
                LinkedObjects *links = m->links();
                if (links) {
                    for (EngravingObject *lo : *links) {
                        if (lo->is_box()) {
                            Box *box = to_box(lo);
                            Score *score = box->score();
                            if (score != lb->score()) {
                                propagate_section_break(lb, box);
                            }
                        }
                    }
                    return;
                } else { // if thera are not linked frames, use previous measure
                    m = m->prev_measure();
                    if (!m) {
                        return;
                    }
                }
            }
            for (Score *s : score_list()) {
                if (s != lb->score()) {
                    Measure *nm = s->tick2measure(m->tick());
                    propagate_section_break(lb, nm);
                }
            }
            return;
        }
    }

    if (ostaff == 0 ||
        (et != ElementType::ARTICULATION && et != ElementType::ORNAMENT && et != ElementType::TAPPING && et != ElementType::CHORDLINE &&
         et != ElementType::LYRICS && et != ElementType::SLUR && et != ElementType::HAMMER_ON_PULL_OFF && et != ElementType::TIE &&
         et != ElementType::NOTE && et != ElementType::INSTRUMENT_CHANGE && et != ElementType::HAIRPIN && et != ElementType::OTTAVA &&
         et != ElementType::TRILL && et != ElementType::VIBRATO && et != ElementType::TEXTLINE && et != ElementType::PEDAL &&
         et != ElementType::LET_RING && et != ElementType::PALM_MUTE && et != ElementType::WHAMMY_BAR && et != ElementType::RASGUEADO &&
         et != ElementType::HARMONIC_MARK && et != ElementType::PICK_SCRAPE && et != ElementType::PARTIAL_LYRICSLINE &&
         et != ElementType::BREATH && et != ElementType::DYNAMIC && et != ElementType::EXPRESSION && et != ElementType::STAFF_TEXT &&
         et != ElementType::STAVE_SHARING_LABEL && et != ElementType::SYSTEM_TEXT && et != ElementType::TRIPLET_FEEL &&
         et != ElementType::PLAYTECH_ANNOTATION && et != ElementType::CAPO && et != ElementType::STRING_TUNINGS &&
         et != ElementType::STICKING && et != ElementType::TREMOLO_SINGLECHORD && et != ElementType::TREMOLO_TWOCHORD &&
         et != ElementType::ARPEGGIO && et != ElementType::CHORD_BRACKET && et != ElementType::SYMBOL && et != ElementType::IMAGE &&
         et != ElementType::TREMOLOBAR && et != ElementType::FRET_DIAGRAM && et != ElementType::FERMATA && et != ElementType::HARMONY &&
         et != ElementType::HARP_DIAGRAM && et != ElementType::FIGURED_BASS && et != ElementType::CLEF && et != ElementType::AMBITUS &&
         et != ElementType::PLAY_COUNT_TEXT)) {
        add_element_tracked(element);
        return;
    }

    loia::Vec<Staff *> staves;
    if (add_to_linked_staves) {
        staves = ostaff->staff_list();
    } else {
        staves.push_back(ostaff);
    }

    if (element_to_relink) {
        muse::remove(staves, ostaff);
    }

    for (Staff *staff : staves) {
        Score *score = staff->score();
        staff_idx_t staff_idx = staff->idx();

        // Some elements in voice 1 of a staff should be copied to every track which has a linked voice in this staff
        static constexpr ElementType voic_e1_copy_type_vals[] = {
            ElementType::SYMBOL,
            ElementType::IMAGE,
            ElementType::TREMOLOBAR,
            ElementType::DYNAMIC,
            ElementType::EXPRESSION,
            ElementType::STAFF_TEXT,
            ElementType::PLAYTECH_ANNOTATION,
            ElementType::CAPO,
            ElementType::STRING_TUNINGS,
            ElementType::STICKING,
            ElementType::FRET_DIAGRAM,
            ElementType::HARMONY,
            ElementType::HAIRPIN,
            ElementType::OTTAVA,
            ElementType::TRILL,
            ElementType::SLUR,
            ElementType::HAMMER_ON_PULL_OFF,
            ElementType::VIBRATO,
            ElementType::RASGUEADO,
            ElementType::HARMONIC_MARK,
            ElementType::PICK_SCRAPE,
            ElementType::TEXTLINE,
            ElementType::PEDAL,
            ElementType::LYRICS,
            ElementType::PARTIAL_LYRICSLINE,
            ElementType::CLEF,
            ElementType::AMBITUS,
        };
        static const loia::FlatSet<ElementType> voic_e1_copy_types = loia::FlatSet<ElementType>::from_span(voic_e1_copy_type_vals);

        track_idx_t linked_track = ostaff->get_linked_track_in_staff(staff, strack);
        if (linked_track == muse::nidx) {
            if (track2voice(strack) == 0 && muse::contains(voic_e1_copy_types, et)) {
                linked_track = staff2track(staff_idx);
            } else {
                continue;
            }
        }

        EngravingItem *ne;
        if (staff == ostaff) {
            ne = element;
        } else {
            if (staff->rstaff() != ostaff->rstaff()) {
                switch (element->type()) {
                    // exclude certain element types except on corresponding staff in part
                    // this should be same list excluded in cloneStaff()
                    case ElementType::STAFF_TEXT:
                    case ElementType::SYSTEM_TEXT:
                    case ElementType::TRIPLET_FEEL:
                    case ElementType::PLAYTECH_ANNOTATION:
                    case ElementType::CAPO:
                    case ElementType::STRING_TUNINGS:
                    case ElementType::FRET_DIAGRAM:
                    case ElementType::HARMONY:
                    case ElementType::FIGURED_BASS:
                    case ElementType::DYNAMIC:
                    case ElementType::EXPRESSION:
                    case ElementType::LYRICS: // not normally segment-attached
                    case ElementType::PARTIAL_LYRICSLINE:
                    case ElementType::PLAY_COUNT_TEXT:
                    case ElementType::WHAMMY_BAR: continue;
                    default: break;
                }
            }
            ne = element->linked_clone();
            ne->set_score(score);
            ne->set_track(linked_track);

            if (ne->is_fret_diagram()) {
                FretDiagram *fd = to_fret_diagram(ne);
                Harmony *fd_harmony = fd->harmony();
                if (fd_harmony) {
                    fd_harmony->set_score(score);
                    fd_harmony->set_track(linked_track);
                }
            }
        }

        if (element->is_articulation_family()) {
            Articulation *a = to_articulation(element);
            Segment *segment;
            SegmentType st;
            Measure *m;
            Fraction tick;
            if (a->ownership_parent()->is_chord_rest()) {
                ChordRest *cr = a->chord_rest();
                segment = cr->segment();
                st = SegmentType::CHORD_REST;
                tick = segment->tick();
                m = score->tick2measure(tick);
            } else {
                segment = to_segment(a->ownership_parent()->ownership_parent());
                st = SegmentType::END_BAR_LINE;
                tick = segment->tick();
                m = score->tick2measure(tick);
                if (m->tick() == tick) {
                    m = m->prev_measure();
                }
            }
            Segment *seg = m->find_segment(st, tick);
            if (seg == 0) {
                LOGW("undoAddSegment: segment not found");
                break;
            }
            Articulation *na = to_articulation(ne);
            na->set_track(linked_track);
            if (a->ownership_parent()->is_chord_rest()) {
                ChordRest *cr = a->chord_rest();
                ChordRest *ncr;
                if (cr->is_grace()) {
                    ncr = find_linked_chord(to_chord(cr), score->staff(staff_idx));
                } else {
                    ncr = to_chord_rest(seg->element(linked_track));
                }
                na->set_ownership_parent(ncr);
            } else {
                BarLine *bl = to_bar_line(seg->element(linked_track));
                na->set_ownership_parent(bl);
            }
            add_element_tracked(na);
        } else if (element->is_chord_line() || element->is_lyrics()) {
            ChordRest *cr = to_chord_rest(element->ownership_parent());
            Segment *segment = cr->segment();
            Fraction tick = segment->tick();
            Measure *m = score->tick2measure(tick);
            Segment *seg = m->find_segment(SegmentType::CHORD_REST, tick);
            if (seg == 0) {
                LOGW("undoAddSegment: segment not found");
                break;
            }
            ne->set_track(linked_track);
            ChordRest *ncr = to_chord_rest(seg->element(linked_track));
            ne->set_ownership_parent(ncr);
            if (element->is_chord_line()) {
                if (cr->is_grace()) {
                    ncr = find_linked_chord(to_chord(cr), score->staff(staff_idx));
                    ne->set_ownership_parent(ncr);
                }
                ChordLine *old_chord_line = to_chord_line(element);
                ChordLine *new_chord_line = to_chord_line(ne);
                // Chordline also needs to know the new note
                Note *new_note = to_chord(ncr)->find_note(old_chord_line->note()->pitch());
                new_chord_line->set_note(new_note);
            }
            add_element_tracked(ne);
        } else if (element->is_harmony() && element->ownership_parent()->is_fret_diagram()) {
            EngravingItem *parent_fd = element->ownership_parent_item();
            if (parent_fd->score() != score) {
                // Find linked fret diagram
                EngravingItem *linked_fd = parent_fd->find_linked_in_score(score);
                ne->set_ownership_parent(linked_fd);
            }
            add_element_tracked(ne);
        }
        //
        // elements with Segment as parent
        //
        else if (element->is_symbol() || element->is_image() || element->is_tremolo_bar() || element->is_dynamic() ||
                 element->is_expression() || element->is_staff_text() || element->is_stave_sharing_label() ||
                 element->is_play_tech_annotation() || element->is_capo() || element->is_string_tunings() || element->is_sticking() ||
                 element->is_fret_diagram() || element->is_fermata() ||
                 element->is_harmony() // Case with parent FretDiagram handled above, so we know it has parent Segment
                 || element->is_harp_pedal_diagram() || element->is_figured_bass() || element->is_clef() || element->is_ambitus()) {
            Segment *segment = to_segment(element->ownership_parent());
            Fraction tick = segment->tick();
            Measure *m = score->tick2measure(tick);
            bool add_clef_to_prev_measure = segment->is_type(SegmentType::CLEF) && element->is_clef() && !to_clef(element)->is_header();
            bool add_bl_to_prev_measure = segment->is_type(SegmentType::END_BAR_LINE);
            if (m->tick() == tick && (add_clef_to_prev_measure || add_bl_to_prev_measure) && m->prev_measure()) {
                m = m->prev_measure();
            }
            Segment *seg = m->ensure_segment(segment->segment_type(), tick);
            ne->set_track(linked_track);
            ne->set_ownership_parent(seg);

            if (ne->is_string_tunings()) {
                StringTunings *string_tunings = to_string_tunings(ne);
                if (string_tunings->string_data()->is_null()) {
                    const StringData *string_data = string_tunings->origin_part()->string_data(tick, staff->idx());
                    int frets = string_data->frets();
                    loia::Vec<mu::engraving::InstrString> string_list = string_data->string_list();

                    string_tunings->set_string_data(StringData(frets, string_list));
                }
            }

            add_element_tracked(ne);
            // transpose harmony if necessary
            if (element->is_harmony() && ne != element) {
                Harmony *h = to_harmony(ne);
                if (score->style().style_b(Sid::CONCERT_PITCH) != element->style().style_b(Sid::CONCERT_PITCH)) {
                    Staff *staff_dest = h->staff();
                    Interval interval = staff_dest->transpose(tick);
                    if (!interval.is_zero()) {
                        if (!score->style().style_b(Sid::CONCERT_PITCH)) {
                            interval.flip();
                        }
                        Transpose::transpose_harmony(h, interval);
                    }
                }
            }

            // Match vertical align settings of exiting items
            if (ne->is_harmony() || ne->is_fret_diagram()) {
                bool exclude = ne->exclude_vertical_align();
                for (EngravingItem *item : seg->annotations()) {
                    if ((!item->is_fret_diagram() && !item->is_harmony()) || item->staff_idx() != ne->staff_idx()) {
                        continue;
                    }

                    exclude = item->exclude_vertical_align();
                    break;
                }
                if (exclude != ne->exclude_vertical_align()) {
                    ne->change_property(Pid::EXCLUDE_VERTICAL_ALIGN, exclude);
                }
            }
        } else if (element->is_slur() || element->is_hairpin() || element->is_ottava() || element->is_trill() || element->is_vibrato() ||
                   element->is_text_line() || element->is_pedal() || element->is_let_ring() || element->is_palm_mute() ||
                   element->is_whammy_bar() || element->is_rasgueado() || element->is_harmonic_mark() || element->is_pick_scrape() ||
                   element->is_partial_lyrics_line()) {
            Spanner *sp = to_spanner(element);
            Spanner *nsp = to_spanner(ne);
            track_idx_t tr2 = sp->effective_track2();
            int diff = static_cast<int>(tr2 - sp->track());
            nsp->set_track2(linked_track + diff);
            nsp->set_track(linked_track);

            // determine start/end element for slurs
            // this is only necessary if start/end element is
            //   a grace note, otherwise the element can be set to zero
            //   and will later be calculated from tick/track values
            //
            if (element->is_slur() && sp != nsp) {
                if (sp->start_element()) {
                    const auto sel = sp->start_element()->link_list();
                    for (EngravingObject *ee : sel) {
                        EngravingItem *e = static_cast<EngravingItem *>(ee);
                        if (e->score() == nsp->score() && e->track() == nsp->track()) {
                            nsp->set_start_element(e);
                            break;
                        }
                    }
                }
                if (sp->end_element()) {
                    const auto eel = sp->end_element()->link_list();
                    for (EngravingObject *ee : eel) {
                        EngravingItem *e = static_cast<EngravingItem *>(ee);
                        if (e->score() == nsp->score() && e->track() == nsp->track2()) {
                            nsp->set_end_element(e);
                            break;
                        }
                    }
                }
            }

            if (sp->is_text_line() && sp != nsp) {
                EngravingItem *parent = sp->ownership_parent_item();
                if (parent && parent->is_note()) {
                    nsp->set_ownership_parent(parent->find_linked_in_staff(staff));
                }
                EngravingItem *end_el = sp->end_element();
                if (end_el && end_el->is_note()) {
                    nsp->set_end_element(end_el->find_linked_in_staff(staff));
                }
            }

            add_element_tracked(nsp);
        } else if (et == ElementType::GLISSANDO || et == ElementType::GUITAR_BEND || et == ElementType::NOTELINE) {
            add_element_tracked(to_spanner(ne));
        } else if (element->is_type(ElementType::TREMOLO_TWOCHORD)) {
            TremoloTwoChord *tremolo = item_cast<TremoloTwoChord *>(element);
            ChordRest *cr1 = to_chord_rest(tremolo->chord1());
            ChordRest *cr2 = to_chord_rest(tremolo->chord2());
            int diff = static_cast<int>(cr2->track() - cr1->track());
            Segment *s1 = cr1->segment();
            Segment *s2 = cr2->segment();
            Measure *m1 = s1->measure();
            Measure *m2 = s2->measure();
            Measure *nm1 = score->tick2measure(m1->tick());
            Measure *nm2 = score->tick2measure(m2->tick());
            Segment *ns1 = nm1->find_segment(s1->segment_type(), s1->tick());
            Segment *ns2 = nm2->find_segment(s2->segment_type(), s2->tick());
            Chord *c1 = to_chord(ns1->element(linked_track));
            Chord *c2 = to_chord(ns2->element(linked_track + diff));
            TremoloTwoChord *ntremolo = item_cast<TremoloTwoChord *>(ne);
            ntremolo->set_chords(c1, c2);
            ntremolo->set_ownership_parent(c1);
            add_element_tracked(ntremolo);
        } else if (element->is_type(ElementType::TREMOLO_SINGLECHORD)) {
            Chord *cr = to_chord(element->ownership_parent());
            Chord *c1 = find_linked_chord(cr, score->staff(staff_idx));
            ne->set_ownership_parent(c1);
            add_element_tracked(ne);
        } else if (element->is_arpeggio() || element->is_chord_bracket()) {
            ChordRest *cr = to_chord_rest(element->ownership_parent());
            Segment *s = cr->segment();
            Measure *m = s->measure();
            Measure *nm = score->tick2measure(m->tick());
            Segment *ns = nm->find_segment(s->segment_type(), s->tick());
            Chord *c1 = to_chord(ns->element(linked_track));
            ne->set_ownership_parent(c1);
            add_element_tracked(ne);
        } else if (element->is_tie()) {
            Tie *tie = to_tie(element);
            Note *n1 = tie->start_note();
            Note *n2 = tie->end_note();
            Chord *cr1 = n1->chord();
            Chord *cr2 = n2 ? n2->chord() : 0;

            // find corresponding notes in linked staff
            // accounting for grace notes and cross-staff notation
            int sm = 0;
            if (cr1->staff_idx() != cr2->staff_idx()) {
                sm = static_cast<int>(cr2->staff_idx() - cr1->staff_idx());
            }
            Chord *c1 = find_linked_chord(cr1, score->staff(staff_idx));
            Chord *c2 = find_linked_chord(cr2, score->staff(staff_idx + sm));

            IF_ASSERT_FAILED(c1) { return; }

            Note *nn1 = c1->find_note(n1->pitch(), n1->unison_index());
            Note *nn2 = c2 ? c2->find_note(n2->pitch(), n2->unison_index()) : 0;

            const track_idx_t track1 = c1->track();
            const track_idx_t track2 = c2 ? c2->track() : track1;

            // create tie
            Tie *ntie = to_tie(ne);
            ntie->erase_spanner_segments();
            ntie->set_track(track1);
            ntie->set_track2(track2);
            ntie->set_start_note(nn1);
            ntie->set_end_note(nn2);
            add_element_tracked(ntie);
        } else if (element->is_instrument_change()) {
            InstrumentChange *is = to_instrument_change(element);
            Segment *s1 = is->segment();
            Measure *m1 = s1->measure();
            Measure *nm1 = score->tick2measure(m1->tick());
            Segment *ns1 = nm1->find_segment(s1->segment_type(), s1->tick());
            InstrumentChange *nis = to_instrument_change(ne);
            nis->set_ownership_parent(ns1);
            Fraction tick_start = nis->segment()->tick();
            Part *part = nis->part();
            Interval old_v = nis->staff()->transpose(tick_start);
            // ws: instrument should not be changed here
            if (is->instrument()->channel().empty() || is->instrument()->channel(0)->program() == -1) {
                nis->set_instrument(*staff->part()->instrument(s1->tick()));
            } else if (nis != is) {
                nis->set_instrument(*is->instrument());
            }
            add_element_tracked(nis);
            // transpose root score; parts will follow
            if (score->is_master() && nis->staff()->transpose(tick_start) != old_v) {
                auto i = part->instruments().upper_bound(tick_start.ticks());
                Fraction tick_end = i == part->instruments().end() ? Fraction(-1, 1) : Fraction::from_ticks(i->first);
                Transpose::transposition_changed(this, part, old_v, tick_start, tick_end);
            }
        } else if (element->is_breath()) {
            Breath *breath = to_breath(element);
            Fraction tick = breath->segment()->tick();
            Measure *m = score->tick2measure(tick);
            // breath appears before barline
            if (m->tick() == tick) {
                m = m->prev_measure();
            }
            Segment *seg = m->ensure_segment(SegmentType::BREATH, tick);
            Breath *nbreath = to_breath(ne);
            nbreath->set_score(score);
            nbreath->set_track(linked_track);
            nbreath->set_ownership_parent(seg);
            add_element_tracked(nbreath);
        } else {
            LOGW("undoAddElement: unhandled: <%s>", element->type_name());
        }
        ne->style_changed();

        if (element_to_relink) {
            LinkedObjects *links = ne->links();
            if (!links) {
                ne->link_to(element_to_relink);
            } else {
                element_to_relink->set_links(links);
                links->push_back(element_to_relink);
            }
        }
    }
}

void Score::add_cr(ChordRest *cr, Measure *measure, const Fraction &tick) {
    assert(!cr->is_chord() || !(to_chord(cr)->notes()).empty());
    if (!cr->lyrics().empty()) {
        // Add chordrest and lyrics separately for correct
        // handling of adding lyrics to linked staves.
        loia::Vec<Lyrics *> lyrics;
        std::swap(lyrics, cr->lyrics());
        add_cr(cr, measure, tick);
        for (Lyrics *l : lyrics) {
            add_element_linked(l);
        }
        return;
    }

    Staff *ostaff = cr->staff();
    track_idx_t strack = cr->track();

    SegmentType segment_type = SegmentType::CHORD_REST;

    for (const Staff *staff : ostaff->staff_list()) {
        track_idx_t linked_track = ostaff->get_linked_track_in_staff(staff, strack);

        if (linked_track == muse::nidx) {
            continue;
        }

        const TrackRange track_range = staff->part()->track_range();
        if (linked_track < track_range.start_track || linked_track >= track_range.end_track) {
            continue;
        }

        Score *score = staff->score();
        Measure *m = (score == this) ? measure : score->tick2measure(tick);
        if (!m) {
            LOGD("measure not found");
            break;
        }
        Segment *seg = m->ensure_segment(segment_type, tick);

        assert(seg->segment_type() == segment_type);

        ChordRest *newcr = (staff == ostaff) ? cr : to_chord_rest(cr->linked_clone());
        newcr->set_score(score);

        newcr->set_track(linked_track);
        newcr->set_ownership_parent(seg);

        if (newcr->is_chord()) {
            Chord *chord = to_chord(newcr);
            // setTpcFromPitch needs to know the note tick position
            for (Note *note : chord->notes()) {
                // if (note->tpc() == Tpc::TPC_INVALID)
                //      note->setTpcFromPitch();
                assert(note->tpc() != Tpc::TPC_INVALID);
            }
        }
        // Climb up the (possibly nested) tuplets from this chordRest
        // Make sure all tuplets are cloned and correctly nested
        DurationElement *element_below = cr;
        Tuplet *tuplet_above = element_below->tuplet();
        while (tuplet_above) {
            DurationElement *linked_element_below = (DurationElement *) element_below->find_linked_in_staff(staff);
            if (!linked_element_below) { // shouldn't happen
                break;
            }
            Tuplet *linked_tuplet = (Tuplet *) tuplet_above->find_linked_in_staff(staff);
            if (!linked_tuplet) {
                linked_tuplet = to_tuplet(tuplet_above->linked_clone());
                linked_tuplet->set_score(score);
                linked_tuplet->set_track(newcr->track());
                linked_tuplet->set_ownership_parent(m);
            }
            linked_element_below->set_tuplet(linked_tuplet);

            element_below = tuplet_above;
            tuplet_above = tuplet_above->tuplet();
        }

        if (newcr->is_rest() && (to_rest(newcr)->is_gap()) && !(to_rest(newcr)->track() % ::mu::engraving::voices)) {
            to_rest(newcr)->set_gap(false);
        }

        if (EngravingItem *existing = seg->element(linked_track); existing && existing != newcr) {
            score->remove_element_tracked(existing);
        }

        add_element_tracked(newcr);
    }
}

void Score::remove_element_linked(EngravingItem *element, bool remove_linked) {
    if (!element) {
        return;
    }
    Measure *repeat_measure = element->is_measure_repeat() ? to_measure_repeat(element)->first_measure_of_group() : nullptr;
    size_t repeat_staff_idx = element->is_measure_repeat() ? element->staff_idx() : 0;
    int repeat_num_measures = element->is_measure_repeat() ? to_measure_repeat(element)->num_measures() : 0;

    loia::Vec<Segment *> segments;
    for (EngravingObject *ee : element->link_list()) {
        EngravingItem *e = static_cast<EngravingItem *>(ee);
        if (e == element || remove_linked) {
            EngravingObject *parent = e->ownership_parent();
            remove_element_tracked(e);

            if (parent && parent->is_segment()) {
                Segment *s = to_segment(parent);
                if (!muse::contains(segments, s)) {
                    segments.push_back(s);
                }
            }
            if (parent && parent->is_system()) {
                e->set_ownership_parent(0); // systems will be regenerated upon redo, so detach
            }
        }
    }

    if (repeat_measure) {
        Measure *measure = repeat_measure;
        for (int i = 0; i < repeat_num_measures && measure; ++i) {
            change_measure_repeat_count(measure, 0, repeat_staff_idx);
            measure = measure->next_measure();
        }
    }

    for (Segment *s : segments) {
        if (s->empty()) {
            remove_element_tracked(s);
        }
    }
}

void Score::remove_hopo_text(HammerOnPullOffText *hopo_text) {
    Chord *start_chord = hopo_text->start_chord();
    Chord *end_chord = hopo_text->end_chord();
    IF_ASSERT_FAILED(start_chord && end_chord) { return; }

    HammerOnPullOffSegment *hopo_segment = hopo_text->hopo_segment();
    HammerOnPullOff *hopo = hopo_segment ? hopo_segment->hammer_on_pull_off() : nullptr;
    IF_ASSERT_FAILED(hopo) { return; }

    Chord *hopo_start_chord = to_chord(hopo->start_element());
    Chord *hopo_end_chord = to_chord(hopo->end_element());
    IF_ASSERT_FAILED(hopo_start_chord && hopo_end_chord) { return; }

    if (start_chord == hopo_start_chord && end_chord == hopo_end_chord) {
        remove_element_linked(hopo);
        return;
    }

    Fraction hopo_start_tick = hopo->tick();
    Fraction hopo_end_tick = hopo->tick2();
    Fraction hopo_text_start_tick = start_chord->tick();
    Fraction hopo_text_end_tick = end_chord->tick();

    bool shorten_from_start = (hopo_text_start_tick - hopo_start_tick) < (hopo_end_tick - hopo_text_end_tick);
    if (shorten_from_start) {
        Fraction new_start_tick = hopo_text_end_tick;
        Fraction new_ticks = hopo_end_tick - new_start_tick;
        hopo->change_property(Pid::SPANNER_TICK, new_start_tick);
        hopo->change_property(Pid::SPANNER_TICKS, new_ticks);
        hopo->change_start_end_elements(end_chord, hopo_end_chord);
        if (start_chord != hopo_start_chord) {
            HammerOnPullOff *new_hopo = Factory::create_hammer_on_pull_off(score()->dummy());
            new_hopo->set_track(hopo->track());
            new_hopo->set_tick(hopo_start_tick);
            new_hopo->set_tick2(hopo_text_start_tick);
            new_hopo->set_start_element(hopo_start_chord);
            new_hopo->set_end_element(start_chord);
            score()->add_element_linked(new_hopo);
        }
    } else {
        Fraction new_end_tick = hopo_text_start_tick;
        Fraction new_ticks = new_end_tick - hopo_start_tick;
        hopo->change_property(Pid::SPANNER_TICKS, new_ticks);
        hopo->change_start_end_elements(hopo_start_chord, start_chord);
        if (end_chord != hopo_end_chord) {
            HammerOnPullOff *new_hopo = new HammerOnPullOff(score()->dummy());
            new_hopo->set_track(hopo->track());
            new_hopo->set_tick(hopo_text_end_tick);
            new_hopo->set_tick2(hopo_end_tick);
            new_hopo->set_start_element(end_chord);
            new_hopo->set_end_element(hopo_end_chord);
            score()->add_element_linked(new_hopo);
        }
    }
}

} // namespace mu::engraving
