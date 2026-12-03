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

#include "systemindicatoricon.h"

namespace mu::engraving {
struct RangeLock;

struct PageLockIndicator : SystemIndicatorIcon {
private:
    DECLARE_CLASSOF(ElementType::PAGE_LOCK_INDICATOR)

public:
    PageLockIndicator(DummyParentOr<System> parent, const RangeLock *lock);

    PageLockIndicator *clone() const override { return new PageLockIndicator(*this); }

    void set_selected(bool v) override;

    const RangeLock *page_lock() const { return page_lock_; }

    const Page *page() const;

    char16_t icon_code() const override { return 0xF4C3; }

    struct LayoutData : public IndicatorIcon::LayoutData {
        ld_field<RectF> inner_range_rect = {"[PageLockIndicator] innerRangeRect", RectF()};
    };
    DECLARE_LAYOUTDATA_METHODS(PageLockIndicator)

private:
    const RangeLock *page_lock_ = nullptr;
};
} // namespace mu::engraving
