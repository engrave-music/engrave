/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

namespace mu::engraving {
struct EngravingItem;

struct CloneDispatch {
    static EngravingItem *clone(const EngravingItem &item);

private:
    struct Impl;
};
} // namespace mu::engraving
