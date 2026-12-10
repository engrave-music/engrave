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

#include <loia/fn.h>

#include "stafftextbase.h"

namespace mu::engraving {
struct StaffText final : StaffTextBase {
private:
    DECLARE_CLASSOF(ElementType::STAFF_TEXT)

public:
    StaffText(DummyParentOr<Segment> parent, TextStyleType = TextStyleType::STAFF);
    StaffText(const StaffText &);
    ~StaffText();

    inline void clear_dom_links_for_rollback() noexcept {
        sound_flag_ = {};
        EngravingItem::clear_dom_links_for_rollback();
    }

    EngravingItem *linked_clone_impl();

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);

    void set_track_impl(track_idx_t idx);

    bool has_sound_flag() const;
    SoundFlag *sound_flag() const;

    inline SoundFlagId sound_flag_id() const noexcept { return sound_flag_; }

    void set_sound_flag(SoundFlag *flag);

private:
    friend struct PropertyDispatch;
    PropertyValue property_default_impl(Pid id) const;

    SoundFlagId sound_flag_{};
};

inline StaffText *to_staff_text(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_staff_text());
    return static_cast<StaffText *>(e);
}

inline const StaffText *to_staff_text(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_staff_text());
    return static_cast<const StaffText *>(e);
}
} // namespace mu::engraving
