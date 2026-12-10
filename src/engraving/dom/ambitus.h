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
#include "accidental.h"
#include "engravingitem.h"
#include "pitchspelling.h"

namespace mu::engraving {
struct Factory;

struct Ambitus final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::AMBITUS)

public:
    ~Ambitus();

    inline void clear_dom_links_for_rollback() noexcept {
        top_accidental_ = {};
        bottom_accidental_ = {};
        EngravingItem::clear_dom_links_for_rollback();
    }

    static constexpr NoteHeadGroup noteheadgroup_default = NoteHeadGroup::HEAD_NORMAL;
    static constexpr NoteHeadType noteheadtype_default = NoteHeadType::HEAD_AUTO;
    static constexpr DirectionH direction_default = DirectionH::AUTO;
    static constexpr bool hasline_default = true;
    static constexpr Spatium linewidth_default = 0.12_sp;
    static constexpr Spatium lineoffset_default = 0.8_sp; // the distance between notehead and line

    double mag_impl() const;

    void init_from(Ambitus *a);

    // getters and setters
    inline NoteHeadGroup note_head_group() const { return note_head_group_; }

    inline NoteHeadType note_head_type() const { return note_head_type_; }

    inline DirectionH direction() const { return direction_; }

    inline bool has_line() const { return has_line_; }

    inline Spatium line_width() const { return line_width_; }

    inline int top_octave() const { return (top_pitch_ / ::mu::engraving::pitch_delta_octave) - 1; }

    inline int bottom_octave() const { return (bottom_pitch_ / ::mu::engraving::pitch_delta_octave) - 1; }

    inline int top_pitch() const { return top_pitch_; }

    inline int bottom_pitch() const { return bottom_pitch_; }

    inline int top_tpc() const { return top_tpc_; }

    inline int bottom_tpc() const { return bottom_tpc_; }

    Accidental *top_accidental() const;

    Accidental *bottom_accidental() const;

    inline AccidentalId top_accidental_id() const noexcept { return top_accidental_; }

    inline AccidentalId bottom_accidental_id() const noexcept { return bottom_accidental_; }

    inline void set_note_head_group(NoteHeadGroup val) { note_head_group_ = val; }

    inline void set_note_head_type(NoteHeadType val) { note_head_type_ = val; }

    inline void set_direction(DirectionH val) { direction_ = val; }

    inline void set_has_line(bool val) { has_line_ = val; }

    inline void set_line_width(Spatium val) { line_width_ = val; }

    void set_top_pitch(int val, bool apply_logic = true);
    void set_bottom_pitch(int val, bool apply_logic = true);
    void set_top_tpc(int val, bool apply_logic = true);
    void set_bottom_tpc(int val, bool apply_logic = true);

    // some utility functions
    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    SymId note_head() const;
    double head_width() const;

    // re-implemented virtual functions
    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);
    void set_track_impl(track_idx_t val);

    void remove_impl(EngravingItem *);

    // properties
    PropertyValue get_property_impl(Pid) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;

    static AccidentalType accidental_type(int tpc, Key key);
    static int staff_line(int tpc, int pitch, ClefType clf);

    struct LayoutData : public EngravingItem::LayoutData {
        PointF top_pos;    // position of top note symbol
        PointF bottom_pos; // position of bottom note symbol
        LineF line;        // the drawn line
    };
    DECLARE_LAYOUTDATA_METHODS(Ambitus)

private:

    friend struct CheckpointAccess;
    friend struct Factory;
    friend struct CloneDispatch;
    Ambitus(DummyParentOr<Segment> parent);
    Ambitus(const Ambitus &a);

    void normalize();

    struct Ranges {
        int top_tpc = Tpc::TPC_INVALID;
        int bottom_tpc = Tpc::TPC_INVALID;
        int top_pitch = ::mu::engraving::invalid_pitch;
        int bottom_pitch = ::mu::engraving::max_pitch + 1;
    };

    Ranges estimate_ranges() const; // scan staff up to next section break and update range pitches

    NoteHeadGroup note_head_group_ = ::mu::engraving::Ambitus::noteheadgroup_default;
    NoteHeadType note_head_type_ = ::mu::engraving::Ambitus::noteheadtype_default;
    DirectionH direction_ = ::mu::engraving::Ambitus::direction_default;
    bool has_line_ = ::mu::engraving::Ambitus::hasline_default;
    Spatium line_width_;
    AccidentalId top_accidental_{};
    AccidentalId bottom_accidental_{};
    int top_pitch_ = ::mu::engraving::invalid_pitch, bottom_pitch_ = ::mu::engraving::invalid_pitch;
    int top_tpc_ = Tpc::TPC_INVALID, bottom_tpc_ = Tpc::TPC_INVALID;
};

inline Ambitus *to_ambitus(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_ambitus());
    return static_cast<Ambitus *>(e);
}

inline const Ambitus *to_ambitus(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_ambitus());
    return static_cast<const Ambitus *>(e);
}
} // namespace mu::engraving
