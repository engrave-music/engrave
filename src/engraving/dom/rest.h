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

#include <loia/algo.h>
#include <loia/fn.h>
#include <loia/vec.h>

#include "chordrest.h"
#include "containers.h"
#include "notedotdata.h"

namespace mu::engraving {
struct TDuration;

struct RestVerticalClearance {
public:

    inline void reset() {
        above_ = 1000; // arbitrary high value
        below_ = 1000; // arbitrary high value
        locked_ = false;
    }

    inline int above() const { return above_; }

    inline int below() const { return below_; }

    inline void set_above(int v) { above_ = loia::max(loia::min(above_, v), 0); }

    inline void set_below(int v) { below_ = loia::max(loia::min(below_, v), 0); }

    inline bool locked() const { return locked_; }

    inline void set_locked(bool v) { locked_ = v; }

private:
    int above_ = 0.0; // In space units
    int below_ = 0.0; // In space units
    bool locked_ = false;
};

///     This class implements a rest.

struct Rest : ChordRest {
private:
    DECLARE_CLASSOF(ElementType::REST)

public:
    AuthoredOverrideTable authored_overrides;

    ~Rest();

    inline void clear_dom_links_for_rollback() noexcept {
        dead_slapped_ = {};
        ChordRest::clear_dom_links_for_rollback();
    }

    Rest &operator=(const Rest &) = delete;

    EngravingItem *linked_clone_impl();

    double mag_impl() const;
    double intrinsic_mag_impl() const;

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);
    void set_track_impl(track_idx_t val);

    inline bool is_gap() const { return gap_; }

    inline void set_gap(bool v) { gap_ = v; }

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);

    const NoteDotData *dot(int n) const;
    const loia::Vec<NoteDotData> &dot_list() const;

    inline int dot_line() const { return ldata()->dotline; }

    static int get_dotline(DurationType duration_type);
    bool accent();
    void set_accent(bool flag);

    bool is_whole_rest() const;
    bool is_breve_rest() const;

    DeadSlapped *dead_slapped() const;

    inline DeadSlappedId dead_slapped_id() const noexcept { return dead_slapped_; }

    double up_pos_impl() const;
    double down_pos_impl() const;
    double right_edge_impl() const;
    double center_x() const;
    RectF number_rect() const;

    inline bool align_with_other_rests() const { return align_with_other_rests_; }

    inline void set_align_with_other_rests(bool v) { align_with_other_rests_ = v; }

    void local_spatium_changed_impl(double old_value, double new_value);
    PropertyValue property_default_impl(Pid) const;
    void reset_property_impl(Pid id);
    bool set_property_impl(Pid property_id, const PropertyValue &v);
    PropertyValue get_property_impl(Pid property_id) const;

    bool should_not_be_drawn() const;

    inline RestVerticalClearance &vertical_clearance() { return mutldata()->vertical_clearance; }

    struct LayoutData : public ChordRest::LayoutData {
        int dotline = -1;
        RestVerticalClearance vertical_clearance;
        loia::Vec<NoteDotData> dots;
        loia::Vec<Rest *> merged_rests; // Rests from other voices that may be merged with this
        ld_field<SymId> sym = {"[Rest] sym", SymId::REST_QUARTER};
        // The "0" of a Jianpu rest; its bbox also covers the dots and lines.
        RectF jianpu_digit_box;
    };
    DECLARE_LAYOUTDATA_METHODS(Rest)

    SymId get_symbol(DurationType type, int line, int lines) const;
    double sym_width_no_ledger_lines(LayoutData *ldata) const;

    void set_offset_impl(const PointF &o);

protected:
    friend struct CheckpointAccess;
    friend struct CloneDispatch;
    friend struct PropertyDispatch;

    Rest(const ElementType &type, DummyParentOr<Segment> parent);
    Rest(const ElementType &type, DummyParentOr<Segment> parent, const TDuration &);
    Rest(const Rest &, bool link = false);
    Rest(ElementType type, const Rest &, bool link = false);

    Sid get_property_style_impl(Pid pid) const;

private:

    friend struct Factory;
    Rest(DummyParentOr<Segment> parent);
    Rest(DummyParentOr<Segment> parent, const TDuration &);

    // values calculated by layout:

    bool gap_ = false; // invisible and not selectable for user
    DeadSlappedId dead_slapped_{};

    bool align_with_other_rests_ = true;
};

inline Rest *to_rest(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_rest_family());
    return static_cast<Rest *>(e);
}

inline const Rest *to_rest(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_rest_family());
    return static_cast<const Rest *>(e);
}
} // namespace mu::engraving
