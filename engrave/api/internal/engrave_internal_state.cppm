// SPDX-License-Identifier: GPL-3.0-only
export module engrave.api.internal:state;

import loia;
import engrave;
import engrave.score.types;
import engrave.score.dom;
import engrave.api.internal.audio;
import :runtime;

export namespace engrave {

// Contract checks stay on in release builds: they guard process-global engine
// state that a violation would corrupt.
void check(bool condition, loia::StrView message) noexcept;

inline loia::Unexpected<Error> fail(ErrorCode code, loia::String message, loia::Optional<loia::usize> op_index = loia::nullopt) {
    Error error{code, loia::move(message), op_index};
    error.poisoned = code == ErrorCode::POISONED;
    return loia::Unexpected(loia::move(error));
}

using EngineSoundFont = engrave::runtime::SoundFontAsset;

struct EngineState {
    loia::ThreadId owner = loia::this_thread::id();
    loia::String resources;
    // Where a render_audio writes its temporary file. Set by Engine::create.
    loia::String cache_dir;

    struct Asset {
        AssetInfo info;
        loia::u64 content;
        bool pinned;
        EngineSoundFont soundfont;
    };

    loia::Vec<Asset> registry;
    loia::u64 next_asset_id = 1;
    Asset &remember_asset(AssetKind kind, loia::u64 content, loia::StrView source, loia::StrView path, loia::StrView fingerprint,
                          bool startup, bool pinned, EngineSoundFont soundfont = {});
    const Asset *find_asset(const AssetRef &ref, bool selected_only = false) const;
    Result<int> soundfont_index(const AssetRef &ref) const;
    // A startup selection remains unparsed until first audio use. A validated
    // selection replaces it as a unit, including the ordered source identities.
    loia::Vec<EngineSoundFont> startup_soundfonts;
    loia::Optional<engrave::runtime::ValidatedSoundFontSet> validated_soundfonts;
    engrave::runtime::SoundFontMetadataCache soundfont_metadata;
    void drain_soundfonts();
    loia::i32 audio_sample_rate = 44100;
    loia::i32 audio_threads = 0;
    loia::u64 font_generation = 0;
    unsigned audio_render_index = 0;
    // Set by prepare_audio and cleared, possibly on another thread, by the
    // PreparedAudio once its render graph is gone. A PreparedAudio borrows
    // this state without owning it, so the final release must find it clear.
    loia::Atomic<bool> audio_job_active{false};
    loia::Optional<loia::Box<engrave::runtime::EngineContext>> context;

    static void release(loia::Arc<EngineState> state) noexcept;

    inline void check_thread() const noexcept {
        check(loia::this_thread::id() == owner, "engrave called from a thread other than the Engine's");
    }

    inline const loia::Vec<EngineSoundFont> &soundfonts() const {
        return validated_soundfonts ? validated_soundfonts->assets : startup_soundfonts;
    }

    inline loia::Vec<loia::String> soundfont_paths() const {
        loia::Vec<loia::String> paths;
        paths.reserve(soundfonts().size());
        for (const auto &font : soundfonts()) paths.push_back(font.path);
        return paths;
    }
};

loia::Mutex<loia::Weak<EngineState>> &active_engine_mutex() noexcept;

struct ScoreMix {
    ScoreSel score;
    DocumentMix mix;
};

struct ArchiveExtra {
    loia::String path;
    loia::Vec<loia::u8> bytes;
    loia::Optional<ElementId> excerpt;
};

struct DocumentState {
    loia::Vec<ScoreMix> mixes;
    loia::Vec<ArchiveExtra> extras;
    Result<DocumentMix> mix_for(const ScoreSel &selection, loia::Span<const ScoreMix> edits = {}) const;
    void capture_extras(loia::StrView bytes, loia::Span<const loia::String> consumed);
    bool write_extras(engrave::score::MscWriter &writer, ExportOutput &output) const;

    struct SnapshotMeta {
        struct Versions {
            loia::String version;
            int revision = 0;
            int msc_version = 0;
        };

        loia::Vec<ScoreMix> mixes;
        loia::Vec<Versions> versions;
        engrave::score::RuntimeTempoState runtime_tempo;
        loia::u64 source_revision = 0;
        loia::u64 saved_revision = 0;
        loia::u64 revision = 0;
    };

    struct Snapshot {
        using Versions = SnapshotMeta::Versions;

        loia::Vec<loia::u8> bytes;
        SnapshotMeta meta;
        loia::usize byte_count = 0;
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
    void rollback_score_checkpoint(engrave::score::ScoreCheckpoint checkpoint, loia::u64 saved_revision);
    Result<void> apply_restored_score(loia::Box<engrave::score::MasterScore> restored, const SnapshotMeta &meta, bool advance_revision);

    explicit DocumentState(loia::Arc<EngineState> eng, loia::Box<engrave::score::MasterScore> score) noexcept;

    loia::Vec<Checkpoint> checkpoints;
    loia::usize checkpoint_byte_limit = 64 * 1024 * 1024;
    ~DocumentState();
    loia::Arc<EngineState> engine;
    // Declared before master: payloads remain available throughout DOM teardown.
    using LayoutOutputs = loia::Vec<loia::Box<engrave::score::rendering::score::LayoutDataStore>>;
    LayoutOutputs layout_outputs;
    mutable loia::Box<engrave::score::MasterScore> master;
    // The source MSCZ's audiosettings.json, read before the DOM exists; a
    // document from any other format, or from a template, has neutral values.
    engrave::runtime::ScoreAudioMixDefaults audio_defaults;
    loia::u64 revision = 1;
    loia::Vec<Diagnostic> diagnostics;
    // Source mutation failed after writing; reads remain available.
    bool poisoned = false;
    void bind_layout_boundary(engrave::score::MasterScore &master, LayoutOutputs &outputs);

    inline engrave::score::rendering::score::LayoutDataStore &adopt_layout_output(engrave::score::Score &score) {
        return adopt_layout_output(score, layout_outputs);
    }

    static engrave::score::rendering::score::LayoutDataStore &adopt_layout_output(engrave::score::Score &score, LayoutOutputs &outputs);
    void ensure_layout(engrave::score::Score &score);
    void discard_layout_output(engrave::score::Score &score);

    static loia::Box<Document> make(const loia::Arc<EngineState> &engine, loia::Box<engrave::score::MasterScore> master,
                                    engrave::runtime::ScoreAudioMixDefaults audio_defaults, loia::Vec<Diagnostic> diagnostics);
};

// Internal access for engine integration and tests.
namespace api {
loia::UniqueFn<void() const> &on_png_encoders_joined_for_test();
} // namespace api

} // namespace engrave

export extern "C++" {
    namespace engrave {

    // Defined in module engrave implementation units (document.cpp, engine.cpp)
    // via DocumentAccess / EngineAccess friends — no extern "C" or void* bridges.
    struct DocAccess {
        static DocumentState &impl(Document &document) noexcept;
        static const DocumentState &impl(const Document &document) noexcept;
        static loia::Box<Document> make_document(loia::Box<DocumentState> state);
        static EngineState &engine_state(const Engine &engine) noexcept;

        static inline engrave::score::MasterScore *master_score(Document &document) noexcept { return impl(document).master.get(); }

        static inline engrave::runtime::EngineContext &context(Document &document) noexcept { return **impl(document).engine->context; }
    };

    } // namespace engrave
} // extern "C++"
