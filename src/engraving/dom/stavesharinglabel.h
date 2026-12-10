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

#include "stafftextbase.h"

namespace mu::engraving {
struct StaveSharingLabel final : StaffTextBase {
private:
    DECLARE_CLASSOF(ElementType::STAVE_SHARING_LABEL)

public:
    StaveSharingLabel(DummyParentOr<Segment> parent, TextStyleType tid = TextStyleType::STAVE_SHARING);
};

inline StaveSharingLabel *to_stave_sharing_label(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_stave_sharing_label());
    return static_cast<StaveSharingLabel *>(e);
}

inline const StaveSharingLabel *to_stave_sharing_label(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_stave_sharing_label());
    return static_cast<const StaveSharingLabel *>(e);
}
} // namespace mu::engraving
