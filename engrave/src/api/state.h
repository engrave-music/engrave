#pragma once

#include <atomic>
#include <memory>
#include <string>

#include <base/box.h>
#include <base/optional.h>
#include <base/str_view.h>
#include <base/string.h>
#include <base/thread.h>
#include <base/traits.h>
#include <base/vec.h>

#include "engrave/src/api/batch.h"
#include "engrave/src/audio/score_audio.h"
#include "engrave/src/runtime/engine_context.h"
#include "engrave/src/runtime/score_io.h"
#include "engraving/dom/tempotimeline.h"
#include "global/unique_fn.h"
#include <engrave/document.h>
#include <engrave/engine.h>

namespace mu::engraving {
struct MasterScore;
} // namespace mu::engraving

namespace mu::engraving::rendering::score {
struct LayoutDataStore;
} // namespace mu::engraving::rendering::score

namespace engrave {

// Contract checks stay on in release builds: they guard process-global engine
// state that a violation would corrupt.
void check(bool condition, base::StrView message) noexcept;

struct EngineState {
    base::ThreadId owner = base::this_thread::id();
    base::String resources;
    // Where a render_audio writes its temporary file. Set by Engine::create.
    base::String cache_dir;
    base::Vec<base::String> soundfonts;
    base::i32 audio_sample_rate = 44100;
    base::i32 audio_threads = 0;
    base::u64 font_generation = 0;
    unsigned audio_render_index = 0;
    // Set by prepare_audio and cleared, possibly on another thread, by the
    // PreparedAudio once its render graph is gone. A PreparedAudio borrows
    // this state without owning it, so the final release must find it clear.
    std::atomic<bool> audio_job_active{false};
    base::Optional<base::Box<music::EngineContext>> context;

    static void release(std::shared_ptr<EngineState> state) noexcept;

    void check_thread() const noexcept { check(base::this_thread::id() == owner, "engrave called from a thread other than the Engine's"); }
};

struct Engine::Impl {
    std::shared_ptr<EngineState> state;
    Result<base::Box<Document>> open_input(base::StrView bytes, const OpenOptions &options);
};

struct Document::Impl {
    struct SnapshotMeta {
        struct Versions {
            std::u16string version;
            int revision = 0;
            int msc_version = 0;
        };

        base::Vec<Versions> versions;
        mu::engraving::RuntimeTempoState runtime_tempo;
        base::u64 source_revision = 0;
        base::u64 saved_revision = 0;
        base::u64 revision = 0;
    };

    struct Snapshot {
        using Versions = SnapshotMeta::Versions;

        base::String bytes;
        SnapshotMeta meta;
        base::usize byte_count = 0;
    };

    // Zero-ZIP in-memory entries used for structural atomic rollback.
    struct RollbackSnapshot {
        mu::engraving::MscMemoryArchive archive;
        SnapshotMeta meta;
    };

    struct Checkpoint {
        base::String name;
        Snapshot snapshot;
        base::usize byte_count = 0;
    };

    Result<Snapshot> capture_snapshot(base::Optional<FnRef<bool()>> cancelled = base::nullopt, base::usize byte_limit = 128 * 1024 * 1024,
                                      base::Optional<base::usize> checkpoint_name_size = {}) const;
    Result<void> restore_snapshot(const Snapshot &snapshot, bool advance_revision);
    Result<RollbackSnapshot> capture_rollback_snapshot(base::Optional<FnRef<bool()>> cancelled = base::nullopt,
                                                       base::usize byte_limit = 128 * 1024 * 1024) const;
    Result<void> restore_rollback_snapshot(const RollbackSnapshot &snapshot);
    Result<void> apply_restored_project(music::ScoreProject restored, const SnapshotMeta &meta, bool advance_revision);

    base::Vec<Checkpoint> checkpoints;
    base::usize checkpoint_byte_limit = 64 * 1024 * 1024;
    ~Impl();
    std::shared_ptr<EngineState> engine;
    // Declared before project: payloads remain available throughout DOM teardown.
    using LayoutOutputs = base::Vec<std::unique_ptr<mu::engraving::rendering::score::LayoutDataStore>>;
    LayoutOutputs layout_outputs;
    music::ScoreProject project;
    // The source MSCZ's audiosettings.json, read before the DOM exists; a
    // document from any other format, or from a template, has neutral values.
    music::ScoreAudioMixDefaults audio_defaults;
    base::u64 revision = 1;
    base::Vec<Diagnostic> diagnostics;
    // Source mutation failed after writing; reads remain available.
    bool poisoned = false;
    void bind_layout_boundary(mu::engraving::MasterScore &master, LayoutOutputs &outputs);

    mu::engraving::rendering::score::LayoutDataStore &adopt_layout_output(mu::engraving::Score &score) {
        return adopt_layout_output(score, layout_outputs);
    }

    static mu::engraving::rendering::score::LayoutDataStore &adopt_layout_output(mu::engraving::Score &score, LayoutOutputs &outputs);
    void ensure_layout(mu::engraving::Score &score);
    void discard_layout_output(mu::engraving::Score &score);

    static base::Box<Document> make(const std::shared_ptr<EngineState> &engine, music::ScoreProject project,
                                    music::ScoreAudioMixDefaults audio_defaults, base::Vec<Diagnostic> diagnostics);
};

// Internal access for engine integration and tests.
namespace api {
muse::UniqueFn<void() const> &on_png_encoders_joined_for_test();
} // namespace api

struct DocumentAccess {
    static Document::Impl &impl(Document &document) { return *document.impl_; }

    static mu::engraving::MasterScore *master_score(Document &document);
    static music::ScoreProject &project(Document &document);
    static music::EngineContext &context(Document &document);
};

// The index of the excerpt the selection names, or -1 for the master score, as
// the audio driver names it. NotFound, StaleHandle and InvalidArgument as
// select_score reports them.
Result<int> excerpt_id_of(mu::engraving::MasterScore &master, const ScoreSel &selection);

} // namespace engrave
