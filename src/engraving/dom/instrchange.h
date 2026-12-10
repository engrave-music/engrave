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

#include "instrument.h"
#include "segment.h"
#include "textbase.h"

namespace mu::engraving {
struct Clef;
struct KeySig;

struct InstrumentChange final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::INSTRUMENT_CHANGE)

public:
    InstrumentChange(EngravingObject *parent);
    InstrumentChange(const Instrument &, EngravingObject *parent);
    InstrumentChange(const InstrumentChange &);
    ~InstrumentChange();

    inline Instrument *instrument() const { return instrument_; }

    inline void set_instrument(Instrument *i) { instrument_ = i; }

    inline void set_instrument(Instrument &&i) { *instrument_ = i; }

    void set_instrument(const Instrument &i);

    loia::Vec<KeySig *> key_sigs(bool all = false) const;
    loia::Vec<Clef *> clefs() const;

    inline bool init() const { return init_; }

    inline void set_init(bool init) { init_ = init; }

    inline Segment *segment() const { return to_segment(ownership_parent()); }

    PropertyValue property_default_impl(Pid) const;

    inline bool place_multiple_impl() const { return false; }

private:

    Instrument *instrument_ = nullptr; // Staff holds ownership if part of score
    bool init_ = false;                // Set if the instrument has been set by the user, as there is no other way to tell.
};

inline InstrumentChange *to_instrument_change(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_instrument_change());
    return static_cast<InstrumentChange *>(e);
}

inline const InstrumentChange *to_instrument_change(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_instrument_change());
    return static_cast<const InstrumentChange *>(e);
}
} // namespace mu::engraving
