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

#include "../types/types.h"
#include "engravingitem.h"

namespace mu::engraving {
struct ChordRest;
struct Factory;
struct Measure;
struct Page;
struct Segment;
struct System;

//---------------------------------------------------------
//    Fermata
//---------------------------------------------------------

struct Fermata final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::FERMATA)

public:

    Fermata(const Fermata &) = default;
    Fermata &operator=(const Fermata &) = delete;

    double mag_impl() const;

    inline SymId sym_id() const { return sym_id_; }

    inline void set_sym_id(SymId id) { sym_id_ = id; }

    void set_sym_id_and_time_stretch(SymId id);
    FermataType fermata_type() const;

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;
    void reset_property_impl(Pid id);

    Segment *segment() const;

    Measure *measure() const;
    System *system() const;
    Page *page() const;

    inline double time_stretch() const { return time_stretch_; }

    inline void set_time_stretch(double val) { time_stretch_ = val; }

    inline bool play() const { return play_; }

    inline void set_play(bool val) { play_ = val; }

    struct LayoutData : EngravingItem::LayoutData {
        SymId sym_id = SymId::NO_SYM;
    };
    DECLARE_LAYOUTDATA_METHODS(Fermata)

private:

    friend struct Factory;
    Fermata(EngravingObject *parent);

    SymId sym_id_ = SymId::NO_SYM;
    double time_stretch_ = -1.0;
    bool play_ = true;
};

inline Fermata *to_fermata(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_fermata());
    return static_cast<Fermata *>(e);
}

inline const Fermata *to_fermata(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_fermata());
    return static_cast<const Fermata *>(e);
}
} // namespace mu::engraving
