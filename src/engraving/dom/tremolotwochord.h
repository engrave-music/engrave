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
#include "beambase.h"
#include "chord.h"
#include "draw/types/painterpath.h"
#include "durationtype.h"
#include "engravingitem.h"

namespace mu::engraving {
struct Chord;

struct TremoloTwoChord final : BeamBase {
private:
    DECLARE_CLASSOF(ElementType::TREMOLO_TWOCHORD)

public:
    AuthoredOverrideTable authored_overrides;

    TremoloTwoChord &operator=(const TremoloTwoChord &) = delete;

    ~TremoloTwoChord();

    inline void clear_dom_links_for_rollback() noexcept {
        chord1_ = {};
        chord2_ = {};
        EngravingItem::clear_dom_links_for_rollback();
    }

    inline Chord *chord() const { return to_chord(ownership_parent()); }

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

    void set_tremolo_type(TremoloType t);

    inline TremoloType tremolo_type() const { return tremolo_type_; }

    double min_height() const;
    void reset_impl();

    PointF chord_beam_anchor(const ChordRest *chord, ChordBeamAnchorType anchor_type) const;

    double chord_mag() const;

    Chord *chord1() const;

    inline ChordId chord1_id() const noexcept { return chord1_; }

    void set_chord1(Chord *ch);

    Chord *chord2() const;

    inline ChordId chord2_id() const noexcept { return chord2_; }

    void set_chord2(Chord *ch);

    void set_chords(Chord *c1, Chord *c2);

    PairF beam_pos() const;

    TDuration duration_type() const;
    void set_duration_type(TDuration d);

    Fraction tremolo_len() const;

    inline int lines() const { return lines_; }

    bool cross_staff_beam_between() const;

    void trigger_layout_impl() const;

    inline TremoloStyle tremolo_style() const { return style_; }

    inline void set_tremolo_style(TremoloStyle v) { style_ = v; }

    void set_direction_impl(DirectionV v);

    void set_beam_fragment(const BeamFragment &bf);

    inline const BeamFragment &beam_fragment() const { return ldata()->beam_fragment; }

    inline BeamFragment &beam_fragment() { return mutldata()->beam_fragment; }

    inline bool play_tremolo() const { return play_tremolo_; }

    inline void set_play_tremolo(bool v) { play_tremolo_ = v; }

    bool custom_style_applicable() const;

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid property_id) const;

    struct LayoutData : BeamBase::LayoutData {
        BeamFragment beam_fragment{};
    };
    DECLARE_LAYOUTDATA_METHODS(TremoloTwoChord)

    void clear_beam_segments_impl();

    int max_cr_move_impl() const;
    int min_cr_move_impl() const;

    //! NOTE for palettes
    muse::draw::PainterPath base_path(double stretch = 0) const;

    inline const muse::draw::PainterPath &path() const { return path_; }

    inline void set_path(const muse::draw::PainterPath &p) { path_ = p; }

    void compute_shape();
    //! -----------------

private:
    friend struct CheckpointAccess;
    friend struct Factory;
    friend struct CloneDispatch;

    TremoloTwoChord(DummyParentOr<Chord> parent);
    TremoloTwoChord(const TremoloTwoChord &);

    void set_beam_pos(const PairF &bp);

    TremoloType tremolo_type_ = TremoloType::INVALID_TREMOLO;
    ChordId chord1_{};
    ChordId chord2_{};
    TDuration duration_type_;
    bool play_tremolo_ = true;

    int lines_ = 0; // derived from _subtype
    TremoloStyle style_ = TremoloStyle::DEFAULT;

    //! NOTE for palette
    PainterPath path_;
};
} // namespace mu::engraving
