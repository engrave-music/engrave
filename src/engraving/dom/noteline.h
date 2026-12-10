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

#include "textlinebase.h"

namespace mu::engraving {
struct NoteLine final : TextLineBase {
private:
    DECLARE_CLASSOF(ElementType::NOTELINE)

public:
    NoteLine(EngravingObject *parent);
    NoteLine(const NoteLine &);

    inline ~NoteLine() {}

    PropertyValue property_default_impl(Pid) const;
    PropertyValue get_property_impl(Pid) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);

    inline NoteLineEndPlacement line_end_placement() { return line_end_placement_; }

    inline void set_line_end_placement(NoteLineEndPlacement v) { line_end_placement_ = v; }

    void reset_impl();

    inline bool enforce_min_length() const { return line_end_placement_ != NoteLineEndPlacement::LEFT_EDGE; }

private:
    NoteLineEndPlacement line_end_placement_ = NoteLineEndPlacement::OFFSET_ENDS;
};

inline NoteLine *to_note_line(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_note_line());
    return static_cast<NoteLine *>(e);
}

inline const NoteLine *to_note_line(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_note_line());
    return static_cast<const NoteLine *>(e);
}
} // namespace mu::engraving
