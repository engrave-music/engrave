// SPDX-License-Identifier: GPL-3.0-only

module;

#include <loia/macros/try.h>

module engrave.internal;

import loia;
import engrave.engraving.dom;
import engrave.mnx.model;
import engrave.iex.mnx;

namespace engrave {
Result<music::ScoreProject> open_mnx(music::EngineContext &context, loia::StrView bytes) {
    // MuseScore cannot target grace notes or voices with ottavas.
    const mu::iex::mnxio::model::IndexOptions options{.ottavas_respect_grace_targets = false, .ottavas_respect_voice_targets = false};
    const auto doc = mu::iex::mnxio::model::load_document(bytes, options);
    if (!doc) return fail(ErrorCode::INVALID_INPUT, loia::String(doc.error().message));
    if (doc->root().global.measures.empty() || doc->root().parts.empty())
        return fail(ErrorCode::INVALID_INPUT, "the score has no measures or no parts");
    auto project = mu::engraving::EngravingProject::create(context.engraving());
    project->set_file_path("Untitled.mnx");
    {
        mu::iex::mnxio::MnxImporter importer(project->master_score(), *doc);
        // A failed import leaves a partly built score; the unpublished project is dropped here.
        if (auto imported = importer.import_mnx(); !imported) return fail(ErrorCode::INVALID_INPUT, loia::move(imported.error()));
    }
    LOIA_TRY_VOID(music::finish_load(*project));
    return project;
}
} // namespace engrave
