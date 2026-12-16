module engrave.score.dom:impl_symbol;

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
import :score;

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
//   Symbol
//---------------------------------------------------------

Symbol::Symbol(const ElementType &type, EngravingObject *parent, ElementFlags f) : BSymbol(type, parent, f) {
    sym_ = SymId::ACCIDENTAL_SHARP; // arbitrary valid default
}

Symbol::Symbol(EngravingObject *parent, ElementFlags f) : Symbol(ElementType::SYMBOL, parent, f) {}

Symbol::Symbol(const Symbol &s) : Symbol(ElementType::SYMBOL, s) {}

Symbol::Symbol(ElementType type, const Symbol &s) : BSymbol(type, s) {
    sym_ = s.sym_;
    score_font_ = s.score_font_;
    symbols_size_ = s.symbols_size_;
    sym_angle_ = s.sym_angle_;
}

void Symbol::set_sym(SymId s, EngravingFont *sf) {
    before_write();
    sym_ = s;

    if (sf) {
        score_font_ = sf;
    }
}

//---------------------------------------------------------
//   symName
//---------------------------------------------------------

loia::StrView Symbol::sym_name() const { return SymNames::name_for_sym_id(sym_); }

//---------------------------------------------------------
//   Symbol::getProperty
//---------------------------------------------------------
PropertyValue Symbol::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::SYMBOL: return PropertyValue::from_value(sym_);
        case Pid::SCORE_FONT:
            if (score_font_) {
                return PropertyValue::from_value(engrave::base::text_ops::from_utf8(score_font_->name()));
            } else {
                return PropertyValue::from_value(loia::String());
            }
        case Pid::SYMBOLS_SIZE: return PropertyValue::from_value(symbols_size_);
        case Pid::SYMBOL_ANGLE: return PropertyValue::from_value(sym_angle_);
        default: break;
    }
    return BSymbol::get_property_impl(property_id);
}

//---------------------------------------------------------
//   Symbol::setProperty
//---------------------------------------------------------

bool Symbol::set_property_impl(Pid property_id, const PropertyValue &v) {
    before_write();
    switch (property_id) {
        case Pid::SYMBOL: sym_ = v.value<SymId>(); break;
        case Pid::SCORE_FONT: score_font_ = score()->engraving_fonts()->font_by_name(v.value<loia::String>()); break;
        case Pid::SYMBOLS_SIZE: symbols_size_ = v.to_double(); break;
        case Pid::SYMBOL_ANGLE: sym_angle_ = v.to_double(); break;
        default: return BSymbol::set_property_impl(property_id, v);
    }
    trigger_layout();
    return true;
}

//---------------------------------------------------------
//   propertyDefault
//---------------------------------------------------------

PropertyValue Symbol::property_default_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::SYMBOL: return SymId::ACCIDENTAL_SHARP;
        case Pid::SYMBOL_ANGLE: return 0.0;
        case Pid::SYMBOLS_SIZE: return 1.0;
        case Pid::SCORE_FONT:
            if (score_font_) {
                return style().style_st(Sid::MUSICAL_SYMBOL_FONT);
            } else {
                return loia::String();
            }
        default: break;
    }
    return EngravingItem::property_default_impl(property_id);
}

void Symbol::reset_impl() {
    before_write();
    reset_property_linked(Pid::SYMBOLS_SIZE);
    reset_property_linked(Pid::SYMBOL_ANGLE);
    reset_property_linked(Pid::SCORE_FONT);
    BSymbol::reset_impl();
}

//---------------------------------------------------------
//   FSymbol
//---------------------------------------------------------

FSymbol::FSymbol(DummyParentOr<EngravingItem> parent) : BSymbol(ElementType::FSYMBOL, parent) { code_ = 0; }

FSymbol::FSymbol(const FSymbol &s) : BSymbol(s) {
    font_ = s.font_;
    code_ = s.code_;
}

// A supplementary code point requires two UTF-16 code units, so return a String.

loia::String FSymbol::to_string() const { return engrave::base::text_ops::from_ucs4(code_); }

//---------------------------------------------------------
//   setFont
//---------------------------------------------------------

void FSymbol::set_font(const Font &f) {
    before_write();
    font_ = f;
}
} // namespace engrave::score
