// SPDX-License-Identifier: GPL-3.0-only
module;

#include "engrave/base/macros/global.h"

export module engrave.audio:types;

import :midi;
import loia;
import engrave.base;
import engrave.mpe;

export namespace engrave::base::audio {
using AutomationEnvelope = mpe::AutomationCurve<engrave::base::secs_t>;

//! NOTE: a parameter that is either a fixed value, or driven by an AutomationEnvelope over time
template <typename T>
struct AutomatableValue {
    AutomatableValue() = default;

    AutomatableValue(const T &value) : value_(value) {}

    AutomatableValue(const AutomationEnvelope &envelope) : value_(envelope) {}

    bool has_automation() const noexcept { return loia::holds_alternative<AutomationEnvelope>(value_); }

    T evaluate_at(engrave::base::secs_t pos, T min, T max) const noexcept {
        if (const T *v = loia::get_if<T>(&value_)) {
            return loia::clamp(*v, min, max);
        }

        const AutomationEnvelope &envelope = loia::get<AutomationEnvelope>(value_);
        if (envelope.empty()) {
            return T{};
        }

        const real_t normalized = mpe::evaluate_curve_at(envelope, pos);
        const T mapped = min + static_cast<T>(normalized.raw()) * (max - min);
        return loia::clamp(mapped, min, max);
    }

    const loia::Variant<T, AutomationEnvelope> &value() const noexcept { return value_; }

    bool operator==(const AutomatableValue &other) const noexcept { return value_ == other.value_; }

private:
    loia::Variant<T, AutomationEnvelope> value_;
};
} // namespace engrave::base::audio

// Forward-declared audioplugins aliases; audio must not depend on that module.
export namespace engrave::base::audioplugins {
using PluginResourceId = loia::String;
using PluginResourceIdList = loia::Vec<PluginResourceId>;
using PluginType = loia::String;
} // namespace engrave::base::audioplugins

export namespace engrave::base::audio {
using secs_t = engrave::base::secs_t;
using msecs_t = engrave::base::msecs_t;
using usecs_t = engrave::base::usecs_t;

using samples_t = loia::u64;
using sample_rate_t = loia::u64;
using audioch_t = loia::u8;
using volume_db_t = db_t;
using volume_dbfs_t = db_t;
using gain_t = float;
using balance_t = NumberT<float>;

using AudioCtxId = loia::u16;

using TrackId = loia::i32;
using TrackIdList = loia::Vec<TrackId>;
using TrackName = loia::String;

using aux_channel_idx_t = loia::u8;

using PlaybackSetupData = mpe::PlaybackSetupData;

inline constexpr TrackId invalid_track_id = -1;
inline constexpr TrackId master_track_id = 0;

inline constexpr char default_device_id[] = "default";

#ifdef _WIN32
inline constexpr samples_t minimum_buffer_size = 256;
#else
inline constexpr samples_t minimum_buffer_size = 128;
#endif

inline constexpr samples_t maximum_buffer_size = 4096;

struct OutputSpec {
    sample_rate_t sample_rate = 0;
    samples_t samples_per_channel = 0;
    audioch_t audio_channel_count = 0;

    inline bool is_valid() const { return sample_rate > 0 && samples_per_channel > 0 && audio_channel_count > 0; }

    inline bool operator==(const OutputSpec &other) const {
        return sample_rate == other.sample_rate && samples_per_channel == other.samples_per_channel &&
               audio_channel_count == other.audio_channel_count;
    }

    loia::String dump() const;
};

enum struct SoundTrackType { UNDEFINED = -1, MP3, OGG, FLAC, WAV };

enum struct AudioSampleFormat { UNDEFINED = 0, INT16, INT24, FLOAT32 };

struct SoundTrackFormat {
    SoundTrackType type = SoundTrackType::UNDEFINED;
    OutputSpec output_spec;
    AudioSampleFormat sample_format = AudioSampleFormat::UNDEFINED;
    int bit_rate = 0;
    secs_t leading_silence_duration = 0.0;
    secs_t trailing_silence_duration = 0.0;

    inline bool operator==(const SoundTrackFormat &other) const {
        return type == other.type && output_spec == other.output_spec && sample_format == other.sample_format &&
               bit_rate == other.bit_rate && leading_silence_duration == other.leading_silence_duration &&
               trailing_silence_duration == other.trailing_silence_duration;
    }

    inline bool is_valid() const {
        if (!output_spec.is_valid()) {
            return false;
        }

        switch (type) {
            case SoundTrackType::WAV:
            case SoundTrackType::FLAC:
                // For lossless/uncompressed, sample format must be defined
                return sample_format != AudioSampleFormat::UNDEFINED;

            case SoundTrackType::MP3:
            case SoundTrackType::OGG:
                // For lossy, bitrate must be positive
                return bit_rate > 0;

            default: return false;
        }
    }
};

struct AudioEngineConfig {
    bool auto_process_online_sounds_in_background = false;
    bool is_lazy_processing_of_online_sounds_enabled = false;
    bool use_sound_font_low_pass_filter = false;
};

using AudioSourceName = loia::String;
using AudioUnitConfig = loia::FlatMap<loia::String, loia::String>;

// Audio-pipeline resource id; distinct role from audioplugins::PluginResourceId (both loia::String).
using AudioResourceId = loia::String;
using AudioResourceIdList = loia::Vec<AudioResourceId>;

inline AudioResourceId to_audio_resource_id(const engrave::base::audioplugins::PluginResourceId &id) { return id; }

inline AudioResourceIdList to_audio_resource_id_list(const engrave::base::audioplugins::PluginResourceIdList &ids) {
    return AudioResourceIdList(ids.begin(), ids.end());
}

// audioplugins::PluginMeta is the cache-domain twin of AudioResourceMeta;
// kept separate so neither module depends on the other.
using AudioResourceVendor = loia::String;
using AudioResourceAttributes = loia::FlatMap<loia::String, loia::String>;

struct AudioResourceMeta {
    AudioResourceId id;
    AudioResourceVendor vendor;
    AudioResourceAttributes attributes;
    loia::String type; // wire-string format identifier; see AudioResourceType enum below

    inline loia::String attribute_val(const loia::String &key) const {
        auto search = attributes.find(key);
        if (search != attributes.cend()) {
            return search->second;
        }
        return {};
    }

    inline bool is_valid() const { return !id.empty() && !vendor.empty() && !type.empty(); }

    inline bool operator==(const AudioResourceMeta &other) const noexcept {
        return id == other.id && vendor == other.vendor && type == other.type && attributes == other.attributes;
    }

    inline bool operator<(const AudioResourceMeta &other) const noexcept {
        if (id != other.id) {
            return id < other.id;
        }
        if (vendor != other.vendor) {
            return vendor < other.vendor;
        }
        if (type != other.type) {
            return type < other.type;
        }
        return attributes < other.attributes;
    }
};

using AudioResourceMetaList = loia::Vec<AudioResourceMeta>;
using AudioResourceMetaSet = loia::BTreeSet<AudioResourceMeta>;

inline bool bool_attribute(const AudioResourceMeta &meta, const loia::String &key, bool fallback = false) {
    const loia::String v = meta.attribute_val(key);
    if (v.empty()) {
        return fallback;
    }
    return v == "true" || v == "1";
}

inline int int_attribute(const AudioResourceMeta &meta, const loia::String &key, int fallback = 0) {
    const loia::String v = meta.attribute_val(key);
    if (v.empty()) {
        return fallback;
    }
    bool ok = true;
    int n = text_ops::to_int(v, &ok);
    return ok ? n : fallback;
}

// Wire strings persisted in the plugin cache; constexpr for the RESOURCE_TYPE_NAMES map below.
inline constexpr char fluid_soundfont_type_name[] = "FluidSoundfont";
inline constexpr char native_effect_type_name[] = "NativeEffect";

// Engine-internal routing enum, distinct from the opaque audioplugins::PluginType string.
enum struct AudioResourceType {
    UNDEFINED = -1,
    FLUID_SOUNDFONT,
    VST_PLUGIN,
    NATIVE_EFFECT,
    MUSE_SAMPLER_SOUND_PACK,
};

const loia::String &resource_type_name(AudioResourceType type);
AudioResourceType resource_type_from_string(loia::StrView name);

inline bool is_resource_type(const AudioResourceMeta &meta, AudioResourceType type) { return resource_type_from_string(meta.type) == type; }

inline const loia::String playback_setup_data_attribute("playbackSetupData");
inline const loia::String has_native_editor_support_attribute("hasNativeEditorSupport");

inline bool has_native_editor_support(const AudioResourceMeta &meta) {
    return bool_attribute(meta, ::engrave::base::audio::has_native_editor_support_attribute);
}

inline const AudioResourceId muse_reverb_id("Muse Reverb");

enum struct AudioFxType {
    UNDEFINED = -1,
    VST_FX,
    MUSE_FX,
};

enum struct AudioFxCategory {
    UNDEFINED = -1,
    FX_EQUALIZER,
    FX_ANALYZER,
    FX_DELAY,
    FX_DISTORTION,
    FX_DYNAMICS,
    FX_FILTER,
    FX_GENERATOR,
    FX_MASTERING,
    FX_MODULATION,
    FX_PITCH_SHIFT,
    FX_RESTORATION,
    FX_REVERB,
    FX_SURROUND,
    FX_TOOLS,
    FX_OTHER,
};

using AudioFxCategories = loia::FlatSet<AudioFxCategory>;
using AudioFxChainOrder = loia::i8;

struct AudioFxParams {
    AudioFxCategories categories;
    AudioUnitConfig configuration;
    AudioResourceMeta resource_meta;
    AudioFxChainOrder chain_order = -1;
    bool active = false;

    inline AudioFxType type() const {
        switch (resource_type_from_string(resource_meta.type)) {
            case AudioResourceType::VST_PLUGIN: return AudioFxType::VST_FX;
            case AudioResourceType::NATIVE_EFFECT: return AudioFxType::MUSE_FX;
            case AudioResourceType::FLUID_SOUNDFONT:
            case AudioResourceType::MUSE_SAMPLER_SOUND_PACK:
            case AudioResourceType::UNDEFINED: break;
        }

        return AudioFxType::UNDEFINED;
    }

    inline bool operator==(const AudioFxParams &other) const noexcept {
        return active == other.active && chain_order == other.chain_order && resource_meta == other.resource_meta &&
               categories == other.categories && configuration == other.configuration;
    }

    inline bool operator<(const AudioFxParams &other) const noexcept {
        return resource_meta < other.resource_meta && chain_order < other.chain_order;
    }

    inline bool is_valid() const { return resource_meta.is_valid(); }
};

using AudioFxChain = loia::FlatMap<AudioFxChainOrder, AudioFxParams>;

struct AuxSendParams {
    gain_t signal_amount = 0.f; // [0; 1]
    bool active = false;

    inline bool operator==(const AuxSendParams &other) const noexcept {
        return real_is_equal(signal_amount, other.signal_amount) && active == other.active;
    }
};

using AuxSendsParams = loia::Vec<AuxSendParams>;

inline constexpr volume_db_t volume_db_min = volume_db_t::make(-60.f);
inline constexpr volume_db_t volume_db_max = volume_db_t::make(12.f);
inline constexpr balance_t balance_min = balance_t::make(-1.f);
inline constexpr balance_t balance_max = balance_t::make(1.f);

struct ControlParams {
    AutomatableValue<volume_db_t> volume;
    AutomatableValue<balance_t> balance;
    bool muted = false;

    inline bool operator==(const ControlParams &other) const {
        return muted == other.muted && volume == other.volume && balance == other.balance;
    }
};

enum struct AudioSourceType { UNDEFINED = -1, FLUID, VSTI, MUSE_SAMPLER };

inline AudioSourceType source_type_from_resource_type(const engrave::base::audioplugins::PluginType &meta_type) {
    switch (resource_type_from_string(meta_type)) {
        case AudioResourceType::FLUID_SOUNDFONT: return AudioSourceType::FLUID;
        case AudioResourceType::VST_PLUGIN: return AudioSourceType::VSTI;
        case AudioResourceType::MUSE_SAMPLER_SOUND_PACK: return AudioSourceType::MUSE_SAMPLER;
        case AudioResourceType::NATIVE_EFFECT:
        case AudioResourceType::UNDEFINED: break;
    }

    return AudioSourceType::UNDEFINED;
}

struct AudioSourceParams {
    AudioResourceMeta resource_meta;
    AudioUnitConfig configuration;

    inline AudioSourceType type() const { return source_type_from_resource_type(resource_meta.type); }

    inline bool is_valid() const { return type() != AudioSourceType::UNDEFINED && resource_meta.is_valid(); }

    inline bool operator==(const AudioSourceParams &other) const {
        return type() == other.type() && resource_meta == other.resource_meta && configuration == other.configuration;
    }
};

using AudioInputParams = AudioSourceParams;

struct TrackParams {
    AudioInputParams source;
    AudioFxChain fx_chain;
    AuxSendsParams aux_sends;
    ControlParams control;
};

struct AudioSignalVal {
    volume_dbfs_t pressure = 0.f;

    inline bool operator==(const AudioSignalVal &other) const noexcept { return pressure == other.pressure; }
};

using AudioSignalValuesMap = loia::FlatMap<audioch_t, AudioSignalVal>;

struct AutomatedControlParams {
    volume_db_t volume = 0.f;
    balance_t balance = 0.f;
};

enum struct PlaybackStatus { STOPPED = 0, PAUSED, RUNNING };

using AudioDeviceID = loia::String;

struct AudioDevice {
    AudioDeviceID id;
    loia::String name;

    inline bool operator==(const AudioDevice &other) const { return id == other.id; }
};

using AudioDeviceList = loia::Vec<AudioDevice>;

using SoundPresetAttributes = loia::FlatMap<loia::String, loia::String>;
inline const loia::String playing_techniques_attribute("playing_techniques");

struct SoundPreset {
    loia::String code;
    loia::String name;
    bool is_default = false;
    SoundPresetAttributes attributes;

    inline bool operator==(const SoundPreset &other) const {
        return code == other.code && name == other.name && is_default == other.is_default && attributes == other.attributes;
    }

    inline bool is_valid() const { return !code.empty(); }
};

using SoundPresetList = loia::Vec<SoundPreset>;

enum struct ProcessMode { UNDEFINED = 0, IDLE, PLAYING, PLAYING_OFFLINE };

loia::String to_string(ProcessMode mode);

inline bool is_mode_playing(ProcessMode mode) { return mode == ProcessMode::PLAYING || mode == ProcessMode::PLAYING_OFFLINE; }

struct InputProcessingProgress {
    struct ChunkInfo {
        secs_t start = 0.0;
        secs_t end = 0.0;

        inline bool operator==(const ChunkInfo &c) const { return start == c.start && end == c.end; }
    };

    using ChunkInfoList = loia::Vec<ChunkInfo>;

    struct ProgressInfo {
        loia::i64 current = 0;
        loia::i64 total = 0;
    };

    enum Status : unsigned int { UNDEFINED = 0, STARTED, PROCESSING, FINISHED };

    struct StatusInfo {
        Status status = Status::UNDEFINED;
        int error_code = 0;
        loia::String error_text;
        using StatusData = loia::FlatMap<loia::String, loia::String>;
        StatusData data;
    };

    bool is_started = false;
};

enum SaveSoundTrackStage {
    UNKNOWN = 0,
    PROCESSING_ONLINE_SOUNDS,
    WRITING_SOUND_TRACK,
};

struct TransportEvent {
    enum struct Type : unsigned char {
        UNKNOWN = 0,
        PLAY,
        PAUSE,
        STOP,
        SEEK,
    };

    struct SeekData {
        secs_t position = 0.;
    };

    static inline TransportEvent play() { return {Type::PLAY, {}}; }

    static inline TransportEvent pause() { return {Type::PAUSE, {}}; }

    static inline TransportEvent stop() { return {Type::STOP, {}}; }

    static inline TransportEvent seek(secs_t pos) { return {Type::SEEK, SeekData{pos}}; }

    Type type = Type::UNKNOWN;
    loia::Variant<loia::Monostate, SeekData> data;
};

using TransportEvents = loia::Vec<TransportEvent>;
} // namespace engrave::base::audio

export inline engrave::base::logger::Stream &operator<<(engrave::base::logger::Stream &s, const engrave::base::audio::OutputSpec &spec) {
    s << "sampleRate: " << spec.sample_rate << ", channels: " << spec.audio_channel_count
      << ", samplesPerChannel: " << spec.samples_per_channel;
    return s;
}

export namespace engrave::base::audio::synth {
using SoundFontUri = loia::String;
using SoundFontPath = loia::String;

bool is_sound_font(loia::StrView file_path);
SoundFontUri soundfont_uri_from_local_file(loia::StrView path);
loia::String soundfont_uri_to_local_file(loia::StrView uri);

struct SoundFontPreset {
    midi::Program program;
    loia::String name;
};

struct SoundFontMeta {
    loia::String name;
    SoundFontPath path;
    // Identical content can have several file names and resource ids.
    loia::Arc<const loia::Vec<SoundFontPreset>> presets;
};

using SoundFontsMap = loia::FlatMap<SoundFontUri, loia::Arc<const SoundFontMeta>>;

inline const loia::String soundfont_name_attribute("soundFontName");
inline const loia::String preset_name_attribute("presetName");
inline const loia::String preset_bank_attribute("presetBank");
inline const loia::String preset_program_attribute("presetProgram");
} // namespace engrave::base::audio::synth

export namespace engrave::base::audio {
AudioResourceMeta make_reverb_meta();
loia::String audio_resource_type_to_string(const engrave::base::audioplugins::PluginType &meta_type);
loia::String audio_source_name(const AudioInputParams &params);
loia::String audio_source_pack_name(const AudioInputParams &params);
loia::String audio_source_category_name(const AudioInputParams &params);
AudioFxCategories audio_fx_categories_from_string(loia::StrView str);

inline bool is_online_audio_resource(const AudioResourceMeta &meta) { return bool_attribute(meta, "isOnline"); }
} // namespace engrave::base::audio

export namespace engrave::base::audio {
struct TimePosition {
    inline samples_t samples() const { return samples_; }

    inline sample_rate_t sample_rate() const { return sample_rate_; }

    inline secs_t time() const { return time_; }

    TimePosition() = default;
    TimePosition(const TimePosition &other) = default;
    TimePosition &operator=(const TimePosition &other) = default;

    inline bool operator==(const TimePosition &other) const { return samples_ == other.samples_ && sample_rate_ == other.sample_rate_; }

    inline bool is_valid() const { return sample_rate_ > 0; }

    inline void forward(samples_t delta) {
        IF_ASSERT_FAILED(sample_rate_ > 0) { return; }
        samples_ += delta;
        time_ += static_cast<double>(delta) / sample_rate_;
    }

    inline void forward(const TimePosition &delta) {
        IF_ASSERT_FAILED(delta.sample_rate() == sample_rate_) { return; }
        forward(delta.samples());
    }

    inline TimePosition forwarded(samples_t delta) const {
        IF_ASSERT_FAILED(sample_rate_ > 0) { return TimePosition(); }
        return TimePosition(samples_ + delta, sample_rate_);
    }

    inline TimePosition forwarded(const TimePosition &delta) const {
        IF_ASSERT_FAILED(delta.sample_rate() == sample_rate_) { return TimePosition(); }
        return forwarded(delta.samples());
    }

    static inline TimePosition zero(sample_rate_t sample_rate) {
        IF_ASSERT_FAILED(sample_rate > 0) { return TimePosition(); }
        return TimePosition(0, sample_rate);
    }

    static inline TimePosition from_samples(samples_t samples, sample_rate_t sample_rate) {
        IF_ASSERT_FAILED(sample_rate > 0) { return TimePosition(); }

        return TimePosition(samples, sample_rate);
    }

    static inline TimePosition from_time(secs_t time, sample_rate_t sample_rate) {
        IF_ASSERT_FAILED(sample_rate > 0) { return TimePosition(); }

        IF_ASSERT_FAILED(time >= 0.0) { return TimePosition(); }

        return TimePosition(static_cast<samples_t>(loia::llround(time.raw() * sample_rate)), sample_rate);
    }

private:
    inline TimePosition(samples_t samples, sample_rate_t sample_rate)
        : samples_(samples), sample_rate_(sample_rate), time_(sample_rate > 0 ? static_cast<double>(samples) / sample_rate : 0.0) {}

    samples_t samples_ = 0;
    sample_rate_t sample_rate_ = 0;
    secs_t time_ = 0.0; // cache
};
} // namespace engrave::base::audio

export namespace engrave::base::audio::engine {
struct OfflineRenderSettings {
    AudioInputParams default_input;
    bool low_pass_filter = true;
};
} // namespace engrave::base::audio::engine

export namespace engrave::base::audio::engine {
struct AudioEngineConfiguration {
    AudioEngineConfiguration() = default;

    inline OfflineRenderSettings render_settings() const { return {default_audio_input_params(), use_sound_font_low_pass_filter()}; }

    void set_config(const AudioEngineConfig &conf);

    bool auto_process_online_sounds_in_background() const;

    bool is_lazy_processing_of_online_sounds_enabled() const;
    void set_is_lazy_processing_of_online_sounds_enabled(bool enabled);

    bool use_sound_font_low_pass_filter() const;

    AudioInputParams default_audio_input_params() const;

private:

    AudioEngineConfig conf_;
};
} // namespace engrave::base::audio::engine

export namespace engrave::base::audio::engine {
using MidiEventSink = loia::Optional<loia::FnRef<void(const midi::Event &)>>;
} // namespace engrave::base::audio::engine

export namespace engrave::base::audio::encode {
struct EncoderTrait {
    struct VTable {
        bool (*begin)(void *, samples_t);
        loia::usize (*encode)(void *, samples_t, const float *);
        loia::Expected<void, loia::String> (*end)(void *);

        template <class T>
            requires requires(T &m, samples_t total_samples, samples_t samples_per_channel, const float *input) {
                { m.begin(total_samples) } -> loia::ConvertibleTo<bool>;
                { m.encode(samples_per_channel, input) } -> loia::ConvertibleTo<loia::usize>;
                { m.end() } -> loia::ConvertibleTo<loia::Expected<void, loia::String>>;
            }
        static consteval VTable make() noexcept {
            return {
                [](void *p, samples_t total_samples) -> bool { return static_cast<T *>(p)->begin(total_samples); },
                [](void *p, samples_t samples_per_channel, const float *input) -> loia::usize {
                    return static_cast<T *>(p)->encode(samples_per_channel, input);
                },
                [](void *p) -> loia::Expected<void, loia::String> { return static_cast<T *>(p)->end(); },
            };
        }
    };

    struct Interface {
        bool begin(this loia::DynMutable auto &&self, samples_t total_samples) { return self.vtable()->begin(self.data(), total_samples); }

        loia::usize encode(this loia::DynMutable auto &&self, samples_t samples_per_channel, const float *input) {
            return self.vtable()->encode(self.data(), samples_per_channel, input);
        }

        loia::Expected<void, loia::String> end(this loia::DynMutable auto &&self) { return self.vtable()->end(self.data()); }
    };
};

// Sole ownership of an optional encoder (16-byte niche Optional<Box<Dyn<>>>).
// Accepts loia::Box<T>, loia::Optional<loia::Box<T>>, and loia::nullopt; rejects raw and shared pointers.
using AudioEncoder = loia::Optional<loia::Box<loia::Dyn<EncoderTrait>>>;
} // namespace engrave::base::audio::encode
