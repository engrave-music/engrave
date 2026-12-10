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

#include "global/types/text_ops.h"
#include "rest.h"
#include "utils.h"

namespace mu::engraving {
struct Segment;

struct MeasureRepeat final : Rest {
private:
    DECLARE_CLASSOF(ElementType::MEASURE_REPEAT)

public:
    MeasureRepeat(DummyParentOr<Segment> parent);
    MeasureRepeat(const MeasureRepeat &);
    MeasureRepeat &operator=(const MeasureRepeat &) = delete;

    inline EngravingItem *linked_clone_impl() { return EngravingItem::linked_clone_impl(); }

    static constexpr int max_num_measures = 4;

    void set_num_measures(int n);

    inline int num_measures() const { return num_measures_; }

    inline void set_number_offset(const Spatium y) { number_offset_ = y; }

    inline Spatium number_offset() const { return number_offset_; }

    Measure *first_measure_of_group() const;
    const Measure *referring_measure(const Measure *measure) const;

    Fraction ticks_impl() const;

    inline Fraction actual_ticks() const { return raw_ticks(); }

    PropertyValue property_default_impl(Pid) const;
    bool set_property_impl(Pid, const PropertyValue &);
    PropertyValue get_property_impl(Pid) const;

    inline bool place_multiple_impl() const { return num_measures() == 1; } // prevent overlapping additions with range selection

    RectF number_rect_impl() const;

    PointF number_position(const RectF &number_bbox) const;

    struct LayoutData : public Rest::LayoutData {
        SymId sym_id = SymId::NO_SYM;
        SymIdList number_sym;

        inline void set_sym_id(SymId id) { sym_id = id; }

        inline void set_number_sym(int n) { number_sym = time_sig_sym_ids_from_string(muse::text_ops::number(n)); }

        inline void set_number_sym(const loia::String &s) { number_sym = time_sig_sym_ids_from_string(s); }

        inline void clear_number_sym() { number_sym.clear(); }

        LineF extender_line_left = LineF();
        LineF extender_line_right = LineF();
    };
    DECLARE_LAYOUTDATA_METHODS(MeasureRepeat)

private:
    int num_measures_ = 0;
    Spatium number_offset_ = 0.0_sp; // vertical offset of number relative to its style position
};

inline MeasureRepeat *to_measure_repeat(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_measure_repeat());
    return static_cast<MeasureRepeat *>(e);
}

inline const MeasureRepeat *to_measure_repeat(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_measure_repeat());
    return static_cast<const MeasureRepeat *>(e);
}
} // namespace mu::engraving
