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
    loia::String soundfont_display_name(loia::usize index) const;
    // A startup selection remains unparsed until first audio use. A validated
    // selection replaces it as a unit, including the ordered source identities.
    loia::Vec<EngineSoundFont> startup_soundfonts;
    loia::Optional<engrave::runtime::ValidatedSoundFontSet> validated_soundfonts;
    engrave::runtime::SoundFontMetadataCache soundfont_metadata;
    void drain_soundfonts();
    loia::i32 audio_sample_rate = 44100;
    loia::i32 audio_threads = 0;
    bool enable_incremental_layout = true;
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

// Resolved playback defaults can be inherited or reduced from several MS4
// tracks. Only explicit edits may replace their original archive fields.
struct MixEdits {
    bool reverb = false;
    bool reverb_send = false;
    loia::Vec<TrackRef> soundfonts;
};

struct ScoreMix {
    ScoreSel score;
    DocumentMix mix;
    MixEdits edits;
};

struct ArchiveExtra {
    loia::String path;
    loia::Vec<loia::u8> bytes;
    loia::Optional<ElementId> excerpt;
};

struct LayoutFingerprint {
    struct MeasureRange {
        loia::i32 first = -1;
        loia::i32 last = -1;
        ElementId first_eid;
        ElementId last_eid;
    };

    struct MMRestRange {
        loia::i32 first = -1;
        loia::i32 last = -1;
        loia::i32 count = 0;
        ElementId first_eid;
        ElementId last_eid;

        inline bool operator==(const MMRestRange &o) const noexcept { return first == o.first && last == o.last && count == o.count; }
    };

    struct SpannerEntry {
        ElementId id;
        loia::u32 segment_count = 0;
        loia::i64 start_ticks = 0;
        loia::i64 end_ticks = 0;
        loia::Optional<ElementId> start_elem;
        loia::Optional<ElementId> end_elem;
        Position start_pos;
        Position end_pos;
    };

    struct BeamEntry {
        loia::Vec<ElementId> members;
        loia::Optional<ElementId> beam_id;
        Position start_pos;
        Position end_pos;
    };

    struct DirectionEntry {
        ElementId id;
        loia::u8 kind = 0; // 0 = stem, 1 = slur, 2 = tuplet
        bool up = true;
        Position at;
    };

    struct OverrideEntry {
        ElementId owner;
        engrave::score::AuthoredChildKey key;
        bool has_carrier = false;
        Position at;
    };

    loia::Vec<MeasureRange> systems;
    loia::Vec<MeasureRange> pages;
    loia::Vec<MMRestRange> mmrests;
    loia::Vec<SpannerEntry> spanners;
    loia::Vec<BeamEntry> beams;
    loia::Vec<DirectionEntry> directions;
    loia::Vec<OverrideEntry> overrides;
    loia::usize estimated_bytes = 0;
};

struct CheckpointLayout {
    loia::Optional<ElementId> excerpt;
    loia::u64 font_generation = 0;
    LayoutFingerprint fingerprint;
};

#ifndef NDEBUG
struct LayoutRangeSignature {
    loia::usize measure_count = 0;
    loia::usize part_count = 0;
    loia::usize staff_count = 0;
    loia::usize excerpt_count = 0;
    loia::u64 style_hash = 0;
    loia::u64 structure_hash = 0;
    loia::u64 font_generation = 0;
    inline bool operator==(const LayoutRangeSignature &) const noexcept = default;
};

#endif

struct ScoreIncrementalState {
    engrave::score::LayoutImpact footprint;
    engrave::score::LayoutVersions versions;
    loia::u64 style_revision = 0;
    loia::u64 font_generation = 0;
    bool valid = false;
#ifndef NDEBUG
    LayoutRangeSignature baseline_sig;
#endif
};

inline constexpr loia::usize k_max_layout_baseline_bytes = 16u * 1024u * 1024u;

Result<LayoutFingerprint> capture_layout_fingerprint(const engrave::score::Score &score);
loia::Vec<LayoutDriftItem> diff_layout_fingerprints(const LayoutFingerprint &baseline, const LayoutFingerprint &current);

struct DocumentState {
    loia::Vec<ScoreMix> mixes;
    loia::Vec<ArchiveExtra> extras;
    Result<DocumentMix> mix_for(const ScoreSel &selection, loia::Span<const ScoreMix> edits = {}) const;
    void capture_extras(loia::StrView bytes, loia::Span<const loia::String> consumed);
    bool write_extras(engrave::score::MscWriter &writer, ExportOutput &output, const ScoreSel &selection) const;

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
        loia::Vec<CheckpointLayout> layouts;
        loia::usize byte_count = 0;
    };

    Result<Snapshot> capture_snapshot(loia::Optional<loia::FnRef<bool()>> cancelled = loia::nullopt,
                                      loia::usize byte_limit = 128 * 1024 * 1024, loia::Optional<loia::usize> checkpoint_name_size = {});
    Result<void> restore_snapshot(const Snapshot &snapshot, bool advance_revision);
    Result<loia::Box<engrave::score::MasterScore>> load_snapshot(const Snapshot &snapshot) const;
    Result<LayoutFingerprint> snapshot_layout(const Snapshot &snapshot, const ScoreSel &selection) const;

    explicit DocumentState(loia::Arc<EngineState> eng, loia::Box<engrave::score::MasterScore> score) noexcept;

    loia::Vec<Checkpoint> checkpoints;
    loia::usize checkpoint_byte_limit = 64 * 1024 * 1024;
    ~DocumentState();
    loia::Arc<EngineState> engine;
    // Declared before master: payloads remain available throughout DOM teardown.
    using LayoutOutputs = loia::Vec<loia::Box<engrave::score::rendering::score::LayoutDataStore>>;
    LayoutOutputs layout_outputs;
    loia::Box<engrave::score::MasterScore> master;
    // The source MSCZ's audiosettings.json, read before the DOM exists; a
    // document from any other format, or from a template, has neutral values.
    engrave::runtime::ScoreAudioMixDefaults audio_defaults;
    loia::u64 revision = 1;
    // All notation edits currently affect geometry. Mix changes never do.
    loia::u64 geometry_generation = 1;
    loia::u64 mix_generation = 1;
    loia::Vec<Diagnostic> diagnostics;
    // Source mutation failed after writing; reads remain available.
    bool poisoned = false;
    bool enable_incremental_layout = true;
    loia::HashMap<engrave::score::DomId, ScoreIncrementalState> incremental_states;
    void record_edit_footprint(const engrave::score::EditImpact &impact);
    void refresh_incremental_baselines();
    void reset_incremental_states();
    void bind_layout_boundary(engrave::score::MasterScore &master, LayoutOutputs &outputs);

    inline engrave::score::rendering::score::LayoutDataStore &adopt_layout_output(engrave::score::Score &score) {
        return adopt_layout_output(score, layout_outputs);
    }

    static engrave::score::rendering::score::LayoutDataStore &adopt_layout_output(engrave::score::Score &score, LayoutOutputs &outputs);
    void ensure_layout(const engrave::score::Score &score, engrave::score::rendering::score::LayoutDataStore &store);

    inline bool has_current_layout(const engrave::score::Score &score) const {
        const auto *store = score.layout_data_store();
        if (!store) return false;
        const auto &layout = store->layout_state;
        if (layout.dirty || layout.revision != geometry_generation || layout.font_generation != engine->font_generation) return false;
        if (const auto it = incremental_states.find(score.dom_id()); it != incremental_states.end() && it->second.valid) {
            if (it->second.versions != score.layout_versions || it->second.style_revision != score.style().revision()) return false;
        }
        return true;
    }

    inline void ensure_layout(const engrave::score::Score &score) { score.ensure_layout(); }

    void discard_layout_output(engrave::score::Score &score);

    static loia::Box<Document> make(const loia::Arc<EngineState> &engine, loia::Box<engrave::score::MasterScore> master,
                                    engrave::runtime::ScoreAudioMixDefaults audio_defaults, loia::Vec<Diagnostic> diagnostics);
};

// Mixed read APIs always inspect a const score. Only a non-const document
// supplies the layout boundary for requests that also need geometry.
struct DocumentRead {
    const engrave::score::MasterScore &master;

    inline explicit DocumentRead(const DocumentState &state) : master(*state.master) { state.engine->check_thread(); }

    inline explicit DocumentRead(DocumentState &state) : master(*state.master), geometry_(&state) { state.engine->check_thread(); }

    inline Result<void> ensure_layout(const engrave::score::Score &score) const {
        if (!geometry_) return fail(ErrorCode::INVALID_ARGUMENT, "geometry requests require a non-const document");
        geometry_->ensure_layout(score);
        return {};
    }

private:
    DocumentState *geometry_ = nullptr;
};

// Internal access for engine integration and tests.
namespace api {
loia::UniqueFn<void() const> &on_png_encoders_joined_for_test();
bool &fixed_pdf_date_for_test();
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
