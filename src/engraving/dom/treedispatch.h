/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

#include <loia/fn.h>

#include "../types/types.h"

namespace mu::engraving {
struct EngravingItem;
struct EngravingObject;
struct Score;

struct TreeDispatch {
    static void scan_elements(EngravingObject &obj, loia::FnRef<void(EngravingItem *)> func);
    static void set_score(EngravingObject &obj, Score *s);
    static void unlink_tracked(EngravingObject &obj);

    static void add(EngravingItem &item, EngravingItem *e);
    static void remove(EngravingItem &item, EngravingItem *e);
    static void set_track(EngravingItem &item, track_idx_t val);
    static void added(EngravingItem &item);
    static void removed(EngravingItem &item);

private:
    struct Impl;
};
} // namespace mu::engraving
