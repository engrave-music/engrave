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

#include <loia/optional.h>

#include "symbol.h"

namespace mu::engraving {
struct System;
//---------------------------------------------------------
//   SystemDivider
//---------------------------------------------------------
enum class SystemDividerType : unsigned char { LEFT, RIGHT };

struct SystemDivider final : Symbol {
private:
    DECLARE_CLASSOF(ElementType::SYSTEM_DIVIDER)

public:
    SystemDivider(DummyParentOr<System> parent);
    SystemDivider(const SystemDivider &);
    ~SystemDivider();

    inline void clear_dom_links_for_rollback() noexcept { BSymbol::clear_dom_links_for_rollback(); }

    inline SystemDividerType divider_type() const { return divider_type_; }

    void set_divider_type(SystemDividerType v);

    System *system() const;

    inline loia::Optional<SymId> authored_sym() const { return authored_sym_; }

    inline void set_authored_sym(SymId sym) {
        authored_sym_ = sym;
        set_sym(sym);
    }

    PropertyValue property_default_impl(Pid id) const;

    void style_changed_impl();
    Sid get_property_style_impl(Pid id) const;

    void reset_impl();

private:
    SystemDividerType divider_type_ = SystemDividerType::LEFT;
    loia::Optional<SymId> authored_sym_;
};

inline SystemDivider *to_system_divider(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_system_divider());
    return static_cast<SystemDivider *>(e);
}

inline const SystemDivider *to_system_divider(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_system_divider());
    return static_cast<const SystemDivider *>(e);
}
} // namespace mu::engraving
