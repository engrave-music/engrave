// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "harmony.h"

namespace mu::engraving {
// Callers resolve the source key, including a mapped origin for display copies.
loia::String harmony_display_name(const Harmony &harmony, Key source_key, loia::Vec<loia::Vec<Harmony::DisplayAction>> *output = nullptr);
} // namespace mu::engraving
