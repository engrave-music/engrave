// SPDX-License-Identifier: GPL-3.0-only
export module engrave.audio.internal;

import loia;
import muse.global;
import muse.mpe;
import muse.audio;
import engrave;
import engrave.engraving.types;
import engrave.engraving.dom;
import engrave.engraving.playback;

export namespace engrave::runtime {

// True when an AudioMix uses neutral output parameters.
inline bool is_neutral_audio_mix(const engrave::AudioMix &mix) noexcept {
    return mix.volume_db == 0.0 && mix.balance == 0.0 && !mix.solo && !mix.mute;
}

struct ScoreAudioDefaultMix {
    engrave::AudioMix master;
    loia::Vec<engrave::AudioMix> tracks;
};

} // namespace engrave::runtime

export namespace engrave::runtime {

// Encoded audio families and their hard cap. Audio renders grow with
// duration: WAV Float32 stereo at 44100 Hz needs about 8 bytes per frame, so
// 1 GiB is roughly 50 minutes. The worker applies the projected size before
// rendering and the parent checks the finished file, so an oversized render
// fails before it fills the disk.
inline constexpr loia::u64 k_audio_output_limit = 1024ULL * 1024 * 1024;

// Upper bound of the file an audio export of `duration_secs` will produce with
// the encoder settings in engine_audio.cpp: stereo output at `sample_rate` (44100
// unless the engine renders another rate), FLAC Int16, and 128 kbps for
// Ogg Opus and MP3. The bound is deliberately loose (1 MiB of container/header
// slack); a real encode is never larger.
inline loia::u64 projected_audio_bytes(engrave::AudioFormat format, double duration_secs, int sample_rate = 44100) noexcept {
    if (!(duration_secs > 0.0) || sample_rate <= 0) {
        return 0;
    }
    const auto frames = static_cast<loia::u64>(duration_secs * sample_rate);
    switch (format) {
        case engrave::AudioFormat::WAV: return 44 + frames * 8;           // Float32 stereo
        case engrave::AudioFormat::FLAC: return 1024 * 1024 + frames * 4; // Int16, uncompressed worst case
        case engrave::AudioFormat::OPUS:
        case engrave::AudioFormat::MP3: return 1024 * 1024 + static_cast<loia::u64>(duration_secs * 16000.0); // 128 kbps
    }
    return 0;
}

} // namespace engrave::runtime

export namespace engrave::runtime {

// One MuseScore playback track (an InstrumentTrackId), in deterministic score
// order: score parts in Score::parts() order, each part's instruments in
// Part::instrumentTrackIdList() order, then the part's chord-symbol pseudo
// track when the part has chord symbols.
//
// A track's public trackId is its zero-based index in this list, not a score
// structure: it only has to be stable for one listing, and it is identical in
// score_audio_tracks, metadata.tracks and the worker snapshot because all of
// them derive the list from the same score. The id is the raw score identity;
// the metronome pseudo track is not listed because it is not addressable
// through a part/instrument identity.
struct ScoreAudioTrackInfo {
    engrave::score::InstrumentTrackId id;
    loia::String part_id;
    loia::String instrument_id;
    loia::String part_name;
    loia::String instrument_name;
    bool chord_symbols = false;
    // Zero-based index in Score::parts().
    loia::usize part_index = 0;
};

// Describes every instrument track of the selected score, including one entry
// per instrument of a multi-instrument part and instrument change, and the
// chord-symbol pseudo track. Panics for a null score.
loia::Vec<ScoreAudioTrackInfo> score_audio_track_info(engrave::score::Score *score);

struct TrackSoloMute {
    bool solo = false;
    bool mute = false;
    bool operator==(const TrackSoloMute &) const = default;
};

using TrackIdentityKey = loia::Pair<loia::String, loia::String>;

struct TrackIdentityKeyHash {
    using is_avalanching = void;

    [[nodiscard]] inline loia::usize operator()(const TrackIdentityKey &key) const noexcept {
        loia::u64 h = key.first.hash();
        h ^= key.second.hash() + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
        return static_cast<loia::usize>(h);
    }
};

struct TrackIdentityKeyEqual {
    [[nodiscard]] inline bool operator()(const TrackIdentityKey &a, const TrackIdentityKey &b) const noexcept { return a == b; }
};

struct LoiaStringHash {
    using is_transparent = void;
    using is_avalanching = void;

    [[nodiscard]] inline loia::usize operator()(loia::StrView sv) const noexcept { return static_cast<loia::usize>(sv.hash()); }
};

struct LoiaStringEqual {
    using is_transparent = void;

    [[nodiscard]] inline bool operator()(loia::StrView a, loia::StrView b) const noexcept { return a == b; }
};

using TrackSoloMuteMap = loia::HashMap<TrackIdentityKey, TrackSoloMute, TrackIdentityKeyHash, TrackIdentityKeyEqual>;

// Per-document default mix read from an MSCZ archive's audiosettings.json.
// Tracks are keyed by the same (partId, instrumentId) identities that
// score_audio_track_info() reports. Volume and balance are project-wide (from
// root audiosettings.json). For the full score (excerptId == -1), solo and
// muted come from the root file. For an excerpt (excerptId >= 0), solo and
// muted come from Excerpts/<name>/audiosettings.json when present, else neutral.
// Unknown entries and fields are ignored; missing, malformed or non-MSCZ input
// yields neutral defaults.
struct ScoreAudioMixDefaults {
    engrave::AudioMix master;
    loia::HashMap<TrackIdentityKey, engrave::AudioMix, TrackIdentityKeyHash, TrackIdentityKeyEqual> tracks;
    loia::HashMap<loia::String, TrackSoloMuteMap, LoiaStringHash, LoiaStringEqual> excerpt_tracks_by_name;
    loia::Vec<TrackSoloMuteMap> excerpt_tracks_by_index;

    inline const TrackSoloMuteMap *get_excerpt_map(int excerpt_id, loia::StrView excerpt_name = {}) const noexcept {
        if (!excerpt_name.empty()) {
            auto it = excerpt_tracks_by_name.find(excerpt_name);
            if (it != excerpt_tracks_by_name.end()) return &it->second;
        }
        if (excerpt_id >= 0 && static_cast<loia::usize>(excerpt_id) < excerpt_tracks_by_index.size()) {
            return &excerpt_tracks_by_index[static_cast<loia::usize>(excerpt_id)];
        }
        return nullptr;
    }

    inline bool is_neutral(int excerpt_id = -1, loia::StrView excerpt_name = {}) const noexcept {
        if (!is_neutral_audio_mix(master)) return false;
        if (excerpt_id < 0) {
            for ([[maybe_unused]] const auto &[identity, output] : tracks) {
                if (!is_neutral_audio_mix(output)) return false;
            }
            return true;
        }
        const auto *excerpt_map = get_excerpt_map(excerpt_id, excerpt_name);
        for (const auto &[identity, output] : tracks) {
            if (output.volume_db != 0.0 || output.balance != 0.0) return false;
            if (excerpt_map) {
                auto it = excerpt_map->find(identity);
                if (it != excerpt_map->end()) {
                    if (it->second.solo || it->second.mute) return false;
                }
            }
        }
        return true;
    }
};

// Reads audiosettings.json from MSCZ bytes. Always succeeds: invalid archives,
// absent files and malformed JSON all produce neutral defaults. Values outside
// the supported range are ignored field by field.
ScoreAudioMixDefaults score_audio_mix_defaults(loia::StrView mscz_bytes);

// The document's default mix for the listed tracks: master volume/balance from
// the archive's root audiosettings.json, each track's volume/balance by
// (partId, instrumentId), and solo/mute from the root file for the master score
// or from the excerpt's own file otherwise. Chord-symbol pseudo tracks are
// muted, so this is the mix a render uses when the caller overrides nothing.
// `tracks` must be the list score_audio_track_info() gave for the same excerpt,
// and `defaults` the values score_audio_mix_defaults() read from the document's
// source.
ScoreAudioDefaultMix score_audio_default_mix(const ScoreAudioMixDefaults &defaults, loia::Span<const ScoreAudioTrackInfo> tracks,
                                             int excerpt_id = -1, loia::StrView excerpt_name = {});

} // namespace engrave::runtime

// Offline driver for the retained audio graph, synthesizers and encoders.
// Services are initialized directly; no RPC channel or controller is installed.
//
// Process-wide audio services and SoundFont resources require one engine per
// process and calls on its owner thread. Each export owns a fresh render graph
// and releases its tracks, synth sources and effects before returning. Track
// synthesis may fan out to a worker pool the engine audio owns. An export is
// prepared on the owner thread and run on any one thread (one render at a time
// per EngineAudio); every callback (cancellation, MIDI hook, encoder factory)
// runs on the thread of the step it belongs to. The native runtime must be
// initialized before initialize_engine_audio().

export namespace engrave::runtime {

// The engine's audio services, SoundFonts and render state. EngineContext owns
// the only instance and creates it idle; initialize_engine_audio() builds the
// services on first use. profiles must outlive it.
struct EngineAudio {
    explicit EngineAudio(const engrave::base::mpe::ArticulationProfilesRepository &profiles);
    ~EngineAudio();

    EngineAudio(const EngineAudio &) = delete;
    EngineAudio &operator=(const EngineAudio &) = delete;

    struct State;

    inline State &state() { return *state_; }

    inline const State &state() const { return *state_; }

private:
    loia::Box<State> state_;
};

// MIDI golden observer: FluidTrack calls this after the legacy staff % 16 remap.
// Frame is the beginning of the writer's 4096-frame chunk, not an intra-chunk
// event offset. The probe retains its existing event schema and truncation limit.
// Setup/program/expression updates outside handle_event are not captured.
// Startup flush reports all-notes-off, sustain and pitch bend for last_staff
// when available. An empty hook disables capture. Calls run on the thread
// that prepares (setup events) or runs the render; the hook must not re-enter
// the engine and must not change while a render is active. While a hook is
// installed, tracks are synthesized serially so events keep track order.
using MidiEventCallback = void(const engrave::base::midi::Event &, loia::u64);
using EngineAudioMidiEventHook = loia::UniqueFn<MidiEventCallback>;
void set_engine_audio_midi_event_hook(EngineAudio &audio, EngineAudioMidiEventHook hook);

struct SoundFontAsset {
    loia::String path;
    loia::String source;
    loia::u64 id = 0; // zero for borrowed paths
    loia::u64 content_id = 0;
    bool managed = false;
};

struct ParsedSoundFont {
    loia::u64 content_id;
    loia::Arc<const engrave::base::audio::synth::SoundFontMeta> meta;
};

using SoundFontMetadataCache = loia::FlatMap<loia::u64, ParsedSoundFont>;

struct ValidatedSoundFontSet {
    loia::Vec<SoundFontAsset> assets;
    loia::Vec<loia::Arc<const engrave::base::audio::synth::SoundFontMeta>> metadata;
    void remember(SoundFontMetadataCache &cache) const;
};

// Initialises the engine's audio services and loads its SoundFonts:
//   Capturing MIDI output, owned audio services, explicit
//   configuration/synth/engine initialization, then SoundFont loading.
// The first font of the list is the default: every track plays it unless its
// request names another index. Borrowed paths use the complete basename
// ("FluidR3Mono_GM" for ".../FluidR3Mono_GM.sf3"), matching
// FluidSoundFontParser::parseSoundFont (fluidsoundfontparser.cpp:70) and
// refresh_audio_resources in audioresources.cpp.
//
// The sample rate is fixed here for the life of the process, like the context
// output spec it feeds; every render the engine writes is at that rate.
//
// Returns INVALID_INPUT while an OfflineRenderJob is alive, if the engine was already
// initialised at a different rate, a path is not .sf2/.sf3, the
// native runtime/NativeFileSystem is missing, a font cannot be parsed, or a parsed
// font does not show up as an engine input resource. A failed replacement
// attempts to restore the previous repository. Failure during initial service
// construction does not promise that a retry is safe.
struct EngineAudioSetup {
    loia::Vec<loia::String> soundfonts; // in order; the first is the default
    int sample_rate = 44100;
    // Per-track synthesis threads, as engrave::EngineOptions::audio_threads;
    // negative is rejected. Unlike the rate it may change between calls.
    int audio_threads = 0;
    const ValidatedSoundFontSet *validated = nullptr;
};

// Fully parse candidates without constructing audio services or refreshing live
// SoundFont handles. The caller supplies immutable paths when retaining a list.
engrave::Result<ValidatedSoundFontSet> validate_engine_soundfonts(loia::Vec<SoundFontAsset> assets,
                                                                  const SoundFontMetadataCache &cache = {});
bool evict_engine_soundfont(EngineAudio &audio, loia::StrView path);
engrave::Result<void> initialize_engine_audio(EngineAudio &audio, const EngineAudioSetup &setup);
// One SoundFont at 44100 Hz.
engrave::Result<void> initialize_engine_audio(EngineAudio &audio, loia::StrView soundfont_path);
bool engine_audio_initialized(const EngineAudio &audio);
// True while prepare_score_audio() runs and then until the OfflineRenderJob
// it returned (and therefore its render session) has been destroyed. Any thread.
bool engine_audio_render_active(const EngineAudio &audio);
// Threads the synthesis pool has started. Renders reuse them, so the count only
// grows until the EngineAudio is destroyed.
loia::usize engine_audio_worker_threads(const EngineAudio &audio);

// SoundFont identity of the successfully initialised engine's default (first)
// font (empty when not initialised). The URI is the encoded "file://" form used
// as the repository key; it lets callers verify the Windows drive-letter/UTF-8
// round trip.
loia::String engine_soundfont_resource_id(const EngineAudio &audio);
loia::String engine_soundfont_uri(const EngineAudio &audio);

// Resolved per-track mix for one offline audio render, indexed by
// engine_audio_tracks(master, excerpt_id) order. Tracks without an entry use
// neutral values. `mix.mute` is folded with solo-exclusion and with the
// engine's chord-symbol/metronome mute rules; see export_score_audio().
struct ResolvedTrackMix {
    engrave::AudioMix mix;
    // Index into EngineAudioSetup::soundfonts (0 is the default).
    int soundfont = 0;
};

using EncoderFactory = engrave::base::audio::encode::AudioEncoder(const engrave::base::audio::SoundTrackFormat &,
                                                                  engrave::base::io::IODevice &) const;

// Optional internal test/diagnostic seams for prepare_score_audio() and
// run_prepared_audio(). Default-constructed hooks impose zero overhead.
struct AudioRenderDebugHooks {
    // Internal test seam; an empty factory uses the format's built-in encoder.
    loia::UniqueFn<EncoderFactory> encoder_factory;
    // Internal diagnostics only. The full model still uses the same audible mix.
    bool full_playback = false;
    loia::UniqueFn<void(const engrave::score::PlaybackScore &) const> inspect_playback;
    bool remove_on_encoder_failure = true;
};

struct OfflineRenderJob;

// Owner thread. Everything that reads the score or loads SoundFonts: excerpt
// selection, the flat playback model, the duration and 1 GiB projection, the
// mix, every track's synth, SoundFont, preset and sample loads, and the aux
// returns. options.cancelled is polled here only. Returns RESOURCE_LIMIT while
// another render is active.
engrave::Result<OfflineRenderJob> prepare_score_audio(EngineAudio &audio, engrave::score::MasterScore *master,
                                                      const engrave::AudioOptions &options, loia::Span<const ResolvedTrackMix> tracks = {},
                                                      int excerpt_id = -1, const engrave::AudioMix &master_mix = {},
                                                      const AudioRenderDebugHooks &hooks = {});

// Any one thread at a time. Synthesizes, mixes and encodes directly into
// output_path, polling `cancelled` only on the calling thread (worker and
// encoder threads see only stop flags), and tears the render session down
// before returning, so a render runs once. Error precedence and output removal
// follow export_score_audio().
engrave::Result<engrave::AudioRenderResult> run_prepared_audio(OfflineRenderJob &job, loia::StrView output_path,
                                                               loia::Optional<loia::FnRef<bool()>> cancelled = loia::nullopt,
                                                               const AudioRenderDebugHooks &hooks = {});

// A render graph with every track loaded, owning no reference to the score, its
// playback model or the request. While one exists (including after it ran), its
// EngineAudio refuses another prepare_score_audio() and initialize_engine_audio().
// Destruction may happen on any thread: it tears the render session down, then
// releases the EngineAudio. Destroy it before the EngineAudio.
struct OfflineRenderJob {
    OfflineRenderJob() noexcept;
    OfflineRenderJob(OfflineRenderJob &&other) noexcept;
    OfflineRenderJob &operator=(OfflineRenderJob &&other) noexcept;
    ~OfflineRenderJob();

    OfflineRenderJob(const OfflineRenderJob &) = delete;
    OfflineRenderJob &operator=(const OfflineRenderJob &) = delete;

    // False once run_prepared_audio() has taken the session (even when that run
    // failed) and after a move.
    bool ready() const noexcept;
    // Active FluidSynth tracks instantiated in this session (excludes muted,
    // metronome, chord-symbol, excerpt-excluded, and note-free tracks).
    loia::usize synth_track_count() const noexcept;
    // Repeat-expanded score play time in seconds, without the 3 s tail.
    double play_time_secs() const noexcept;

private:
    friend engrave::Result<OfflineRenderJob> prepare_score_audio(EngineAudio &, engrave::score::MasterScore *,
                                                                 const engrave::AudioOptions &, loia::Span<const ResolvedTrackMix>, int,
                                                                 const engrave::AudioMix &, const AudioRenderDebugHooks &);
    friend engrave::Result<engrave::AudioRenderResult>
    run_prepared_audio(OfflineRenderJob &, loia::StrView, loia::Optional<loia::FnRef<bool()>>, const AudioRenderDebugHooks &);

    EngineAudio::State *state_ = nullptr;
    bool owns_lane_ = false;
    loia::Optional<loia::Box<engrave::base::audio::engine::OfflineRenderSession>> session_;
    engrave::AudioFormat format_ = engrave::AudioFormat::WAV;
    engrave::base::audio::SoundTrackFormat soundtrack_format_;
    engrave::base::audio::secs_t render_secs_;
    loia::u64 total_frames_ = 0;
    double play_time_ = 0.0;
    double duration_secs_ = 0.0;
    loia::Optional<loia::u64> max_bytes_;
    loia::Optional<loia::u64> max_write_bytes_;
    bool async_encode_ = false;
    // The preparing thread's setup timings, carried to the run's report.
    engrave::base::audio::OfflineTiming timing_;
};

// Renders `master` with the engine and writes one audio file. The options
// format selects the upstream encoder defaults, which bitrate_kbps/bit_depth
// can override (engine_audio.cpp validates neither: the caller does).
//   WAV Float32, FLAC Int16, MP3 128 kbps, OPUS 128 kbps (Opus in Ogg).
// The engine renders at the rate initialize_engine_audio() fixed, in 4096-frame
// chunks. Ogg/Opus is resampled to 48 kHz inside libopusenc (upstream OggWriter
// behavior too), so the decoded Ogg stream is 48 kHz while its duration follows
// the engine render.
//
// A PlaybackScoreBuilder walks the score once into a flat, repeat-expanded MPE
// store; each track's sequencer lowers it, and the store is released before
// synthesis. Tracks use explicit SoundFont resources and two
// auxiliary returns (Muse Reverb and an empty return). The retained nested
// master chains preserve the existing gain initialization and mix behavior.
// The writer clears its additive mix buffer before each 4096-frame block,
// finalizes the encoder, and writes directly to `output_path`.
//
// Muted tracks (including metronome, chord-symbol, solo-excluded, and
// excerpt-excluded tracks) and note-free tracks are skipped instead of added
// to the render session, so no FluidSynth instance is created for them.
// `tracks` is indexed by the track list for the same excerpt
// (engine_audio_tracks); tracks outside the excerpt keep neutral values and
// are skipped as muted.
//
// prepare_score_audio() followed by run_prepared_audio() on the same thread.
engrave::Result<engrave::AudioRenderResult> export_score_audio(EngineAudio &audio, engrave::score::MasterScore *master,
                                                               loia::StrView output_path, const engrave::AudioOptions &options = {},
                                                               loia::Span<const ResolvedTrackMix> tracks = {}, int excerpt_id = -1,
                                                               const engrave::AudioMix &master_mix = {},
                                                               const AudioRenderDebugHooks &hooks = {}, double *play_time_secs = nullptr);

// Lists the selected score's parts, their instrument tracks (one per
// InstrumentTrackId, including instrument changes) and chord-symbol
// pseudo-tracks in deterministic score order; the list index is the public
// trackId. excerpt_id == -1 lists the master score; a non-negative value lists
// only the excerpt's parts, matching what export_score_audio() renders.
// Returns INVALID_ARGUMENT / NOT_FOUND for a null master or invalid excerpt id.
engrave::Result<loia::Vec<ScoreAudioTrackInfo>> engine_audio_tracks(engrave::score::MasterScore *master, int excerpt_id = -1);

} // namespace engrave::runtime

// Test-only capture around the flat MPE store of an export (playback DoD steps 4b-4c). This header and
// every call site are absent from ordinary production builds.
#ifdef ENGRAVE_PLAYBACK_HARNESS

export namespace engrave::runtime {
struct FlatPlaybackCapture {
    using DumpNote = loia::String(const engrave::base::mpe::TrackEvents &, const engrave::base::mpe::NoteRecord &,
                                  const engrave::base::mpe::ArticulationMap &);
    inline static loia::UniqueFn<DumpNote> dump_note;
    using Projection = void(const engrave::score::PlaybackScore &);
    inline static loia::UniqueFn<Projection> projection;
};
} // namespace engrave::runtime
#endif
