/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2022 MuseScore Limited and others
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

#include "filterbase.h"

namespace mu::engraving {
struct SpannerFilter : FilterBase<SpannerFilter> {
    //!HACK Unfortunately, the behavior of different types of "spanners" is not consistent in terms of
    //!     calculation of their durations. This hack would not be actual once we'll get rid of "anchors" system
    static int spanner_actual_duration_ticks(const Spanner *spanner, const int nominal_duration_ticks);
    static bool is_multi_staff_spanner(const Spanner *spanner);

protected:
    friend struct FilterBase<SpannerFilter>;
    static bool is_playable(const EngravingItem *item, const RenderingContext &ctx);
};
} // namespace mu::engraving
