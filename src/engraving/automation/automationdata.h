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

#include <loia/arc.h>
#include <loia/optional.h>

#include "automationtypes.h"

namespace mu::engraving {
struct AutomationData {
    const AutomationCurveMap &curves() const;
    const AutomationCurve &curve(const AutomationCurveKey &key) const;

    bool is_empty() const;

    //! NOTE: full replacement; any existing key absent from the argument is removed
    void set_curves(AutomationCurveMap curves);

    //! NOTE: replaces only the given curves, keeping all others; keys absent from the argument are untouched
    void replace_curves(AutomationCurveMap curves);

    //! NOTE: writes, moves, or erases points in one batch, per each edit's SetPoint/MovePoint/ErasePoint
    void edit_points(const AutomationCurveKey &key, const AutomationPointEdits &edits);

private:

    AutomationCurveMap curve_map_;
};

using AutomationDataPtr = loia::Optional<loia::Arc<AutomationData>>;
using AutomationDataConstPtr = loia::Optional<loia::Arc<const AutomationData>>;
} // namespace mu::engraving
