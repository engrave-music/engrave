module engrave.score.dom:impl_tripletfeel;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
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

static StyledText triplet_content(TripletFeelType type) {
    struct Pattern {
        TripletFeelType type;
        loia::Array<SymId, 3> straight;
        loia::Array<SymId, 6> played;
    };

    constexpr Pattern patterns[]{
        {TripletFeelType::TRIPLET_8TH,
         {SymId::TEXT_BLACK_NOTE_SHORT_STEM, SymId::TEXT_CONT8TH_BEAM_SHORT_STEM, SymId::TEXT_BLACK_NOTE_FRAC8TH_SHORT_STEM},
         {SymId::TEXT_BLACK_NOTE_SHORT_STEM, SymId::TEXT_TUPLET_BRACKET_START_SHORT_STEM, SymId::TEXT_TUPLET3_SHORT_STEM, SymId::NOTE8TH_UP,
          SymId::TEXT_TUPLET_BRACKET_END_SHORT_STEM}},
        {TripletFeelType::TRIPLET_16TH,
         {SymId::TEXT_BLACK_NOTE_SHORT_STEM, SymId::TEXT_CONT16TH_BEAM_SHORT_STEM, SymId::TEXT_BLACK_NOTE_FRAC16TH_SHORT_STEM},
         {SymId::TEXT_BLACK_NOTE_SHORT_STEM, SymId::TEXT_TUPLET_BRACKET_START_SHORT_STEM, SymId::TEXT_CONT8TH_BEAM_SHORT_STEM,
          SymId::TEXT_TUPLET3_SHORT_STEM, SymId::TEXT_BLACK_NOTE_FRAC16TH_SHORT_STEM, SymId::TEXT_TUPLET_BRACKET_END_SHORT_STEM}},
        {TripletFeelType::DOTTED_8TH,
         {SymId::TEXT_BLACK_NOTE_SHORT_STEM, SymId::TEXT_CONT8TH_BEAM_SHORT_STEM, SymId::TEXT_BLACK_NOTE_FRAC8TH_SHORT_STEM},
         {SymId::TEXT_BLACK_NOTE_SHORT_STEM, SymId::TEXT_CONT8TH_BEAM_SHORT_STEM, SymId::TEXT_AUGMENTATION_DOT,
          SymId::TEXT_CONT8TH_BEAM_SHORT_STEM, SymId::TEXT_BLACK_NOTE_FRAC16TH_SHORT_STEM}},
        {TripletFeelType::DOTTED_16TH,
         {SymId::TEXT_BLACK_NOTE_SHORT_STEM, SymId::TEXT_CONT16TH_BEAM_SHORT_STEM, SymId::TEXT_BLACK_NOTE_FRAC16TH_SHORT_STEM},
         {SymId::TEXT_BLACK_NOTE_LONG_STEM, SymId::TEXT_CONT16TH_BEAM_LONG_STEM, SymId::TEXT_AUGMENTATION_DOT,
          SymId::TEXT_CONT16TH_BEAM_LONG_STEM, SymId::TEXT_BLACK_NOTE_FRAC32ND_LONG_STEM}},
        {TripletFeelType::SCOTTISH_8TH,
         {SymId::TEXT_BLACK_NOTE_SHORT_STEM, SymId::TEXT_CONT8TH_BEAM_SHORT_STEM, SymId::TEXT_BLACK_NOTE_FRAC8TH_SHORT_STEM},
         {SymId::TEXT_BLACK_NOTE_SHORT_STEM, SymId::TEXT_CONT16TH_BEAM_SHORT_STEM, SymId::TEXT_BLACK_NOTE_FRAC8TH_SHORT_STEM,
          SymId::TEXT_AUGMENTATION_DOT}},
        {TripletFeelType::SCOTTISH_16TH,
         {SymId::TEXT_BLACK_NOTE_SHORT_STEM, SymId::TEXT_CONT16TH_BEAM_SHORT_STEM, SymId::TEXT_BLACK_NOTE_FRAC16TH_SHORT_STEM},
         {SymId::TEXT_BLACK_NOTE_LONG_STEM, SymId::TEXT_CONT32ND_BEAM_LONG_STEM, SymId::TEXT_BLACK_NOTE_FRAC16TH_LONG_STEM,
          SymId::TEXT_AUGMENTATION_DOT}},
        {TripletFeelType::NONE,
         {SymId::TEXT_BLACK_NOTE_SHORT_STEM, SymId::TEXT_CONT8TH_BEAM_SHORT_STEM, SymId::TEXT_BLACK_NOTE_FRAC8TH_SHORT_STEM},
         {SymId::TEXT_BLACK_NOTE_SHORT_STEM, SymId::TEXT_CONT8TH_BEAM_SHORT_STEM, SymId::TEXT_BLACK_NOTE_FRAC8TH_SHORT_STEM}},
    };
    StyledText result;
    auto append_notes = [&](const auto &notes) {
        for (auto note : notes) {
            if (note == SymId::NO_SYM) break;
            result.append_symbol(SymId::STAFF_POS_LOWER3);
            result.append_symbol(note);
        }
    };
    for (const auto &pattern : patterns) {
        if (pattern.type != type) continue;
        append_notes(pattern.straight);
        result.append_text(" = ");
        append_notes(pattern.played);
        break;
    }
    return result;
}

TripletFeel::TripletFeel(DummyParentOr<Segment> parent, TripletFeelType triplet_fill_type)
    : SystemText(parent, TextStyleType::SYSTEM, ElementType::TRIPLET_FEEL) {
    triplet_feel_type_ = triplet_fill_type;
    set_triplet_property();
    init_element_style(&::engrave::score::triplet_feel_style);
}

TripletFeel::TripletFeel(const TripletFeel &tf) : SystemText(ElementType::TRIPLET_FEEL, tf), triplet_feel_type_(tf.triplet_feel_type_) {}

void TripletFeel::set_triplet_property() {
    before_write();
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

    set_styled_text(triplet_content(triplet_feel_type_));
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
