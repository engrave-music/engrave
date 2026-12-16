module;
#include "engrave/base/macros/global.h"

module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.render;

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

using namespace engrave::base::draw;
using namespace engrave::score;

namespace engrave::score {
//---------------------------------------------------------
//   tremoloStyle
//---------------------------------------------------------

static const ElementStyle tremolo_style = ElementStyle::of(StyledProperty{Sid::TREMOLO_STYLE, Pid::TREMOLO_STYLE});

//---------------------------------------------------------
//   Tremolo
//---------------------------------------------------------

TremoloTwoChord::TremoloTwoChord(DummyParentOr<Chord> parent) : BeamBase(ElementType::TREMOLO_TWOCHORD, parent, ElementFlag::NOTHING) {
    init_element_style(&::engrave::score::tremolo_style);
}

TremoloTwoChord::TremoloTwoChord(const TremoloTwoChord &t) : BeamBase(t) {
    if (is_tx_snapshot_active()) {
        authored_overrides = t.authored_overrides;
        tremolo_type_ = t.tremolo_type_;
        chord1_ = t.chord1_;
        chord2_ = t.chord2_;
        duration_type_ = t.duration_type_;
        play_tremolo_ = t.play_tremolo_;
        lines_ = t.lines_;
        style_ = t.style_;
        path_ = t.path_;
        return;
    }
    set_tremolo_type(t.tremolo_type());
    chord1_ = t.chord1_;
    chord2_ = t.chord2_;
    duration_type_ = t.duration_type_;
    clone_authored_overrides(authored_overrides, t.authored_overrides, *master_score()->eid_register());
}

TremoloTwoChord::~TremoloTwoChord() {
    if (score()) {
        if (auto *store = score()->layout_data_store()) store->retire_beam_borrowers(*this);
    }
    //
    // delete all references from chords
    //
    const TremoloTwoChordId self_id = dom_handle<TremoloTwoChord>();
    if (Chord *c1 = resolve(chord1_); c1 && c1->tremolo_two_chord_id() == self_id) {
        c1->detach_tremolo_two_chord(this);
    }
    if (Chord *c2 = resolve(chord2_); c2 && c2->tremolo_two_chord_id() == self_id) {
        c2->detach_tremolo_two_chord(this);
    }
}

Chord *TremoloTwoChord::chord1() const {
    if (Chord *c = resolve(chord1_)) {
        return c;
    }
    return is_layout_data_current() ? ldata()->chord1 : nullptr;
}

void TremoloTwoChord::set_chord1(Chord *ch) {
    before_write();
    chord1_ = EngravingObject::dom_handle(ch);
    if (has_layout_data()) {
        mutldata()->chord1 = nullptr;
    }
}

Chord *TremoloTwoChord::chord2() const { return resolve(chord2_); }

void TremoloTwoChord::set_chord2(Chord *ch) {
    before_write();
    chord2_ = EngravingObject::dom_handle(ch);
}

void TremoloTwoChord::set_chords(Chord *c1, Chord *c2) {
    before_write();
    chord1_ = EngravingObject::dom_handle(c1);
    chord2_ = EngravingObject::dom_handle(c2);
    if (has_layout_data()) {
        mutldata()->chord1 = nullptr;
    }
}

//---------------------------------------------------------
//   chordMag
//---------------------------------------------------------

double TremoloTwoChord::chord_mag() const { return chord() ? chord()->intrinsic_mag() : 1.0; }

//---------------------------------------------------------
//   minHeight
//---------------------------------------------------------

double TremoloTwoChord::min_height() const {
    const double sw = style().style_s(Sid::TREMOLO_LINE_WIDTH).val() * chord_mag();
    const double td = style().style_s(Sid::TREMOLO_DISTANCE).val() * chord_mag();
    return (lines() - 1) * td + sw;
}

//---------------------------------------------------------
//   chordBeamAnchor
//---------------------------------------------------------

PointF TremoloTwoChord::chord_beam_anchor(const ChordRest *chord, ChordBeamAnchorType anchor_type) const {
    return rendering::score::BeamTremoloLayout::chord_beam_anchor(this->ldata(), chord, anchor_type);
}

//---------------------------------------------------------
//   setTremoloType
//---------------------------------------------------------

void TremoloTwoChord::set_tremolo_type(TremoloType t) {
    before_write();
    IF_ASSERT_FAILED(is_tremolo_two_chord(t)) { return; }
    tremolo_type_ = t;
    switch (tremolo_type()) {
        case TremoloType::R16:
        case TremoloType::C16: lines_ = 2; break;
        case TremoloType::R32:
        case TremoloType::C32: lines_ = 3; break;
        case TremoloType::R64:
        case TremoloType::C64: lines_ = 4; break;
        case TremoloType::R128:
        case TremoloType::C128: lines_ = 5; break;
        case TremoloType::R256:
        case TremoloType::C256: lines_ = 6; break;
        default: lines_ = 1; break;
    }

    style_changed();
}

//---------------------------------------------------------
//   reset
//---------------------------------------------------------

void TremoloTwoChord::reset_impl() {
    before_write();
    EngravingItem::reset_impl();
    if (has_manual_beam_position()) {
        //undoChangeProperty(Pid::BEAM_POS, PropertyValue::fromValue(beamPos()));
        change_property(Pid::USER_MODIFIED, false);
    }
    change_property(Pid::STEM_DIRECTION, DirectionV::AUTO);
    reset_property(Pid::BEAM_NO_SLOPE);
}

//---------------------------------------------------------
//   setBeamDirection
//---------------------------------------------------------

void TremoloTwoChord::set_direction_impl(DirectionV d) {
    before_write();
    if (direction() == d) {
        return;
    }

    do_set_direction(d);

    if (Chord *c1 = chord1()) {
        c1->set_stem_direction(d);
    }
    if (Chord *c2 = chord2()) {
        c2->set_stem_direction(d);
    }
}

//---------------------------------------------------------
//   crossStaffBeamBetween
//    Return true if tremolo is two-note cross-staff and beams between staves
//---------------------------------------------------------

bool TremoloTwoChord::cross_staff_beam_between() const {
    const Chord *c1 = chord1();
    const Chord *c2 = chord2();
    if (!c1 || !c2) {
        return false;
    }
    return ((c1->staff_move() > c2->staff_move()) && c1->up() && !c2->up()) ||
           ((c1->staff_move() < c2->staff_move()) && !c1->up() && c2->up());
}

TDuration TremoloTwoChord::duration_type() const { return duration_type_; }

void TremoloTwoChord::set_duration_type(TDuration d) {
    before_write();
    if (duration_type_ == d) {
        return;
    }

    duration_type_ = d;
    style_changed();
}

//---------------------------------------------------------
//   tremoloLen
//---------------------------------------------------------

Fraction TremoloTwoChord::tremolo_len() const {
    Fraction f;
    switch (lines()) {
        case 1: f.set(1, 8); break;
        case 2: f.set(1, 16); break;
        case 3: f.set(1, 32); break;
        case 4: f.set(1, 64); break;
        case 5: f.set(1, 128); break;
        case 6: f.set(1, 256); break;
    }
    return f;
}

//---------------------------------------------------------
//   setBeamPos
//---------------------------------------------------------

void TremoloTwoChord::set_beam_pos(const PairF &bp) {
    before_write();
    const int idx = direction_idx();
    authored_overrides.set({{AuthoredChildRole::BEAM_FRAGMENT, 0, static_cast<loia::u8>(idx)},
                            Pid::BEAM_POS,
                            PropertyValue::from_value(bp),
                            PropertyFlags::NOSTYLE});
}

void TremoloTwoChord::set_beam_fragment(const BeamFragment &bf) {
    before_write();
    const int idx = direction_idx();
    set_beam_pos(PairF(bf.py1[idx] / spatium(), bf.py2[idx] / spatium()));
}

PairF TremoloTwoChord::beam_pos() const {
    const auto *entry =
        authored_overrides.find({AuthoredChildRole::BEAM_FRAGMENT, 0, static_cast<loia::u8>(direction_idx())}, Pid::BEAM_POS);
    return entry ? entry->value.value<PairF>() : PairF(0.0, 0.0);
}

//---------------------------------------------------------
//   triggerLayout
//---------------------------------------------------------

void TremoloTwoChord::trigger_layout_impl() {
    Chord *c1 = chord1();
    Chord *c2 = chord2();
    if (c1 && c2) {
        to_chord_rest(c1)->trigger_layout();
        to_chord_rest(c2)->trigger_layout();
    } else {
        EngravingItem::trigger_layout_impl();
    }
}

//---------------------------------------------------------
//   customStyleApplicable
//---------------------------------------------------------

bool TremoloTwoChord::custom_style_applicable() const {
    return (duration_type().type() == DurationType::V_HALF) && (staff_type()->group() != StaffGroup::TAB);
}

//---------------------------------------------------------
//   getProperty
//---------------------------------------------------------

PropertyValue TremoloTwoChord::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::BEAM_POS: return PropertyValue::from_value(beam_pos());
        case Pid::TREMOLO_TYPE: return int(tremolo_type_);
        case Pid::TREMOLO_STYLE: return int(style_);
        case Pid::PLAY: return play_tremolo_;
        default: break;
    }
    return BeamBase::get_property_impl(property_id);
}

//---------------------------------------------------------
//   setProperty
//---------------------------------------------------------

bool TremoloTwoChord::set_property_impl(Pid property_id, const PropertyValue &val) {
    before_write();
    if (property_id == Pid::GENERATED) return EngravingItem::set_property_impl(property_id, val);
    switch (property_id) {
        case Pid::TREMOLO_TYPE: set_tremolo_type(TremoloType(val.to_int())); break;
        case Pid::TREMOLO_STYLE:
            if (custom_style_applicable()) {
                set_tremolo_style(TremoloStyle(val.to_int()));
            }
            break;
        case Pid::BEAM_POS: set_beam_pos(val.value<PairF>()); break;
        case Pid::USER_MODIFIED: set_manual_beam_position(val.to_bool()); break;
        case Pid::PLAY: set_play_tremolo(val.to_bool()); break;
        default: return BeamBase::set_property_impl(property_id, val);
    }
    trigger_layout();
    return true;
}

//---------------------------------------------------------
//   propertyDefault
//---------------------------------------------------------

PropertyValue TremoloTwoChord::property_default_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::BEAM_POS: return PropertyValue::from_value(PairF(0.0, 0.0));
        case Pid::TREMOLO_STYLE: return style().style_i(Sid::TREMOLO_STYLE);
        case Pid::PLAY: return true;
        default: return BeamBase::property_default_impl(property_id);
    }
}

//---------------------------------------------------------
//   scanElements
//---------------------------------------------------------

void TremoloTwoChord::scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const {
    if (chord() && chord()->tremolo_chord_type() == TremoloChordType::TREMOLO_SECOND_CHORD) {
        return;
    }
    EngravingItem::scan_elements_impl(func);
}

void TremoloTwoChord::clear_beam_segments(rendering::score::LayoutDataStore &store) const {
    if (const Chord *c1 = chord1(); c1) {
        if (const auto *ld1 = store.find(*c1); ld1 && ld1->beamlet && ld1->beamlet->beam == this) {
            store.mut_data(*c1)->beamlet = loia::nullopt;
        }
    }
    if (const Chord *c2 = chord2(); c2) {
        if (const auto *ld2 = store.find(*c2); ld2 && ld2->beamlet && ld2->beamlet->beam == this) {
            store.mut_data(*c2)->beamlet = loia::nullopt;
        }
    }
    if (store.find(*this)) {
        store.mut_data(*this)->beam_segments.clear();
    }
}

void TremoloTwoChord::clear_beam_segments_impl() {
    if (auto *store = score_ ? score_->layout_data_store() : nullptr) {
        clear_beam_segments(*store);
    }
}

int TremoloTwoChord::max_cr_move_impl() const {
    const Chord *c1 = chord1();
    const Chord *c2 = chord2();
    return (c1 && c2) ? loia::max(c1->staff_move(), c2->staff_move()) : 0;
}

int TremoloTwoChord::min_cr_move_impl() const {
    const Chord *c1 = chord1();
    const Chord *c2 = chord2();
    return (c1 && c2) ? loia::min(c1->staff_move(), c2->staff_move()) : 0;
}

// used for palettes
PainterPath TremoloTwoChord::base_path(double stretch) const {
    bool trad_alternate = style_ == TremoloStyle::TRADITIONAL_ALTERNATE;
    if (trad_alternate && engrave::base::real_is_equal(stretch, 0.)) {
        // this shape will have to be constructed after the stretch
        // is known
        return PainterPath();
    }

    // TODO: This should be a style setting, to replace tremoloStrokeLengthMultiplier
    static constexpr Spatium stem_gap_sp = 0.65_sp;

    const double sp = spatium() * chord_mag();

    // overall width of two-note tremolos should not be changed if chordMag() isn't 1.0
    double w2 = sp * style().style_s(Sid::TREMOLO_WIDTH).val() * .5 / chord_mag();
    double lw = sp * style().style_s(Sid::TREMOLO_LINE_WIDTH).val();
    double td = sp * style().style_s(Sid::TREMOLO_DISTANCE).val();

    PainterPath ppath;

    // first line
    ppath.add_rect(-w2, 0.0, 2.0 * w2, lw);
    double ty = td;

    // other lines
    for (int i = 1; i < lines_; i++) {
        if (trad_alternate) {
            const Chord *c1 = chord1();
            const Chord *c2 = chord2();
            double stem_width1 = c1 ? c1->stem_line_width_mag() / stretch : 0.0;
            double stem_width2 = c2 ? c2->stem_line_width_mag() / stretch : 0.0;
            double inset = stem_gap_sp.to_absolute(spatium()) / stretch;

            ppath.add_rect(-w2 + inset + stem_width1, ty, 2.0 * w2 - (inset * 2.) - (stem_width2 + stem_width1), lw);
        } else {
            ppath.add_rect(-w2, ty, 2.0 * w2, lw);
        }
        ty += td;
    }

    if (!chord()) {
        // for the palette or for one-note tremolos
        Transform shear_transform;
        shear_transform.shear(0.0, -(lw / 2.0) / w2);
        ppath = shear_transform.map(ppath);
    }

    return ppath;
}

void TremoloTwoChord::compute_shape() {
    before_write();
    path_ = base_path();
    setbbox(path_.bounding_rect());
}
} // namespace engrave::score
