export module engrave:audio;

import :error;
import :export_warning;
import :fn;
import :handle;
import loia.containers.seq;
import loia.core;
import loia.mem;
import loia.text;

export namespace engrave {

struct Document;

struct AssetId {
    loia::u64 value = 0;
    bool operator==(const AssetId &) const = default;
};
enum struct AssetKind : loia::u8 { FONT, SOUNDFONT };

struct AssetInfo {
    AssetId id;
    AssetKind kind;
    loia::String name;
    loia::String source_path;
    loia::String fingerprint;
    bool is_default = false;
    bool selected = false;
    loia::String retained_path;
};

using AssetRef = loia::Variant<AssetId, loia::String>;

struct AssetConfig {
    loia::Vec<loia::String> add_fonts;
    // Unset leaves the selection unchanged. An empty list disables audio.
    loia::Optional<loia::Vec<AssetRef>> soundfonts;
};

// The audio formats the engine encodes. Every one of them is compiled in; a
// build without an encoder would report it through Capabilities and answer
// Unsupported for it.
enum struct AudioFormat {
    WAV,  // 32-bit float PCM, or 16/24-bit with a bit depth
    FLAC, // 16-bit or 24-bit
    OPUS, // 128 kbps Opus in an Ogg container, which the encoder resamples to 48 kHz
    MP3,  // 128 kbps
};

loia::StrView to_string(AudioFormat format) noexcept;

// One track's mix values, in the score's audiosettings.json representation.
struct AudioMix {
    double volume_db = 0.0; // -120..24
    double balance = 0.0;   // -1 (left) .. 1 (right)
    bool mute = false;
    bool solo = false;
    bool operator==(const AudioMix &) const = default;
};

struct TrackRef {
    ElementId part;
    loia::String instrument_id;
    bool chord_symbols = false;
    bool operator==(const TrackRef &) const = default;
};

struct TrackMix {
    TrackRef track;
    double gain_db = 0.0;
    double pan = 0.0;
    bool mute = false;
    bool solo = false;
    // Explicit per-track SoundFont override (canonical filename/name); unset uses default.
    loia::Optional<loia::String> soundfont;
    // Resolved MIDI bank and program for this track's instrument mapping.
    loia::Optional<loia::i32> bank;
    loia::Optional<loia::i32> program;
    bool operator==(const TrackMix &) const = default;
};

struct DocumentMix {
    AudioMix master;
    loia::Vec<TrackMix> tracks;
    bool reverb = false;
    double reverb_send = 0.0;
    bool operator==(const DocumentMix &) const = default;
};

struct MixPatch {
    loia::Optional<double> gain_db;
    loia::Optional<double> pan;
    loia::Optional<bool> mute;
    loia::Optional<bool> solo;
};

struct TrackMixPatch {
    TrackRef track;
    loia::Optional<double> gain_db;
    loia::Optional<double> pan;
    loia::Optional<bool> mute;
    loia::Optional<bool> solo;
    // Per-track instrument overrides. soundfont applies to both SetAudioMix (empty string clears
    // override) and AudioOptions; preset is render-only.
    loia::Optional<AssetRef> soundfont;
    loia::String preset;
    // SetAudioMix only. Overrides track.part at this step (ElementId, PartIndex or OpRef).
    // Omit track.instrument_id to select the part's first matching track.
    loia::Optional<Ref> part;
};

// One playback track of the selected score, in the order the engine plays and
// AudioOptions names them.
struct AudioTrackInfo {
    TrackRef ref;
    loia::i32 track = 0;
    loia::i32 part = 0; // 0-based outline part index in the selected score
    loia::String part_id;
    loia::String instrument_id;
    loia::String part_name;
    loia::String instrument_name;
    bool chord_symbols = false; // the part's chord-symbol pseudo track, always muted
    AudioMix mix;               // the document's default for this track
    // Effective resolved SoundFont filename/name (override or runtime default if configured)
    // and MIDI bank/program for this track.
    loia::Optional<loia::String> soundfont;
    loia::Optional<loia::i32> bank;
    loia::Optional<loia::i32> program;
};

struct AudioTracks {
    loia::Vec<AudioTrackInfo> tracks;
    AudioMix master; // the document's default master volume and balance
};

struct AudioOptions {
    ScoreSel score;
    AudioFormat format = AudioFormat::WAV;
    // Encoder settings; 0 keeps the format's default. bitrate_kbps applies to
    // Opus and MP3 (32..512); bit_depth to WAV (16, 24 or 32) and FLAC
    // (16 or 24).
    loia::i32 bitrate_kbps = 0;
    loia::i32 bit_depth = 0;
    bool use_repeats = true;
    loia::Optional<double> master_volume_db;
    loia::Optional<double> master_balance;
    loia::Vec<TrackMixPatch> tracks;
    // The Muse Reverb aux return; the send is 0..1 and defaults to the 0.30
    // desktop mixes use. With the reverb off the render is the dry mix.
    loia::Optional<bool> reverb;
    loia::Optional<double> reverb_send;
    // 0 takes the Engine's rate, which EngineOptions::audio_sample_rate fixed;
    // any other value must equal it, and is Unsupported when it does not.
    loia::i32 sample_rate = 0;
    // Hard limits on the seekable intermediate encoded file. max_bytes limits
    // its final extent (and therefore bytes sent to the sink); max_write_bytes
    // separately counts every successful write, including header rewrites.
    // Unset means unlimited apart from the engine's existing 1 GiB projection.
    // A limit hit discards the file and calls no sink. Budget for the encoder's
    // headers and final flush as well as the repeat-expanded score and 3 s audio
    // tail. The engine renders stereo at sample_rate: WAV grows with rate and
    // bit depth; FLAC also depends on compressibility; lossy formats depend on
    // bitrate, packet/container overhead and the encoder's final flush.
    loia::Optional<loia::u64> max_bytes;
    loia::Optional<loia::u64> max_write_bytes;
    // Same callback contract as CaptureOptions: owner thread, no reentry.
    // Polled during setup, then per synthesis block (and
    // about every millisecond while tracks synthesize in parallel) and
    // encoded-file write, including finalization. No sink is called when
    // cancellation is observed. prepare_audio polls it during setup only;
    // PreparedAudio::run takes its own callback.
    loia::Optional<FnRef<bool()>> cancelled = loia::nullopt;
};

// Receives the finished encoded stream in chunks after the intermediate file has
// been finalized.
using ByteSink = FnRef<void(loia::Span<const loia::u8> chunk)>;

struct AudioRenderResult {
    loia::u64 bytes = 0;           // what the sink received, or the size of the file PreparedAudio::run wrote
    loia::u64 frames = 0;          // sample frames the engine rendered
    double seconds = 0.0;          // the encoded span: play time plus the 3 s tail
    float peak_sample = 0.f;       // Post-master, before encoding.
    loia::u64 clipped_samples = 0; // Individual channel samples exceeding full scale or non-finite.
    loia::u64 nonfinite_samples = 0;
    bool float_wav = false;
    // Non-clipping render warnings (e.g. AUDIO_PRESET_SUBSTITUTED, AUDIO_SOUNDFONT_FALLBACK).
    loia::Vec<ExportWarning> warnings;
    loia::Optional<ExportWarning> clipping_warning() const;
};

// An audio render that Document::prepare_audio set up on the Engine's thread:
// every track is loaded and nothing refers to the Document any more, so the
// Document may be edited, rendered or destroyed while run() synthesizes.
//
// One render at a time per Engine: from prepare_audio until the PreparedAudio
// holding the render is destroyed, whether or not run() was called,
// prepare_audio and render_audio answer ResourceLimit. Destroying it (on any
// thread) tears the render graph down and then frees the Engine for the next
// render. It does not keep the Engine alive: destroy every PreparedAudio before
// the Engine and all of its Documents are gone; releasing the last of them
// while a render is held aborts.
struct PreparedAudio {
    PreparedAudio(PreparedAudio &&) noexcept;
    PreparedAudio &operator=(PreparedAudio &&) noexcept;
    ~PreparedAudio();

    // Synthesizes, mixes and encodes on the calling thread, which may be any
    // thread (one call at a time), writing directly to output_path. Its parent
    // directory must exist: IO otherwise. Each plan runs once. InvalidArgument
    // for an exhausted batch, a moved-from object or an empty path. Cancelled,
    // ResourceLimit (a byte limit of the AudioOptions) and IO as render_audio
    // reports them; returns ENGINE_FAILURE if the engine's audio graph or
    // encoder fails. Cancellation, a byte limit or any render failure removes
    // output_path. `cancelled` is polled only on this thread (worker and encoder
    // threads see only stop flags) and must not reenter the Engine or any
    // Document.
    // For a batch, consumes the next plan. max_bytes may tighten its file limit
    // to the remaining staging budget after earlier plans have run.
    Result<AudioRenderResult> run(loia::StrView output_path, loia::Optional<FnRef<bool()>> cancelled = loia::nullopt,
                                  loia::Optional<loia::u64> max_bytes = loia::nullopt);

    // Document::revision() when prepare_audio ran.
    loia::u64 source_revision() const noexcept;

private:
    friend struct Document;

    struct AssetId {
        loia::u64 value = 0;
        bool operator==(const AssetId &) const = default;
    };
    enum struct AssetKind : loia::u8 { FONT, SOUNDFONT };

    struct AssetInfo {
        AssetId id;
        AssetKind kind;
        loia::String name;
        loia::String source_path;
        loia::String fingerprint;
        bool is_default = false;
        bool selected = false;
        loia::String retained_path;
    };

    using AssetRef = loia::Variant<AssetId, loia::String>;

    struct AssetConfig {
        loia::Vec<loia::String> add_fonts;
        // Unset leaves the selection unchanged. An empty list disables audio.
        loia::Optional<loia::Vec<AssetRef>> soundfonts;
    };
    struct Impl;
    explicit PreparedAudio(loia::Box<Impl> impl) noexcept;
    loia::Optional<loia::Box<Impl>> impl_;
};

} // namespace engrave
