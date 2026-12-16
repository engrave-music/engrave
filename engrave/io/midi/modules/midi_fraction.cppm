// SPDX-License-Identifier: GPL-3.0-only
// MuseScore-Studio-CLA-applies
// Copyright (C) 2021 MuseScore Limited and others
export module engrave.io.midi:fraction;

import loia;
import engrave.score.types;

namespace engrave::io::midi {
using engrave::score::Fraction;

// MIDI has no special -1 tick. Preserve its signed remainder rounding even
// for negative offsets, independently of the score's invalid-tick sentinel.
export constexpr Fraction from_midi_ticks(int ticks) noexcept { return Fraction(ticks, engrave::score::Constants::division * 4).reduced(); }

export int to_midi_ticks(Fraction time) noexcept;
export Fraction to_score_ticks(int tick, int old_division, bool is_division_in_tps);
} // namespace engrave::io::midi
