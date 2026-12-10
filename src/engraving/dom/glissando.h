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

#include <loia/optional.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "../types/types.h"
#include "engravingitem.h"
#include "line.h"
#include "property.h"

namespace mu::engraving {
struct Note;
enum class GlissandoType : unsigned char;

struct Glissando final : SLine {
private:
    DECLARE_CLASSOF(ElementType::GLISSANDO)

    M_PROPERTY(loia::String, text, set_text)
    M_PROPERTY(GlissandoType, glissando_type, set_glissando_type)
    M_PROPERTY(GlissandoStyle, glissando_style, set_glissando_style)
    M_PROPERTY(bool, glissando_shift, set_glissando_shift)
    M_PROPERTY(loia::String, font_face, set_font_face)
    M_PROPERTY(double, font_size, set_font_size)
    M_PROPERTY(bool, show_text, set_show_text)
    M_PROPERTY(FontStyle, font_style, set_font_style)
    M_PROPERTY(int, ease_in, set_ease_in)
    M_PROPERTY(int, ease_out, set_ease_out)

public:
    struct LayoutData : public SLine::LayoutData {
        loia::Vec<LineSegmentDataBase> segments;
        ~LayoutData() noexcept;
    };
    DECLARE_LAYOUTDATA_METHODS(Glissando)

    static constexpr double gliss_palette_width = 4.0;
    static constexpr double gliss_palette_height = 4.0;

    Glissando(DummyParentOr<EngravingItem> parent);
    Glissando(const Glissando &);

    static Note *guess_initial_note(Chord *chord);

    inline loia::Optional<bool> is_harp_gliss() const { return is_harp_gliss_; }

    inline void set_is_harp_gliss(loia::Optional<bool> v) { is_harp_gliss_ = v; }

    const loia::Vec<LineSegmentDataBase> &glissando_segments() const;
    LineSegmentDataBase *glissando_segment_at(loia::usize idx);
    const LineSegmentDataBase *glissando_segment_at(loia::usize idx) const;

    // property/style methods
    Sid get_property_style_impl(Pid id) const;
    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    static bool pitch_steps(const Spanner *spanner, loia::Vec<int> &pitch_offsets);

private:

    loia::Optional<bool> is_harp_gliss_ = loia::nullopt;
};

inline Glissando *to_glissando(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_glissando());
    return static_cast<Glissando *>(e);
}

inline const Glissando *to_glissando(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_glissando());
    return static_cast<const Glissando *>(e);
}
} // namespace mu::engraving
