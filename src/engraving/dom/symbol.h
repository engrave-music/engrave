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

#ifndef MU_ENGRAVING_SYMBOL_H
#define MU_ENGRAVING_SYMBOL_H

#include <memory>

#include "bsymbol.h"
#include "draw/types/font.h"
#include "engraving/internal/engravingfontsprovider.h"

namespace mu::engraving {
struct Segment;
struct EngravingFont;

//---------------------------------------------------------
//   @@ Symbol
///    Symbol constructed from builtin symbol.
//
//   @P symbol       string       the SMuFL name of the symbol
//---------------------------------------------------------

struct Symbol : BSymbol {
private:
    DECLARE_CLASSOF(ElementType::SYMBOL)

public:
    Symbol(const ElementType &type, EngravingObject *parent, ElementFlags f = ElementFlag::NOTHING);
    Symbol(EngravingObject *parent, ElementFlags f = ElementFlag::NOTHING);
    Symbol(const Symbol &);

    Symbol &operator=(const Symbol &) = delete;

    Symbol *clone() const override { return new Symbol(*this); }

    void set_sym(SymId s, const std::shared_ptr<EngravingFont> &sf = nullptr);

    void set_score_font(const std::shared_ptr<EngravingFont> &font) { score_font_ = font; }

    void set_symbols_size(double size) { symbols_size_ = size; }

    void set_sym_angle(double angle) { sym_angle_ = angle; }

    SymId sym() const { return sym_; }

    const std::shared_ptr<EngravingFont> &score_font() const { return score_font_; }

    double symbols_size() const { return symbols_size_; }

    double sym_angle() const { return sym_angle_; }

    AsciiStringView sym_name() const;

    int subtype() const override { return int(sym_); }

    muse::TranslatableString subtype_user_name() const override;

    PropertyValue get_property(Pid) const override;
    bool set_property(Pid, const PropertyValue &) override;
    PropertyValue property_default(Pid) const override;

    double base_line() const override { return 0.0; }

    virtual Segment *segment() const { return (Segment *) ownership_parent(); }

    void reset() override;

protected:
    Symbol(ElementType type, const Symbol &);

    SymId sym_ = SymId::NO_SYM;
    std::shared_ptr<EngravingFont> score_font_ = nullptr;
    double symbols_size_ = 1.0;
    double sym_angle_ = 0.0;
};

//---------------------------------------------------------
//   @@ FSymbol
///    Symbol constructed from a font glyph (i.e. a text character or emoji).
//---------------------------------------------------------

struct FSymbol final : BSymbol {
private:
    DECLARE_CLASSOF(ElementType::FSYMBOL)

public:
    FSymbol(DummyParentOr<EngravingItem> parent);
    FSymbol(const FSymbol &);

    FSymbol *clone() const override { return new FSymbol(*this); }

    String to_string() const;

    double base_line() const override { return 0.0; }

    Segment *segment() const { return (Segment *) ownership_parent(); }

    const muse::draw::Font &font() const { return font_; }

    char32_t code() const { return code_; }

    void set_font(const muse::draw::Font &f);

    void set_code(char32_t val) { code_ = val; }

private:
    muse::draw::Font font_;
    char32_t code_ = 0; // character code point (Unicode)
};
} // namespace mu::engraving
#endif
