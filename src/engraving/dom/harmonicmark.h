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

#ifndef MU_ENGRAVING_HARMONICMARK_H
#define MU_ENGRAVING_HARMONICMARK_H

#include "chordtextlinebase.h"

namespace mu::engraving {
struct HarmonicMark;

//---------------------------------------------------------
//   @@ HarmonicMarkSegment
//---------------------------------------------------------

struct HarmonicMarkSegment final : TextLineBaseSegment {
private:
    DECLARE_CLASSOF(ElementType::HARMONIC_MARK_SEGMENT)

public:
    HarmonicMarkSegment(HarmonicMark *sp);

    HarmonicMark *harmonic_mark() const { return (HarmonicMark *) spanner(); }

    friend struct HarmonicMark;
};

//---------------------------------------------------------
//   @@ HarmonicMark
//---------------------------------------------------------

struct HarmonicMark final : ChordTextLineBase {
private:
    DECLARE_CLASSOF(ElementType::HARMONIC_MARK)

public:
    HarmonicMark(DummyParentOr<EngravingItem> parent);

    Anchor anchor() const override { return Anchor::SEGMENT; }

    LineSegment *create_line_segment() override;

    PropertyValue property_default_impl(Pid property_id) const;
    Sid get_property_style_impl(Pid) const;
    bool set_property_impl(Pid property_id, const PropertyValue &value);

private:

    loia::String text_;
};
} // namespace mu::engraving
#endif
