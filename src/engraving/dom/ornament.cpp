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

#include "ornament.h"

#include "accidental.h"
#include "chord.h"
#include "containers.h"
#include "editing/editchord.h"
#include "editing/editparentheses.h"
#include "editing/transpose.h"
#include "engraving/dom/dummyparent.h"
#include "engravingitem.h"
#include "factory.h"
#include "key.h"
#include "note.h"
#include "score.h"
#include "shape.h"
#include "staff.h"
#include "utils.h"

using namespace mu::engraving;

Ornament::Ornament(DummyParentOr<ChordRest> parent) : Articulation(parent, ElementType::ORNAMENT) {
    interval_above_value = ::mu::engraving::default_ornament_interval;
    interval_below_value = ::mu::engraving::default_ornament_interval;
    show_accidental_value = OrnamentShowAccidental::DEFAULT;
    start_on_upper_note_value = false;
}

Ornament::Ornament(const Ornament &o) : Articulation(ElementType::ORNAMENT, o) {
    interval_above_value = o.interval_above_value;
    interval_below_value = o.interval_below_value;
    show_accidental_value = o.show_accidental_value;
    start_on_upper_note_value = o.start_on_upper_note_value;
    show_cue_note_ = o.show_cue_note_;

    if (is_checkpoint_copy_active()) {
        notes_above_and_below_ = o.notes_above_and_below_;
        accidentals_above_and_below_ = o.accidentals_above_and_below_;
        cue_note_chord_ = o.cue_note_chord_;
        trill_old_compat_accidental_ = o.trill_old_compat_accidental_;
        return;
    }

    if (Chord *src_cue = o.cue_note_chord()) {
        cue_note_chord_ = EngravingObject::dom_handle(src_cue->clone());
    }

    for (size_t i = 0; i < accidentals_above_and_below_.size(); ++i) {
        Accidental *old_accidental = o.resolve(o.accidentals_above_and_below_[i]);
        if (!old_accidental) {
            continue;
        }
        Accidental *new_accidental = old_accidental->clone();
        new_accidental->set_ownership_parent(this);
        accidentals_above_and_below_[i] = EngravingObject::dom_handle(new_accidental);
    }
}

Ornament::~Ornament() {
    if (Chord *cue = resolve(cue_note_chord_)) {
        for (NoteId nid : notes_above_and_below_) {
            if (Note *note = resolve(nid)) {
                cue->detach_note(note);
            }
        }
        cue_note_chord_ = {};
        delete cue;
    } else {
        cue_note_chord_ = {};
    }

    for (NoteId &nid : notes_above_and_below_) {
        Note *note = resolve(nid);
        nid = {};
        delete note;
    }

    for (AccidentalId &aid : accidentals_above_and_below_) {
        Accidental *acc = resolve(aid);
        aid = {};
        delete acc;
    }
}

Chord *Ornament::cue_note_chord() const { return resolve(cue_note_chord_); }

void Ornament::set_cue_note_chord(Chord *c) { cue_note_chord_ = EngravingObject::dom_handle(c); }

void Ornament::set_note_above(Note *n) { notes_above_and_below_[0] = EngravingObject::dom_handle(n); }

Accidental *Ornament::accidental_above() const { return resolve(accidentals_above_and_below_[0]); }

Accidental *Ornament::accidental_below() const { return resolve(accidentals_above_and_below_[1]); }

void Ornament::set_accidental_above(Accidental *a) { accidentals_above_and_below_[0] = EngravingObject::dom_handle(a); }

void Ornament::set_accidental_below(Accidental *a) { accidentals_above_and_below_[1] = EngravingObject::dom_handle(a); }

void Ornament::set_trill_old_compat_accidental(Accidental *a) { trill_old_compat_accidental_ = EngravingObject::dom_handle(a); }

Note *Ornament::note_above() const { return resolve(notes_above_and_below_[0]); }

Note *Ornament::note_below() const { return resolve(notes_above_and_below_[1]); }

void Ornament::remove_impl(EngravingItem *e) {
    if (e && e->is_accidental()) {
        for (AccidentalId &acc_id : accidentals_above_and_below_) {
            if (e->dom_id() == acc_id.id) {
                acc_id = {};
                e->removed();
            }
        }
    }
}

void Ornament::set_track_impl(track_idx_t val) {
    for (NoteId nid : notes_above_and_below_) {
        if (Note *note = resolve(nid)) {
            note->set_track(val);
        }
    }
    if (Chord *cue = cue_note_chord()) {
        cue->set_track(val);
    }
    track_ = val;
}

void Ornament::scan_elements_impl(loia::FnRef<void(EngravingItem *)> func) {
    func(this);
    for (Accidental *accidental : accidentals_above_and_below()) {
        if (accidental) {
            func(accidental);
        }
    }
    if (Chord *cue = cue_note_chord()) {
        cue->scan_elements(func);
    }
}

PropertyValue Ornament::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::INTERVAL_ABOVE: return interval_above_value;
        case Pid::INTERVAL_BELOW: return interval_below_value;
        case Pid::ORNAMENT_SHOW_ACCIDENTAL: return show_accidental_value;
        case Pid::ORNAMENT_SHOW_CUE_NOTE: return show_cue_note_;
        case Pid::START_ON_UPPER_NOTE: return start_on_upper_note_value;
        default: return Articulation::get_property_impl(property_id);
    }
}

Sid Ornament::get_property_style_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::ARTICULATION_ANCHOR: return Sid::ARTICULATION_ANCHOR_DEFAULT;
        default: return Articulation::get_property_style_impl(property_id);
    }
}

PropertyValue Ornament::property_default_impl(Pid id) const {
    switch (id) {
        case Pid::INTERVAL_ABOVE:
        case Pid::INTERVAL_BELOW: return ::mu::engraving::default_ornament_interval;
        case Pid::ORNAMENT_SHOW_ACCIDENTAL: return OrnamentShowAccidental::DEFAULT;
        case Pid::ORNAMENT_SHOW_CUE_NOTE: return AutoOnOff::AUTO;
        case Pid::START_ON_UPPER_NOTE: return false;
        case Pid::ARTICULATION_ANCHOR: return static_cast<int>(ArticulationAnchor::AUTO);
        default: return Articulation::property_default_impl(id);
    }
}

bool Ornament::set_property_impl(Pid property_id, const PropertyValue &v) {
    switch (property_id) {
        case Pid::INTERVAL_ABOVE: set_interval_above(v.value<OrnamentInterval>()); break;
        case Pid::INTERVAL_BELOW: set_interval_below(v.value<OrnamentInterval>()); break;
        case Pid::ORNAMENT_SHOW_ACCIDENTAL: set_show_accidental(v.value<OrnamentShowAccidental>()); break;
        case Pid::ORNAMENT_SHOW_CUE_NOTE: set_show_cue_note(v.value<AutoOnOff>()); break;
        case Pid::START_ON_UPPER_NOTE: set_start_on_upper_note(v.to_bool()); break;
        default: return Articulation::set_property_impl(property_id, v);
    }
    trigger_layout();
    return true;
}

bool Ornament::has_interval_above() const {
    SymId id = sym_id();
    return id == SymId::ORNAMENT_TURN_INVERTED || id == SymId::ORNAMENT_TRILL || id == SymId::ORNAMENT_TURN_SLASH ||
           id == SymId::ORNAMENT_TURN || id == SymId::ORNAMENT_SHORT_TRILL || id == SymId::ORNAMENT_TREMBLEMENT ||
           id == SymId::ORNAMENT_PRALL_MORDENT || id == SymId::ORNAMENT_UP_PRALL || id == SymId::ORNAMENT_PRECOMP_MORDENT_UPPER_PREFIX ||
           id == SymId::ORNAMENT_UP_MORDENT || id == SymId::ORNAMENT_PRALL_UP;
}

bool Ornament::has_interval_below() const {
    SymId id = sym_id();
    return id == SymId::ORNAMENT_TURN_INVERTED || id == SymId::ORNAMENT_MORDENT || id == SymId::ORNAMENT_TURN_SLASH ||
           id == SymId::ORNAMENT_TURN || id == SymId::ORNAMENT_TREMBLEMENT || id == SymId::ORNAMENT_PRALL_MORDENT ||
           id == SymId::ORNAMENT_DOWN_MORDENT || id == SymId::ORNAMENT_PRALL_DOWN || id == SymId::ORNAMENT_PRALL_MORDENT ||
           id == SymId::ORNAMENT_PRALL_MORDENT;
}

bool Ornament::has_full_interval_choice() const {
    SymId id = sym_id();
    return id == SymId::ORNAMENT_TRILL;
}

bool Ornament::show_cue_note() {
    if (show_cue_note_ == AutoOnOff::AUTO) {
        return (has_full_interval_choice() && style().style_b(Sid::TRILL_ALWAYS_SHOW_CUE_NOTE)) ||
               interval_above_value.step != IntervalStep::SECOND;
    }

    return show_cue_note_ == AutoOnOff::ON;
}

void Ornament::compute_notes_above_and_below(AccidentalState *acc_state) {
    ChordRest *parent_chord_rest = chord_rest();
    Chord *parent_chord = parent_chord_rest && parent_chord_rest->is_chord() ? to_chord(parent_chord_rest) : nullptr;

    const Note *main_note = parent_chord ? parent_chord->up_note() : nullptr;

    if (!main_note) {
        return;
    }

    if (Chord *cue = cue_note_chord(); cue && !cue->ownership_parent()) {
        cue->set_ownership_parent(parent_chord->segment());
    }

    for (size_t i = 0; i < notes_above_and_below_.size(); ++i) {
        bool above = (i == 0);
        bool has_int_above = has_interval_above();
        bool has_int_below = has_interval_below();

        if ((above && !has_int_above) || (!above && !has_int_below)) {
            continue;
        }

        Note *note = resolve(notes_above_and_below_[i]);
        if (!note && above) {
            if (Chord *cue = cue_note_chord()) {
                note = cue->up_note();
                notes_above_and_below_[i] = EngravingObject::dom_handle(note);
            }
        }

        if (!note) {
            note = main_note->clone();
            notes_above_and_below_[i] = EngravingObject::dom_handle(note);
            Tie *tie = note->tie_for();
            if (tie) {
                score()->remove_element_linked((EngravingItem *) tie);
            }
        } else {
            note->set_tpc1(main_note->tpc1());
            note->set_tpc2(main_note->tpc2());
            note->set_pitch(main_note->pitch());
        }
        note->set_track(track());

        if (Accidental::is_microtonal(note->accidental_type())) {
            // If mainNote has microtonal accidental, don't clone it to the ornament note because microtonal intervals are not supported.
            note->set_accidental_type(Accidental::value2subtype(tpc2alter(note->tpc())));
        }

        bool auto_mode =
            (above && interval_above_value.type == IntervalType::AUTO) || (!above && interval_below_value.type == IntervalType::AUTO);
        if (auto_mode) {
            // NOTE: In AUTO mode, the ornament note should match not only any alteration from the
            // key signature, but also any alteration present in the measure before this point.
            int interval_steps = above ? static_cast<int>(interval_above_value.step) : -static_cast<int>(interval_below_value.step);
            note->transpose_diatonic(interval_steps, false, true);
            if (resolve(trill_old_compat_accidental_)) {
                map_old_trill_accidental(note, main_note);
                trill_old_compat_accidental_ = {};
            } else {
                int pitch_line = abs_step(note->tpc(), note->epitch());
                AccidentalVal accidental_val = acc_state->accidental_val(pitch_line);
                AccidentalVal note_accidental_val = tpc2alter(note->tpc());
                int accidental_diff = static_cast<int>(accidental_val) - static_cast<int>(note_accidental_val);
                note->transpose(Interval(0, accidental_diff), true);
            }
        } else {
            Interval interval = Interval::from_ornament_interval(above ? interval_above_value : interval_below_value);
            if (!above) {
                interval.flip();
            }
            note->transpose(interval, true);
        }

        AccidentalState copy_of_acc_state = *acc_state;
        note->update_accidental(&copy_of_acc_state);
        if (note->accidental()) {
            int pitch_line = abs_step(note->tpc(), note->epitch());
            acc_state->set_force_restate_accidental(pitch_line, true);
        }

        manage_accidental_visibility_rules(note);
    }

    update_accidentals_above_and_below();
    update_cue_note();
}

void Ornament::manage_accidental_visibility_rules(Note *note) {
    if (show_accidental_value == OrnamentShowAccidental::DEFAULT) {
        return;
    }

    AccidentalVal accidental_value = tpc2alter(note->tpc());
    AccidentalType accidental_type = Accidental::value2subtype(accidental_value);
    if (accidental_type == AccidentalType::NONE) {
        accidental_type = AccidentalType::NATURAL;
    }
    if (note->accidental_type() == accidental_type) {
        return;
    }

    bool show = false;
    if (show_accidental_value == OrnamentShowAccidental::ALWAYS) {
        show = true;
    } else if (show_accidental_value == OrnamentShowAccidental::ANY_ALTERATION) {
        Key key = staff()->key(tick());
        AccidentalState unaltered_state;
        unaltered_state.init(key);
        int pitch_line = abs_step(note->tpc(), note->epitch() + note->ottave_capo_fret());
        AccidentalVal unaltered_accidental_val = unaltered_state.accidental_val(pitch_line);
        show = accidental_value != unaltered_accidental_val;
    }

    if (show) {
        note->set_accidental_type(accidental_type);
        note->accidental()->set_role(AccidentalRole::AUTO);
    }
}

void Ornament::update_accidentals_above_and_below() {
    for (size_t i = 0; i < notes_above_and_below_.size(); ++i) {
        Note *note = resolve(notes_above_and_below_[i]);
        Accidental *accidental = note ? note->accidental() : nullptr;
        Accidental *cur_accidental = resolve(accidentals_above_and_below_[i]);
        if (show_cue_note() || !accidental) {
            if (cur_accidental) {
                accidentals_above_and_below_[i] = {};
                delete cur_accidental;
            }
            continue;
        }
        if (accidental) {
            if (!cur_accidental) {
                cur_accidental = accidental->clone();
                cur_accidental->set_ownership_parent(this);
                cur_accidental->set_placement(i == 0 ? PlacementV::ABOVE : PlacementV::BELOW);
                accidentals_above_and_below_[i] = EngravingObject::dom_handle(cur_accidental);
            } else {
                cur_accidental->set_accidental_type(accidental->accidental_type());
                cur_accidental->set_role(accidental->role());
            }
        }
    }
}

void Ornament::update_cue_note() {
    ChordRest *parent_chord_rest = chord_rest();
    Chord *parent_chord = parent_chord_rest && parent_chord_rest->is_chord() ? to_chord(parent_chord_rest) : nullptr;

    if (!show_cue_note()) {
        if (note_above() && ownership_parent()) {
            note_above()->set_ownership_parent(parent_chord);
        }
        if (Chord *cue = resolve(cue_note_chord_)) {
            cue->clear_notes();
            cue_note_chord_ = {};
            delete cue;
        }
        return;
    }

    if (!parent_chord) {
        return;
    }

    Note *cue_note = note_above();
    // If needed, create cue note
    Chord *cue = cue_note_chord();
    if (!cue) {
        cue = Factory::create_chord(parent_chord->segment());
        cue_note_chord_ = EngravingObject::dom_handle(cue);
        cue->set_small(true);
        cue_note->set_head_type(NoteHeadType::HEAD_QUARTER);
        cue->add(cue_note);
        cue_note->set_ownership_parent(cue);

        EditParentheses::add_parentheses_to_notes(loia::Vec<Note *>::of(cue_note));
    }
    cue->set_track(track());
    cue->set_ownership_parent(parent_chord->segment());
    cue->set_staff_move(parent_chord->staff_move());
    cue_note->update_line();
    cue_note->set_is_trill_cue_note(true);
}

SymId Ornament::from_trill_type(TrillType trill_type) {
    switch (trill_type) {
        case TrillType::TRILL_LINE: return SymId::ORNAMENT_TRILL;
        case TrillType::UPPRALL_LINE: return SymId::ORNAMENT_UP_PRALL;
        case TrillType::DOWNPRALL_LINE: return SymId::ORNAMENT_DOWN_MORDENT;
        case TrillType::PRALLPRALL_LINE: return SymId::ORNAMENT_TRILL;
        default: return SymId::NO_SYM;
    }
}

void Ornament::map_old_trill_accidental(Note *note, const Note *main_note) {
    // Compatibility with trills pre-4.1
    Accidental *old_acc = resolve(trill_old_compat_accidental_);
    AccidentalVal old_compat_value = Accidental::subtype2value(old_acc->accidental_type());
    AccidentalVal note_accidental_val = tpc2alter(note->tpc());
    int accidental_diff = static_cast<int>(old_compat_value) - static_cast<int>(note_accidental_val);
    note->transpose(Interval(0, accidental_diff), true);
    int semitones = note->pitch() - main_note->pitch();
    switch (semitones) {
        case 0: interval_above_value.type = IntervalType::DIMINISHED; break;
        case 1: interval_above_value.type = IntervalType::MINOR; break;
        case 2: interval_above_value.type = IntervalType::MAJOR; break;
        case 3: interval_above_value.type = IntervalType::AUGMENTED; break;
        default: break;
    }
}
