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

#include <loia/fn.h>
#include <loia/vec.h>

#include "engravingitem.h"

namespace mu::engraving {
//---------------------------------------------------------
//   @@ BSymbol
///    base class for Symbol and Image
//---------------------------------------------------------

struct BSymbol : EngravingItem {
public:
    ~BSymbol();

    inline void clear_dom_links_for_rollback() noexcept {
        leafs_.clear();
        EngravingItem::clear_dom_links_for_rollback();
    }

    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

    BSymbol &operator=(const BSymbol &) = delete;

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);

    inline Align align() const { return align_; }

    inline void set_align(Align a) { align_ = a; }

    inline DomHandleRange<EngravingItem> leafs() const noexcept { return DomHandleRange<EngravingItem>(score(), leafs_.as_span()); }

    inline const loia::Vec<ItemId> &leaf_ids() const noexcept { return leafs_; }

    PointF page_pos_impl() const;
    PointF canvas_pos_impl() const;

protected:
    BSymbol(const ElementType &type, EngravingObject *parent, ElementFlags f = ElementFlag::NOTHING);
    BSymbol(const BSymbol &);
    BSymbol(ElementType type, const BSymbol &);

private:

    loia::Vec<ItemId> leafs_;
    Align align_ = {AlignH::LEFT, AlignV::BASELINE};
};

inline BSymbol *to_b_symbol(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_b_symbol());
    return static_cast<BSymbol *>(e);
}

inline const BSymbol *to_b_symbol(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_b_symbol());
    return static_cast<const BSymbol *>(e);
}
} // namespace mu::engraving
