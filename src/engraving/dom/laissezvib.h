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

#include "tie.h"

namespace mu::engraving {
struct LaissezVib : Tie {
private:
    DECLARE_CLASSOF(ElementType::LAISSEZ_VIB);

public:
    LaissezVib(DummyParentOr<Note> parent);
    LaissezVib(const LaissezVib &);

    PropertyValue get_property_impl(Pid property_id) const;
    PropertyValue property_default_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);

    inline Spatium min_length() const { return min_length_; }

    inline void set_min_length(Spatium val) { min_length_ = val; }

    SymId sym_id() const;

    void set_end_note_impl(Note *note);
    void set_end_element_impl(EngravingItem *);

private:
    Spatium min_length_ = 2.0_sp;
};

inline LaissezVib *to_laissez_vib(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_laissez_vib());
    return static_cast<LaissezVib *>(e);
}

inline const LaissezVib *to_laissez_vib(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_laissez_vib());
    return static_cast<const LaissezVib *>(e);
}
} // namespace mu::engraving
