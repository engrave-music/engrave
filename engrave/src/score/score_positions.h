// SPDX-License-Identifier: GPL-3.0-only
// Adapted from partitioncloud/webmscore web/importexport/positionjsonwriter.cpp.
// The pinned engine revision is the vendor/musescore submodule (docs/dev/fork.md).
#pragma once

#include <loia/fn.h>
#include <loia/optional.h>
#include <loia/traits.h>
#include <loia/utility.h>

#include "engrave/src/score/json.h"
#include <engrave/error.h>

namespace mu::engraving {
struct Score;
} // namespace mu::engraving

namespace music {
// Layout coordinates use the upstream 1200-DPI units; event times are milliseconds.
// Requires a laid-out score and execution on its owner thread. IDs are local to this result.
engrave::Result<Json> score_positions(mu::engraving::Score *score, bool segments);

struct PositionVisitor {
    loia::FnRef<bool(int, double, double, double, double, int)> element;
    loia::FnRef<bool(int, int)> event;
};

// The counting pass does not build an id index. The emitting pass can reserve
// the exact count before the shared traversal begins.
// Returns Err on invalid/unlaid-out score, Ok(nullopt) when the visitor stops
// early, and Ok(page_size) on completion.
engrave::Result<loia::Optional<loia::Pair<double, double>>> visit_score_positions(mu::engraving::Score *score, bool segments,
                                                                                  const PositionVisitor &visitor, bool resolve_ids,
                                                                                  loia::usize element_count = 0);
} // namespace music
