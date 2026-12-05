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

#include "notedot.h"

#include "log.h"
#include "note.h"
#include "rest.h"
#include "style/style.h"

using namespace mu;

namespace mu::engraving {
//---------------------------------------------------------
//   NoteDot
//---------------------------------------------------------

NoteDot::NoteDot(DummyParentOr<Note> parent) : EngravingItem(ElementType::NOTEDOT, parent) {}

NoteDot::NoteDot(Rest *parent) : EngravingItem(ElementType::NOTEDOT, parent) {}

//---------------------------------------------------------
//   elementBase
//---------------------------------------------------------

EngravingItem *NoteDot::element_base_impl() const {
    return ownership_parent_item(); // a dot can belong to a note or a rest
}

//---------------------------------------------------------
//   mag
//---------------------------------------------------------

double NoteDot::mag_impl() const { return layout_parent()->mag() * style().style_d(Sid::DOT_MAG); }
} // namespace mu::engraving
