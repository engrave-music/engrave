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

#include <loia/btree.h>
#include <loia/optional.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "engraving/automation/automationtypes.h"
#include "engraving/types/bps.h"

namespace mu::engraving {
using PausesMap = loia::BTreeMap<int, double>;          // utick -> held seconds
using TempoValues = loia::Vec<loia::Pair<int, double>>; // utick -> bps, sorted by utick, no duplicate uticks

struct TempoTimePoint {
    int utick = 0;
    double time = 0.0;  // cumulative nominal elapsed time at utick, pauses already included
    double bps = 0.0;   // tempo held flat from utick until the next point (or indefinitely, for the last one)
    double pause = 0.0; // seconds held at utick before "time" was reached, if this point is a pause
};

struct TempoTimeline {
    void rebuild(const AutomationCurve &tempo_curve, const PausesMap &pauses);
    void rebuild(const TempoValues &tempo_values, const PausesMap &pauses);

    double utick2utime(int utick) const;
    int utime2utick(double time) const;
    BeatsPerSecond tempo(int utick) const;

    inline const PausesMap &pauses() const { return pauses_; }

    inline const loia::Vec<TempoTimePoint> &points() const { return points_; }

    inline const BeatsPerSecond &tempo_multiplier() const { return tempo_multiplier_; }

    void set_tempo_multiplier(const BeatsPerSecond &bps);

private:
    loia::Vec<TempoTimePoint> points_; // sorted by utick for O(logN) lookup
    PausesMap pauses_;
    BeatsPerSecond tempo_multiplier_ = 1.0;
};

// Runtime playback options are independent of serialized authored tempo curves.
struct RuntimeTempoState {
    BeatsPerSecond multiplier = 1.0;
    loia::Optional<TempoTimeline> override_timeline;
};
} // namespace mu::engraving
