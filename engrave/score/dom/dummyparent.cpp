module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

module engrave.score.dom:impl_dummyparent;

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
import :parts;
import :page_layout;
import :score;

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

DummyParent::DummyParent(Score *score) : EngravingObject(ElementType::DUMMY, score) {}

DummyParent::~DummyParent() {
    while (!owned_.empty()) {
        const ObjectId id = owned_.back();
        owned_.pop_back();
        delete resolve(id);
    }
}

void DummyParent::add_owned(EngravingObject *o) {
    before_write();
    IF_ASSERT_FAILED(o != this) { return; }
    LOIA_DEBUG_ASSERT(!o->is_layout_owned());
    LOIA_DEBUG_ASSERT(!o->dom_id().is_null());
    owned_.push_back(o->dom_handle());
}

void DummyParent::remove_owned(ObjectId id) {
    before_write();
    // Search from the back: an unattached object is often reparented or deleted shortly after parking.
    for (loia::usize i = owned_.size(); i-- > 0;) {
        if (owned_[i] == id) {
            owned_.erase(owned_.begin() + i);
            return;
        }
    }
}
