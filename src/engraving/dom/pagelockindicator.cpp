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

#include "pagelockindicator.h"

#include "engraving/rendering/score/scorerenderer.h"
#include "measure.h"
#include "measurebase.h"
#include "page.h"
#include "rangelock.h"
#include "system.h"

namespace mu::engraving {
PageLockIndicator::PageLockIndicator(DummyParentOr<System> parent, const RangeLock *lock)
    : SystemIndicatorIcon(ElementType::PAGE_LOCK_INDICATOR, parent, ElementFlag::SYSTEM | ElementFlag::GENERATED), page_lock_(lock) {}

void PageLockIndicator::set_selected(bool v) {
    EngravingItem::set_selected(v);
    renderer()->layout_item(this);
}

const Page *PageLockIndicator::page() const { return system() ? system()->page() : nullptr; }
} // namespace mu::engraving
