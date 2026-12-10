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

#include <loia/utility.h>
#include <loia/vec.h>

#include "engraving/types/midicoreevent.h"

namespace mu::iex::midi {
struct MidiEvent : engraving::MidiCoreEvent {
protected:
    loia::Vec<uchar> edata_value;
    int len_value{0};
    int meta_type_value{0};

public:
    inline MidiEvent() {}

    inline MidiEvent(uchar t, uchar c, uchar a, uchar b) : MidiCoreEvent(t, c, a, b), len_value(0) {}

    inline const uchar *edata() const { return edata_value.data(); }

    inline void set_e_data(loia::Vec<uchar> &&d) { edata_value = loia::move(d); }

    inline int len() const { return len_value; }

    inline void set_len(int l) { len_value = l; }

    inline int meta_type() const { return meta_type_value; }

    inline void set_meta_type(int v) { meta_type_value = v; }
};
} // namespace mu::iex::midi
