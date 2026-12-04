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
#include <memory>

#include <loia/hash_map.h>
#include <loia/string.h>
#include <loia/vec.h>

#include "draw/types/font.h"
#include "draw/types/geometry.h"
#include "engraving/types/propertyvalue.h"
#include "global/flatmap.h"
#include "global/types/string.h"
#include "infrastructure/shape.h"
#include "infrastructure/smufl.h"
#include "io/iodevice.h"
#include "style/sid.h"
#include "types/symid.h"

namespace muse::draw {
struct FontProvider;
struct Painter;
} // namespace muse::draw

namespace mu::engraving {
struct Shape;
struct EngravingFontsProvider;
struct EngravingFont;
using EngravingFontPtr = std::shared_ptr<EngravingFont>;

struct EngravingFont {

    EngravingFont(muse::draw::FontProvider &font_provider, const EngravingFontsProvider &engraving_fonts, loia::StrView name,
                  loia::StrView family, loia::StrView file_path, loia::StrView metadata_path);
    EngravingFont(muse::draw::FontProvider &font_provider, const EngravingFontsProvider &engraving_fonts, loia::StrView name,
                  loia::StrView family, std::shared_ptr<muse::io::IODevice> font, std::shared_ptr<muse::io::IODevice> metadata);
    EngravingFont(const EngravingFont &other);

    const loia::String &name() const;
    const loia::String &family() const;

    loia::HashMap<Sid, PropertyValue> engraving_defaults() const;
    double text_enclosure_thickness();

    char32_t sym_code(SymId id) const;
    SymId from_code(char32_t code) const;
    String to_string(SymId id) const;

    bool is_valid(SymId id) const;

    RectF bbox(SymId id, double mag) const;
    RectF bbox(SymId id, const SizeF &) const;
    RectF bbox(const SymIdList &s, double mag) const;
    RectF bbox(const SymIdList &s, const SizeF &mag) const;
    Shape shape(const SymIdList &s, double mag) const;
    Shape shape(const SymIdList &s, const SizeF &mag) const;
    Shape shape_with_cutouts(SymId id, double mag);
    Shape shape_with_cutouts(SymId id, const SizeF &mag);

    double width(SymId id, double mag) const;
    double width(const SymIdList &, double mag) const;
    double height(SymId id, double mag) const;
    double advance(SymId id, double mag) const;

    PointF smufl_anchor(SymId sym_id, SmuflAnchorId anchor_id, double mag) const;

    // Draw
    void draw(SymId id, muse::draw::Painter *p, double mag, const PointF &pos, const double angle = 0) const;
    void draw(SymId id, muse::draw::Painter *p, const SizeF &mag, const PointF &pos, const double angle = 0) const;

    void draw(const SymIdList &ids, muse::draw::Painter *p, double mag, const PointF &pos, const double angle = 0) const;
    void draw(const SymIdList &ids, muse::draw::Painter *p, const SizeF &mag, const PointF &pos, const double angle = 0) const;

    void ensure_load();

private:

    friend struct SymbolFonts;

    struct Sym {
        char32_t code;
        RectF bbox;
        Shape shape_with_cutouts;
        double advance = 0.0;

        muse::FlatMap<SmuflAnchorId, PointF> smufl_anchors;
        SymIdList sub_symbol_ids;

        bool is_valid() const { return code != 0 && bbox.is_valid(); }

        bool is_compound() const { return !sub_symbol_ids.empty(); }
    };

    struct Metadata;
    void load_glyphs_with_anchors(const Metadata &metadata);
    void load_composed_glyphs();
    void load_stylistic_alternates(const Metadata &metadata);
    void load_engraving_defaults(const Metadata &metadata);
    void compute_metrics(Sym &sym, const Smufl::Code &code);

    void construct_shape_with_cutouts(Shape &shape, SymId id);

    Sym &sym(SymId id);
    const Sym &sym(SymId id) const;

    bool use_fallback_font(SymId id) const;

    muse::draw::FontProvider *font_provider() const { return font_provider_; }

    const EngravingFontsProvider *engraving_fonts() const { return engraving_fonts_; }

    muse::draw::FontProvider *font_provider_ = nullptr;
    const EngravingFontsProvider *engraving_fonts_ = nullptr;
    bool loaded_ = false;
    loia::Vec<Sym> symbols_;
    mutable muse::draw::Font font_;

    loia::String name_;
    loia::String family_;
    loia::String font_path_;
    loia::String metadata_path_;
    std::shared_ptr<muse::io::IODevice> font_device_;
    std::shared_ptr<muse::io::IODevice> metadata_device_;

    loia::HashMap<Sid, PropertyValue> engraving_defaults_;
    double text_enclosure_thickness_ = 0;
};
} // namespace mu::engraving
