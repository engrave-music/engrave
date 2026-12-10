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
#include <loia/string.h>
#include <loia/vec.h>

#include "../types/types.h"
#include "measure.h"
#include "textbase.h"

namespace mu::engraving {
///    Jump label
//
//   @P continueAt  string
//   @P jumpTo      string
// not used?
//      jumpType    enum (Jump.DC, .DC_AL_FINE, .DC_AL_CODA, .DS_AL_CODA, .DS_AL_FINE, .DS, USER) (read only)
//   @P playUntil   string

struct Jump final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::JUMP)

public:

    Jump(DummyParentOr<Measure> parent);

    void set_jump_type(JumpType t);
    JumpType jump_type() const;

    inline Measure *measure() const { return to_measure(ownership_parent()); }

    inline loia::String jump_to() const { return jump_to_; }

    inline loia::String play_until() const { return play_until_; }

    inline loia::String continue_at() const { return continue_at_; }

    inline void set_jump_to(const loia::String &s) { jump_to_ = s; }

    inline void set_play_until(const loia::String &s) { play_until_ = s; }

    inline void set_continue_at(const loia::String &s) { continue_at_ = s; }

    inline bool play_repeats() const { return play_repeats_; }

    inline void set_play_repeats(bool val) { play_repeats_ = val; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

private:
    loia::String jump_to_;
    loia::String play_until_;
    loia::String continue_at_;
    bool play_repeats_ = false;
};

inline Jump *to_jump(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_jump());
    return static_cast<Jump *>(e);
}

inline const Jump *to_jump(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_jump());
    return static_cast<const Jump *>(e);
}

struct JumpTypeTableItem {
    JumpType type;
    loia::StrView text;
    loia::StrView jump_to;
    loia::StrView play_until;
    loia::StrView continue_at;
};

extern const loia::Vec<JumpTypeTableItem> jump_type_table;
} // namespace mu::engraving
