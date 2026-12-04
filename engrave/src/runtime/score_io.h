#pragma once

#include <memory>

#include <loia/str_view.h>
#include <loia/string.h>

#include "engrave/src/score/export_options.h"
#include "engraving/infrastructure/mscio.h"
#include <engrave/error.h>
#include <engrave/output.h>

namespace mu::engraving {
struct EngravingProject;
struct Score;
} // namespace mu::engraving

namespace music {
struct EngineContext;

using ScoreProject = std::shared_ptr<mu::engraving::EngravingProject>;
engrave::Result<ScoreProject> load_native_score(const EngineContext &context, loia::StrView bytes, loia::StrView format,
                                                bool transaction_snapshot = false);
// Loads the .mscx of an MSCX directory (score_style.mss and META-INF/ beside
// it, the layout of the score templates) with load_native_score's post-load steps.
engrave::Result<ScoreProject> load_native_score_dir(const EngineContext &context, loia::StrView mscx_path);
engrave::Result<mu::engraving::MscMemoryArchive> capture_memory_snapshot(const ScoreProject &project);
engrave::Result<ScoreProject> load_memory_snapshot(const EngineContext &context, const mu::engraving::MscMemoryArchive &archive);
engrave::Result<loia::String> export_native_score(const EngineContext &context, const ScoreProject &project, loia::StrView format,
                                                  int page);
engrave::Result<loia::String> export_native_score(const EngineContext &context, const ScoreProject &project, loia::StrView format,
                                                  const ExportOptions &options);
engrave::Result<engrave::ExportOutput> export_native_score_470(mu::engraving::Score &selected, loia::StrView format);
} // namespace music
