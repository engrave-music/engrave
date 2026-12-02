// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <loia/expected.h>
#include <loia/str_view.h>
#include <loia/string.h>

#include "engrave/src/runtime/score_io.h"

namespace engrave {
// Imports an MNX document. Malformed input (invalid JSON, a schema violation or a semantic
// error) comes back as the error message; it does not throw.
loia::Expected<music::ScoreProject, loia::String> open_mnx(music::EngineContext &context, loia::StrView bytes);
} // namespace engrave
