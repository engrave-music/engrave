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

#include "engravingitem.h"

namespace mu::engraving {
//---------------------------------------------------------
//    @@ DeadSlapped
///     This class implements a dead slapped element.
//---------------------------------------------------------

struct DeadSlapped : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::DEAD_SLAPPED)

public:

    inline ~DeadSlapped() {}

    struct LayoutData : public EngravingItem::LayoutData {
        muse::draw::PainterPath path1;
        muse::draw::PainterPath path2;
    };
    DECLARE_LAYOUTDATA_METHODS(DeadSlapped)

private:

    friend struct Factory;

    DeadSlapped(Rest *parent);
};

inline DeadSlapped *to_dead_slapped(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_dead_slapped());
    return static_cast<DeadSlapped *>(e);
}

inline const DeadSlapped *to_dead_slapped(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_dead_slapped());
    return static_cast<const DeadSlapped *>(e);
}
} // namespace mu::engraving
