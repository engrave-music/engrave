module;
#include "engrave/base/macros/global.h"

module engrave.score.dom:impl_tapping;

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
import :slurs;
import :notation;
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

namespace engrave::score {
Tapping::Tapping(DummyParentOr<ChordRest> parent) : Articulation(parent, ElementType::TAPPING) {}

Tapping::Tapping(const Tapping &other) : Articulation(ElementType::TAPPING, other) {
    hand_ = other.hand_;
    if (is_tx_snapshot_active()) {
        authored_overrides = other.authored_overrides;
    } else {
        clone_authored_overrides(authored_overrides, other.authored_overrides, *master_score()->eid_register());
    }
}

Tapping::LayoutData::~LayoutData() { delete tapping_text; }

Tapping::~Tapping() { release_layout_data(); }

LHTappingShowItems Tapping::lh_show_items() const {
    DO_ASSERT(hand_ == TappingHand::LEFT);

    const MStyle &s = style();
    bool tab_staff = staff_type()->is_tab_staff();

    return static_cast<LHTappingShowItems>(
        s.style_v(tab_staff ? Sid::LH_TAPPING_SHOW_ITEMS_TAB : Sid::LH_TAPPING_SHOW_ITEMS_NORMAL_STAVE).to_int());
}

void Tapping::style_changed_impl() {
    if (TappingText *t = text()) {
        t->style_changed();
    }
    Articulation::style_changed_impl();
}

double Tapping::mag_impl() const { return ldata()->mag() * Articulation::mag_impl(); }

static ElementStyle tap_text_style;

TappingText::TappingText(Tapping *parent)
    : TextBase(ElementType::TAPPING_TEXT, parent && parent->score() ? parent->score()->dummy() : nullptr, TextStyleType::HAMMER_ON_PULL_OFF,
               ElementFlag::GENERATED | ElementFlag::ON_STAFF) {
    if (parent) {
        set_layout_owner(*parent);
    }
    init_element_style(&tap_text_style);
}

TappingText::TappingText(const Tapping *parent)
    : TextBase(ElementType::TAPPING_TEXT,
               parent && parent->score() ? rendering::score::LayoutDataStore::active_layout_dummy(parent->score()) : nullptr,
               TextStyleType::HAMMER_ON_PULL_OFF, ElementFlag::GENERATED | ElementFlag::ON_STAFF) {
    if (parent) {
        set_layout_owner(*parent);
    }
    init_element_style(&tap_text_style);
}

TappingText::TappingText(const TappingText &t) : TextBase(t) {}

Color TappingText::cur_color_impl() const {
    if (const Tapping *t = tapping()) {
        return t->cur_color();
    }

    return EngravingItem::cur_color_impl();
}
} // namespace engrave::score
