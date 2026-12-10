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

#include "../types/types.h"
#include "stafftextbase.h"

namespace mu::engraving {
struct PlayTechAnnotation final : StaffTextBase {
private:
    DECLARE_CLASSOF(ElementType::PLAYTECH_ANNOTATION)

public:
    PlayTechAnnotation(DummyParentOr<Segment> parent, PlayingTechniqueType technique_type = PlayingTechniqueType::NATURAL,
                       TextStyleType tid = TextStyleType::STAFF);

    PlayingTechniqueType technique_type() const;
    void set_technique_type(const PlayingTechniqueType technique_type);

    inline bool play_play_tech_annotation() const { return play_play_tech_annotation_; }

    inline void set_play_play_tech_annotation(bool play) { play_play_tech_annotation_ = play; }

    bool is_handbells_symbol() const;

    PropertyValue get_property_impl(Pid id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &val);
    PropertyValue property_default_impl(Pid id) const;

private:
    PlayingTechniqueType technique_type_ = PlayingTechniqueType::UNDEFINED;
    bool play_play_tech_annotation_ = true;
};

inline PlayTechAnnotation *to_play_tech_annotation(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_play_tech_annotation());
    return static_cast<PlayTechAnnotation *>(e);
}

inline const PlayTechAnnotation *to_play_tech_annotation(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_play_tech_annotation());
    return static_cast<const PlayTechAnnotation *>(e);
}
} // namespace mu::engraving
