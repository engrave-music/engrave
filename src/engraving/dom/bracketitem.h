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

#include <loia/string.h>
#include <loia/types.h>

#include "../types/types.h"
#include "engravingitem.h"
#include "stafflabel.h"

namespace mu::engraving {
struct Factory;

//---------------------------------------------------------
//   BracketItem
//---------------------------------------------------------

struct BracketItem final : EngravingItem {

public:
    PropertyValue get_property_impl(Pid) const;
    bool set_property_impl(Pid, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;

    inline loia::usize bracket_span() const { return bracket_span_; }

    inline BracketType bracket_type() const { return bracket_type_; }

    inline void set_bracket_span(loia::usize v) { bracket_span_ = v; }

    inline void set_bracket_type(BracketType v) { bracket_type_ = v; }

    inline staff_idx_t start_staff_idx() const { return start_staff_idx_; }

    inline void set_start_staff_idx(staff_idx_t staff_idx) { start_staff_idx_ = staff_idx; }

    Staff *start_staff() const;

    inline loia::usize column() const { return column_; }

    inline void set_column(loia::usize v) { column_ = v; }

    inline StaffLabel &label() { return name_; }

    inline const StaffLabel &label() const { return name_; }

    inline const loia::String &long_name() const { return name_.long_name(); }

    inline const loia::String &short_name() const { return name_.short_name(); }

    inline bool show_text() const { return show_text_; }

    inline bool show_bracket() const { return show_bracket_; }

    bool intersects(const BracketItem *other) const;
    bool intersects(staff_idx_t first, staff_idx_t last) const;

private:

    friend struct Factory;

    BracketItem(DummyParentOr<EngravingItem> parent);
    BracketItem(DummyParentOr<EngravingItem> parent, BracketType bracket_type, loia::usize span);

    BracketType bracket_type_ = BracketType::NO_BRACKET;
    loia::usize column_ = 0;
    loia::usize bracket_span_ = 0;
    staff_idx_t start_staff_idx_ = muse::nidx;

    StaffLabel name_ = StaffLabel(loia::String("GROUP"), loia::String("GR."));
    bool show_text_ = true;
    bool show_bracket_ = true;
};

inline BracketItem *to_bracket_item(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_bracket_item());
    return static_cast<BracketItem *>(e);
}

inline const BracketItem *to_bracket_item(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_bracket_item());
    return static_cast<const BracketItem *>(e);
}
} // namespace mu::engraving
