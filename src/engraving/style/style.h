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

#include <loia/array.h>
#include <loia/assert.h>
#include <loia/fn.h>
#include <loia/optional.h>
#include <loia/string.h>

#include "../types/propertyvalue.h"
#include "../types/spatium.h"
#include "global/io/iodevice.h"
#include "sid.h"

namespace mu::engraving::compat {
struct ReadChordListHook;
} // namespace mu::engraving::compat

namespace mu::engraving {
struct Score;
struct XmlReader;
struct XmlWriter;

namespace write {
struct Write470Features;
} // namespace write

struct MStyle {
    MStyle() = default;

    inline const PropertyValue &style_v(Sid idx) const { return value(idx); }

    inline Spatium style_s(Sid idx) const {
        LOIA_DEBUG_ASSERT(MStyle::value_type(idx) == PType::SPATIUM);
        return value(idx).value<Spatium>();
    }

    inline double style_absolute(Sid idx) const {
        LOIA_DEBUG_ASSERT(MStyle::value_type(idx) == PType::SPATIUM);
        return value_absolute(idx);
    }

    inline loia::String style_st(Sid idx) const {
        LOIA_DEBUG_ASSERT(MStyle::value_type(idx) == PType::STRING);
        return value(idx).value<loia::String>();
    }

    inline bool style_b(Sid idx) const {
        LOIA_DEBUG_ASSERT(MStyle::value_type(idx) == PType::BOOL);
        return value(idx).to_bool();
    }

    inline double style_d(Sid idx) const {
        LOIA_DEBUG_ASSERT(MStyle::value_type(idx) == PType::REAL);
        return value(idx).to_real();
    }

    inline int style_i(Sid idx) const { /* can be int or enum, so no assert */ return value(idx).to_int(); }

    const PropertyValue &value(Sid idx) const;
    double value_absolute(Sid idx) const;

    void set(Sid idx, const PropertyValue &v);
    void clear(Sid idx);

    inline double spatium() const { return style_d(Sid::SPATIUM); }

    inline void set_spatium(double v) { set(Sid::SPATIUM, v); }

    double default_spatium() const;

    bool is_default(Sid idx) const;

    inline bool has_explicit_value(Sid idx) const { return idx != Sid::NOSTYLE && values_[loia::usize(idx)].is_valid(); }

    void set_default_style_version(const int defaults_version);
    int default_style_version() const;

    bool read(muse::io::IODevice *device, bool ign = false);
    void read(XmlReader &e, compat::ReadChordListHook *read_chord_list_hook, int msc_version);
    bool write(muse::io::IODevice *device, bool transaction_snapshot = false);
    void save(XmlWriter &xml, bool optimize);
    void save_470(XmlWriter &xml, const write::Write470Features &features, bool force_show_one_instrument,
                  loia::Optional<loia::FnRef<void(XmlWriter &)>> write_inline_chord_list = loia::nullopt) const;
    static bool is_valid(muse::io::IODevice *device);

    void precompute_values();

    static PType value_type(const Sid);
    static const char *value_name(const Sid);
    static Sid style_idx(loia::StrView name);

private:
    bool read_properties(XmlReader &);

    void apply_compat_style_vals(int msc_version);

    loia::Array<PropertyValue, loia::usize(Sid::STYLES)> values_;
    loia::Array<double, loia::usize(Sid::STYLES)> precomputed_values_;
};

loia::Optional<loia::String> validate_style_470(const Score &score, const write::Write470Features &features);
} // namespace mu::engraving
