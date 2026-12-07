/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

#include <loia/btree.h>
#include <loia/flat_set.h>

#include "types.h"

namespace mu::engraving {
// Map from origin track to shared track
using SharedTrackMap = loia::BTreeMap<track_idx_t, track_idx_t>;

struct RenderedStaveSharingState {
    SharedTrackMap shared_track_map;
    bool is_user_map_valid = false;
    bool capacity_exhausted = false;
    bool operator==(const RenderedStaveSharingState &) const noexcept = default;
};

using RenderedStaveSharingStates = loia::FlatMap<Fraction, RenderedStaveSharingState>;
} // namespace mu::engraving
