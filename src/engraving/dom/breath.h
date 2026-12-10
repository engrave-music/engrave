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

#include <loia/vec.h>

#include "engravingitem.h"

namespace mu::engraving {
struct Factory;

struct BreathType {
    SymId id = SymId::NO_SYM;
    bool is_caesura = false;
    double pause = false;
};

//!    breathType() is index in symList

struct Breath final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::BREATH)

public:

    double mag_impl() const;

    inline void set_sym_id(SymId id) { sym_id_ = id; }

    inline SymId sym_id() const { return sym_id_; }

    inline double pause() const { return pause_; }

    inline void set_pause(double v) { pause_ = v; }

    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    bool is_caesura() const;

    static const loia::Vec<BreathType> breath_list;

private:

    friend struct Factory;
    Breath(DummyParentOr<Segment> parent);

    double pause_ = 0.0;
    SymId sym_id_ = SymId::BREATH_MARK_COMMA;
};

inline Breath *to_breath(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_breath());
    return static_cast<Breath *>(e);
}

inline const Breath *to_breath(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_breath());
    return static_cast<const Breath *>(e);
}
} // namespace mu::engraving
