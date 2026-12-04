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

#ifndef MU_ENGRAVING_SYSTEMTEXT_H
#define MU_ENGRAVING_SYSTEMTEXT_H

#include "stafftextbase.h"

namespace mu::engraving {
//---------------------------------------------------------
//   SystemText
//---------------------------------------------------------

struct SystemText : StaffTextBase {
private:
    DECLARE_CLASSOF(ElementType::SYSTEM_TEXT)

public:
    SystemText(DummyParentOr<Segment> parent, TextStyleType = TextStyleType::SYSTEM, ElementType type = ElementType::SYSTEM_TEXT);
    SystemText(const SystemText &st);

    Segment *segment() const { return (Segment *) ownership_parent(); }

    bool can_be_excluded_from_other_parts() const override { return true; }

    PropertyValue property_default_with_style(Pid id, Sid sid) const;

protected:
    friend struct PropertyDispatch;
    SystemText(ElementType type, const SystemText &st);
    PropertyValue property_default_impl(Pid id) const;
};
} // namespace mu::engraving
#endif
