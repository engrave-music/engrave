module engrave.score.dom:impl_systemdivider;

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

System *SystemDivider::system() const {
    auto *parent = ownership_parent();
    return parent && parent->is_system() ? to_system(parent) : nullptr;
}

//---------------------------------------------------------
//   SystemDivider
//---------------------------------------------------------

static const ElementStyle divider_style =
    ElementStyle::of(StyledProperty{Sid::DIVIDER_LEFT_SIZE, Pid::SYMBOLS_SIZE}, // left or right is decided later
                     StyledProperty{Sid::MUSICAL_SYMBOL_FONT, Pid::SCORE_FONT});

SystemDivider::SystemDivider(DummyParentOr<System> parent) : Symbol(ElementType::SYSTEM_DIVIDER, parent, ElementFlag::SYSTEM) {
    // default value, but not valid until setDividerType()
    divider_type_ = SystemDividerType::LEFT;
    sym_ = SymId::SYSTEM_DIVIDER;
}

//---------------------------------------------------------
//   SystemDivider
//---------------------------------------------------------

SystemDivider::SystemDivider(const SystemDivider &sd)
    : Symbol(ElementType::SYSTEM_DIVIDER, sd), divider_type_(sd.divider_type_), authored_sym_(sd.authored_sym_) {}

SystemDivider::~SystemDivider() {
    // BSymbol's ordinary teardown parks nested symbols on the dummy. Divider
    // clones instead release their authored leaf tree with the output shell.
    const auto delete_leafs = [&](auto &&self, BSymbol &symbol) -> void {
        while (!symbol.leafs().empty()) {
            auto *leaf = symbol.leafs().back();
            self(self, *static_cast<BSymbol *>(leaf));
            symbol.remove(leaf);
            delete leaf;
        }
    };
    delete_leafs(delete_leafs, *this);
}

//---------------------------------------------------------
//   setDividerType
//---------------------------------------------------------

void SystemDivider::set_divider_type(SystemDividerType v) {
    before_write();
    divider_type_ = v;

    if (v == SystemDividerType::LEFT) {
        set_sym(SymNames::sym_id_by_name(style().style_st(Sid::DIVIDER_LEFT_SYM)));
    } else {
        set_sym(SymNames::sym_id_by_name(style().style_st(Sid::DIVIDER_RIGHT_SYM)));
    }

    init_element_style(&::engrave::score::divider_style);
}

void SystemDivider::style_changed_impl() {
    if (authored_sym_) {
        set_sym(*authored_sym_);
    } else if (divider_type_ == SystemDividerType::LEFT) {
        set_sym(SymNames::sym_id_by_name(style().style_st(Sid::DIVIDER_LEFT_SYM)));
    } else {
        set_sym(SymNames::sym_id_by_name(style().style_st(Sid::DIVIDER_RIGHT_SYM)));
    }

    if (is_styled(Pid::SYMBOLS_SIZE)) {
        symbols_size_ = style().style_d(get_property_style(Pid::SYMBOLS_SIZE));
    }

    Symbol::style_changed_impl();
}

Sid SystemDivider::get_property_style_impl(Pid id) const {
    if (id == Pid::SYMBOLS_SIZE) {
        return divider_type_ == SystemDividerType::LEFT ? Sid::DIVIDER_LEFT_SIZE : Sid::DIVIDER_RIGHT_SIZE;
    }

    return Symbol::get_property_style_impl(id);
}

void SystemDivider::reset_impl() {
    before_write();
    Symbol::reset_impl();
    set_generated(true);
}

//---------------------------------------------------------
//   drag
//---------------------------------------------------------

PropertyValue SystemDivider::property_default_impl(Pid id) const {
    switch (id) {
        case Pid::SYMBOLS_SIZE:
            return style().style_d(divider_type_ == SystemDividerType::LEFT ? Sid::DIVIDER_LEFT_SIZE : Sid::DIVIDER_RIGHT_SIZE);
        default: return Symbol::property_default_impl(id);
    }
}
} // namespace engrave::score
