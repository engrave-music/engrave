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

#include "engravingitem.h"

namespace mu::engraving {
struct Factory;

constexpr bool breaks_coexist(LayoutBreakType a, LayoutBreakType b) {
    return (a == LayoutBreakType::PAGE && b == LayoutBreakType::SECTION) || (a == LayoutBreakType::SECTION && b == LayoutBreakType::PAGE);
}

//---------------------------------------------------------
//   @@ LayoutBreak
///    symbols for line break, page break etc.
//---------------------------------------------------------
struct LayoutBreak final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::LAYOUT_BREAK)

public:

    void set_ownership_parent(DummyParentOr<MeasureBase> parent);

    void set_layout_break_type(LayoutBreakType);

    inline LayoutBreakType layout_break_type() const { return layout_break_type_; }

    inline MeasureBase *measure() const { return (MeasureBase *) ownership_parent(); }

    inline double pause() const { return pause_; }

    inline void set_pause(double v) { pause_ = v; }

    inline bool start_with_long_names() const { return start_with_long_names_; }

    inline void set_start_with_long_names(bool v) { start_with_long_names_ = v; }

    inline bool start_with_measure_one() const { return start_with_measure_one_; }

    inline void set_start_with_measure_one(bool v) { start_with_measure_one_ = v; }

    inline bool first_system_indentation() const { return first_system_indentation_; }

    inline void set_first_system_indentation(bool v) { first_system_indentation_ = v; }

    inline bool show_courtesy() const { return show_courtesy_; }

    inline void set_show_courtesy(bool v) { show_courtesy_ = v; }

    inline bool is_page_break() const { return layout_break_type_ == LayoutBreakType::PAGE; }

    inline bool is_line_break() const { return layout_break_type_ == LayoutBreakType::LINE; }

    inline bool is_section_break() const { return layout_break_type_ == LayoutBreakType::SECTION; }

    inline bool is_no_break() const { return layout_break_type_ == LayoutBreakType::NOBREAK; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

private:

    friend struct CheckpointAccess;
    friend struct Factory;
    friend struct CloneDispatch;
    LayoutBreak(DummyParentOr<MeasureBase> parent);
    LayoutBreak(const LayoutBreak &);

    double pause_ = 0.0;
    bool start_with_long_names_ = false;
    bool start_with_measure_one_ = false;
    bool first_system_indentation_ = false;
    bool show_courtesy_ = false;
    LayoutBreakType layout_break_type_ = LayoutBreakType::NOBREAK;
};

inline LayoutBreak *to_layout_break(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_layout_break());
    return static_cast<LayoutBreak *>(e);
}

inline const LayoutBreak *to_layout_break(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_layout_break());
    return static_cast<const LayoutBreak *>(e);
}
} // namespace mu::engraving
