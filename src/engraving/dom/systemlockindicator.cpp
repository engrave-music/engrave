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

#include "systemlockindicator.h"

#include "engraving/rendering/score/scorerenderer.h"
#include "measure.h"
#include "measurebase.h"
#include "rangelock.h"
#include "system.h"

namespace mu::engraving {
SystemLockIndicator::SystemLockIndicator(DummyParentOr<System> parent, const RangeLock *lock)
    : SystemIndicatorIcon(ElementType::SYSTEM_LOCK_INDICATOR, parent, ElementFlag::SYSTEM | ElementFlag::GENERATED), system_lock_(lock) {}

void SystemLockIndicator::set_selected(bool v) {
    EngravingItem::set_selected(v);
    renderer()->layout_item(this);
}
} // namespace mu::engraving
