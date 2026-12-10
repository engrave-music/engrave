/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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
#include <loia/hash_map.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "../dom/engravingobject.h"
#include "../dom/mscore.h"
#include "../types/types.h"
#include "engraving/dom/property.h"

namespace mu::engraving {
struct ScoreChanges {
    int tick_from = -1;
    int tick_to = -1;
    staff_idx_t staff_idx_from = muse::nidx;
    staff_idx_t staff_idx_to = muse::nidx;

    bool is_text_editing = false;

    loia::HashSet<EngravingObject *> changed_objects;
    ElementTypeSet changed_types;
    PropertyIdSet changed_property_id_set;

    inline bool is_valid_boundary() const {
        bool tick_range_valid = (tick_from != -1 && tick_to != -1);
        bool staff_range_valid = (staff_idx_from != muse::nidx && staff_idx_to != muse::nidx);

        return tick_range_valid && staff_range_valid;
    }

    inline bool is_valid() const { return is_valid_boundary() || !changed_types.empty(); }

    inline void clear() { *this = ScoreChanges(); }
};

bool note_change(EngravingObject *object);
loia::Vec<EngravingObject *> compound_objects(EngravingObject *object);

//
//    the following variables are reset on startCmd()
//    modified during cmd processing and used in endCmd() to
//    determine what to layout and what to repaint:

struct CmdState {
    ScoreChanges changes;
    loia::usize mutation_count = 0;
    LayoutFlags layout_flags;

    bool excerpts_changed = false;
    bool instruments_changed = false;
    MsError error = MsError::MS_NO_ERROR;
    bool error_is_warning = false;

    inline void set_error(MsError err, bool is_warning = false) {
        error = err;
        error_is_warning = is_warning;
    }

    inline void clear_error() { set_error(MsError::MS_NO_ERROR, false); }

    void reset();

    void set_update_mode(UpdateMode m);
    void assign_update_mode(UpdateMode m);

    inline bool layout_range() const { return update_mode_ == UpdateMode::LAYOUT; }

    void set_tick(const Fraction &t);
    void set_staff(staff_idx_t staff);
    void set_element(const EngravingItem *e);
    void unset_element(const EngravingItem *e);

    inline Fraction start_tick() const { return start_tick_; }

    inline Fraction end_tick() const { return end_tick_; }

    inline staff_idx_t start_staff() const { return start_staff_; }

    inline staff_idx_t end_staff() const { return end_staff_; }

    void delete_later(EngravingObject *e);
    loia::Vec<EngravingObject *> take_postponed_deletions();
    void flush_postponed_deletions();

    inline bool locked() const { return locked_; }

    inline void lock() { locked_ = true; }

    inline void unlock() { locked_ = false; }

private:
    void set_measure_base(const MeasureBase *mb);

    UpdateMode update_mode_ = UpdateMode::DO_NOTHING;
    Fraction start_tick_{-1, 1}; // start tick for mode LayoutTick
    Fraction end_tick_{-1, 1};   // end tick for mode LayoutTick
    staff_idx_t start_staff_ = muse::nidx;
    staff_idx_t end_staff_ = muse::nidx;
    const EngravingItem *el_ = nullptr;
    const MeasureBase *mb_ = nullptr;
    bool one_element_ = true;
    bool one_measure_base_ = true;
    loia::Vec<EngravingObject *> postponed_deletions_;

    bool locked_ = false;
};
} // namespace mu::engraving
