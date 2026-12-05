#pragma once

#include <loia/arc.h>
#include <loia/atomic.h>
#include <loia/box.h>
#include <loia/expected.h>
#include <loia/optional.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/thread.h>
#include <loia/traits.h>
#include <loia/unique_fn.h>
#include <loia/vec.h>

#include "engrave/src/api/batch.h"
#include "engrave/src/audio/score_audio.h"
#include "engrave/src/runtime/engine_context.h"
#include "engrave/src/runtime/score_io.h"
#include "engraving/dom/tempotimeline.h"
#include <engrave/document.h>
#include <engrave/engine.h>
#include <engrave/error.h>

namespace mu::engraving {
struct MasterScore;
struct ScoreCheckpoint;
} // namespace mu::engraving

namespace mu::engraving::rendering::score {
struct LayoutDataStore;
} // namespace mu::engraving::rendering::score

namespace engrave {

// Contract checks stay on in release builds: they guard process-global engine
// state that a violation would corrupt.
void check(bool condition, loia::StrView message) noexcept;

inline loia::Unexpected<Error> fail(ErrorCode code, loia::String message, loia::Optional<loia::usize> op_index = loia::nullopt) {
    Error error{code, loia::move(message), op_index};
    error.poisoned = code == ErrorCode::POISONED;
    return loia::Unexpected(loia::move(error));
}

struct EngineState {
    loia::ThreadId owner = loia::this_thread::id();
    loia::String resources;
    // Where a render_audio writes its temporary file. Set by Engine::create.
    loia::String cache_dir;
    loia::Vec<loia::String> soundfonts;
    loia::i32 audio_sample_rate = 44100;
    loia::i32 audio_threads = 0;
    loia::u64 font_generation = 0;
    unsigned audio_render_index = 0;
    // Set by prepare_audio and cleared, possibly on another thread, by the
    // PreparedAudio once its render graph is gone. A PreparedAudio borrows
    // this state without owning it, so the final release must find it clear.
    loia::Atomic<bool> audio_job_active{false};
    loia::Optional<loia::Box<music::EngineContext>> context;

    static void release(loia::Arc<EngineState> state) noexcept;

    void check_thread() const noexcept { check(loia::this_thread::id() == owner, "engrave called from a thread other than the Engine's"); }
};

struct Engine::Impl {
    loia::Arc<EngineState> state;
    Result<loia::Box<Document>> open_input(loia::StrView bytes, const OpenOptions &options);
};

struct Document::Impl {
    struct SnapshotMeta {
        struct Versions {
            loia::String version;
            int revision = 0;
            int msc_version = 0;
        };

        loia::Vec<Versions> versions;
        mu::engraving::RuntimeTempoState runtime_tempo;
        loia::u64 source_revision = 0;
        loia::u64 saved_revision = 0;
        loia::u64 revision = 0;
    };

    struct Snapshot {
        using Versions = SnapshotMeta::Versions;

        loia::String bytes;
        SnapshotMeta meta;
        loia::usize byte_count = 0;
    };

    // Zero-ZIP in-memory entries used for structural atomic rollback.
    struct RollbackSnapshot {
        mu::engraving::MscMemoryArchive archive;
        SnapshotMeta meta;
    };

    struct Checkpoint {
        loia::String name;
        Snapshot snapshot;
        loia::usize byte_count = 0;
    };

    Result<Snapshot> capture_snapshot(loia::Optional<loia::FnRef<bool()>> cancelled = loia::nullopt,
                                      loia::usize byte_limit = 128 * 1024 * 1024,
                                      loia::Optional<loia::usize> checkpoint_name_size = {}) const;
    Result<void> restore_snapshot(const Snapshot &snapshot, bool advance_revision);
    Result<RollbackSnapshot> capture_rollback_snapshot(loia::Optional<loia::FnRef<bool()>> cancelled = loia::nullopt,
                                                       loia::usize byte_limit = 128 * 1024 * 1024) const;
    Result<void> restore_rollback_snapshot(const RollbackSnapshot &snapshot);
    void rollback_score_checkpoint(mu::engraving::ScoreCheckpoint checkpoint, loia::u64 saved_revision);
    Result<void> apply_restored_project(music::ScoreProject restored, const SnapshotMeta &meta, bool advance_revision);

    explicit Impl(loia::Arc<EngineState> eng, music::ScoreProject proj) noexcept;

    loia::Vec<Checkpoint> checkpoints;
    loia::usize checkpoint_byte_limit = 64 * 1024 * 1024;
    ~Impl();
    loia::Arc<EngineState> engine;
    // Declared before project: payloads remain available throughout DOM teardown.
    using LayoutOutputs = loia::Vec<loia::Box<mu::engraving::rendering::score::LayoutDataStore>>;
    LayoutOutputs layout_outputs;
    music::ScoreProject project;
    // The source MSCZ's audiosettings.json, read before the DOM exists; a
    // document from any other format, or from a template, has neutral values.
    music::ScoreAudioMixDefaults audio_defaults;
    loia::u64 revision = 1;
    loia::Vec<Diagnostic> diagnostics;
    // Source mutation failed after writing; reads remain available.
    bool poisoned = false;
    void bind_layout_boundary(mu::engraving::MasterScore &master, LayoutOutputs &outputs);

    mu::engraving::rendering::score::LayoutDataStore &adopt_layout_output(mu::engraving::Score &score) {
        return adopt_layout_output(score, layout_outputs);
    }

    static mu::engraving::rendering::score::LayoutDataStore &adopt_layout_output(mu::engraving::Score &score, LayoutOutputs &outputs);
    void ensure_layout(mu::engraving::Score &score);
    void discard_layout_output(mu::engraving::Score &score);

    static loia::Box<Document> make(const loia::Arc<EngineState> &engine, music::ScoreProject project,
                                    music::ScoreAudioMixDefaults audio_defaults, loia::Vec<Diagnostic> diagnostics);
};

// Internal access for engine integration and tests.
namespace api {
loia::UniqueFn<void() const> &on_png_encoders_joined_for_test();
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
