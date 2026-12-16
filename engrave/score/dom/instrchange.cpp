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
static const ElementStyle instrument_change_style =
    ElementStyle::of(StyledProperty{Sid::INSTRUMENT_CHANGE_PLACEMENT, Pid::PLACEMENT},
                     StyledProperty{Sid::INSTRUMENT_CHANGE_MIN_DISTANCE, Pid::MIN_DISTANCE});

InstrumentChange::InstrumentChange(EngravingObject *parent)
    : TextBase(ElementType::INSTRUMENT_CHANGE, parent, TextStyleType::INSTRUMENT_CHANGE, ElementFlag::ON_STAFF) {
    init_element_style(&::engrave::score::instrument_change_style);
    instrument_ = loia::make_box<Instrument>();
    instrument()->assign_owner(*this, InstrumentOwnerKind::INSTRUMENT_CHANGE);
}

InstrumentChange::InstrumentChange(const Instrument &i, EngravingObject *parent)
    : TextBase(ElementType::INSTRUMENT_CHANGE, parent, TextStyleType::INSTRUMENT_CHANGE, ElementFlag::ON_STAFF) {
    init_element_style(&::engrave::score::instrument_change_style);
    instrument_ = loia::make_box<Instrument>(i);
    instrument()->assign_owner(*this, InstrumentOwnerKind::INSTRUMENT_CHANGE);
}

InstrumentChange::InstrumentChange(const InstrumentChange &other)
    : TextBase(other), instrument_(loia::make_box<Instrument>(*other.instrument())), init_(other.init_) {
    instrument()->assign_owner(*this, InstrumentOwnerKind::INSTRUMENT_CHANGE);
}

loia::Vec<KeySig *> InstrumentChange::key_sigs(bool all) const {
    loia::Vec<KeySig *> keysigs;
    Segment *seg = segment()->prev1(SegmentType::KEY_SIG);
    if (seg) {
        voice_idx_t start_voice = part()->staff(0)->idx() * ::engrave::score::voices;
        voice_idx_t end_voice = part()->staff(part()->nstaves() - 1)->idx() * ::engrave::score::voices;
        Fraction t = tick();
        for (voice_idx_t i = start_voice; i <= end_voice; i += ::engrave::score::voices) {
            KeySig *ks = to_key_sig(seg->element(i));
            if (ks && (all || ks->for_instrument_change()) && ks->tick() == t) {
                keysigs.push_back(ks);
            }
        }
    }
    return keysigs;
}

loia::Vec<Clef *> InstrumentChange::clefs() const {
    loia::Vec<Clef *> clefs;
    Segment *seg = segment()->prev1(SegmentType::CLEF);
    if (seg) {
        voice_idx_t start_voice = part()->staff(0)->idx() * ::engrave::score::voices;
        voice_idx_t end_voice = part()->staff(part()->nstaves() - 1)->idx() * ::engrave::score::voices;
        Fraction t = tick();
        for (voice_idx_t i = start_voice; i <= end_voice; i += ::engrave::score::voices) {
            Clef *clef = to_clef(seg->element(i));
            if (clef && clef->for_instrument_change() && clef->tick() == t) {
                clefs.push_back(clef);
            }
        }
    }
    return clefs;
}

engrave::score::PropertyValue InstrumentChange::property_default_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::TEXT_STYLE: return TextStyleType::INSTRUMENT_CHANGE;
        default: return TextBase::property_default_impl(property_id);
    }
}
} // namespace engrave::score
