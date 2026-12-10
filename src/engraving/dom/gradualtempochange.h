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

#include "../types/types.h"
#include "textlinebase.h"

namespace mu::engraving {
struct TempoText;

struct GradualTempoChange : TextLineBase {
private:
    DECLARE_CLASSOF(ElementType::GRADUAL_TEMPO_CHANGE)

public:
    GradualTempoChange(DummyParentOr<EngravingItem> parent);

    GradualTempoChangeType tempo_change_type() const;
    ChangeMethod easing_method() const;
    void set_tempo_change_type(const GradualTempoChangeType type);

    double tempo_change_factor() const;

    PropertyValue get_property_impl(Pid id) const;
    bool set_property_impl(Pid id, const PropertyValue &val);
    PropertyValue property_default_impl(Pid property_id) const;
    Sid get_property_style_impl(Pid id) const;

    inline bool snap_to_item_after() const { return snap_to_item_after_; }

    inline void set_snap_to_item_after(bool v) { snap_to_item_after_ = v; }

    bool adjust_for_rehearsal_mark(bool start) const;
    PointF line_pos_impl(Grip grip, System **system) const;

    SnapNode find_element_to_snap_before(const System *sys) const;
    TempoText *find_element_to_snap_after(const TextLineBaseSegmentData &seg) const;

private:
    GradualTempoChangeType tempo_change_type_ = GradualTempoChangeType::UNDEFINED;
    ChangeMethod tempo_easing_method_ = ChangeMethod::NORMAL;
    loia::Optional<float> tempo_change_factor_;

    bool snap_to_item_after_ = true;

    bool align_right_of_rehearsal_mark_ = true;
};

inline GradualTempoChange *to_gradual_tempo_change(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_gradual_tempo_change());
    return static_cast<GradualTempoChange *>(e);
}

inline const GradualTempoChange *to_gradual_tempo_change(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_gradual_tempo_change());
    return static_cast<const GradualTempoChange *>(e);
}
} // namespace mu::engraving
