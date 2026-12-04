// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <loia/optional.h>
#include <loia/string.h>
#include <loia/utility.h>

#include "engraving/types/types.h"

namespace mu::iex::musicxml {

struct RepeatDirection {
    loia::StrView type;
    loia::StrView segno_name;
    loia::StrView segno_number;
    loia::StrView coda_number;
};

// Numeral extraction historically requires a parenthesis to follow immediately.
RepeatDirection parse_repeat_direction(loia::StrView text, bool allow_space_before_parenthesis = true);
bool matches_fingering(const loia::String &fingering);
loia::Pair<loia::String, loia::String> process_instr_name(const loia::String &name);
loia::Optional<double> substitute_tempo_note(loia::String &words, bool sibelius, const loia::String &font_family);
mu::engraving::PlayingTechniqueType infer_playing_technique(const loia::String &words_text);

} // namespace mu::iex::musicxml
