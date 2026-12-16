module;
#include <loia/macros/assert.h>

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

using namespace engrave::score;

namespace engrave::score {
NoteParenthesisInfo::NoteParenthesisInfo(loia::Vec<Note *> n_list, bool generated) : generated_(generated) {
    loia::sort(n_list.begin(), n_list.end(), note_is_before);
    notes_.reserve(n_list.size());
    for (Note *note : n_list) {
        if (!note) continue;
        LOIA_DEBUG_ASSERT(!note->dom_id().is_null());
        if (!score_) score_ = note->score();
        notes_.push_back(NoteId{note->dom_id()});
    }
}

loia::SmallVec<Note *, 4> NoteParenthesisInfo::notes() const { return notes(score_); }

loia::SmallVec<Note *, 4> NoteParenthesisInfo::notes(Score *score) const {
    loia::SmallVec<Note *, 4> result;
    if (!score) return result;
    result.reserve(notes_.size());
    for (NoteId id : notes_) {
        if (Note *n = score->resolve(id)) {
            result.push_back(n);
        }
    }
    return result;
}

loia::SmallVec<const Note *, 4> NoteParenthesisInfo::notes(const Score *score) const {
    loia::SmallVec<const Note *, 4> result;
    if (!score) return result;
    result.reserve(notes_.size());
    for (NoteId id : notes_) {
        if (const Note *n = score->resolve(id)) {
            result.push_back(n);
        }
    }
    return result;
}

bool NoteParenthesisInfo::contains(const Note *note) const noexcept {
    if (!note || note->dom_id().is_null()) {
        return false;
    }
    return engrave::base::contains(notes_, NoteId{note->dom_id()});
}

void NoteParenthesisInfo::insert_note(Note *note) {
    if (!note) return;
    LOIA_DEBUG_ASSERT(!note->dom_id().is_null());
    if (!score_) score_ = note->score();
    const NoteId id{note->dom_id()};
    auto pos = notes_.begin();
    while (pos != notes_.end()) {
        Note *existing = score_ ? score_->resolve(*pos) : nullptr;
        if (existing && note_is_before(note, existing)) break;
        ++pos;
    }
    notes_.insert(pos, id);
}

void NoteParenthesisInfo::remove_note(Note *note) {
    if (!note || note->dom_id().is_null()) return;
    engrave::base::remove(notes_, NoteId{note->dom_id()});
}

Note *Chord::up_note() const {
    LOIA_DEBUG_ASSERT(!notes_.empty());

    Note *result = resolve(notes_.back());
    const Staff *stf = staff();
    if (!stf) {
        return result;
    }

    const StaffType *st = stf->staff_type_for_element(this);
    if (st->is_drum_staff()) {
        for (Note *n : notes()) {
            if (n->line() < result->line()) {
                result = n;
            }
        }
    } else if (st->is_tab_staff()) {
        int line = st->lines(); // start at bottom line
        int note_line;
        // scan each note: if TAB strings are not in sequential order,
        // visual order of notes might not correspond to pitch order
        for (Note *n : notes()) {
            if (n->should_hide_fret()) {
                continue;
            }
            note_line = st->phys_string_to_visual(n->string());
            if (note_line < line) {
                line = note_line;
                result = n;
            }
        }
    }
    return result;
}

Note *Chord::down_note() const {
    LOIA_DEBUG_ASSERT(!notes_.empty());

    Note *result = resolve(notes_.front());
    const Staff *stf = staff();
    if (!stf) {
        return result;
    }

    const StaffType *st = stf->staff_type_for_element(this);
    if (st->is_drum_staff()) {
        for (Note *n : notes()) {
            if (n->line() > result->line()) {
                result = n;
            }
        }
    } else if (st->is_tab_staff()) {
        int line = 0; // start at top line
        int note_line;
        // scan each note: if TAB strings are not in sequential order,
        // visual order of notes might not correspond to pitch order
        for (Note *n : notes()) {
            if (n->should_hide_fret()) {
                continue;
            }
            note_line = st->phys_string_to_visual(n->string());
            if (note_line > line) {
                line = note_line;
                result = n;
            }
        }
    }
    return result;
}

//   upLine / downLine

int Chord::up_line() const { return on_tab_staff() ? up_string() * 2 : up_note()->line(); }

int Chord::down_line() const { return on_tab_staff() ? down_string() * 2 : down_note()->line(); }

//   upString / downString
//
//    return the topmost / bottommost string used by chord
//    Top and bottom refer to the DRAWN position, not the position in the instrument
//    (i.e., upside-down TAB are taken into account)
//
//    If no staff, always return 0
//    If staff is not a TAB, always returns TOP and BOTTOM staff lines

int Chord::up_string() const {
    // if no staff or staff not a TAB, return 0 (=topmost line)
    const Staff *st = staff();
    if (!st) {
        return 0;
    }

    const StaffType *tab = st->staff_type_for_element(this);
    if (!tab->is_tab_staff()) {
        return 0;
    }

    int line = tab->lines() - 1; // start at bottom line
    int note_line;
    // scan each note: if TAB strings are not in sequential order,
    // visual order of notes might not correspond to pitch order
    for (Note *note : notes()) {
        note_line = tab->phys_string_to_visual(note->string());
        if (note_line < line) {
            line = note_line;
        }
    }
    return line;
}

int Chord::down_string() const {
    const Staff *st = staff();
    if (!st) { // if no staff, return 0
        return 0;
    }

    const StaffType *tab = st->staff_type_for_element(this);
    if (!tab->is_tab_staff()) { // if staff not a TAB, return bottom line
        return st->lines(tick()) - 1;
    }

    int line = 0; // start at top line
    int note_line;
    for (Note *note : notes()) {
        note_line = tab->phys_string_to_visual(note->string());
        if (note_line > line) {
            line = note_line;
        }
    }
    return line;
}

loia::Vec<int> Chord::note_distances() const {
    const StaffType *staff_type = this->staff_type();
    LOIA_DEBUG_ASSERT(staff_type);
    bool is_tab_staff = staff_type->is_tab_staff();
    int staff_middle_line = staff_type->middle_line();

    loia::Vec<int> distances;
    distances.reserve(notes_.size());
    for (Note *note : notes()) {
        int note_line = is_tab_staff ? note->string() : note->line();
        distances.push_back(note_line - staff_middle_line);
    }
    return distances;
}

Chord::Chord(DummyParentOr<Segment> parent) : ChordRest(ElementType::CHORD, parent) {
    stem_direction_ = DirectionV::AUTO;
    note_type_ = NoteType::NORMAL;
    no_stem_ = false;
    show_stem_slash_ = note_type_ == NoteType::ACCIACCATURA;
    play_event_type_ = PlayEventType::AUTO;
    cross_measure_ = CrossMeasure::UNKNOWN;
    grace_index_ = 0;
    combine_voice_ = AutoOnOff::AUTO;
}

Chord::Chord(const Chord &c, Chord *link_source) : ChordRest(c, link_source != nullptr) {
    const bool link = link_source != nullptr;
    if (is_tx_snapshot_active()) {
        authored_overrides = c.authored_overrides;
        notes_ = c.notes_;
        note_parens_ = c.note_parens_;
        stem_override_ = c.stem_override_;
        show_stem_slash_ = c.show_stem_slash_;
        arpeggio_ = c.arpeggio_;
        span_arpeggio_ = c.span_arpeggio_;
        tremolo_two_chord_ = c.tremolo_two_chord_;
        tremolo_single_chord_ = c.tremolo_single_chord_;
        grace_notes_ = c.grace_notes_;
        grace_index_ = c.grace_index_;
        is_trill_cue_note_ = c.is_trill_cue_note_;
        stem_direction_ = c.stem_direction_;
        note_type_ = c.note_type_;
        no_stem_ = c.no_stem_;
        play_event_type_ = c.play_event_type_;
        starting_spanners_ = c.starting_spanners_;
        ending_spanners_ = c.ending_spanners_;
        combine_voice_ = c.combine_voice_;
        articulations_ = c.articulations_;
        return;
    }

    clone_authored_overrides(authored_overrides, c.authored_overrides, *master_score()->eid_register());
    // The legacy pair retained its source track when an excerpt remapped the chord.
    if (!authored_overrides.carriers().empty())
        for (auto &carrier : authored_overrides.edit_carriers())
            if (carrier.child.subordinal == 1 && carrier.track == engrave::base::nidx &&
                (carrier.child.role == AuthoredChildRole::PAREN_LEFT || carrier.child.role == AuthoredChildRole::PAREN_RIGHT))
                carrier.track = c.track();
    if (link) {
        mutate_link_objects(this, link_source);
    }

    for (Note *onote : c.notes()) {
        Note *nnote = Factory::copy_note(score(), *onote, link);
        add(nnote);
    }
    for (Chord *gn : c.grace_notes()) {
        Chord *nc = Factory::copy_chord(score(), *gn, link);
        nc->set_grace_index(grace_notes_.size());
        add(nc);
    }
    for (Articulation *a : c.articulations()) { // make deep copy
        Articulation *na = a->clone();
        if (link) {
            mutate_link_objects(na, a);
        }
        na->set_ownership_parent(this);
        na->set_track(track());
        LOIA_DEBUG_ASSERT(!na->dom_id().is_null());
        articulations_.push_back(EngravingObject::dom_handle(na));
    }

    span_arpeggio_ = c.span_arpeggio_;
    grace_index_ = c.grace_index_;
    stem_override_ = c.stem_override_;
    no_stem_ = c.no_stem_;
    show_stem_slash_ = c.show_stem_slash_;
    play_event_type_ = c.play_event_type_;
    stem_direction_ = c.stem_direction_;
    note_type_ = c.note_type_;
    cross_measure_ = CrossMeasure::UNKNOWN;
    combine_voice_ = c.combine_voice_;

    if (Arpeggio *orig_arp = c.arpeggio()) {
        Arpeggio *a = orig_arp->clone();
        add(a);
        if (link) {
            mutate_link_objects(a, orig_arp);
        }
    }

    if (TremoloSingleChord *orig_tsc = c.tremolo_single_chord()) {
        TremoloSingleChord *t = Factory::copy_tremolo_single_chord(score(), *orig_tsc);
        if (link) {
            mutate_link_objects(t, orig_tsc);
        }
        add(t);
    } else if (TremoloTwoChord *orig_trem = c.tremolo_two_chord()) {
        if (orig_trem->chord1_id() == c.dom_handle<Chord>()) {
            TremoloTwoChord *t = Factory::copy_tremolo_two_chord(score(), *orig_trem);
            if (link) {
                mutate_link_objects(t, orig_trem);
            }
            t->set_chords(this, nullptr);
            add(t);
        }
    }

    for (EngravingItem *e : c.el()) {
        if (e->is_chord_line()) {
            ChordLine *cl = to_chord_line(e);
            ChordLine *ncl = Factory::copy_chord_line(score(), *cl);
            add(ncl);
            if (cl->note()) {
                ncl->set_note(find_note(cl->note()->pitch()));
            }
            if (link) {
                mutate_link_objects(ncl, cl);
            }
        }
    }

    for (EngravingItem *e : c.el()) {
        if (e->is_chord_bracket()) {
            EngravingItem *cloned_chord_bracket = link ? e->linked_clone() : e->clone();
            add(cloned_chord_bracket);
        }
    }

    if (!c.note_parentheses().empty()) {
        note_parens_.reserve(c.note_parentheses().size());
        for (const NoteParenthesisInfo &info : c.note_parentheses()) {
            loia::Vec<Note *> new_notes;
            new_notes.reserve(info.notes().size());
            for (Note *note : info.notes()) {
                new_notes.push_back(find_note(note->pitch()));
            }

            NoteParenthesisInfo cloned_info(loia::move(new_notes), info.generated());
            cloned_info.set_score(score());
            note_parens_.push_back(loia::move(cloned_info));
        }
    }
}

void Chord::delete_all_notes() {
    before_write();
    loia::Vec<NoteId> owned = loia::move(notes_);
    notes_.clear();
    for (NoteId id : owned) {
        delete resolve(id);
    }
}

bool Chord::detach_note(const Note *note) {
    if (!note || note->dom_id().is_null()) return false;
    before_write();
    return engrave::base::remove(notes_, EngravingObject::dom_handle(note));
}

void Chord::unlink_tracked_impl() {
    before_write();
    ChordRest::unlink_tracked_impl();
    for (Note *n : notes()) {
        if (n) n->unlink_tracked();
    }
    for (Chord *gn : grace_notes()) {
        if (gn) gn->unlink_tracked();
    }
    for (Articulation *a : articulations()) {
        if (a) a->unlink_tracked();
    }
    /*      if (_glissando)
            _glissando->undoUnlink(); */
    if (Arpeggio *arp = arpeggio()) {
        arp->unlink_tracked();
    }

    if (TremoloSingleChord *t = tremolo_single_chord()) {
        t->unlink_tracked();
    }

    for (EngravingItem *e : el()) {
        if (e && e->is_chord_line()) {
            e->unlink_tracked();
        }
    }
}

//   ~Chord

Chord::~Chord() {
    {
        loia::Vec<ArticulationId> owned = loia::move(articulations_);
        articulations_.clear();
        for (ArticulationId id : owned) {
            delete resolve(id);
        }
    }

    if (TremoloSingleChord *t = resolve(tremolo_single_chord_)) {
        tremolo_single_chord_ = {};
        delete t;
    } else {
        tremolo_single_chord_ = {};
    }

    if (TremoloTwoChord *t = resolve(tremolo_two_chord_)) {
        const ChordId self_id = dom_handle<Chord>();
        const TremoloTwoChordId trem_id = tremolo_two_chord_;
        tremolo_two_chord_ = {};
        if (t->chord1_id() == self_id) {
            t->set_chord1(nullptr);
            if (Chord *c2 = t->chord2(); c2 && c2->tremolo_two_chord_id() == trem_id) {
                t->set_chord2(nullptr);
                c2->tremolo_two_chord_ = {};
            }
            delete t;
        } else if (t->chord2_id() == self_id) {
            t->set_chord2(nullptr);
        }
    } else {
        tremolo_two_chord_ = {};
    }

    if (Arpeggio *arp = resolve(arpeggio_)) {
        arpeggio_ = {};
        delete arp;
    } else {
        arpeggio_ = {};
    }
    // ChordBracket lives in ChordRest::el_ and calls chord() in ~Arpeggio().
    delete_all_els();
    {
        loia::Vec<ChordId> owned = loia::move(grace_notes_);
        grace_notes_.clear();
        for (ChordId id : owned) {
            delete resolve(id);
        }
    }
    delete_all_notes();
}

EngravingItem *Chord::linked_clone_impl() { return Factory::copy_chord(score(), *this, true); }

double Chord::note_head_width() const { return score()->note_head_width() * mag(); }

double Chord::right_edge_impl() const {
    double right = 0.0;
    for (Note *n : notes()) {
        right = loia::max(right, x() + n->x() + n->bbox_right_pos());
    }

    return right;
}

TremoloType Chord::tremolo_type() const {
    if (tremolo_single_chord()) {
        return tremolo_single_chord()->tremolo_type();
    } else if (tremolo_two_chord()) {
        return tremolo_two_chord()->tremolo_type();
    } else {
        return TremoloType::INVALID_TREMOLO;
    }
}

Arpeggio *Chord::arpeggio() const { return resolve(arpeggio_); }

Arpeggio *Chord::authored_span_arpeggio() const { return resolve(span_arpeggio_); }

Arpeggio *Chord::span_arpeggio() const {
    if (!LayoutReadBarrier::active() && is_layout_data_current()) {
        if (const auto *ld = ldata(); ld->span_links && ld->span_links->has_span_arpeggio) {
            return resolve(ld->span_links->span_arpeggio);
        }
    }
    return resolve(span_arpeggio_);
}

void Chord::set_span_arpeggio(Arpeggio *a) {
    before_write();
    span_arpeggio_ = EngravingObject::dom_handle(a);
}

void Chord::set_layout_span_arpeggio(Arpeggio *a) { set_layout_span_arpeggio(a, ensure_layout_store()); }

void Chord::set_layout_span_arpeggio(const Arpeggio *a, rendering::score::LayoutDataStore &store) const {
    auto &links = store.mut_data(*this)->span_links.ensure();
    links.span_arpeggio = EngravingObject::dom_handle(a);
    links.has_span_arpeggio = true;
}

void Chord::clear_layout_span_arpeggio(const Arpeggio *expected) {
    if (!has_layout_data()) return;
    clear_layout_span_arpeggio(expected, ensure_layout_store());
}

void Chord::clear_layout_span_arpeggio(const Arpeggio *expected, rendering::score::LayoutDataStore &store) const {
    if (!store.find(*this)) return;
    auto *ld = store.mut_data(*this);
    if (!ld->span_links || !ld->span_links->has_span_arpeggio) return;
    if (expected && ld->span_links->span_arpeggio != EngravingObject::dom_handle(expected)) return;
    ld->span_links->span_arpeggio = {};
    ld->span_links->has_span_arpeggio = false;
}

void Chord::detach_tremolo_two_chord(TremoloTwoChord *cur) {
    if (!cur || tremolo_two_chord_ != EngravingObject::dom_handle(cur)) {
        return;
    }
    before_write();
    source_child_removed(*this, cur);
    TDuration d;
    const Fraction f = ticks();
    if (f.numerator() > 0) {
        d = TDuration(f);
    } else {
        d = cur->duration_type();
        const int dots = d.dots();
        d = d.shift(1);
        d.set_dots(dots);
    }
    set_duration_type(d);
    tremolo_two_chord_ = {};
}

void Chord::set_tremolo_two_chord(TremoloTwoChord *tr, bool apply_logic) {
    before_write();
    const ChordId self_id = dom_handle<Chord>();
    TremoloTwoChord *cur = resolve(tremolo_two_chord_);
    if (cur && tr && tr == cur) {
        if (tr->chord1_id() == self_id) source_child_added(*this, tr);
        return;
    }
    source_child_removed(*this, cur);
    source_child_removed(*this, resolve(tremolo_single_chord_));

    if (cur) {
        TDuration d;
        const Fraction f = ticks();
        if (f.numerator() > 0) {
            d = TDuration(f);
        } else {
            d = cur->duration_type();
            const int dots = d.dots();
            d = d.shift(1);
            d.set_dots(dots);
        }

        set_duration_type(d);
        Chord *other = cur->chord1_id() == self_id ? cur->chord2() : cur->chord1();
        tremolo_two_chord_ = {};
        if (other) {
            other->set_tremolo_two_chord(nullptr);
        }
    }
    tremolo_single_chord_ = {};

    if (tr && apply_logic) {
        TDuration d = tr->duration_type();
        if (!d.is_valid()) {
            d = duration_type();
            const int dots = d.dots();
            d = d.shift(-1);
            d.set_dots(dots);
            tr->set_duration_type(d);
        }

        set_duration_type(d);
        Chord *other = tr->chord1_id() == self_id ? tr->chord2() : tr->chord1();
        tremolo_two_chord_ = EngravingObject::dom_handle(tr);
        if (other) {
            other->set_tremolo_two_chord(tr);
        }
    }

    tremolo_two_chord_ = EngravingObject::dom_handle(tr);
    if (tr && tr->chord1_id() == self_id) source_child_added(*this, tr);
}

void Chord::set_tremolo_single_chord(TremoloSingleChord *tr) {
    before_write();
    TremoloSingleChord *cur_single = resolve(tremolo_single_chord_);
    if (cur_single && tr && tr == cur_single) {
        source_child_added(*this, tr);
        return;
    }
    TremoloTwoChord *cur = resolve(tremolo_two_chord_);
    source_child_removed(*this, cur_single);
    source_child_removed(*this, cur);

    if (cur) {
        TDuration d;
        const Fraction f = ticks();
        if (f.numerator() > 0) {
            d = TDuration(f);
        } else {
            d = cur->duration_type();
            const int dots = d.dots();
            d = d.shift(1);
            d.set_dots(dots);
        }

        set_duration_type(d);
        Chord *other = cur->chord1_id() == dom_handle<Chord>() ? cur->chord2() : cur->chord1();
        tremolo_two_chord_ = {};
        if (other) {
            other->set_tremolo_two_chord(nullptr);
        }
    }

    tremolo_single_chord_ = EngravingObject::dom_handle(tr);
    source_child_added(*this, tr);
}

void Chord::set_arpeggio(Arpeggio *a) {
    before_write();
    Arpeggio *cur = resolve(arpeggio_);
    if (cur != a) source_child_removed(*this, cur);
    arpeggio_ = EngravingObject::dom_handle(a);
    source_child_added(*this, a);
}

void Chord::add_impl(EngravingItem *e) {
    before_write();
    if (e->ownership_parent() != this) {
        e->set_ownership_parent(this);
    }
    e->set_track(track());
    switch (e->type()) {
        case ElementType::NOTE: {
            Note *note = to_note(e);
            LOIA_DEBUG_ASSERT(!note->dom_id().is_null());
            const NoteId note_id = EngravingObject::dom_handle(note);
            bool tab = staff() && staff()->is_tab_staff(tick());
            bool found = false;

            for (unsigned idx = 0; idx < notes_.size(); ++idx) {
                Note *existing = resolve(notes_[idx]);
                if (tab) {
                    // _notes should be sorted by string
                    if (note->string() > existing->string()) {
                        notes_.insert(notes_.begin() + idx, note_id);
                        found = true;
                        break;
                    }
                } else {
                    // _notes should be sorted by line position,
                    // but it's often not yet possible since line is unknown
                    // use pitch instead, and line as a second sort criteria.
                    if (note->pitch() <= existing->pitch()) {
                        if (note->pitch() == existing->pitch() && note->line() >= existing->line()) {
                            notes_.insert(notes_.begin() + idx + 1, note_id);
                        } else {
                            notes_.insert(notes_.begin() + idx, note_id);
                        }
                        found = true;
                        break;
                    }
                }
            }
            if (!found) {
                notes_.push_back(note_id);
            }
            note->connect_tied_notes();
            if (source_object(*this) && voice() && measure() && note->visible()) {
                measure()->set_has_voices(staff_idx(), true);
            }
        } break;
        case ElementType::ARPEGGIO: arpeggio_ = EngravingObject::dom_handle(to_arpeggio(e)); break;
        case ElementType::CHORD_BRACKET: add_el(e); break;
        case ElementType::TREMOLO_TWOCHORD: set_tremolo_two_chord(item_cast<TremoloTwoChord *>(e)); break;
        case ElementType::TREMOLO_SINGLECHORD: set_tremolo_single_chord(item_cast<TremoloSingleChord *>(e)); break;
        case ElementType::CHORDLINE: add_el(e); break;
        case ElementType::CHORD: {
            Chord *gc = to_chord(e);
            LOIA_DEBUG_ASSERT(gc->note_type() != NoteType::NORMAL);
            LOIA_DEBUG_ASSERT(!gc->dom_id().is_null());
            // A linked chord may have fewer grace notes than the chord being edited.
            loia::usize idx = loia::min(gc->grace_index(), grace_notes_.size());
            grace_notes_.insert(grace_notes_.begin() + idx, EngravingObject::dom_handle(gc));
            for (loia::usize i = idx; i < grace_notes_.size(); ++i) resolve(grace_notes_[i])->set_grace_index(i);
        } break;
        case ElementType::ARTICULATION:
        case ElementType::ORNAMENT:
        case ElementType::TAPPING: {
            Articulation *a = to_articulation(e);
            LOIA_DEBUG_ASSERT(!a->dom_id().is_null());
            const ArticulationId a_id = EngravingObject::dom_handle(a);
            if (a->layout_close_to_note()) {
                if (a->is_staccato()) {
                    // staccato is always the first articulation
                    articulations_.insert(articulations_.begin(), a_id);
                } else {
                    auto i = articulations_.begin();
                    while (i != articulations_.end() && resolve(*i)->layout_close_to_note()) {
                        i++;
                    }
                    articulations_.insert(i, a_id);
                }
            } else {
                articulations_.push_back(a_id);
            }
        } break;
        default: ChordRest::add_impl(e); return;
    }

    source_child_added(*this, e);

    e->added();
}

void Chord::remove_impl(EngravingItem *e) {
    before_write();
    if (!e) {
        return;
    }

    switch (e->type()) {
        case ElementType::NOTE: {
            Note *note = to_note(e);
            auto i = loia::find(notes_.begin(), notes_.end(), EngravingObject::dom_handle(note));
            if (i != notes_.end()) {
                notes_.erase(i);
                if (has_layout_data())
                    for (auto &group : mutldata()->parentheses) group.info.remove_note(note);
                note->disconnect_tied_notes();
                for (Spanner *s : note->spanner_back()) {
                    note->remove_spanner_back(s);
                }
                for (Spanner *s : note->spanner_for()) {
                    note->remove_spanner_for(s);
                }
                EditChord::remove_chord_parentheses(this, loia::Vec<Note *>::of(note));
            } else {
                LOGD("Chord::remove() note %p not found!", e);
            }
            if (source_object(*this) && voice() && measure() && note->visible()) {
                measure()->check_multi_voices(staff_idx());
            }
        } break;

        case ElementType::ARPEGGIO:
            if (span_arpeggio_ == arpeggio_) {
                span_arpeggio_ = {};
            }
            arpeggio_ = {};
            break;
        case ElementType::CHORD_BRACKET: remove_el(e); break;
        case ElementType::TREMOLO_TWOCHORD: set_tremolo_two_chord(nullptr); break;
        case ElementType::TREMOLO_SINGLECHORD: set_tremolo_single_chord(nullptr); break;
        case ElementType::CHORDLINE: remove_el(e); break;
        case ElementType::CHORD: {
            Chord *grace = to_chord(e);
            auto i = loia::find(grace_notes_.begin(), grace_notes_.end(), EngravingObject::dom_handle(grace));
            IF_ASSERT_FAILED(i != grace_notes_.end()) { break; }
            grace->set_grace_index(i - grace_notes_.begin());
            grace_notes_.erase(i);
            for (loia::usize idx = 0; idx < grace_notes_.size(); ++idx) resolve(grace_notes_[idx])->set_grace_index(idx);
        } break;
        case ElementType::ARTICULATION:
        case ElementType::ORNAMENT:
        case ElementType::TAPPING: {
            Articulation *a = to_articulation(e);
            if (!engrave::base::remove(articulations_, EngravingObject::dom_handle(a))) {
                LOGD("Chord::remove(): articulation not found");
            }
        } break;

        default: ChordRest::remove_impl(e); return;
    }

    source_child_removed(*this, e);

    e->removed();
}

double Chord::max_head_width() const {
    // determine max head width in chord
    double hw = 0;
    for (const Note *n : notes()) {
        double t = n->head_width();
        if (t > hw) {
            hw = t;
        }
    }
    return hw;
}

double Chord::up_pos_impl() const { return up_note()->pos().y(); }

double Chord::down_pos_impl() const { return down_note()->pos().y(); }

bool Chord::all_notes_tied_to_next() const {
    Chord *tied_chord = nullptr;
    for (Note *note : notes()) {
        if (!note->tie_for()) {
            return false;
        }

        Note *end_note = note->tie_for()->end_note();
        Chord *end_chord = end_note ? end_note->chord() : nullptr;
        if (!end_chord) {
            return false;
        }

        if (!tied_chord) {
            tied_chord = end_chord;
            continue;
        }

        if (end_chord != tied_chord) {
            return false;
        }
    }

    return true;
}

bool Chord::all_elements_invisible() const {
    bool visible_child = false;
    scan_elements_impl([&](const EngravingItem *child) {
        if (child != this && child->visible()) visible_child = true;
    });
    if (visible_child) return false;

    for (Chord *grace : grace_notes()) {
        if (!grace->all_elements_invisible()) {
            return false;
        }
    }

    return true;
}

void Chord::process_siblings(loia::FnRef<void(EngravingItem *)> func) const {
    if (Arpeggio *arp = arpeggio()) {
        func(arp);
    }
    if (TremoloTwoChord *t = tremolo_two_chord()) {
        func(t);
    }
    if (TremoloSingleChord *t = tremolo_single_chord()) {
        func(t);
    }
    for (Articulation *a : articulations()) {
        if (a) func(a);
    }
    for (Note *note : notes()) {
        if (note) func(note);
    }
    for (Chord *chord : grace_notes()) { // process grace notes last, needed for correct shape calculation
        if (chord) func(chord);
    }
}

void Chord::set_track_impl(track_idx_t val) {
    before_write();
    ChordRest::set_track_impl(val);
    if (has_layout_data()) {
        if (mutldata()->stem) mutldata()->stem->track = val;
        if (mutldata()->hook) mutldata()->hook->track = val;
        if (mutldata()->stem_slash) mutldata()->stem_slash->track = val;
    }
    process_siblings([val](EngravingItem *e) { e->set_track(val); });
}

bool Chord::should_combine_voice() const {
    return combine_voice() == AutoOnOff::ON || (combine_voice() == AutoOnOff::AUTO && style().style_b(Sid::COMBINE_VOICE));
}

bool Chord::combine_voice(const Chord *chord1, const Chord *chord2) {
    return chord1->should_combine_voice() && chord2->should_combine_voice();
}

void Chord::set_score_impl(Score *s) {
    Score *old_score = this->score();
    Score *resolver = old_score ? old_score : s;
    Arpeggio *arp = resolve_dom_handle(resolver, arpeggio_);
    TremoloTwoChord *ttc = resolve_dom_handle(resolver, tremolo_two_chord_);
    TremoloSingleChord *tsc = resolve_dom_handle(resolver, tremolo_single_chord_);
    ChordRest::set_score_impl(s);
    for (auto &info : note_parens_) {
        info.set_score(s);
    }
    if (arp) {
        arp->set_score(s);
    }
    if (ttc) {
        ttc->set_score(s);
    }
    if (tsc) {
        tsc->set_score(s);
    }
    for (ArticulationId id : articulations_) {
        if (Articulation *a = resolve_dom_handle(resolver, id)) {
            a->set_score(s);
        }
    }
    for (NoteId id : notes_) {
        if (Note *note = resolve_dom_handle(resolver, id)) {
            note->set_score(s);
        }
    }
    for (ChordId id : grace_notes_) {
        if (Chord *chord = resolve_dom_handle(resolver, id)) {
            chord->set_score(s);
        }
    }
}

Fraction Chord::end_tick_including_tied() const {
    const Chord *last_tied = this;
    while (last_tied) {
        const Chord *next = last_tied->next_tied_chord();
        if (next) {
            last_tied = next;
        } else {
            break;
        }
    }
    return last_tied->end_tick();
}

Chord *Chord::prev() {
    auto *cr = Navigation::prev_chord_rest(this);
    return cr && cr->is_chord() ? to_chord(cr) : nullptr;
}

const Chord *Chord::prev() const {
    auto *cr = Navigation::prev_chord_rest(this);
    return cr && cr->is_chord() ? to_chord(cr) : nullptr;
}

Chord *Chord::next() {
    auto *cr = Navigation::next_chord_rest(this);
    return cr && cr->is_chord() ? to_chord(cr) : nullptr;
}

const Chord *Chord::next() const {
    auto *cr = Navigation::next_chord_rest(this);
    return cr && cr->is_chord() ? to_chord(cr) : nullptr;
}

PointF Chord::hook_smufl_anchor() const {
    const HookData *h = hook();
    if (!h) {
        return PointF();
    }
    return sym_smufl_anchor(h->sym, up() ? SmuflAnchorId::STEM_UP_NW : SmuflAnchorId::STEM_DOWN_SW);
}

SymId ChordHookData::sym_id_for_index(int index, bool straight) {
    switch (index) {
        case 0: return SymId::NO_SYM;
        case 1: return straight ? SymId::FLAG8TH_UP_STRAIGHT : SymId::FLAG8TH_UP;
        case 2: return straight ? SymId::FLAG16TH_UP_STRAIGHT : SymId::FLAG16TH_UP;
        case 3: return straight ? SymId::FLAG32ND_UP_STRAIGHT : SymId::FLAG32ND_UP;
        case 4: return straight ? SymId::FLAG64TH_UP_STRAIGHT : SymId::FLAG64TH_UP;
        case 5: return straight ? SymId::FLAG128TH_UP_STRAIGHT : SymId::FLAG128TH_UP;
        case 6: return straight ? SymId::FLAG256TH_UP_STRAIGHT : SymId::FLAG256TH_UP;
        case 7: return straight ? SymId::FLAG512TH_UP_STRAIGHT : SymId::FLAG512TH_UP;
        case 8: return straight ? SymId::FLAG1024TH_UP_STRAIGHT : SymId::FLAG1024TH_UP;

        case -1: return straight ? SymId::FLAG8TH_DOWN_STRAIGHT : SymId::FLAG8TH_DOWN;
        case -2: return straight ? SymId::FLAG16TH_DOWN_STRAIGHT : SymId::FLAG16TH_DOWN;
        case -3: return straight ? SymId::FLAG32ND_DOWN_STRAIGHT : SymId::FLAG32ND_DOWN;
        case -4: return straight ? SymId::FLAG64TH_DOWN_STRAIGHT : SymId::FLAG64TH_DOWN;
        case -5: return straight ? SymId::FLAG128TH_DOWN_STRAIGHT : SymId::FLAG128TH_DOWN;
        case -6: return straight ? SymId::FLAG256TH_DOWN_STRAIGHT : SymId::FLAG256TH_DOWN;
        case -7: return straight ? SymId::FLAG512TH_DOWN_STRAIGHT : SymId::FLAG512TH_DOWN;
        case -8: return straight ? SymId::FLAG1024TH_DOWN_STRAIGHT : SymId::FLAG1024TH_DOWN;
        default: LOGE() << "No hook/flag for hook index: " << index; break;
    }

    return SymId::NO_SYM;
}

void Chord::resize_ledger_lines_to(loia::usize new_size) { resize_ledger_lines_to(new_size, ensure_layout_store()); }

void Chord::resize_ledger_lines_to(loia::usize new_size, rendering::score::LayoutDataStore &store) const {
    store.mut_data(*this)->ledger_lines.resize(new_size);
}

void Chord::set_beam_extension(double extension) { set_beam_extension(extension, ensure_layout_store()); }

void Chord::set_beam_extension(double extension, rendering::score::LayoutDataStore &store) const {
    if (StemData *s = mut_stem(store)) {
        auto *ld = store.mut_data(*this);
        double base_length = absolute_from_spatium(s->base_length);
        s->set_base_length(loia::max(Spatium::from_absolute(base_length + extension, spatium()), 0.0_sp));
        ld->default_stem_length = loia::max(ld->default_stem_length + extension, absolute_from_spatium(s->base_length));
    }
}

bool Chord::should_have_stem() const {
    const Staff *staff = this->staff();
    const StaffType *staff_type = staff ? staff->staff_type_for_element(this) : nullptr;

    return !no_stem_ && duration_type().has_stem() &&
           !(duration_type().type() == DurationType::V_HALF && staff_type && staff_type->is_tab_staff() &&
             staff_type->minim_style() == TablatureMinimStyle::NONE) &&
           !(measure() && measure()->stemless(staff_idx())) && !(staff_type && staff_type->is_tab_staff() && staff_type->stemless()) &&
           !(staff && staff->is_jianpu_staff(tick()));
}

bool Chord::should_have_hook() const { return should_have_stem() && duration_type().hooks() > 0 && !beam() && !tremolo_two_chord(); }

//    underBeam: true, if grace note is placed under a beam.

bool Chord::under_beam() const {
    if (note_type_ == NoteType::NORMAL) {
        return false;
    }
    const Chord *cr = to_chord(ownership_parent());
    const Beam *beam = cr->beam();
    if (!beam || !cr->beam()->up()) {
        return false;
    }
    loia::usize s = beam->rendered_elements().size();
    if (is_grace_before()) {
        if (beam->rendered_elements()[0] != cr) {
            return true;
        }
    }
    if (is_grace_after()) {
        if (beam->rendered_elements()[s - 1] != cr) {
            return true;
        }
    }
    return false;
}

void Chord::cmd_update_notes(AccidentalState *as, staff_idx_t staff_idx) {
    // TAB_STAFF is different, as each note has to be fretted
    // in the context of the all of the chords of the whole segment

    const Staff *st = staff();
    StaffGroup staff_group = st->staff_type_for_element(this)->group();
    if (staff_group == StaffGroup::TAB) {
        Fraction tick = this->tick();
        const StringData *string_data = origin_part()->string_data(tick, st->idx());
        for (Chord *ch : grace_notes()) {
            string_data->fret_chords(ch);
        }
        string_data->fret_chords(this);
        return;
    } else {
        // if not tablature, use instrument->useDrumset to set staffGroup (to allow pitched to unpitched in same staff)
        staff_group = origin_part()->instrument(this->tick())->use_drumset() ? StaffGroup::PERCUSSION : StaffGroup::STANDARD;
    }

    // PITCHED_ and PERCUSSION_STAFF can go note by note

    if (staff_group == StaffGroup::STANDARD) {
        const loia::Vec<Chord *> gnb(grace_notes_before());
        for (Chord *ch : gnb) {
            if (ch->v_staff_idx() != staff_idx) {
                continue;
            }
            loia::Vec<Note *> notes = ch->notes().to_vec(); // we need a copy!
            for (Note *note : notes) {
                note->update_accidental(as);
            }
            ch->sort_notes();
        }
        if (v_staff_idx() == staff_idx) {
            loia::Vec<Note *> lnotes = notes().to_vec(); // we need a copy!
            for (Note *note : lnotes) {
                if (note->tie_back_non_partial() && note->tpc() == note->tie_back()->start_note()->tpc()) {
                    // same pitch
                    if (note->accidental() && note->accidental()->role() == AccidentalRole::AUTO) {
                        // not courtesy
                        // TODO: remove accidental only if note is not
                        // on new system
                        score()->remove_element_linked(note->accidental());
                    }
                }
                note->update_accidental(as);
            }
            for (Articulation *art : articulations()) {
                if (!art->is_ornament()) {
                    continue;
                }
                Ornament *ornament = to_ornament(art);
                ornament->compute_notes_above_and_below(as);
            }
            for (Spanner *spanner : starting_spanners()) {
                if (spanner->is_trill()) {
                    Ornament *ornament = to_trill(spanner)->ornament();
                    if (ornament) {
                        ornament->set_ownership_parent(this);
                        ornament->compute_notes_above_and_below(as);
                    }
                }
            }
            sort_notes();
        }
        const loia::Vec<Chord *> gna(grace_notes_after());
        for (Chord *ch : gna) {
            if (ch->v_staff_idx() != staff_idx) {
                continue;
            }
            loia::Vec<Note *> notes = ch->notes().to_vec(); // we need a copy!
            for (Note *note : notes) {
                note->update_accidental(as);
            }
            ch->sort_notes();
        }
    } else if (staff_group == StaffGroup::PERCUSSION) {
        const Instrument *instrument = origin_part()->instrument(this->tick());
        const Drumset *drumset = instrument->drumset();
        if (!drumset) {
            LOGW("no drumset");
        }
        update_percussion_notes(this, drumset);
        sort_notes();
    }
}

PointF Chord::page_pos_impl() const {
    if (!is_grace()) {
        return EngravingItem::page_pos_impl();
    }

    PointF p(pos());
    if (!ownership_parent()) {
        return p;
    }
    p.rx() = page_x();

    const Chord *pc = to_chord(ownership_parent());
    System *system = pc->segment()->system();
    if (!system) {
        return p;
    }
    p.ry() += system->staff_ypage(v_staff_idx()) + staff_offset_y();
    return p;
}

void Chord::scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const {
    for (Articulation *a : articulations()) {
        if (a) a->scan_elements(func);
    }
    if (Arpeggio *arp = arpeggio()) {
        func(arp);
    }
    if (TremoloTwoChord *t = tremolo_two_chord(); t && (tremolo_chord_type() != TremoloChordType::TREMOLO_SECOND_CHORD)) {
        func(t);
    }
    if (TremoloSingleChord *t = tremolo_single_chord()) {
        func(t);
    }
    for (Note *note : notes()) {
        if (note) note->scan_elements(func);
    }
    for (Chord *chord : grace_notes()) {
        if (chord) chord->scan_elements(func);
    }
    for (EngravingItem *e : el()) {
        if (e) e->scan_elements(func);
    }

    ChordRest::scan_elements_impl(func);
}

const loia::Vec<Chord::ParenthesisGroup> &Chord::layout_parentheses() const {
    static const loia::Vec<ParenthesisGroup> empty;
    return has_layout_data() ? ldata()->parentheses : empty;
}

const Chord::ParenthesisGroup *Chord::layout_parenthesis_group(const Note *note) const {
    for (const auto &group : layout_parentheses())
        if (group.info.contains(note)) return &group;
    return nullptr;
}

const NoteParenthesisInfo *Chord::matching_parenthesis_group(const NoteParenthesisInfo &group) const {
    const auto group_notes = group.notes();
    for (loia::usize i = note_parens_.size(); i-- > 0;) {
        const NoteParenthesisInfo &info = note_parens_[i];
        const auto notes = info.notes();
        if (!notes.empty() && notes.size() == group_notes.size() &&
            loia::all_of(group_notes.begin(), group_notes.end(), [&](const Note *note) {
                return loia::any_of(notes.begin(), notes.end(),
                                    [&](const Note *candidate) { return candidate == note || note->is_linked(candidate); });
            }))
            return &info;
    }
    return nullptr;
}

loia::usize Chord::parenthesis_group_index(const NoteParenthesisInfo *info) const {
    if (info && info >= note_parens_.data() && info < note_parens_.data() + note_parens_.size()) {
        return static_cast<loia::usize>(info - note_parens_.data());
    }
    return note_parens_.size();
}

const NoteParenthesisInfo *Chord::find_note_parenthesis_info(const Note *note) const {
    for (const NoteParenthesisInfo &info : note_parens_) {
        if (info.contains(note)) {
            return &info;
        }
    }

    DO_ASSERT("Parentheses are not in chord");
    return nullptr;
}

void Chord::add_note_parenthesis_info(NoteParenthesisInfo note_paren_info) {
    before_write();
    if (!note_paren_info.score()) {
        note_paren_info.set_score(score());
    }
    for (auto role : loia::Array{AuthoredChildRole::PAREN_LEFT, AuthoredChildRole::PAREN_RIGHT}) {
        const AuthoredChildKey key{role, static_cast<loia::u32>(note_parens_.size()), 0, 1};
        if (!authored_overrides.carrier(key))
            authored_overrides.set_carrier({key, ElementType::PARENTHESIS, master_score()->eid_register()->new_eid(false)});
    }
    note_parens_.push_back(loia::move(note_paren_info));
}

void Chord::remove_note_parenthesis_info(const NoteParenthesisInfo *note_paren_info) {
    if (note_parens_.empty() || !note_paren_info) {
        return;
    }

    const loia::usize index = parenthesis_group_index(note_paren_info);
    if (index < note_parens_.size()) {
        before_write();
        const auto grouped = [](const auto &entry) {
            return entry.child.subordinal == 1 &&
                   (entry.child.role == AuthoredChildRole::PAREN_LEFT || entry.child.role == AuthoredChildRole::PAREN_RIGHT);
        };
        authored_overrides.edit_entries().erase_if([&](const auto &entry) { return grouped(entry) && entry.child.ordinal == index; });
        authored_overrides.edit_carriers().erase_if([&](const auto &entry) { return grouped(entry) && entry.child.ordinal == index; });
        for (auto &entry : authored_overrides.edit_entries())
            if (grouped(entry) && entry.child.ordinal > index) --entry.child.ordinal;
        for (auto &entry : authored_overrides.edit_carriers())
            if (grouped(entry) && entry.child.ordinal > index) --entry.child.ordinal;
        note_parens_.erase(note_parens_.begin() + index);
    }
}

void Chord::add_note_to_parenthesis_info(Note *note, NoteParenthesisInfo *note_paren_info) {
    before_write();

    if (!note_paren_info) {
        return;
    }

    note_paren_info->insert_note(note);
}

void Chord::remove_note_from_parenthesis_info(Note *note, const NoteParenthesisInfo *group) {
    before_write();
    const auto index = parenthesis_group_index(group);
    if (index < note_parens_.size()) note_parens_[index].remove_note(note);
}

//   @note Now every related to chord element has it's own "PLAY" property,
//         However, there is no way to control these properties outside the scope of the chord since the new Properties panel.
//         So we'll use a chord as a proxy entity for "PLAY" property handling

bool Chord::is_chord_playable() const {
    if (!notes_.empty()) {
        Note *first = resolve(notes_.front());
        if (first->is_pre_bend_or_dive_start()) {
            return false;
        }

        return first->get_property(Pid::PLAY).to_bool();
    } else if (tremolo_two_chord()) {
        return tremolo_two_chord()->get_property(Pid::PLAY).to_bool();
    } else if (tremolo_single_chord()) {
        return tremolo_single_chord()->get_property(Pid::PLAY).to_bool();
    } else if (Arpeggio *arp = arpeggio()) {
        return arp->get_property(Pid::PLAY).to_bool();
    }

    return false;
}

void Chord::set_is_chord_playable(const bool is_playable) {
    before_write();
    for (Note *note : notes()) {
        note->change_property(Pid::PLAY, is_playable);
    }

    if (Arpeggio *arp = arpeggio()) {
        arp->change_property(Pid::PLAY, is_playable);
    }

    if (tremolo_two_chord()) {
        tremolo_two_chord()->change_property(Pid::PLAY, is_playable);
    }

    if (tremolo_single_chord()) {
        tremolo_single_chord()->change_property(Pid::PLAY, is_playable);
    }

    trigger_layout();
}

Note *Chord::find_note(int pitch, int skip) const {
    for (Note *n : notes()) {
        if (n->pitch() == pitch) {
            if (skip == 0) {
                return n;
            } else {
                --skip;
            }
        }
    }
    return 0;
}

void Chord::change_span_arpeggio(Arpeggio *a) {
    before_write();
    if (authored_span_arpeggio() == a) {
        return;
    }

    // TODO: change arpeggio for links
    apply_change_span_arpeggio(this, a);
}

ChordLine *Chord::chord_line() const {
    for (EngravingItem *item : el()) {
        if (item && item->is_chord_line()) {
            return to_chord_line(item);
        }
    }

    return nullptr;
}

void Chord::set_color_impl(const Color &color) {
    before_write();
    ChordRest::set_color_impl(color);

    for (Note *note : notes()) {
        note->change_property(Pid::COLOR, PropertyValue::from_value(color));
    }
}

void Chord::set_stem_direction(DirectionV d) {
    before_write();
    stem_direction_ = d;
}

void Chord::local_spatium_changed_impl(double old_value, double new_value) {
    ChordRest::local_spatium_changed_impl(old_value, new_value);
    for (EngravingItem *e : grace_notes()) {
        e->local_spatium_changed(old_value, new_value);
    }
    if (Arpeggio *arp = arpeggio()) {
        arp->local_spatium_changed(old_value, new_value);
    }

    if (TremoloSingleChord *t = tremolo_single_chord()) {
        t->local_spatium_changed(old_value, new_value);
    } else if (TremoloTwoChord *t = tremolo_two_chord(); t && (tremolo_chord_type() != TremoloChordType::TREMOLO_SECOND_CHORD)) {
        t->local_spatium_changed(old_value, new_value);
    }

    for (EngravingItem *e : articulations()) {
        e->local_spatium_changed(old_value, new_value);
    }
    for (Note *note : notes()) {
        note->local_spatium_changed(old_value, new_value);
    }
}

PropertyValue Chord::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::NO_STEM: return no_stem();
        case Pid::SHOW_STEM_SLASH: return show_stem_slash();
        case Pid::STEM_DIRECTION: return PropertyValue::from_value<DirectionV>(stem_direction());
        case Pid::PLAY: return is_chord_playable();
        case Pid::COMBINE_VOICE: return PropertyValue::from_value<AutoOnOff>(combine_voice());
        case Pid::VISIBLE: return true; // Chord cannot be set invisible, only its elements can
        default: return ChordRest::get_property_impl(property_id);
    }
}

PropertyValue Chord::property_default_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::NO_STEM: return false;
        case Pid::SHOW_STEM_SLASH: return note_type() == NoteType::ACCIACCATURA;
        case Pid::STEM_DIRECTION: return PropertyValue::from_value<DirectionV>(DirectionV::AUTO);
        case Pid::PLAY: return true;
        case Pid::COMBINE_VOICE: return AutoOnOff::AUTO;
        default: return ChordRest::property_default_impl(property_id);
    }
}

bool Chord::set_property_impl(Pid property_id, const PropertyValue &v) {
    before_write();
    switch (property_id) {
        case Pid::NO_STEM: set_no_stem(v.to_bool()); break;
        case Pid::SHOW_STEM_SLASH: request_show_stem_slash(v.to_bool()); break;
        case Pid::STEM_DIRECTION: set_stem_direction(v.value<DirectionV>()); break;
        case Pid::PLAY: set_is_chord_playable(v.to_bool()); break;
        case Pid::COMBINE_VOICE: set_combine_voice(v.value<AutoOnOff>()); break;
        default: return ChordRest::set_property_impl(property_id, v);
    }
    trigger_layout();
    return true;
}

Articulation *Chord::has_articulation(const Articulation *aa) const {
    for (Articulation *a : articulations()) {
        if (a->type() == aa->type() && a->canonical_subtype() == aa->canonical_subtype()) {
            return a;
        }
    }
    return 0;
}

Tapping *Chord::tapping() const {
    loia::Vec<Tapping *> tappings;
    tappings.reserve(1);
    for (Articulation *a : articulations()) {
        if (a->is_tapping()) {
            tappings.push_back(to_tapping(a));
        }
    }
    DO_ASSERT(tappings.size() <= 1);

    return tappings.size() > 0 ? tappings.front() : nullptr;
}

void Chord::update_articulations(const loia::FlatSet<SymId> &new_articulation_ids, ArticulationsUpdateMode update_mode) {
    Articulation *staccato = nullptr;
    Articulation *accent = nullptr;
    Articulation *marcato = nullptr;
    Articulation *tenuto = nullptr;
    ArticulationAnchor overall_anchor = ArticulationAnchor::AUTO;
    bool mixed_directions = false;
    if (!articulations_.empty()) {
        loia::Vec<Articulation *> artics_to_remove;
        // split all articulations
        for (Articulation *artic : articulations().to_vec()) {
            if (!artic->is_double()) {
                continue;
            }
            const SymId sym_vals[] = {artic->sym_id()};
            auto split_syms = split_articulations(loia::FlatSet<SymId>::from_span(sym_vals));
            for (const SymId &id : split_syms) {
                Articulation *new_articulation = Factory::create_articulation(this);
                new_articulation->set_sym_id(id);
                new_articulation->set_anchor(artic->anchor());
                new_articulation->set_property_flags(Pid::ARTICULATION_ANCHOR, artic->property_flags(Pid::ARTICULATION_ANCHOR));
                if (!has_articulation(new_articulation)) {
                    EditChord::toggle_articulation(score(), this, new_articulation);
                } else {
                    delete new_articulation;
                }
            }
            artics_to_remove.push_back(artic);
        }
        for (Articulation *artic : artics_to_remove) {
            score()->remove_element_linked(artic);
        }
        // now we have guaranteed no more combined artics
        // take an inventory of which articulations are already present
        for (Articulation *artic : articulations()) {
            PropertyFlags pf = artic->property_flags(Pid::ARTICULATION_ANCHOR);
            if (!mixed_directions && pf == PropertyFlags::UNSTYLED && artic->anchor() != ArticulationAnchor::AUTO) {
                if (overall_anchor != ArticulationAnchor::AUTO && artic->anchor() != overall_anchor) {
                    mixed_directions = true;
                    overall_anchor = ArticulationAnchor::AUTO;
                } else {
                    overall_anchor = artic->anchor();
                }
            }
            if (artic->is_staccato()) {
                staccato = artic;
            } else if (artic->is_accent()) {
                accent = artic;
            } else if (artic->is_marcato()) {
                marcato = artic;
            } else if (artic->is_tenuto()) {
                tenuto = artic;
            }
        }
    }
    loia::FlatSet<SymId> new_artics;
    // get symbol id's for correct direction
    for (const SymId &id : new_articulation_ids) {
        if (id == SymId::ARTIC_ACCENT_ABOVE || id == SymId::ARTIC_ACCENT_BELOW) {
            if (marcato && update_mode == ArticulationsUpdateMode::INSERT) {
                // adding an accent, which replaces marcato
                score()->remove_element_linked(marcato);
            }
        } else if (id == SymId::ARTIC_MARCATO_ABOVE || id == SymId::ARTIC_MARCATO_BELOW) {
            if (accent && update_mode == ArticulationsUpdateMode::INSERT) {
                // adding a marcato, which replaces accent
                score()->remove_element_linked(accent);
            }
        }
        new_artics.insert(id);
    }

    // newArtics now contains the articulations in the correct direction
    if (update_mode == ArticulationsUpdateMode::REMOVE) {
        // remove articulations from _articulations that are found in newArtics
        for (const SymId &id : new_artics) {
            switch (id) {
                case SymId::ARTIC_ACCENT_ABOVE:
                case SymId::ARTIC_ACCENT_BELOW:
                    score()->remove_element_linked(accent);
                    accent = nullptr;
                    break;
                case SymId::ARTIC_MARCATO_ABOVE:
                case SymId::ARTIC_MARCATO_BELOW:
                    score()->remove_element_linked(marcato);
                    marcato = nullptr;
                    break;
                case SymId::ARTIC_TENUTO_ABOVE:
                case SymId::ARTIC_TENUTO_BELOW:
                    score()->remove_element_linked(tenuto);
                    tenuto = nullptr;
                    break;
                case SymId::ARTIC_STACCATO_ABOVE:
                case SymId::ARTIC_STACCATO_BELOW:
                    score()->remove_element_linked(staccato);
                    staccato = nullptr;
                    break;
                default: break;
            }
        }
    } else {
        // add articulations from newArtics that are not found in articulations_
        for (const SymId &id : new_artics) {
            Articulation *new_articulation = Factory::create_articulation(this);
            new_articulation->set_sym_id(id);
            if (overall_anchor != ArticulationAnchor::AUTO) {
                new_articulation->set_anchor(overall_anchor);
                new_articulation->set_property_flags(Pid::ARTICULATION_ANCHOR, PropertyFlags::UNSTYLED);
            }
            if (!has_articulation(new_articulation)) {
                EditChord::toggle_articulation(score(), this, new_articulation);
            } else {
                delete new_articulation;
            }
        }
    }
}

void Chord::reset_impl() {
    before_write();
    change_property(Pid::STEM_DIRECTION, DirectionV::AUTO);
    ChordRest::reset_impl();
}

bool Chord::slash() const {
    const Note *n = up_note();
    return n->fixed();
}

void Chord::set_slash(bool flag, bool stemless) {
    before_write();
    int line = 0;
    NoteHeadGroup head = NoteHeadGroup::HEAD_SLASH;

    if (!flag) {
        // restore to normal
        change_property(Pid::NO_STEM, false);
        change_property(Pid::SMALL, false);
        change_property(Pid::OFFSET, PointF());
        for (Note *n : notes()) {
            n->reset_property_linked(Pid::HEAD_GROUP);
            n->change_property(Pid::FIXED, false);
            n->change_property(Pid::FIXED_LINE, 0);
            n->change_property(Pid::PLAY, true);
            EditVisibility::change_dots_visible(n, dots(), true);
            n->change_property(Pid::VISIBLE, true);
            if (staff()->is_drum_staff(tick())) {
                const Drumset *ds = origin_part()->instrument(tick())->drumset();
                int pitch = n->pitch();
                if (ds && ds->is_valid(pitch)) {
                    change_property(Pid::STEM_DIRECTION, ds->stem_direction(pitch));
                }
            }
        }
        return;
    }

    // make stemless if asked
    if (stemless) {
        change_property(Pid::NO_STEM, true);
        change_property(Pid::BEAM_MODE, BeamMode::NONE);
    }

    const StaffType *staff_type = this->staff_type();

    // voice-dependent attributes - line, size, offset, head
    if (track() % ::engrave::score::voices < 2) {
        // use middle line
        line = staff_type->middle_line();
        change_property(Pid::STEM_DIRECTION, PropertyValue::from_value<DirectionV>(DirectionV::DOWN));
    } else {
        // set small
        change_property(Pid::SMALL, true);
        // set outside the staff
        double y = 0.0;
        if (track() % 2) {
            line = staff_type->bottom_line() + 1;
            y = 0.5 * spatium();
            change_property(Pid::STEM_DIRECTION, PropertyValue::from_value<DirectionV>(DirectionV::DOWN));
        } else {
            line = -1;
            if (!staff_type->is_drum_staff()) {
                y = -0.5 * spatium();
            }
            change_property(Pid::STEM_DIRECTION, PropertyValue::from_value<DirectionV>(DirectionV::UP));
        }
        // for non-drum staves, add an additional offset
        // for drum staves, no offset, but use normal head
        if (!staff_type->is_drum_staff()) {
            mutldata()->move_y(y);
        } else {
            head = NoteHeadGroup::HEAD_NORMAL;
        }
    }

    loia::usize ns = notes_.size();
    for (loia::usize i = 0; i < ns; ++i) {
        Note *n = resolve(notes_[i]);
        n->change_property(Pid::HEAD_GROUP, head);
        n->change_property(Pid::FIXED, true);
        n->change_property(Pid::FIXED_LINE, line);
        n->change_property(Pid::PLAY, false);
        // hide all but first notehead
        if (i) {
            EditVisibility::change_dots_visible(n, dots(), false);
            n->change_property(Pid::VISIBLE, false);
        }
    }
}

bool Chord::ends_note_anchored_line() const {
    for (const Note *note : notes()) {
        for (const Spanner *sp : note->spanner_back()) {
            if (sp->is_glissando() || sp->is_guitar_bend() || (sp->is_note_line() && to_note_line(sp)->enforce_min_length())) {
                return true;
            }
        }
    }
    return false;
}

//    - this is normally called after cloning a chord to tie a note over the barline
//    - there is no special undo handling; the assumption is that undo will simply remove the cloned chord
//    - two note tremolos are converted into simple notes
//    - single note tremolos are optionally retained

void Chord::remove_markings_impl(bool keep_tremolo) {
    before_write();
    if (TremoloSingleChord *t = tremolo_single_chord(); t && !keep_tremolo) {
        remove(t);
    }

    if (TremoloTwoChord *t = tremolo_two_chord(); t && !keep_tremolo) {
        remove(t);
    }

    if (arpeggio()) {
        remove(arpeggio());
    }

    if (span_arpeggio_) {
        span_arpeggio_ = {};
    }

    // Detach before deleting: the source registry reads each grace chord it is told about.
    const loia::Vec<Chord *> graces = grace_notes().to_vec();
    remove_all_grace_notes();
    engrave::base::delete_all(graces);
    {
        loia::Vec<ArticulationId> owned = loia::move(articulations_);
        articulations_.clear();
        for (ArticulationId id : owned) {
            delete resolve(id);
        }
    }
    for (Note *n : notes()) {
        for (EngravingItem *e : n->el().to_vec()) {
            n->remove(e);
        }
    }
}

//   returns the INTRINSIC mag of the chord (i.e. NOT scaled
//   by staff size)

double Chord::intrinsic_mag_impl() const {
    double m = 1.0;
    if (is_small()) {
        m *= style().style_d(Sid::SMALL_NOTE_MAG);
    }
    if (note_type_ != NoteType::NORMAL) {
        bool tab_grace_size_exception =
            staff_type()->is_tab_staff() && is_pre_bend_or_grace_bend_start() && !style().style_b(Sid::USE_CUE_SIZE_FRET_FOR_GRACE_BENDS);
        if (!tab_grace_size_exception) {
            m *= style().style_d(Sid::GRACE_NOTE_MAG);
        }
    }
    return m;
}

double Chord::mag_impl() const {
    const Staff *st = staff();
    return (st ? st->staff_mag(this) : 1.0) * intrinsic_mag_impl();
}

void GraceNotesView::Iterator::skip_unmatched() {
    while (index < source->size()) {
        const Chord *chord = **this;
        const NoteType type = chord->note_type();
        LOIA_DEBUG_ASSERT(type != NoteType::NORMAL && type != NoteType::INVALID);
        const bool matches =
            after ?
                bool(type & (NoteType::GRACE8_AFTER | NoteType::GRACE16_AFTER | NoteType::GRACE32_AFTER)) :
                bool(type & (NoteType::ACCIACCATURA | NoteType::APPOGGIATURA | NoteType::GRACE4 | NoteType::GRACE16 | NoteType::GRACE32));
        if (matches && (!filter_unplayable || chord->is_chord_playable())) {
            return;
        }
        ++index;
    }
}

GraceNotesView::Iterator &GraceNotesView::Iterator::operator++() {
    ++index;
    skip_unmatched();
    return *this;
}

Chord *GraceNotesView::back() const {
    Chord *last = nullptr;
    for (Chord *chord : *this) {
        last = chord;
    }
    LOIA_DEBUG_ASSERT(last);
    return last;
}

Chord *GraceNotesView::at(loia::usize index) const {
    for (Chord *chord : *this) {
        if (index-- == 0) {
            return chord;
        }
    }
    loia::panic("grace note index");
}

GraceNotesView Chord::grace_notes_before(bool filter_unplayable) const { return {score_, &grace_notes_, false, filter_unplayable}; }

GraceNotesView Chord::grace_notes_after(bool filter_unplayable) const { return {score_, &grace_notes_, true, filter_unplayable}; }

void Chord::remove_all_grace_notes() {
    before_write();
    for (Chord *grace : grace_notes()) source_child_removed(*this, grace);
    grace_notes_.clear();
}

Chord *Chord::grace_note_at(loia::usize idx) const {
    if (idx >= grace_notes_.size()) {
        return nullptr;
    }

    return resolve(grace_notes_[idx]);
}

//   returns a list containing all grace notes (chords) attached to the main chord and the main chord itself, in order
loia::Vec<Chord *> Chord::all_grace_chords_of_main_chord() {
    Chord *main_chord = is_grace() ? to_chord(ownership_parent()) : this;
    loia::Vec<Chord *> chords;
    for (Chord *c : main_chord->grace_notes_before()) {
        chords.push_back(c);
    }
    chords.push_back(main_chord);
    for (Chord *c : main_chord->grace_notes_after()) {
        chords.push_back(c);
    }
    return chords;
}

void Chord::set_show_stem_slash_in_advance() {
    before_write();
    if (note_type_ == NoteType::NORMAL) {
        return;
    }
    if (is_grace_before()) {
        const auto grace_before = to_chord(ownership_parent())->grace_notes_before();
        Chord *grace = grace_before.empty() ? nullptr : grace_before.front();
        if (grace && grace->beam_mode() != BeamMode::NONE && grace->beam_mode() != BeamMode::BEGIN) {
            grace->request_show_stem_slash(show_stem_slash());
        }
    }
    if (is_grace_after()) {
        const auto grace_after = to_chord(ownership_parent())->grace_notes_after();
        Chord *grace = grace_after.empty() ? nullptr : grace_after.back();
        if (grace && grace->beam_mode() != BeamMode::NONE) {
            grace->request_show_stem_slash(show_stem_slash());
        }
    }
}

void Chord::request_show_stem_slash(bool show) {
    if (note_type_ == NoteType::NORMAL) {
        return;
    }
    set_show_stem_slash(show);
    if (!ownership_parent() || !ownership_parent()->is_chord()) return;
    for (auto *peer : compute_beam_group(*this)) {
        if (peer != this && peer->is_chord()) to_chord(peer)->set_show_stem_slash(show);
    }
}

void Chord::sort_notes() {
    before_write();
    loia::stable_sort(notes_.begin(), notes_.end(), [this](NoteId a, NoteId b) noexcept { return note_is_before(resolve(a), resolve(b)); });
}

//    Return next chord if all notes in this chord are tied to it.
//    Set backwards=true to return the previous chord instead.
//
//    Note: the next chord might have extra notes that are not tied
//    back to this one. Set sameSize=true to return 0 in this case.

Chord *Chord::next_tied_chord(bool backwards, bool same_size) const {
    Segment *next_seg = backwards ? segment()->prev1(SegmentType::CHORD_REST) : segment()->next1(SegmentType::CHORD_REST);
    if (!next_seg) {
        return 0;
    }
    ChordRest *next_cr = next_seg->next_chord_rest(track(), backwards);
    if (!next_cr || !next_cr->is_chord()) {
        return 0;
    }
    Chord *next = to_chord(next_cr);
    if (same_size && notes().size() != next->notes().size()) {
        return 0; // sizes don't match so some notes can't be tied
    }
    if (tuplet() != next->tuplet()) {
        return 0; // next chord belongs to a different tuplet
    }
    for (Note *n : notes()) {
        Tie *tie = backwards ? n->tie_back() : n->tie_for();
        if (!tie) {
            return 0; // not tied
        }
        Note *nn = backwards ? tie->start_note() : tie->end_note();
        if (!nn || nn->chord() != next) {
            return 0; // tied to note in wrong voice, or tied over rest
        }
    }
    return next; // all notes in this chord are tied to notes in next chord
}

void Chord::set_note_type(NoteType t) {
    before_write();
    note_type_ = t;
    set_property(Pid::SHOW_STEM_SLASH, property_default(Pid::SHOW_STEM_SLASH));
}

void Chord::to_grace_after() {
    switch (note_type()) {
        case NoteType::APPOGGIATURA: set_note_type(NoteType::GRACE8_AFTER); break;
        case NoteType::GRACE16: set_note_type(NoteType::GRACE16_AFTER); break;
        case NoteType::GRACE32: set_note_type(NoteType::GRACE32_AFTER); break;
        default: break;
    }
}

bool Chord::is_pre_bend_or_grace_bend_start() const {
    if (!is_grace()) {
        return false;
    }

    for (const Note *note : notes()) {
        GuitarBend *gb = note->bend_for();
        if (gb && (gb->bend_type() == GuitarBendType::PRE_BEND || gb->bend_type() == GuitarBendType::GRACE_NOTE_BEND ||
                   gb->bend_type() == GuitarBendType::PRE_DIVE)) {
            return true;
        }
    }

    return false;
}

bool Chord::is_grace_bend_end() const {
    if (is_grace() || grace_notes_.empty()) {
        return false;
    }

    for (const Note *note : notes()) {
        GuitarBend *bend_back = note->bend_back();
        if (bend_back && bend_back->bend_type() == GuitarBendType::GRACE_NOTE_BEND) {
            return true;
        }
    }

    return false;
}

void Chord::set_is_trill_cue_note(bool v) {
    before_write();
    is_trill_cue_note_ = v;
}

TremoloChordType Chord::tremolo_chord_type() const {
    if (TremoloTwoChord *t = tremolo_two_chord()) {
        const ChordId self_id = dom_handle<Chord>();
        if (t->chord1_id() == self_id) {
            return TremoloChordType::TREMOLO_FIRST_CHORD;
        } else if (t->chord2_id() == self_id) {
            return TremoloChordType::TREMOLO_SECOND_CHORD;
        } else {
            ASSERT_X("Chord::tremoloChordType(): inconsistency");
        }
    } else if (tremolo_single_chord()) {
        return TremoloChordType::TREMOLO_SINGLE;
    }

    return TremoloChordType::TREMOLO_NONE;
}

void Chord::change_property_impl(Pid id, const PropertyValue &new_value, PropertyFlags ps) {
    before_write();
    if (id == Pid::VISIBLE) {
        for (auto role : loia::Array{AuthoredChildRole::STEM, AuthoredChildRole::HOOK, AuthoredChildRole::STEM_SLASH})
            EditVisibility::change_chord_child_visible(this, role, new_value.to_bool());
        process_siblings([=](EngravingItem *element) { element->change_property(id, new_value, ps); });
    }

    ChordRest::change_property_impl(id, new_value, ps);
}

loia::FlatSet<SymId> Chord::articulation_symbol_ids() const {
    loia::FlatSet<SymId> result;
    for (const Articulation *artic : articulations()) {
        result.insert(artic->sym_id());
    }

    return result;
}

void Chord::style_changed_impl() {
    auto update_elements_style = [this](const EngravingItem *e) {
        if (EngravingItem *mut = score()->resolve(ItemId{e->dom_id()})) mut->style_changed();
    };
    scan_elements(update_elements_style);
}

void Chord::compute_kerning_exceptions() { compute_kerning_exceptions(ensure_layout_store()); }

void Chord::compute_kerning_exceptions(rendering::score::LayoutDataStore &store) const {
    auto *ld = store.mut_data(*this);
    ld->allow_kerning_above = true;
    ld->allow_kerning_below = true;
    for (const Articulation *art : articulations()) {
        if (art->up()) {
            ld->allow_kerning_above = false;
        } else {
            ld->allow_kerning_below = false;
        }
    }
    if ((ld->start_end_slurs.start_up || ld->start_end_slurs.end_up) && !ld->up) {
        ld->allow_kerning_above = false;
    }
    if ((ld->start_end_slurs.start_down || ld->start_end_slurs.end_down) && ld->up) {
        ld->allow_kerning_below = false;
    }
}

Ornament *Chord::find_ornament(bool for_playback) const {
    for (Articulation *art : articulations()) {
        if (art->is_ornament()) {
            return to_ornament(art);
        }
    }
    for (SpannerId sp_id : starting_spanners_) {
        if (sp_id.type() != ElementType::TRILL) {
            continue;
        }
        if (Spanner *spanner = resolve(sp_id)) {
            return to_trill(spanner)->ornament();
        }
    }
    if (for_playback) {
        // TODO: cleanup.
        // We shouldn't do this kind of special cases, and the DOM shouldn't know anything about playback.
        // This should be in a different function that returns the ornament from the Trill ending on this chord. [MS]
        for (SpannerId sp_id : ending_spanners_) {
            if (sp_id.type() != ElementType::TRILL) {
                continue;
            }
            if (Spanner *spanner = resolve(sp_id)) {
                return to_trill(spanner)->ornament();
            }
        }
    }
    return nullptr;
}

Note *Chord::first_grace_or_note() const {
    const auto grace_notes_before = this->grace_notes_before();
    if (!grace_notes_before.empty()) {
        if (Chord *grace_notes_before_first_chord = grace_notes_before.front()) {
            return grace_notes_before_first_chord->notes().front();
        }
    }

    return this->notes().back();
}

loia::SmallVec<Spanner *, 4> Chord::starting_spanners() const {
    loia::SmallVec<Spanner *, 4> result;
    for (SpannerId id : starting_spanners_) {
        if (Spanner *sp = resolve(id)) {
            result.push_back(sp);
        }
    }
    return result;
}

loia::SmallVec<Spanner *, 4> Chord::ending_spanners() const {
    loia::SmallVec<Spanner *, 4> result;
    for (SpannerId id : ending_spanners_) {
        if (Spanner *sp = resolve(id)) {
            result.push_back(sp);
        }
    }
    if (!LayoutReadBarrier::active() && is_layout_data_current()) {
        if (const auto *ld = ldata(); ld->span_links) {
            for (SpannerId id : ld->span_links->layout_ending_spanners) {
                if (ending_spanners_.contains(id)) continue;
                if (Spanner *sp = resolve(id)) {
                    const EngravingItem *ee = sp->end_element();
                    if (!ee && sp->is_slur()) ee = sp->find_end_chord();
                    if (ee == this) {
                        result.push_back(sp);
                    }
                }
            }
        }
    }
    return result;
}

void Chord::add_starting_spanner(Spanner *spanner) {
    before_write();
    if (!spanner) return;
    LOIA_DEBUG_ASSERT(!spanner->dom_id().is_null());
    starting_spanners_.insert(SpannerId{spanner->dom_id()});
}

void Chord::remove_starting_spanner(Spanner *spanner) {
    before_write();
    if (!spanner || spanner->dom_id().is_null()) return;
    starting_spanners_.erase(SpannerId{spanner->dom_id()});
}

void Chord::add_ending_spanner(Spanner *spanner) {
    before_write();
    if (!spanner) return;
    LOIA_DEBUG_ASSERT(!spanner->dom_id().is_null());
    ending_spanners_.insert(SpannerId{spanner->dom_id()});
}

void Chord::add_layout_ending_spanner(Spanner *spanner) { add_layout_ending_spanner(spanner, ensure_layout_store()); }

void Chord::add_layout_ending_spanner(const Spanner *spanner, rendering::score::LayoutDataStore &store) const {
    if (!spanner || spanner->dom_id().is_null()) return;
    const SpannerId id{spanner->dom_id()};
    if (ending_spanners_.contains(id)) return;
    auto &extra = store.mut_data(*this)->span_links.ensure().layout_ending_spanners;
    if (!engrave::base::contains(extra, id)) {
        extra.push_back(id);
    }
}

void Chord::remove_ending_spanner(Spanner *spanner) {
    before_write();
    if (!spanner || spanner->dom_id().is_null()) return;
    ending_spanners_.erase(SpannerId{spanner->dom_id()});
}

// GRACE NOTES

void GraceNotesGroup::set_pos(double x, double y) {
    pos_value = PointF(x, y);
    for (Chord *chord : *this) {
        chord->mutldata()->move(PointF(x, y));
    }
}

void GraceNotesGroup::add_to_shape(rendering::score::LayoutDataStore &store) {
    if (!empty()) {
        appended_segment_value->mark_pre_appended_shapes(store);
    }
    for (const Chord *grace : *this) {
        const PointF y_offset = grace->staff_offset();
        staff_idx_t staff_idx = grace->staff_idx();
        staff_idx_t v_staff_idx = grace->v_staff_idx();
        Shape &s = appended_segment_value->staff_shape(staff_idx, store);
        s.add(grace->shape(LdAccess::PASS).translate(grace->pos() + y_offset));
        if (v_staff_idx != staff_idx) {
            // Cross-staff grace notes add their shape to both the origin and the destination staff
            Shape &s2 = appended_segment_value->staff_shape(v_staff_idx, store);
            s2.add(grace->shape().translate(grace->pos() + y_offset));
        }
    }
}

void GraceNotesGroup::add_to_shape() {
    if (empty()) {
        return;
    }
    if (auto *store = front()->score()->layout_data_store()) {
        add_to_shape(*store);
    }
}
} // namespace engrave::score
