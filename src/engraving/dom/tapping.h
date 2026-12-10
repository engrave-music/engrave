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

#include "articulation.h"
#include "engraving/types/types.h"
#include "slur.h"
#include "textbase.h"

namespace mu::engraving {
struct TappingText;

struct TappingHalfSlurData {
    bool is_above = true;
    bool up = true;
    DirectionV slur_direction = DirectionV::AUTO;
    SlurStyleType style_type = SlurStyleType::SOLID;
    AutoOnOff mask_slur_tie = AutoOnOff::AUTO;
    PartialSpannerDirection partial_spanner_direction = PartialSpannerDirection::NONE;
    Slur::StemFloated stem_floated;
    Color color;
    int z = default_z(ElementType::TAPPING_HALF_SLUR);
    bool visible = true;
    bool autoplace = true;
    SlurTieSegmentData seg;
};

struct Tapping : Articulation {
private:
    DECLARE_CLASSOF(ElementType::TAPPING)

public:
    Tapping(const Tapping &);
    ~Tapping();

    AuthoredOverrideTable authored_overrides;

    inline bool is_user_modified_impl() const { return !authored_overrides.entries.empty(); }

    struct LayoutData : public Articulation::LayoutData {
        ~LayoutData();
        loia::Optional<TappingHalfSlurData> half_slur_above;
        loia::Optional<TappingHalfSlurData> half_slur_below;
        TappingText *tapping_text = nullptr;
    };
    DECLARE_LAYOUTDATA_METHODS(Tapping)

    inline TappingHand hand() const { return hand_; }

    inline void set_hand(TappingHand h) { hand_ = h; }

    inline TappingText *text() const { return is_layout_data_current() ? ldata()->tapping_text : nullptr; }

    inline void set_text(TappingText *text) { mutldata()->tapping_text = text; }

    inline const TappingHalfSlurData *half_slur_above() const {
        if (!is_layout_data_current()) return nullptr;
        const auto &opt = ldata()->half_slur_above;
        return opt ? &*opt : nullptr;
    }

    inline TappingHalfSlurData *mut_half_slur_above() {
        auto &opt = mutldata()->half_slur_above;
        return opt ? &*opt : nullptr;
    }

    inline const TappingHalfSlurData *half_slur_below() const {
        if (!is_layout_data_current()) return nullptr;
        const auto &opt = ldata()->half_slur_below;
        return opt ? &*opt : nullptr;
    }

    inline TappingHalfSlurData *mut_half_slur_below() {
        auto &opt = mutldata()->half_slur_below;
        return opt ? &*opt : nullptr;
    }

    LHTappingShowItems lh_show_items() const;

    void style_changed_impl();

    double mag_impl() const;

protected:
    friend struct mu::engraving::Factory;
    Tapping(DummyParentOr<ChordRest> parent);

private:
    TappingHand hand_ = TappingHand::INVALID;
};

inline Tapping *to_tapping(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_tapping());
    return static_cast<Tapping *>(e);
}

inline const Tapping *to_tapping(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_tapping());
    return static_cast<const Tapping *>(e);
}

struct TappingText final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::TAPPING_TEXT)

public:
    TappingText(Tapping *parent = nullptr);
    TappingText(const TappingText &t);

    inline Tapping *tapping() const { return to_tapping(ownership_parent()); }

    Color cur_color_impl() const;
};
} // namespace mu::engraving
