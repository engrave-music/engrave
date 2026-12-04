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

#include <loia/str_view.h>

#include "symid.h"
#include "types/string.h"

namespace mu::engraving {
struct SymNames {
    static loia::StrView name_for_sym_id(SymId id);

    static SymId sym_id_by_name(loia::StrView name, SymId def = SymId::NO_SYM);
    static SymId sym_id_by_name(const muse::String &name, SymId def = SymId::NO_SYM);

    static SymId sym_id_by_name(const char *name, SymId def = SymId::NO_SYM) {
        return sym_id_by_name(name ? loia::StrView(name) : loia::StrView(), def);
    }

    static SymId sym_id_by_old_name(loia::StrView old_name);
};
} // namespace mu::engraving
