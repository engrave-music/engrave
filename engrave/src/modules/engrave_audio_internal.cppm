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

// --- engrave/src/audio/audio_mix.h ---
export namespace music {

// Per-track output values used by both the score-facing mix API and the
// MuseScore audio-engine request. Values are the score/audiosettings.json
// representation: volume in decibels and balance in [-1, 1].
struct AudioOutputParams {
    double volume_db = 0;
    double balance = 0;
    bool solo = false;
    bool muted = false;
    bool force_mute = false;
    bool operator==(const AudioOutputParams &) const = default;
};

struct AudioTrackParams {
    loia::i64 track_id = 0;
    AudioOutputParams output;
    bool operator==(const AudioTrackParams &) const = default;
};

struct AudioMix {
    AudioOutputParams master;
    loia::Vec<AudioTrackParams> tracks;
    bool operator==(const AudioMix &) const = default;
};

// Recomputes forceMute as playback does: when any track is soloed, every
// non-solo track is force-muted. The stored mute flags are left untouched.
inline void derive_force_mute(AudioMix &mix) noexcept {
    bool has_solo = false;
    for (const AudioTrackParams &track : mix.tracks) {
        if (track.output.solo) {
            has_solo = true;
            break;
        }
    }
    for (AudioTrackParams &track : mix.tracks) {
        track.output.force_mute = has_solo && !track.output.solo;
    }
}

// True when master and every track use neutral output parameters.
inline bool is_neutral_mix(const AudioMix &mix) noexcept {
    const auto neutral = [](const AudioOutputParams &output) {
        return output.volume_db == 0.0 && output.balance == 0.0 && !output.solo && !output.muted && !output.force_mute;
    };
    if (!neutral(mix.master)) return false;
    for (const AudioTrackParams &track : mix.tracks) {
        if (!neutral(track.output)) return false;
    }
    return true;
}

} // namespace music

// --- engrave/src/audio/audio_output.h ---
export namespace music {

// Encoded audio families and their hard cap. Non-audio exports keep the
// previous 256 MiB bound. Audio renders grow with duration: WAV Float32 stereo
// at 44100 Hz needs about 8 bytes per frame, so 1 GiB is roughly 50 minutes.
// The worker applies the projected size before rendering and the parent checks
// the finished file, so an oversized render fails before it fills the disk.
enum class AudioOutputCodec {
    WAV,
    FLAC,
    OGG,
    MP3,
};

inline constexpr loia::u64 k_audio_output_limit = 1024ULL * 1024 * 1024;
inline constexpr loia::u64 k_non_audio_output_limit = 256ULL * 1024 * 1024;

// Upper bound of the file an audio export of `duration_secs` will produce with
// the encoder settings in engine_audio.cpp: stereo output at `sample_rate` (44100
// unless the engine renders another rate), FLAC Int16, and 128 kbps for
// Ogg Opus and MP3 (engine_audio.h). The bound is deliberately loose (1 MiB of
// container/header slack); a real encode is never larger.
inline loia::u64 projected_audio_bytes(AudioOutputCodec codec, double duration_secs, int sample_rate = 44100) noexcept {
    if (!(duration_secs > 0.0) || sample_rate <= 0) {
        return 0;
    }
    const auto frames = static_cast<loia::u64>(duration_secs * sample_rate);
    switch (codec) {
        case AudioOutputCodec::WAV: return 44 + frames * 8;           // Float32 stereo
        case AudioOutputCodec::FLAC: return 1024 * 1024 + frames * 4; // Int16, uncompressed worst case
        case AudioOutputCodec::OGG:
        case AudioOutputCodec::MP3: return 1024 * 1024 + static_cast<loia::u64>(duration_secs * 16000.0); // 128 kbps
    }
    return 0;
}

} // namespace music

// --- engrave/src/audio/score_audio.h ---
export namespace music {

// One MuseScore playback track (an InstrumentTrackId), in deterministic score
// order: score parts in Score::parts() order, each part's instruments in
// Part::instrumentTrackIdList() order, then the part's chord-symbol pseudo
// track when the part has chord symbols.
//
// A track's public trackId is its zero-based index in this list, not a score
// structure: it only has to be stable for one listing, and it is identical in
// score_audio_tracks, metadata.tracks and the worker snapshot because all of
// them derive the list from the same score.
struct ScoreAudioTrackInfo {
    mu::engraving::InstrumentTrackId id;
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
loia::Vec<ScoreAudioTrackInfo> score_audio_track_info(mu::engraving::Score *score);

struct TrackSoloMute {
    bool solo = false;
    bool muted = false;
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
    AudioOutputParams master;
    loia::HashMap<TrackIdentityKey, AudioOutputParams, TrackIdentityKeyHash, TrackIdentityKeyEqual> tracks;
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
        if (!(master == AudioOutputParams{})) return false;
        if (excerpt_id < 0) {
            for ([[maybe_unused]] const auto &[identity, output] : tracks) {
                if (!(output == AudioOutputParams{})) return false;
            }
            return true;
        }
        const auto *excerpt_map = get_excerpt_map(excerpt_id, excerpt_name);
        for (const auto &[identity, output] : tracks) {
            if (output.volume_db != 0.0 || output.balance != 0.0) return false;
            if (excerpt_map) {
                auto it = excerpt_map->find(identity);
                if (it != excerpt_map->end()) {
                    if (it->second.solo || it->second.muted) return false;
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
// or from the excerpt's own file otherwise. forceMute is derived as playback
// derives it and chord-symbol pseudo tracks are muted, so this is the mix a
// render uses when the caller overrides nothing. `tracks` must be the list
// score_audio_track_info() gave for the same excerpt, and `defaults` the values
// score_audio_mix_defaults() read from the document's source.
AudioMix score_audio_default_mix(const ScoreAudioMixDefaults &defaults, loia::Span<const ScoreAudioTrackInfo> tracks, int excerpt_id = -1,
                                 loia::StrView excerpt_name = {});

} // namespace music

// --- engrave/src/audio/engine_audio.h ---
// SPDX-License-Identifier: GPL-3.0-only
//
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

export namespace music {

// The engine's audio services, SoundFonts and render state. EngineContext owns
// the only instance and creates it idle; initialize_engine_audio() builds the
// services on first use. profiles must outlive it.
struct EngineAudio {
    explicit EngineAudio(const muse::mpe::ArticulationProfilesRepository &profiles);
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
using MidiEventCallback = void(const muse::midi::Event &, loia::u64);
using EngineAudioMidiEventHook = loia::UniqueFn<MidiEventCallback>;
void set_engine_audio_midi_event_hook(EngineAudio &audio, EngineAudioMidiEventHook hook);

// Initialises the engine's audio services and loads its SoundFonts:
//   Capturing MIDI output, owned audio services, explicit
//   configuration/synth/engine initialization, then SoundFont loading.
// The first font of the list is the default: every track plays it unless its
// request names another index. A SoundFont's resource id is its complete basename
// ("FluidR3Mono_GM" for ".../FluidR3Mono_GM.sf3"), matching
// FluidSoundFontParser::parseSoundFont (fluidsoundfontparser.cpp:70) and
// refresh_audio_resources in audioresources.cpp.
//
// The sample rate is fixed here for the life of the process, like the context
// output spec it feeds; every render the engine writes is at that rate.
//
// Returns false and fills `error` (when not null) while a PreparedAudioRender
// is alive, if the engine was already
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
};

// Fully parse candidates without constructing audio services or refreshing live
// SoundFont handles. The caller supplies immutable paths when retaining a list.
bool validate_engine_soundfonts(loia::Span<const loia::String> soundfonts, loia::String *error = nullptr);
bool initialize_engine_audio(EngineAudio &audio, const EngineAudioSetup &setup, loia::String *error = nullptr);
// One SoundFont at 44100 Hz.
bool initialize_engine_audio(EngineAudio &audio, loia::StrView soundfont_path, loia::String *error = nullptr);
bool engine_audio_initialized(const EngineAudio &audio);
// True while prepare_score_audio() runs and then until the PreparedAudioRender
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

enum class EngineAudioFormat {
    WAV,
    FLAC,
    OGG,
    MP3,
};

// Per-track mix override. Entries are indexed by the public trackId returned
// by engine_audio_tracks() (and score_audio_tracks / metadata.tracks), i.e. by
// position in the selected score's track list. Tracks without an entry use
// neutral values. `muted` is folded with the derived forceMute (any solo and
// this track is not solo) and with the engine's chord-symbol/metronome mute
// rules; see export_score_audio().
struct EngineAudioTrackParams {
    double volume_db = 0.0;
    double balance = 0.0;
    bool solo = false;
    bool muted = false;
    // Index into EngineAudioSetup::soundfonts, or -1 for the default (the
    // first). Every track resolves its own Fluid source from it.
    int soundfont = -1;
};

using EncoderFactory = muse::audio::encode::AudioEncoder(const muse::audio::SoundTrackFormat &, muse::io::IODevice &) const;

struct AudioRenderRequest {
    EngineAudioFormat format = EngineAudioFormat::WAV;
    // Read only by export_score_audio(); a prepared render takes its path at run time.
    loia::String output_path;
    // Internal test seam; an empty factory uses the format's built-in encoder.
    // Read only by export_score_audio().
    loia::UniqueFn<EncoderFactory> encoder_factory;
    // -1 renders the master score. A non-negative value renders the master
    // score with every part that is absent from, or invisible in, that excerpt
    // muted, like MasterNotation::initNotationSoloMuteState
    // (masternotation.cpp:748-770).
    int excerpt_id = -1;
    bool use_repeats = true;
    double master_volume_db = 0.0;
    double master_balance = 0.0;
    // Indexed by engine_audio_tracks(master, excerpt_id) order.
    loia::Vec<EngineAudioTrackParams> tracks;
    // Encoder settings. bit_rate is in kbps and applies to MP3 and Ogg Opus;
    // bit_depth is 16 or 24 for WAV and FLAC, and 32 for a Float32 WAV. 0 keeps
    // the format's default (128 kbps; Float32 WAV, Int16 FLAC).
    int bit_rate = 0;
    int bit_depth = 0;
    loia::Optional<loia::u64> max_bytes;
    loia::Optional<loia::u64> max_write_bytes;
    // The Muse Reverb aux send: on by default at 0.30, as desktop mixes; off
    // sends nothing to the reverb return and renders the dry mix.
    bool reverb = true;
    double reverb_send = 0.30;
    loia::UniqueFn<bool() const> cancelled;
};

struct AudioRenderResult {
    // Why a render failed. EngineFailure is the only kind the caller cannot act
    // on: the engine's graph, synthesizer or encoder failed.
    enum class Failure {
        NONE,
        CANCELLED,
        INVALID_SCORE,  // nothing to play, or no length to play it
        RESOURCE_LIMIT, // the projected output exceeds the 1 GiB cap
        IO,             // opening, writing or closing the output failed
        ENGINE_FAILURE,
    };

    bool ok = false;
    Failure failure = Failure::NONE;
    loia::String error;
    // Total sample frames the writer emits: (repeat-expanded play time + 3 s,
    // truncated to milliseconds) at 44100 Hz. Computed from the same duration
    // handed to SoundTrackWriter (engine_audio.cpp); the writer has no
    // frames-written return value.
    loia::u64 frames = 0;
    // Repeat-expanded score play time, without the 3 s tail.
    double play_time_secs = 0.0;
    // Audio span of the written file: play_time_secs + 3 s, in milliseconds.
    double duration_secs = 0.0;
    // File size after a successful export; 0 when the file does not exist.
    loia::u64 bytes = 0;
};

// Renders `master` with the engine and writes one audio file. The request
// format selects the upstream encoder defaults, which bit_rate/bit_depth can
// override (engine_audio.cpp validates neither: the caller does).
//   WAV Float32, FLAC Int16, MP3 128 kbps, OGG 128 kbps (Opus in Ogg).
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
// finalizes the encoder, and returns through the existing public ByteSink
// adapter (which uses a seekable temporary file for header finalization).
//
// Muted tracks (including metronome, chord-symbol, solo-excluded, and
// excerpt-excluded tracks) and note-free tracks are skipped instead of added
// to the render session, so no FluidSynth instance is created for them.
// request.tracks is indexed by the track list for the same excerpt
// (engine_audio_tracks); tracks outside the excerpt keep neutral values and
// are skipped as muted.
//
// Inspect AudioRenderResult for failure details.
// prepare_score_audio() followed by run_prepared_audio() on the same thread.
AudioRenderResult export_score_audio(EngineAudio &audio, mu::engraving::MasterScore *master, const AudioRenderRequest &request);

// A render graph with every track loaded, owning no reference to the score, its
// playback model or the request. While one exists (including after it ran), its
// EngineAudio refuses another prepare_score_audio() and initialize_engine_audio().
// Destruction may happen on any thread: it tears the render session down, then
// releases the EngineAudio. Destroy it before the EngineAudio.
struct PreparedAudioRender {
    PreparedAudioRender() noexcept;
    PreparedAudioRender(PreparedAudioRender &&) noexcept;
    PreparedAudioRender &operator=(PreparedAudioRender &&) noexcept;
    ~PreparedAudioRender();

    // False once run_prepared_audio() has taken the session (even when that run
    // failed) and after a move.
    bool ready() const noexcept;
    // Active FluidSynth tracks instantiated in this session (excludes muted,
    // metronome, chord-symbol, excerpt-excluded, and note-free tracks).
    loia::usize synth_track_count() const noexcept;

    struct Impl;
    loia::Optional<loia::Box<Impl>> impl;
};

// Owner thread. Everything that reads the score or loads SoundFonts: excerpt
// selection, the flat playback model, the duration and 1 GiB projection, the
// mix, every track's synth, SoundFont, preset and sample loads, and the aux
// returns. request.cancelled is polled here only; request.output_path and
// request.encoder_factory are ignored. A failure carries the AudioRenderResult
// export_score_audio() would return; RESOURCE_LIMIT while another render is
// active.
loia::Expected<PreparedAudioRender, AudioRenderResult> prepare_score_audio(EngineAudio &audio, mu::engraving::MasterScore *master,
                                                                           const AudioRenderRequest &request);

// Any one thread at a time. Synthesizes, mixes and encodes directly into
// output_path, polling `cancelled` only on the calling thread (worker and
// encoder threads see only stop flags), and tears the render session down
// before returning, so a render runs once. Error precedence and output removal
// follow export_score_audio(). encoder_factory is the export_score_audio() test seam.
AudioRenderResult run_prepared_audio(PreparedAudioRender &prepared, loia::StrView output_path, loia::UniqueFn<bool() const> cancelled,
                                     loia::Optional<loia::FnRef<EncoderFactory>> encoder_factory = loia::nullopt,
                                     bool remove_on_encoder_failure = true);

// One playable track for score_audio_tracks. `id` is the raw score identity
// (muse::ID hex string / loia::String); the public trackId is this entry's
// zero-based index in the list. The chord-symbol pseudo track has
// chord_symbols == true. The metronome pseudo track is not listed because it
// is not addressable through a part/instrument identity.
struct EngineAudioTrackInfo {
    mu::engraving::InstrumentTrackId id;
    loia::String part_id;
    loia::String instrument_id;
    loia::String part_name;
    loia::String instrument_name;
    bool chord_symbols = false;
    // Zero-based index in MasterScore::parts().
    loia::usize part_index = 0;
};

// Lists the selected score's parts, their instrument tracks (one per
// InstrumentTrackId, including instrument changes) and chord-symbol
// pseudo-tracks in deterministic score order; the list index is the public
// trackId. excerpt_id == -1 lists the master score; a non-negative value lists
// only the excerpt's parts, matching what export_score_audio() renders.
// Returns INVALID_ARGUMENT / NOT_FOUND for a null master or invalid excerpt id.
engrave::Result<loia::Vec<EngineAudioTrackInfo>> engine_audio_tracks(mu::engraving::MasterScore *master, int excerpt_id = -1);

} // namespace music

// --- engrave/src/audio/flat_playback_capture.h ---
// SPDX-License-Identifier: GPL-3.0-only

// Test-only capture around the flat MPE store of an export (playback DoD steps 4b-4c). This header and
// every call site are absent from ordinary production builds.
#ifdef ENGRAVE_PLAYBACK_HARNESS

export namespace music {
struct FlatPlaybackCapture {
    using DumpNote = loia::String(const muse::mpe::TrackEvents &, const muse::mpe::NoteRecord &, const muse::mpe::ArticulationMap &);
    inline static loia::UniqueFn<DumpNote> dump_note;
    using Projection = void(const mu::engraving::PlaybackScore &);
    inline static loia::UniqueFn<Projection> projection;
};
} // namespace music
#endif
