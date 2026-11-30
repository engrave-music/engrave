#pragma once

#include <base/str_view.h>

#include "engrave/src/runtime/score_io.h"
#include <engrave/error.h>
#include <engrave/output.h>

namespace mu::engraving {
struct Score;
} // namespace mu::engraving

namespace engrave::write470 {

// Internal, one-shot fault injection for export boundary tests; thread-local.
void set_warning_identity_test_fault(ExportWarning);

// Convert shared notation and supported connectors to the legacy native format.
// Active 5.00-only constructs without a mapping produce object-specific warnings.
Result<ExportOutput> export_score(const music::EngineContext &, const music::ScoreProject &, mu::engraving::Score &, base::StrView format,
                                  const music::ExportOptions &);

} // namespace engrave::write470
