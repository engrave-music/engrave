// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <utility>

#include <loia/optional.h>

#include "engraving/types/types.h"
#include "global/types/string.h"

namespace mu::iex::musicxml {

struct RepeatDirection {
    std::u16string_view type;
    std::u16string_view segno_name;
    std::u16string_view segno_number;
    std::u16string_view coda_number;
};

// Numeral extraction historically requires a parenthesis to follow immediately.
RepeatDirection parse_repeat_direction(std::u16string_view text, bool allow_space_before_parenthesis = true);
bool matches_fingering(const muse::String &fingering);
std::pair<muse::String, muse::String> process_instr_name(const muse::String &name);
loia::Optional<double> substitute_tempo_note(muse::String &words, bool sibelius, const muse::String &font_family);
mu::engraving::PlayingTechniqueType infer_playing_technique(const muse::String &words_text);

} // namespace mu::iex::musicxml
