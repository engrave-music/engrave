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

#include <loia/fn.h>

#include "../types/types.h"
#include "beam.h"
#include "chord.h"
#include "draw/types/painterpath.h"
#include "durationtype.h"
#include "engravingitem.h"

namespace mu::engraving {
struct Chord;

struct TremoloSingleChord final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::TREMOLO_SINGLECHORD)

public:

    TremoloSingleChord &operator=(const TremoloSingleChord &) = delete;

    ~TremoloSingleChord();

    inline Chord *chord() const { return to_chord(ownership_parent()); }

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

    void set_tremolo_type(TremoloType t);

    inline TremoloType tremolo_type() const { return tremolo_type_; }

    double min_height() const;

    double chord_mag() const;

    TDuration duration_type() const;
    void set_duration_type(TDuration d);

    Fraction tremolo_len() const;

    inline bool is_buzz_roll() const { return tremolo_type_ == TremoloType::BUZZ_ROLL; }

    inline int lines() const { return lines_; }

    void spatium_changed_impl(double old_value, double new_value);
    void local_spatium_changed_impl(double old_value, double new_value);
    void style_changed_impl();
    staff_idx_t v_staff_idx_impl() const;

    inline bool play_tremolo() const { return play_tremolo_; }

    inline void set_play_tremolo(bool v) { play_tremolo_ = v; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid property_id) const;

    muse::draw::PainterPath base_path(double stretch = 0) const;

    inline const muse::draw::PainterPath &path() const { return path_; }

    inline void set_path(const muse::draw::PainterPath &p) { path_ = p; }

    void compute_shape();

private:
    friend struct CheckpointAccess;
    friend struct Factory;
    friend struct CloneDispatch;

    TremoloSingleChord(DummyParentOr<Chord> parent);
    TremoloSingleChord(const TremoloSingleChord &);

    TremoloType tremolo_type_ = TremoloType::INVALID_TREMOLO;
    TDuration duration_type_;
    muse::draw::PainterPath path_;
    bool play_tremolo_ = true;

    int lines_ = 0; // derived from _subtype
};
} // namespace mu::engraving
