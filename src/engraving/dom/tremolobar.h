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
//---------------------------------------------------------
//   @@ TremoloBar
//
//   @P userMag    double
//   @P lineWidth  double
//   @P play       bool         play tremolo bar
//---------------------------------------------------------

enum class TremoloBarType : unsigned char { DIP = 0, DIVE, RELEASE_UP, INVERTED_DIP, RETURN, RELEASE_DOWN, CUSTOM };

struct TremoloBar final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::TREMOLOBAR)

public:

    inline PitchValues &points() { return points_; }

    inline const PitchValues &points() const { return points_; }

    inline void set_points(const PitchValues &p) { points_ = p; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    inline double user_mag() const { return user_mag_; }

    inline void set_user_mag(double m) { user_mag_ = m; }

    inline void set_line_width(Spatium v) { lw_ = v; }

    inline Spatium line_width() const { return lw_; }

    inline bool play() const { return play_; }

    inline void set_play(bool val) { play_ = val; }

    struct LayoutData : public EngravingItem::LayoutData {
        PolygonF polygon;
    };
    DECLARE_LAYOUTDATA_METHODS(TremoloBar)

private:

    friend struct Factory;
    TremoloBar(DummyParentOr<EngravingItem> parent);

    TremoloBarType parse_tremolo_bar_type_from_curve(const PitchValues &curve) const;
    void update_points_by_tremolo_bar_type(const TremoloBarType type);

    Spatium lw_;
    double user_mag_ = 1.0; // allowed 0.1 - 10.0
    bool play_ = true;

    PitchValues points_;
};

inline TremoloBar *to_tremolo_bar(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_tremolo_bar());
    return static_cast<TremoloBar *>(e);
}

inline const TremoloBar *to_tremolo_bar(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_tremolo_bar());
    return static_cast<const TremoloBar *>(e);
}
} // namespace mu::engraving
