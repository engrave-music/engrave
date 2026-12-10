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

#include <loia/types.h>

#include "line.h"

namespace mu::engraving {
struct Vibrato final : SLine {
private:
    DECLARE_CLASSOF(ElementType::VIBRATO)

public:
    struct LayoutData : public SLine::LayoutData {
        loia::Vec<SymbolLineSegmentData> segments;
        ~LayoutData() noexcept;
    };
    DECLARE_LAYOUTDATA_METHODS(Vibrato)

    Vibrato(DummyParentOr<EngravingItem> parent);
    ~Vibrato();

    PointF line_pos_impl(Grip grip, System **system) const;

    const loia::Vec<SymbolLineSegmentData> &vibrato_segments() const;
    SymbolLineSegmentData *vibrato_segment_at(loia::usize idx);
    const SymbolLineSegmentData *vibrato_segment_at(loia::usize idx) const;

    inline void set_vibrato_type(VibratoType tt) { vibrato_type_ = tt; }

    inline VibratoType vibrato_type() const { return vibrato_type_; }

    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

private:
    VibratoType vibrato_type_ = VibratoType::GUITAR_VIBRATO;
};

inline Vibrato *to_vibrato(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_vibrato());
    return static_cast<Vibrato *>(e);
}

inline const Vibrato *to_vibrato(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_vibrato());
    return static_cast<const Vibrato *>(e);
}
} // namespace mu::engraving
