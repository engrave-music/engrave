module;
#include "engrave/base/macros/global.h"

module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;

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

Ambitus::Ambitus(DummyParentOr<Segment> parent) : EngravingItem(ElementType::AMBITUS, parent, ElementFlag::ON_STAFF) {
    note_head_group_ = ::engrave::score::Ambitus::noteheadgroup_default;
    note_head_type_ = ::engrave::score::Ambitus::noteheadtype_default;
    direction_ = ::engrave::score::Ambitus::direction_default;
    has_line_ = ::engrave::score::Ambitus::hasline_default;
    line_width_ = ::engrave::score::Ambitus::linewidth_default;
    top_pitch_ = ::engrave::score::invalid_pitch;
    bottom_pitch_ = ::engrave::score::invalid_pitch;
    top_tpc_ = Tpc::TPC_INVALID;
    bottom_tpc_ = Tpc::TPC_INVALID;

    top_accidental_ = EngravingObject::dom_handle(Factory::create_accidental(this));
    bottom_accidental_ = EngravingObject::dom_handle(Factory::create_accidental(this));
}

Ambitus::Ambitus(const Ambitus &a) : EngravingItem(a) {
    note_head_group_ = a.note_head_group_;
    note_head_type_ = a.note_head_type_;
    direction_ = a.direction_;
    has_line_ = a.has_line_;
    line_width_ = a.line_width_;

    if (is_tx_snapshot_active()) {
        top_accidental_ = a.top_accidental_;
        bottom_accidental_ = a.bottom_accidental_;
    } else {
        if (Accidental *ta = a.top_accidental()) {
            Accidental *cloned = ta->clone();
            cloned->set_ownership_parent(this);
            top_accidental_ = EngravingObject::dom_handle(cloned);
        }

        if (Accidental *ba = a.bottom_accidental()) {
            Accidental *cloned = ba->clone();
            cloned->set_ownership_parent(this);
            bottom_accidental_ = EngravingObject::dom_handle(cloned);
        }
    }

    top_pitch_ = a.top_pitch_;
    top_tpc_ = a.top_tpc_;
    bottom_pitch_ = a.bottom_pitch_;
    bottom_tpc_ = a.bottom_tpc_;
}

Ambitus::~Ambitus() {
    Accidental *ta = resolve(top_accidental_);
    top_accidental_ = {};
    delete ta;
    Accidental *ba = resolve(bottom_accidental_);
    bottom_accidental_ = {};
    delete ba;
}

Accidental *Ambitus::top_accidental() const { return resolve(top_accidental_); }

Accidental *Ambitus::bottom_accidental() const { return resolve(bottom_accidental_); }

double Ambitus::mag_impl() const { return staff() ? staff()->staff_mag(tick()) : 1.0; }

void Ambitus::init_from(Ambitus *a) {
    before_write();
    note_head_group_ = a->note_head_group_;
    note_head_type_ = a->note_head_type_;
    direction_ = a->direction_;
    has_line_ = a->has_line_;
    line_width_ = a->line_width_;
    top_pitch_ = a->top_pitch_;
    bottom_pitch_ = a->bottom_pitch_;
    top_tpc_ = a->top_tpc_;
    bottom_tpc_ = a->bottom_tpc_;
}

//
//    when the Ambitus element is assigned a track,
//    initialize top and bottom 'notes' to top and bottom staff lines

void Ambitus::set_track_impl(track_idx_t t) {
    before_write();
    EngravingItem::set_track_impl(t);

    // if not initialized and there is a segment and a staff,
    // initialize pitches and tpc's to first and last staff line
    // (for use in palettes)
    if (!pitch_is_valid(top_pitch_) || !tpc_is_valid(top_tpc_) || !pitch_is_valid(bottom_pitch_) || !tpc_is_valid(bottom_tpc_)) {
        if (segment() && staff()) {
            Ambitus::Ranges ranges = estimate_ranges();
            top_tpc_ = ranges.top_tpc;
            bottom_tpc_ = ranges.bottom_tpc;
            top_pitch_ = ranges.top_pitch;
            bottom_pitch_ = ranges.bottom_pitch;

            if (Accidental *ta = top_accidental()) ta->set_track(t);
            if (Accidental *ba = bottom_accidental()) ba->set_track(t);
        }
    }
}

//   setTop/BottomPitch
//
//    setting either pitch requires to adjust the corresponding tpc

void Ambitus::set_top_pitch(int val, bool apply_logic) {
    before_write();
    if (!apply_logic) {
        top_pitch_ = val;
        return;
    }

    // if pitch difference is not an integer number of octaves, adjust tpc
    // (to avoid 'wild' tpc changes with octave changes)
    if ((val - top_pitch()) % ::engrave::score::pitch_delta_octave != 0) {
        Key key = (staff() && segment()) ? staff()->key(segment()->tick()) : Key::C;
        top_tpc_ = pitch2tpc(val, key, Prefer::NEAREST);
    }
    top_pitch_ = val;
    normalize();
}

void Ambitus::set_bottom_pitch(int val, bool apply_logic) {
    before_write();
    if (!apply_logic) {
        bottom_pitch_ = val;
        return;
    }

    // if pitch difference is not an integer number of octaves, adjust tpc
    // (to avoid 'wild' tpc changes with octave changes)
    if ((val - bottom_pitch()) % ::engrave::score::pitch_delta_octave != 0) {
        Key key = (staff() && segment()) ? staff()->key(segment()->tick()) : Key::C;
        bottom_tpc_ = pitch2tpc(val, key, Prefer::NEAREST);
    }
    bottom_pitch_ = val;
    normalize();
}

//   setTop/BottomTpc
//
//    setting either tpc requires to adjust the corresponding pitch
//    (but remaining in the same octave)

void Ambitus::set_top_tpc(int val, bool apply_logic) {
    before_write();
    top_tpc_ = val;

    if (!apply_logic) {
        return;
    }

    int octave = top_pitch() / ::engrave::score::pitch_delta_octave;
    int new_octaved_pitch = (tpc2pitch(val) + ::engrave::score::pitch_delta_octave) % ::engrave::score::pitch_delta_octave;
    top_pitch_ = (octave * ::engrave::score::pitch_delta_octave) + new_octaved_pitch;
    normalize();
}

void Ambitus::set_bottom_tpc(int val, bool apply_logic) {
    before_write();
    bottom_tpc_ = val;

    if (!apply_logic) {
        return;
    }

    int octave = bottom_pitch() / ::engrave::score::pitch_delta_octave;
    int new_octaved_pitch = (tpc2pitch(val) + ::engrave::score::pitch_delta_octave) % ::engrave::score::pitch_delta_octave;
    bottom_pitch_ = (octave * ::engrave::score::pitch_delta_octave) + new_octaved_pitch;
    normalize();
}

void Ambitus::scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const {
    func(this);
    if (Accidental *ta = top_accidental();
        ta && (ta->is_layout_data_current() ? !ta->ldata()->syms.empty() : ta->accidental_type() != AccidentalType::NONE)) {
        func(ta);
    }

    if (Accidental *ba = bottom_accidental();
        ba && (ba->is_layout_data_current() ? !ba->ldata()->syms.empty() : ba->accidental_type() != AccidentalType::NONE)) {
        func(ba);
    }
}

SymId Ambitus::note_head() const {
    int hg = 1;
    NoteHeadType ht = NoteHeadType::HEAD_QUARTER;

    if (note_head_type_ != NoteHeadType::HEAD_AUTO) {
        ht = note_head_type_;
    }

    SymId t = Note::note_head(hg, note_head_group_, ht);
    if (t == SymId::NO_SYM) {
        LOGD("invalid notehead %d/%d", int(note_head_group_), int(note_head_type_));
        t = Note::note_head(0, NoteHeadGroup::HEAD_NORMAL, ht);
    }
    return t;
}

//
//    returns the width of the notehead symbol

double Ambitus::head_width() const { return sym_width(note_head()); }

//
//    makes sure topPitch is not < bottomPitch

void Ambitus::normalize() {
    if (top_pitch_ < bottom_pitch_) {
        loia::swap(top_pitch_, bottom_pitch_);
        loia::swap(top_tpc_, bottom_tpc_);
    }
}

//
//    scans the staff contents up to next section break to update the range pitches/tpc's

Ambitus::Ranges Ambitus::estimate_ranges() const {
    Ambitus::Ranges result;

    Segment *s = segment() ? segment()->measure()->find_segment(SegmentType::CHORD_REST, segment()->tick()) : nullptr;
    for (; s && !s->measure()->section_break(); s = s->next_cr()) {
        for (track_idx_t t = track(); t < track() + ::engrave::score::voices; t++) {
            EngravingItem *e = s->element(t);
            if (!e || !e->is_chord()) {
                continue;
            }
            Chord *chord = to_chord(e);
            for (Note *n : chord->notes()) {
                if (!n->play()) {
                    continue;
                }
                int pitch = n->epitch() + n->ottave_capo_fret(); // written pitch, accounting for octave offset
                if (pitch > result.top_pitch) {
                    result.top_pitch = pitch;
                    result.top_tpc = n->tpc();
                }
                if (pitch < result.bottom_pitch) {
                    result.bottom_pitch = pitch;
                    result.bottom_tpc = n->tpc();
                }
            }
        }
    }

    return result;
}

void Ambitus::remove_impl(EngravingItem *e) {
    before_write();
    if (e->is_accidental()) {
        //! NOTE Do nothing (removing _topAccid or _bottomAccid)
        return;
    }

    EngravingItem::remove_impl(e);
}

PropertyValue Ambitus::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::HEAD_GROUP: return note_head_group();
        case Pid::HEAD_TYPE: return note_head_type();
        case Pid::MIRROR_HEAD: return direction();
        case Pid::GHOST: // recycled property = _hasLine
            return has_line();
        case Pid::LINE_WIDTH: return line_width();
        case Pid::TPC1: return top_tpc();
        case Pid::FBPARENTHESIS1: // recycled property = _bottomTpc
            return bottom_tpc();
        case Pid::PITCH: return top_pitch();
        case Pid::FBPARENTHESIS2: // recycled property = _bottomPitch
            return bottom_pitch();
        case Pid::FBPARENTHESIS3: // recycled property = octave of _topPitch
            return top_octave();
        case Pid::FBPARENTHESIS4: // recycled property = octave of _bottomPitch
            return bottom_octave();
        default: return EngravingItem::get_property_impl(property_id);
    }
}

bool Ambitus::set_property_impl(Pid property_id, const PropertyValue &v) {
    before_write();
    switch (property_id) {
        case Pid::HEAD_GROUP: set_note_head_group(v.value<NoteHeadGroup>()); break;
        case Pid::HEAD_TYPE: set_note_head_type(v.value<NoteHeadType>()); break;
        case Pid::MIRROR_HEAD: set_direction(v.value<DirectionH>()); break;
        case Pid::GHOST: // recycled property = _hasLine
            set_has_line(v.to_bool());
            break;
        case Pid::LINE_WIDTH: set_line_width(v.value<Spatium>()); break;
        case Pid::TPC1: set_top_tpc(v.to_int()); break;
        case Pid::FBPARENTHESIS1: // recycled property = _bottomTpc
            set_bottom_tpc(v.to_int());
            break;
        case Pid::PITCH: set_top_pitch(v.to_int()); break;
        case Pid::FBPARENTHESIS2: // recycled property = _bottomPitch
            set_bottom_pitch(v.to_int());
            break;
        case Pid::FBPARENTHESIS3: // recycled property = octave of _topPitch
            set_top_pitch(top_pitch() % ::engrave::score::pitch_delta_octave + (v.to_int() + 1) * ::engrave::score::pitch_delta_octave);
            break;
        case Pid::FBPARENTHESIS4: // recycled property = octave of _bottomPitch
            set_bottom_pitch(bottom_pitch() % ::engrave::score::pitch_delta_octave +
                             (v.to_int() + 1) * ::engrave::score::pitch_delta_octave);
            break;
        case Pid::COLOR:
        case Pid::VISIBLE:
            if (Accidental *ta = top_accidental()) ta->set_property(property_id, v);
            if (Accidental *ba = bottom_accidental()) ba->set_property(property_id, v);
            EngravingItem::set_property_impl(property_id, v);
            break;
        default: return EngravingItem::set_property_impl(property_id, v);
    }
    trigger_layout();
    return true;
}

PropertyValue Ambitus::property_default_impl(Pid id) const {
    switch (id) {
        case Pid::HEAD_GROUP: return ::engrave::score::Ambitus::noteheadgroup_default;
        case Pid::HEAD_TYPE: return ::engrave::score::Ambitus::noteheadtype_default;
        case Pid::MIRROR_HEAD: return ::engrave::score::Ambitus::direction_default;
        case Pid::GHOST: return ::engrave::score::Ambitus::hasline_default;
        case Pid::LINE_WIDTH: return ::engrave::score::Ambitus::linewidth_default;
        case Pid::TPC1: return estimate_ranges().top_tpc;
        case Pid::FBPARENTHESIS1: return estimate_ranges().bottom_tpc;
        case Pid::PITCH: return estimate_ranges().top_pitch;
        case Pid::FBPARENTHESIS2: return estimate_ranges().bottom_pitch;
        case Pid::FBPARENTHESIS3: return int(estimate_ranges().top_pitch / ::engrave::score::pitch_delta_octave) - 1;
        case Pid::FBPARENTHESIS4: return int(estimate_ranges().bottom_pitch / ::engrave::score::pitch_delta_octave) - 1;
        default: return EngravingItem::property_default_impl(id);
    }
}

AccidentalType Ambitus::accidental_type(int tpc, Key key) {
    AccidentalType accid_type = AccidentalType::NONE;
    // if (13 <= (tpc - key) <= 19) there is no accidental)
    if (tpc - int(key) >= 13 && tpc - int(key) <= 19) {
        accid_type = AccidentalType::NONE;
    } else {
        AccidentalVal accid_val = tpc2alter(tpc);
        accid_type = Accidental::value2subtype(accid_val);
        if (accid_type == AccidentalType::NONE) {
            accid_type = AccidentalType::NATURAL;
        }
    }

    return accid_type;
}

//! TODO Seems to need to be moved to utilities
int Ambitus::staff_line(int tpc, int pitch, ClefType clf) {
    int line = abs_step(tpc, pitch);
    line = rel_step(line, clf);
    return line;
}
