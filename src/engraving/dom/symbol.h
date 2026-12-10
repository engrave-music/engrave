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

#pragma once

#include <loia/str_view.h>
#include <loia/string.h>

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

    void set_sym(SymId s, EngravingFont *sf = nullptr);

    inline void set_score_font(EngravingFont *font) { score_font_ = font; }

    inline void set_symbols_size(double size) { symbols_size_ = size; }

    inline void set_sym_angle(double angle) { sym_angle_ = angle; }

    inline SymId sym() const { return sym_; }

    inline EngravingFont *score_font() const { return score_font_; }

    inline double symbols_size() const { return symbols_size_; }

    inline double sym_angle() const { return sym_angle_; }

    loia::StrView sym_name() const;

    PropertyValue get_property_impl(Pid) const;
    bool set_property_impl(Pid, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    inline double base_line_impl() const { return 0.0; }

    inline Segment *segment() const { return is_system_divider() ? nullptr : (Segment *) ownership_parent(); }

    void reset_impl();

protected:
    Symbol(ElementType type, const Symbol &);

    SymId sym_ = SymId::NO_SYM;
    EngravingFont *score_font_ = nullptr;
    double symbols_size_ = 1.0;
    double sym_angle_ = 0.0;
};

inline Symbol *to_symbol(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_symbol());
    return static_cast<Symbol *>(e);
}

inline const Symbol *to_symbol(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_symbol());
    return static_cast<const Symbol *>(e);
}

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

    loia::String to_string() const;

    inline double base_line_impl() const { return 0.0; }

    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    inline const muse::draw::Font &font() const { return font_; }

    inline char32_t code() const { return code_; }

    void set_font(const muse::draw::Font &f);

    inline void set_code(char32_t val) { code_ = val; }

private:
    muse::draw::Font font_;
    char32_t code_ = 0; // character code point (Unicode)
};

inline FSymbol *to_f_symbol(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_f_symbol());
    return static_cast<FSymbol *>(e);
}

inline const FSymbol *to_f_symbol(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_f_symbol());
    return static_cast<const FSymbol *>(e);
}
} // namespace mu::engraving
