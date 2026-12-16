module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

module engrave.score.dom:impl_bsymbol;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :infra_style;
import :infra_rhythm;
import :infra_harmony;
import :infra_staff;
import :object;
import :item_bases;
import :measure;
import :chord_note;
import :text;
import :staff;
import :page_layout;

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

using namespace engrave::score;

namespace engrave::score {
//---------------------------------------------------------
//   BSymbol
//---------------------------------------------------------

BSymbol::BSymbol(const ElementType &type, EngravingObject *parent, ElementFlags f) : EngravingItem(type, parent, f) {
    align_ = {AlignH::LEFT, AlignV::BASELINE};
}

BSymbol::BSymbol(const BSymbol &s) : BSymbol(s.type(), s) {}

BSymbol::BSymbol(ElementType type, const BSymbol &s) : EngravingItem(type, s) {
    align_ = s.align_;
    if (is_tx_snapshot_active()) {
        leafs_ = s.leafs_;
        return;
    }
    for (EngravingItem *e : s.leafs()) {
        EngravingItem *ee = e->clone();
        ee->set_ownership_parent(this);
        LOIA_DEBUG_ASSERT(!ee->dom_id().is_null());
        leafs_.push_back(EngravingObject::dom_handle(ee));
    }
}

BSymbol::~BSymbol() {
    loia::Vec<ItemId> owned = loia::move(leafs_);
    leafs_.clear();
    for (ItemId id : owned) {
        delete resolve(id);
    }
}

//---------------------------------------------------------
//   add
//---------------------------------------------------------

void BSymbol::add_impl(EngravingItem *e) {
    before_write();
    if (e->is_symbol() || e->is_image()) {
        e->set_ownership_parent(this);
        e->set_track(track());
        LOIA_DEBUG_ASSERT(!e->dom_id().is_null());
        leafs_.push_back(EngravingObject::dom_handle(e));
        to_b_symbol(e)->set_z(z() - 1); // draw on top of parent
        source_child_added(*this, e);
        e->added();
    } else {
        LOGD("BSymbol::add: unsupported type %s", e->type_name());
    }
}

//---------------------------------------------------------
//   scanElements
//---------------------------------------------------------

void BSymbol::scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const {
    func(this);
    for (EngravingItem *e : leafs()) {
        if (e) e->scan_elements(func);
    }
}

//---------------------------------------------------------
//   remove
//---------------------------------------------------------

void BSymbol::remove_impl(EngravingItem *e) {
    before_write();
    if (e->is_symbol() || e->is_image()) {
        if (!e->dom_id().is_null() && engrave::base::remove(leafs_, EngravingObject::dom_handle(e))) {
            source_child_removed(*this, e);
            e->removed();
        } else {
            LOGD("BSymbol::remove: element <%s> not found", e->type_name());
        }
    } else {
        LOGD("BSymbol::remove: unsupported type %s", e->type_name());
    }
}

//---------------------------------------------------------
//   pagePos
//---------------------------------------------------------

PointF BSymbol::page_pos_impl() const {
    if (ownership_parent() && (ownership_parent()->is_segment())) {
        PointF p(pos());
        System *system = segment()->measure()->system();
        if (system) {
            p.ry() += system->staff(staff_idx())->y() + system->y();
        }
        p.rx() = page_x();
        return p;
    } else {
        return EngravingItem::page_pos_impl();
    }
}

//---------------------------------------------------------
//   canvasPos
//---------------------------------------------------------

PointF BSymbol::canvas_pos_impl() const {
    if (ownership_parent() && (ownership_parent()->is_segment())) {
        PointF p(pos());
        Segment *s = to_segment(ownership_parent());

        System *system = s->measure()->system();
        if (system) {
            staff_idx_t si = staff_idx();
            p.ry() += system->staff(si)->y() + system->y();
            Page *page = system->page();
            if (page) {
                p.ry() += page->y();
            }
        }
        p.rx() = canvas_x();
        return p;
    } else {
        return EngravingItem::canvas_pos_impl();
    }
}
} // namespace engrave::score
