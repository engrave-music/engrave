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

#include "textbase.h"

namespace mu::engraving {
//---------------------------------------------------------
//   @@ RehearsalMark
//---------------------------------------------------------

struct RehearsalMark final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::REHEARSAL_MARK)

public:
    enum class Type : unsigned char { MAIN = 0, ADDITIONAL };

    RehearsalMark(DummyParentOr<Segment> parent);

    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    PropertyValue property_default_impl(Pid id) const;

    void set_type(Type type);

    inline Type type() const { return type_; }

    void style_changed_impl();

private:
    void apply_type_style();

    Type type_ = Type::MAIN;
};

inline RehearsalMark *to_rehearsal_mark(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_rehearsal_mark());
    return static_cast<RehearsalMark *>(e);
}

inline const RehearsalMark *to_rehearsal_mark(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_rehearsal_mark());
    return static_cast<const RehearsalMark *>(e);
}
} // namespace mu::engraving
