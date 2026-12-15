module engrave.engraving.dom:impl_tripletfeel;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :infra_style;
import :infra_rhythm;
import :infra_harmony;
import :infra_staff;
import :object;
import :item_bases;
import :measure;
import :text;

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
static const ElementStyle triplet_feel_style =
    ElementStyle::of(StyledProperty{Sid::SUB_TITLE_FONT_SIZE, Pid::FONT_SIZE}, // TODO: add styles
                     StyledProperty{Sid::TEMPO_FONT_STYLE, Pid::FONT_STYLE});

static const loia::HashMap<TripletFeelType, loia::String> tuplet_symbols = [] {
    const loia::Pair<TripletFeelType, loia::String> vals[] = {
        {TripletFeelType::TRIPLET_8TH, loia::String("%1textBlackNoteShortStem%2"
                                                    "%1textCont8thBeamShortStem%2"
                                                    "%1textBlackNoteFrac8thShortStem%2"
                                                    " = "
                                                    "%1textBlackNoteShortStem%2"
                                                    "%1textTupletBracketStartShortStem%2"
                                                    "%1textTuplet3ShortStem%2"
                                                    "%1note8thUp%2"
                                                    "%1textTupletBracketEndShortStem%2")},

        {TripletFeelType::TRIPLET_16TH, loia::String("%1textBlackNoteShortStem%2"
                                                     "%1textCont16thBeamShortStem%2"
                                                     "%1textBlackNoteFrac16thShortStem%2"
                                                     " = "
                                                     "%1textBlackNoteShortStem%2"
                                                     "%1textTupletBracketStartShortStem%2"
                                                     "%1textCont8thBeamShortStem%2"
                                                     "%1textTuplet3ShortStem%2"
                                                     "%1textBlackNoteFrac16thShortStem%2"
                                                     "%1textTupletBracketEndShortStem%2")},

        {TripletFeelType::DOTTED_8TH, loia::String("%1textBlackNoteShortStem%2"
                                                   "%1textCont8thBeamShortStem%2"
                                                   "%1textBlackNoteFrac8thShortStem%2"
                                                   " = "
                                                   "%1textBlackNoteShortStem%2"
                                                   "%1textCont8thBeamShortStem%2"
                                                   "%1textAugmentationDot%2"
                                                   "%1textCont8thBeamShortStem%2"
                                                   "%1textBlackNoteFrac16thShortStem%2")},

        {TripletFeelType::DOTTED_16TH, loia::String("%1textBlackNoteShortStem%2"
                                                    "%1textCont16thBeamShortStem%2"
                                                    "%1textBlackNoteFrac16thShortStem%2"
                                                    " = "
                                                    "%1textBlackNoteLongStem%2"
                                                    "%1textCont16thBeamLongStem%2"
                                                    "%1textAugmentationDot%2"
                                                    "%1textCont16thBeamLongStem%2"
                                                    "%1textBlackNoteFrac32ndLongStem%2")},

        {TripletFeelType::SCOTTISH_8TH, loia::String("%1textBlackNoteShortStem%2"
                                                     "%1textCont8thBeamShortStem%2"
                                                     "%1textBlackNoteFrac8thShortStem%2"
                                                     " = "
                                                     "%1textBlackNoteShortStem%2"
                                                     "%1textCont16thBeamShortStem%2"
                                                     "%1textBlackNoteFrac8thShortStem%2"
                                                     "%1textAugmentationDot%2")},

        {TripletFeelType::SCOTTISH_16TH, loia::String("%1textBlackNoteShortStem%2"
                                                      "%1textCont16thBeamShortStem%2"
                                                      "%1textBlackNoteFrac16thShortStem%2"
                                                      " = "
                                                      "%1textBlackNoteLongStem%2"
                                                      "%1textCont32ndBeamLongStem%2"
                                                      "%1textBlackNoteFrac16thLongStem%2"
                                                      "%1textAugmentationDot%2")},

        {TripletFeelType::NONE, loia::String("%1textBlackNoteShortStem%2"
                                             "%1textCont8thBeamShortStem%2"
                                             "%1textBlackNoteFrac8thShortStem%2"
                                             " = "
                                             "%1textBlackNoteShortStem%2"
                                             "%1textCont8thBeamShortStem%2"
                                             "%1textBlackNoteFrac8thShortStem%2")},
    };
    return loia::HashMap<TripletFeelType, loia::String>::from_span(vals);
}();

TripletFeel::TripletFeel(DummyParentOr<Segment> parent, TripletFeelType triplet_fill_type)
    : SystemText(parent, TextStyleType::SYSTEM, ElementType::TRIPLET_FEEL) {
    triplet_feel_type_ = triplet_fill_type;
    set_triplet_property();
    init_element_style(&::engrave::score::triplet_feel_style);
}

TripletFeel::TripletFeel(const TripletFeel &tf) : SystemText(ElementType::TRIPLET_FEEL, tf), triplet_feel_type_(tf.triplet_feel_type_) {}

void TripletFeel::set_triplet_property() {
    set_swing(true);

    switch (triplet_feel_type_) {
        case TripletFeelType::TRIPLET_8TH:
            set_swing_parameters(Constants::division / ::engrave::score::TripletFeel::eight_division,
                                 ::engrave::score::TripletFeel::triplet_ratio);
            break;

        case TripletFeelType::TRIPLET_16TH:
            set_swing_parameters(Constants::division / ::engrave::score::TripletFeel::sixteenth_division,
                                 ::engrave::score::TripletFeel::triplet_ratio);
            break;

        case TripletFeelType::DOTTED_8TH:
            set_swing_parameters(Constants::division / ::engrave::score::TripletFeel::eight_division,
                                 ::engrave::score::TripletFeel::dotted_ratio);
            break;

        case TripletFeelType::DOTTED_16TH:
            set_swing_parameters(Constants::division / ::engrave::score::TripletFeel::sixteenth_division,
                                 ::engrave::score::TripletFeel::dotted_ratio);
            break;

        case TripletFeelType::SCOTTISH_8TH:
            set_swing_parameters(Constants::division / ::engrave::score::TripletFeel::eight_division,
                                 ::engrave::score::TripletFeel::scottish_ratio);
            break;

        case TripletFeelType::SCOTTISH_16TH:
            set_swing_parameters(Constants::division / ::engrave::score::TripletFeel::sixteenth_division,
                                 ::engrave::score::TripletFeel::scottish_ratio);
            break;

        case TripletFeelType::NONE: set_swing_parameters(0, ::engrave::score::TripletFeel::zero_ratio); break;
    }

    if (auto it = ::engrave::score::tuplet_symbols.find(triplet_feel_type_); it != ::engrave::score::tuplet_symbols.end()) {
        set_xml_text(engrave::base::text_ops::arg(it->second, "<sym>staffPosLower3</sym><sym>", "</sym>"));
    }
}

//---------------------------------------------------------
//   propertyDefault
//---------------------------------------------------------

PropertyValue TripletFeel::property_default_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::FONT_SIZE: return style().style_v(Sid::SUB_TITLE_FONT_SIZE);

        case Pid::FONT_STYLE: return style().style_v(Sid::TEMPO_FONT_STYLE);

        default: return SystemText::property_default_impl(property_id);
    }
}

//---------------------------------------------------------
//   getPropertyStyle
//---------------------------------------------------------

Sid TripletFeel::get_property_style_impl(Pid id) const {
    switch (id) {
        case Pid::FONT_SIZE: return Sid::SUB_TITLE_FONT_SIZE;

        case Pid::FONT_STYLE: return Sid::TEMPO_FONT_STYLE;
        default: break;
    }

    return SystemText::get_property_style_impl(id);
}

} // namespace engrave::score
