/* SPDX-License-Identifier: GPL-3.0-only */

#pragma once

#include <loia/array.h>

#include "../style/sid.h"
#include "../types/types.h"

namespace mu::engraving {

struct ElementTypeTraits {
    bool is_engraving_item = true;
    bool is_text_base = false;
    bool allow_time_anchor = false;
    bool position_relative_to_notehead_rest = false;
    bool is_in_spanner_map = true;
    bool can_be_excluded_from_other_parts = false;
    bool has_voice_assignment_properties = false;
    unsigned char spanner_anchor = 0; // matches Spanner::Anchor (0=SEGMENT, 1=MEASURE, 2=CHORDREST, 3=NOTE)
    Sid default_pos_above = Sid::NOSTYLE;
    Sid default_pos_below = Sid::NOSTYLE;
};

extern constinit const loia::Array<ElementTypeTraits, 256> g_element_type_traits;

inline const ElementTypeTraits &element_type_traits(ElementType type) noexcept {
    return g_element_type_traits[static_cast<unsigned char>(type)];
}

} // namespace mu::engraving
