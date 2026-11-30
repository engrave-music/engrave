// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <base/expected.h>
#include <base/str_view.h>
#include <base/string.h>

#include "engrave/src/runtime/score_io.h"

namespace engrave {
// Imports an MNX document. Malformed input (invalid JSON, a schema violation or a semantic
// error) comes back as the error message; it does not throw.
base::Expected<music::ScoreProject, base::String> open_mnx(music::EngineContext &context, base::StrView bytes);
} // namespace engrave
