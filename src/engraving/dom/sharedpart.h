/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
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

#include <loia/string.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "../types/stavesharing.h"
#include "part.h"

namespace mu::engraving {
loia::String dump(const SharedTrackMap &map);

struct AuthoredStaveSharingState {
    SharedTrackMap user_track_map;
    bool is_reset = false;
    bool operator==(const AuthoredStaveSharingState &) const noexcept = default;
};

using AuthoredStaveSharingStates = loia::Vec<loia::Pair<Fraction, AuthoredStaveSharingState>>;

struct SharedPart final : Part {
private:
    DECLARE_CLASSOF(ElementType::SHARED_PART)

public:
    SharedPart(Score *score);

    inline SharedPart(CheckpointCopyTag, const SharedPart &other)
        : Part(CheckpointCopyTag{}, other), is_same_instruments_(other.is_same_instruments_), authored_states_(other.authored_states_),
          enabled_(other.enabled_), origin_parts_(other.origin_parts_) {}

    inline void clear_dom_links_for_rollback() noexcept {
        origin_parts_.clear();
        Part::clear_dom_links_for_rollback();
    }

    void add_origin_part(Part *p, loia::usize position = muse::nidx);
    void remove_origin_part(Part *p);

    loia::Vec<Part *> origin_parts() const;

    inline const loia::Vec<PartId> &origin_part_ids() const noexcept { return origin_parts_; }

    const Part *origin_part_impl(track_idx_t shared_track, const Fraction &tick) const;
    Part *origin_part_for_staff(staff_idx_t shared_staff_idx, const Fraction &tick) const;

    loia::String part_name_impl() const;

    PropertyValue get_property_impl(Pid pid) const;
    PropertyValue property_default_impl(Pid pid) const;
    bool set_property_impl(Pid pid, const PropertyValue &v);

    bool enabled() const;
    bool show_impl() const;

    const SharedTrackMap &track_map_at_tick(const Fraction &tick) const;
    const RenderedStaveSharingState *rendered_state_at_tick(const Fraction &tick) const;
    const RenderedStaveSharingStates &rendered_states() const;
    void set_rendered_state(const Fraction &tick, RenderedStaveSharingState state);
    void remove_rendered_states(const Fraction &start_tick, const Fraction &end_tick);

    inline const AuthoredStaveSharingStates &authored_states() const { return authored_states_; }

    const AuthoredStaveSharingState *exact_authored_state(const Fraction &tick) const;
    void set_authored_state(const Fraction &tick, AuthoredStaveSharingState state);
    void remove_authored_state(const Fraction &tick);
    void insert_time_shared(const Fraction &tick, const Fraction &len);

    bool is_same_instruments_at_tick(const Fraction &tick);

    inline bool is_same_instruments() const { return is_same_instruments_; }

private:
    Part *mapped_origin_part(track_idx_t shared_track, const Fraction &tick) const;

    void compute_is_same_instruments();
    bool is_same_instruments_ = true;

    AuthoredStaveSharingStates authored_states_;
    bool enabled_ = true;
    loia::Vec<PartId> origin_parts_;
};

inline SharedPart *to_shared_part(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_shared_part());
    return static_cast<SharedPart *>(e);
}

inline const SharedPart *to_shared_part(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_shared_part());
    return static_cast<const SharedPart *>(e);
}
} // namespace mu::engraving
