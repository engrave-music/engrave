// SPDX-License-Identifier: GPL-3.0-only
module;

#include <loia/macros/assert.h>

#include "muse/macros/global.h"

export module muse.audio:common;

import :midi;
import loia;
import muse.global;
import muse.mpe;

// === automatablevalue ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

export namespace muse::audio {
using AutomationEnvelope = mpe::AutomationCurve<muse::secs_t>;

//! NOTE: a parameter that is either a fixed value, or driven by an AutomationEnvelope over time
template <typename T>
struct AutomatableValue {
    AutomatableValue() = default;

    AutomatableValue(const T &value) : value_(value) {}

    AutomatableValue(const AutomationEnvelope &envelope) : value_(envelope) {}

    bool has_automation() const noexcept { return loia::holds_alternative<AutomationEnvelope>(value_); }

    T evaluate_at(muse::secs_t pos, T min, T max) const noexcept {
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
} // namespace muse::audio

// === audiotypes ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

// Forward-declared audioplugins aliases; audio must not depend on that module.
export namespace muse::audioplugins {
using PluginResourceId = loia::String;
using PluginResourceIdList = loia::Vec<PluginResourceId>;
using PluginType = loia::String;
} // namespace muse::audioplugins

export namespace muse::audio {
using secs_t = muse::secs_t;
using msecs_t = muse::msecs_t;
using usecs_t = muse::usecs_t;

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

    inline loia::String dump() const {
        return loia::format("sampleRate: {}, samplesPerChannel: {}, audioChannelCount: {}", sample_rate, samples_per_channel,
                            audio_channel_count);
    }
};

enum class SoundTrackType { UNDEFINED = -1, MP3, OGG, FLAC, WAV };

enum class AudioSampleFormat { UNDEFINED = 0, INT16, INT24, FLOAT32 };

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

inline AudioResourceId to_audio_resource_id(const muse::audioplugins::PluginResourceId &id) { return id; }

inline AudioResourceIdList to_audio_resource_id_list(const muse::audioplugins::PluginResourceIdList &ids) {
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
enum class AudioResourceType {
    UNDEFINED = -1,
    FLUID_SOUNDFONT,
    VST_PLUGIN,
    NATIVE_EFFECT,
    MUSE_SAMPLER_SOUND_PACK,
};

inline const loia::HashMap<AudioResourceType, loia::String> resource_type_names = [] {
    using Map = loia::HashMap<AudioResourceType, loia::String>;
    const Map::value_type entries[] = {
        {AudioResourceType::FLUID_SOUNDFONT, loia::String(::muse::audio::fluid_soundfont_type_name)},
        {AudioResourceType::VST_PLUGIN, "VstPlugin"},
        {AudioResourceType::NATIVE_EFFECT, loia::String(::muse::audio::native_effect_type_name)},
        {AudioResourceType::MUSE_SAMPLER_SOUND_PACK, "MuseSamplerSoundPack"},
    };
    return Map::from_span(entries);
}();

inline const loia::String &resource_type_name(AudioResourceType type) {
    auto it = ::muse::audio::resource_type_names.find(type);
    if (it != ::muse::audio::resource_type_names.end()) {
        return it->second;
    }
    static const loia::String empty;
    return empty;
}

inline AudioResourceType resource_type_from_string(loia::StrView name) {
    for (const auto &kv : ::muse::audio::resource_type_names) {
        if (kv.second == name) {
            return kv.first;
        }
    }
    return AudioResourceType::UNDEFINED;
}

inline bool is_resource_type(const AudioResourceMeta &meta, AudioResourceType type) { return resource_type_from_string(meta.type) == type; }

inline const loia::String playback_setup_data_attribute("playbackSetupData");
inline const loia::String has_native_editor_support_attribute("hasNativeEditorSupport");

inline bool has_native_editor_support(const AudioResourceMeta &meta) {
    return bool_attribute(meta, ::muse::audio::has_native_editor_support_attribute);
}

inline const loia::HashMap<AudioResourceType, loia::String> resource_type_map = [] {
    using Map = loia::HashMap<AudioResourceType, loia::String>;
    const Map::value_type entries[] = {
        {AudioResourceType::UNDEFINED, "undefined"},
        {AudioResourceType::MUSE_SAMPLER_SOUND_PACK, "muse_sampler_sound_pack"},
        {AudioResourceType::FLUID_SOUNDFONT, "fluid_soundfont"},
        {AudioResourceType::VST_PLUGIN, "vst_plugin"},
        {AudioResourceType::NATIVE_EFFECT, "muse_plugin"},
    };
    return Map::from_span(entries);
}();

inline const AudioResourceId muse_reverb_id("Muse Reverb");

enum class AudioFxType {
    UNDEFINED = -1,
    VST_FX,
    MUSE_FX,
};

enum class AudioFxCategory {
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

inline const loia::HashMap<AudioFxCategory, loia::String> audio_fx_category_to_string_map = [] {
    using Map = loia::HashMap<AudioFxCategory, loia::String>;
    const Map::value_type entries[] = {
        {AudioFxCategory::FX_EQUALIZER, "EQ"},
        {AudioFxCategory::FX_ANALYZER, "Analyzer"},
        {AudioFxCategory::FX_DELAY, "Delay"},
        {AudioFxCategory::FX_DISTORTION, "Distortion"},
        {AudioFxCategory::FX_DYNAMICS, "Dynamics"},
        {AudioFxCategory::FX_FILTER, "Filter"},
        {AudioFxCategory::FX_GENERATOR, "Generator"},
        {AudioFxCategory::FX_MASTERING, "Mastering"},
        {AudioFxCategory::FX_MODULATION, "Modulation"},
        {AudioFxCategory::FX_PITCH_SHIFT, "Pitch Shift"},
        {AudioFxCategory::FX_RESTORATION, "Restoration"},
        {AudioFxCategory::FX_REVERB, "Reverb"},
        {AudioFxCategory::FX_SURROUND, "Surround"},
        {AudioFxCategory::FX_TOOLS, "Tools"},
        {AudioFxCategory::FX_OTHER, "Fx"},
    };
    return Map::from_span(entries);
}();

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

enum class AudioSourceType { UNDEFINED = -1, FLUID, VSTI, MUSE_SAMPLER };

inline AudioSourceType source_type_from_resource_type(const muse::audioplugins::PluginType &meta_type) {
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

enum class PlaybackStatus { STOPPED = 0, PAUSED, RUNNING };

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

enum class ProcessMode { UNDEFINED = 0, IDLE, PLAYING, PLAYING_OFFLINE };

inline loia::String to_string(ProcessMode mode) {
    switch (mode) {
        case ProcessMode::UNDEFINED: return "Undefined";
        case ProcessMode::IDLE: return "Idle";
        case ProcessMode::PLAYING: return "Playing";
        case ProcessMode::PLAYING_OFFLINE: return "PlayingOffline";
    }
    return "Unknown";
}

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
    enum class Type : unsigned char {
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
} // namespace muse::audio

export inline muse::logger::Stream &operator<<(muse::logger::Stream &s, const muse::audio::OutputSpec &spec) {
    s << "sampleRate: " << spec.sample_rate << ", channels: " << spec.audio_channel_count
      << ", samplesPerChannel: " << spec.samples_per_channel;
    return s;
}

// === soundfonttypes ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

export namespace muse::audio::synth {
using SoundFontUri = loia::String;
using SoundFontPath = loia::String;

inline bool is_sound_font(loia::StrView file_path) {
    loia::StrView ext = loia::path::extension(file_path);
    if (!ext.empty() && ext[0] == '.') {
        ext = ext.substr(1);
    }
    if (ext.size() != 3) {
        return false;
    }
    auto ascii_lower = [](char c) -> char { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; };
    return ascii_lower(ext[0]) == 's' && ascii_lower(ext[1]) == 'f' && (ext[2] == '2' || ext[2] == '3');
}

inline SoundFontUri soundfont_uri_from_local_file(loia::StrView path) {
    loia::String absolute_path;
    if (!path.empty()) {
        if (auto abs = loia::fs::absolute(path)) {
            absolute_path = loia::path::lexically_normal(*abs);
        }
    }

    static constexpr char k_hex[] = "0123456789ABCDEF";
    loia::String encoded;
    encoded.reserve(7 + absolute_path.size());
    encoded.append("file://");
    for (const char raw_c : absolute_path) {
#ifdef _WIN32
        const char c = (raw_c == '\\') ? '/' : raw_c;
#else
        const char c = raw_c;
#endif
        const bool safe = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' ||
                          c == '~' || c == '/';
        if (!safe) {
            const unsigned char uc = static_cast<unsigned char>(c);
            encoded.push_back('%');
            encoded.push_back(k_hex[uc >> 4]);
            encoded.push_back(k_hex[uc & 0xF]);
        } else {
            encoded.push_back(c);
        }
    }
    return encoded;
}

inline loia::String soundfont_uri_to_local_file(loia::StrView uri) {
    static constexpr loia::StrView k_file_scheme = "file://";
    if (uri.starts_with(k_file_scheme)) {
        uri = uri.substr(k_file_scheme.size());
    }
    auto hex_nibble = [](char ch) -> int {
        if (ch >= '0' && ch <= '9') return ch - '0';
        if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
        if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
        return -1;
    };
    loia::String decoded;
    decoded.reserve(uri.size());
    for (loia::usize i = 0; i < uri.size(); ++i) {
        if (uri[i] == '%' && i + 2 < uri.size()) {
            const int hi = hex_nibble(uri[i + 1]);
            const int lo = hex_nibble(uri[i + 2]);
            if (hi >= 0 && lo >= 0) {
                decoded.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
                continue;
            }
        }
        decoded.push_back(uri[i]);
    }
    return decoded;
}

struct SoundFontPreset {
    midi::Program program;
    loia::String name;
};

struct SoundFontMeta {
    loia::String name;
    SoundFontPath path;
    loia::Vec<SoundFontPreset> presets;
};

using SoundFontsMap = loia::FlatMap<SoundFontUri, SoundFontMeta>;

inline const loia::String soundfont_name_attribute("soundFontName");
inline const loia::String preset_name_attribute("presetName");
inline const loia::String preset_bank_attribute("presetBank");
inline const loia::String preset_program_attribute("presetProgram");
} // namespace muse::audio::synth

// === audioutils ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

export namespace muse::audio {
inline AudioResourceMeta make_reverb_meta() {
    AudioResourceMeta meta;
    meta.id = ::muse::audio::muse_reverb_id;
    meta.type = ::muse::audio::native_effect_type_name;
    meta.vendor = "Muse";
    meta.attributes.emplace(::muse::audio::has_native_editor_support_attribute, "true");

    return meta;
}

inline loia::String audio_resource_type_to_string(const muse::audioplugins::PluginType &meta_type) {
    AudioResourceType type = resource_type_from_string(meta_type);
    auto search = ::muse::audio::resource_type_map.find(type);

    if (search != ::muse::audio::resource_type_map.end()) {
        return search->second;
    }

    return ::muse::audio::resource_type_map.at(AudioResourceType::UNDEFINED);
}

inline loia::String audio_source_name(const AudioInputParams &params) {
    if (params.type() == AudioSourceType::MUSE_SAMPLER) {
        return params.resource_meta.attribute_val("museName");
    }

    if (is_resource_type(params.resource_meta, AudioResourceType::FLUID_SOUNDFONT)) {
        const loia::String preset_name = params.resource_meta.attribute_val(synth::preset_name_attribute);
        if (!preset_name.empty()) {
            return preset_name;
        }

        const loia::String sound_font_name = params.resource_meta.attribute_val(synth::soundfont_name_attribute);
        if (!sound_font_name.empty()) {
            return sound_font_name;
        }
    }

    return params.resource_meta.id;
}

inline loia::String audio_source_pack_name(const AudioInputParams &params) {
    if (params.type() == AudioSourceType::MUSE_SAMPLER) {
        return params.resource_meta.attribute_val("musePack");
    }

    return {};
}

inline loia::String audio_source_category_name(const AudioInputParams &params) {
    if (params.type() == AudioSourceType::MUSE_SAMPLER) {
        return params.resource_meta.attribute_val("museCategory");
    }

    if (is_resource_type(params.resource_meta, AudioResourceType::FLUID_SOUNDFONT)) {
        return params.resource_meta.attribute_val(synth::soundfont_name_attribute);
    }

    return params.resource_meta.id;
}

inline AudioFxCategories audio_fx_categories_from_string(loia::StrView str) {
    if (str.empty()) {
        return {};
    }

    loia::Vec<loia::StrView> list = text_ops::split(str, '|');

    AudioFxCategories result;
    for (const loia::StrView name : list) {
        result.insert(muse::key(::muse::audio::audio_fx_category_to_string_map, name, AudioFxCategory::FX_OTHER));
    }

    return result;
}

inline bool is_online_audio_resource(const AudioResourceMeta &meta) { return bool_attribute(meta, "isOnline"); }
} // namespace muse::audio

// === timeposition ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

export namespace muse::audio {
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
} // namespace muse::audio

// === offlinerendersettings ===
// SPDX-License-Identifier: GPL-3.0-only

export namespace muse::audio::engine {
struct OfflineRenderSettings {
    AudioInputParams default_input;
    bool low_pass_filter = true;
};
} // namespace muse::audio::engine

// === audioengineconfiguration ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

export namespace muse::audio::engine {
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
} // namespace muse::audio::engine

// === offlinecancellation ===
// SPDX-License-Identifier: GPL-3.0-only

export namespace muse::audio {
// Owner-thread only. The driver catches callback exceptions before entering C
// codecs; inner polls return failure, never unwind through a C callback.
struct OfflineCancellation {
private:
    inline static thread_local loia::Optional<loia::FnRef<bool() const>> s_poll = loia::nullopt;
    loia::Optional<loia::FnRef<bool() const>> previous_;
public:
    enum class Phase { OTHER, PLAYBACK_MODEL, SEQUENCER, SYNTHESIS, ENCODING, EVENT_RELEASE };
    inline static thread_local Phase phase = Phase::OTHER;

    struct EventReleaseScope {
    private:
        Phase previous = loia::exchange(phase, Phase::EVENT_RELEASE);
    public:
        inline ~EventReleaseScope() { phase = previous; }
    };

    struct SequencerScope {
    private:
        Phase previous = loia::exchange(phase, Phase::SEQUENCER);
    public:
        inline ~SequencerScope() { phase = previous; }
    };

    struct EncodingScope {
    private:
        Phase previous = loia::exchange(phase, Phase::ENCODING);
    public:
        inline ~EncodingScope() { phase = previous; }
    };

    struct ModelScope {
    private:
        Phase previous = loia::exchange(phase, Phase::PLAYBACK_MODEL);
    public:
        inline ~ModelScope() { phase = previous; }
    };

    struct SynthesisScope {
    private:
        Phase previous = loia::exchange(phase, Phase::SYNTHESIS);
    public:
        inline ~SynthesisScope() { phase = previous; }
    };

    inline explicit OfflineCancellation(loia::FnRef<bool() const> poll) : previous_(loia::exchange(s_poll, poll)) {}

    template <class F>
        requires(!loia::is_lvalue_reference_v<F> && !loia::SameAs<loia::remove_cvref_t<F>, loia::FnRef<bool() const>>)
    explicit OfflineCancellation(F &&) = delete;

    inline ~OfflineCancellation() { s_poll = previous_; }

    OfflineCancellation(const OfflineCancellation &) = delete;
    OfflineCancellation &operator=(const OfflineCancellation &) = delete;

    static inline bool requested() { return s_poll && (*s_poll)(); }
};
} // namespace muse::audio

// === playbackmetrics ===
// SPDX-License-Identifier: GPL-3.0-only
#ifdef ENGRAVE_PLAYBACK_HARNESS

export namespace muse::audio::test {
struct AllocationMetrics {
    enum Operation { OP_NEW, OP_DELETE, OP_MALLOC, OP_REALLOC, OP_FREE, OP_CALLOC, OP_ALIGNED_NEW, OP_COUNT };

    static constexpr unsigned phase_count = 12;
    inline static constexpr const char *names[phase_count] = {"other",  "synth", "render", "encode", "setup",  "teardown",
                                                              "create", "fonts", "flush",  "model",  "tracks", "aux"};
    inline static loia::Atomic<unsigned> phase{0};
    inline static loia::Atomic<bool> enabled{false};
    inline static loia::Atomic<loia::u64> counts[phase_count][OP_COUNT]{};

    static void count(Operation op) noexcept {
        if (enabled.load(loia::MemoryOrder::Relaxed)) {
            const unsigned index = phase.load(loia::MemoryOrder::Relaxed);
            if (index >= phase_count) loia::panic("AllocationMetrics phase out of range");
            counts[index][op].fetch_add(1, loia::MemoryOrder::Relaxed);
        }
    }
};
} // namespace muse::audio::test
#endif

// === offlinetiming ===
// SPDX-License-Identifier: GPL-3.0-only

export namespace muse::audio {
// Owner-thread totals. synth is the wall time of per-track synthesis, serial or
// fanned out; synth_total and synth_max_track sum each track's own time across
// blocks, whichever thread ran it. mix covers summing, the reverb and the master
// stages. A pipelined render overlaps stages: a prefetched block's synth runs
// from its start to its finish, and encode is the encoder thread's own time
// (added after it joins), so the stages can sum to more than the wall time;
// encode_wait is the time the owner spent blocked on the encoder.
struct OfflineTiming {
    double synth = 0, render = 0, encode = 0, setup = 0, teardown = 0, create = 0, fonts = 0, flush = 0, model = 0, tracks = 0, aux = 0;
    double mix = 0, encode_wait = 0;
    double synth_total = 0, synth_max_track = 0;
    loia::usize synth_threads = 0, synth_tracks = 0;

    static inline bool enabled() {
        static const bool value = loia::env::has("ENGRAVE_AUDIO_TIMING");
        return value;
    }

    static inline OfflineTiming &current() {
        static thread_local OfflineTiming value;
        return value;
    }
};

struct OfflineTimer {
private:
    double &total_;
    loia::TimePoint start_{};
#ifdef ENGRAVE_PLAYBACK_HARNESS
    unsigned previous_phase_ = 0;
#endif
public:
    inline explicit OfflineTimer(double &total) : total_(total) {
#ifdef ENGRAVE_PLAYBACK_HARNESS
        auto &t = OfflineTiming::current();
        const double *fields[] = {nullptr,   &t.synth, &t.render, &t.encode, &t.setup,  &t.teardown,
                                  &t.create, &t.fonts, &t.flush,  &t.model,  &t.tracks, &t.aux};
        unsigned phase = 0;
        for (unsigned i = 1; i < test::AllocationMetrics::phase_count; ++i)
            if (&total == fields[i]) phase = i;
        previous_phase_ = test::AllocationMetrics::phase.exchange(phase);
#endif
        if (OfflineTiming::enabled()) start_ = loia::SteadyClock::now();
    }

    inline ~OfflineTimer() {
#ifdef ENGRAVE_PLAYBACK_HARNESS
        test::AllocationMetrics::phase.store(previous_phase_);
#endif
        if (OfflineTiming::enabled()) total_ += (loia::SteadyClock::now() - start_).as_s_f64();
    }
};

struct OfflineTimingReport {
    inline OfflineTimingReport() { OfflineTiming::current() = {}; }

    inline ~OfflineTimingReport() {
        if (!OfflineTiming::enabled()) return;
        const auto &t = OfflineTiming::current();
        loia::eprintln("offline_audio_seconds synth={:.9f} mix={:.9f} encode={:.9f} encode_wait={:.9f}", t.synth, t.mix, t.encode,
                       t.encode_wait);
        loia::eprintln("offline_audio_seconds setup={:.9f} teardown={:.9f} create={:.9f} fonts={:.9f} flush={:.9f}", t.setup, t.teardown,
                       t.create, t.fonts, t.flush);
        loia::eprintln("offline_audio_seconds model={:.9f} tracks={:.9f} aux={:.9f}", t.model, t.tracks, t.aux);
        loia::eprintln("offline_audio_seconds synth_wall={:.9f} synth_total={:.9f} synth_max_track={:.9f}", t.synth, t.synth_total,
                       t.synth_max_track);
        loia::eprintln("offline_audio_synth threads={} tracks={}", t.synth_threads, t.synth_tracks);
    }
};
} // namespace muse::audio

// === playbackcapture ===
// SPDX-License-Identifier: GPL-3.0-only

// This header and every call site are absent from ordinary production builds.
#ifdef ENGRAVE_PLAYBACK_HARNESS

export namespace muse::audio::test {
struct PlaybackCapture {
    // Dump A of each export track, from the flat store (with its per-note dumps), in export order
    inline static loia::UniqueFn<void(loia::u64, const loia::String &, const mpe::TrackEvents &) const> track;
    inline static loia::UniqueFn<void(loia::StrView) const> synth;
    inline static loia::HashMap<const void *, unsigned> ids;

    static unsigned id(const void *source) {
        auto [it, inserted] = ids.emplace(source, static_cast<unsigned>(ids.size()));
        return it->second;
    }

    // Record the arguments passed to the actual call, never a parallel description.
    template <typename Function, typename Synth, typename... Args>
    static auto setup_call(const void *source, const char *name, Function function, Synth *fluid, Args... args) {
        if (synth) {
            loia::StrBuf out;
            loia::format_to(out, "setup {} {}", id(source), name);
            const auto argument = [&](auto value) {
                out.push_back(' ');
                using T = decltype(value);
                if constexpr (loia::is_same_v<T, loia::nullptr_t>) {
                    out.append("null");
                } else if constexpr (loia::is_convertible_v<T, const char *>) {
                    const char *str = value;
                    out.push_back('"');
                    if (str) {
                        for (; *str != '\0'; ++str) {
                            if (*str == '\\' || *str == '"') {
                                out.push_back('\\');
                            }
                            out.push_back(*str);
                        }
                    }
                    out.push_back('"');
                } else {
                    loia::format_to(out, "{}", +value);
                }
            };
            (argument(args), ...);
            out.push_back('\n');
            synth(out.view());
        }
        return function(fluid, args...);
    }
};
} // namespace muse::audio::test
#endif

// === midieventsink ===
// SPDX-License-Identifier: GPL-3.0-only

export namespace muse::audio::engine {
using MidiEventSink = loia::Optional<loia::FnRef<void(const midi::Event &)>>;
} // namespace muse::audio::engine

// === miditimeline ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

export namespace muse::audio::engine {
// The checked uint32 buffer helpers are shared with the flat MPE store
using mpe::Buf;
using mpe::StoreLimit;
using mpe::try_checked_grow;
using mpe::try_emplace_checked;
using mpe::try_reserve_checked;

struct TimedMidiEvent {
    mpe::timestamp_t timestamp = 0;
    midi::Event event;
};

static_assert(loia::is_trivially_copyable_v<TimedMidiEvent>);
static_assert(sizeof(TimedMidiEvent) == 24);

struct CcKey {
    midi::Event::Opcode opcode = midi::Event::Opcode::CONTROL_CHANGE;
    midi::channel_t channel = 0;
    loia::u8 controller = 0;
    loia::u32 value = 0;

    bool operator==(const CcKey &other) const noexcept = default;
};

struct CcKeyHash {
    using is_avalanching = void;

    inline loia::u64 operator()(const CcKey &key) const noexcept {
        const loia::u64 packed = (static_cast<loia::u64>(key.opcode) << 48) | (static_cast<loia::u64>(key.channel) << 40) |
                                 (static_cast<loia::u64>(key.controller) << 32) | static_cast<loia::u64>(key.value);
        return loia::Hash<loia::u64>{}(packed);
    }
};

inline bool is_dedup_eligible_cc(const midi::Event &event) {
    return event.is_channel_voice() && event.opcode() == midi::Event::Opcode::CONTROL_CHANGE &&
           event.index() != static_cast<loia::u8>(midi::expression_controller);
}

enum class TimelineStream : loia::u8 {
    MAIN = 0,
    OFF = 1,
};

struct ChunkSlice {
    mpe::timestamp_t at = 0;
    loia::u32 first = 0;
    loia::u32 count = 0;
    TimelineStream stream = TimelineStream::MAIN;
};

static_assert(loia::is_trivially_copyable_v<ChunkSlice>);

struct MidiTimeline {
    Buf<TimedMidiEvent> events;
    loia::u32 cursor = 0;

    inline void clear() {
        events.clear();
        cursor = 0;
    }

    inline bool empty() const { return events.empty(); }

    inline void seek(const mpe::timestamp_t position) {
        const auto it =
            loia::lower_bound(events.cbegin(), events.cend(), position,
                              [](const TimedMidiEvent &entry, const mpe::timestamp_t target) noexcept { return entry.timestamp < target; });
        cursor = static_cast<loia::u32>(it - events.cbegin());
    }
};

} // namespace muse::audio::engine

// === samplerateconvertor ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

export namespace muse::audio::engine {
struct SampleRateConvertor {
    enum Method { SINC, FIR };

    explicit SampleRateConvertor(const loia::Vec<float> &data, unsigned int channels_count, unsigned int sample_rate_in,
                                 unsigned int sample_rate_out);

    //! offline convert full data set
    loia::Vec<float> convert();

    //! online convert
    unsigned int convert(float *buffer, unsigned int from, unsigned int count);

    void set_channel_count(unsigned int count);
    void set_sample_rate_in(unsigned int sample_rate);
    void set_sample_rate_out(unsigned int sample_rate);

private:

    //! return value of sinc function (LPF) with consideration of used sampleRates
    double sinc(double value) const;

    //! output sample value
    float y(unsigned int sample, unsigned int channel) const;
    float y_sinc(unsigned int sample, unsigned int channel) const;
    float y_fir(unsigned int sample, unsigned int channel) const;

    //! return true if there are samples in input buffer for conversion
    bool available_samples(unsigned int sample) const;

    //! calculate window function values
    void init_window();

    const static unsigned int use_samples = 16; //!< this value defines the quality and complexity of SRC.
    const loia::Vec<float> &data_;

    //! values of window function for USE_SAMPLES
    const static unsigned int fir_length = 33;
    unsigned int m_ = 1, l_ = 1;
    loia::Vec<float> fir_;
    mutable loia::Vec<float> y_;

    unsigned int channels_count_ = 0;
    unsigned int sample_rate_in_ = 0;
    unsigned int sample_rate_out_ = 0;
    Method method_ = FIR;
};
} // namespace muse::audio::engine

// === workerpool ===
// SPDX-License-Identifier: GPL-3.0-only

export namespace muse::audio::engine {
struct WorkerPoolResult {
    enum class Status : loia::u8 {
        Completed,
        Cancelled,
        Error,
    };

    Status status = Status::Completed;
    loia::String error;

    inline bool completed() const noexcept { return status == Status::Completed; }

    inline bool cancelled() const noexcept { return status == Status::Cancelled; }

    inline bool failed() const noexcept { return status == Status::Error; }
};

namespace detail {
struct WorkerPoolState {
    loia::Vec<loia::Thread> threads;
    loia::Optional<loia::FnRef<loia::Expected<void, loia::String>(loia::usize) const>> task;
    loia::u64 generation = 0;
    loia::usize participants = 0;
    loia::usize count = 0;
    loia::usize next = 0;
    loia::usize running = 0;
    loia::Optional<loia::String> error;
    bool shutdown = false;
};
} // namespace detail

// Persistent threads for fork/join blocks issued by one coordinator thread at a
// time. Threads start on the first block that needs them and are joined by the
// destructor. A block is either run() synchronously, or start()ed and later
// finish()ed or abandon()ed by the same coordinator; at most one block is in
// flight.
struct WorkerPool {
    static constexpr loia::usize k_max_workers = 64;
    using TaskFn = loia::FnRef<loia::Expected<void, loia::String>(loia::usize) const>;

    WorkerPool();
    ~WorkerPool();
    WorkerPool(const WorkerPool &) = delete;
    WorkerPool &operator=(const WorkerPool &) = delete;

    // Runs task(i) for every i in [0, count) on at most `workers` pool threads
    // and returns once every started task has returned. The coordinator runs no
    // task: it waits in waits of at most 1 ms and calls poll() after each one
    // that the block outlasts. Once poll() returns true or a task returns an
    // error, stopping() turns true and unstarted tasks are skipped. Cancellation
    // takes precedence over concurrent worker errors.
    WorkerPoolResult run(loia::usize workers, loia::usize count, TaskFn task, loia::FnRef<bool() const> poll);

    // Starts the same block without waiting and returns true, or returns false
    // with nothing started when no pool thread is available. Panics if a block
    // is already in flight. The target of `task` must outlive the block.
    bool start(loia::usize workers, loia::usize count, TaskFn task);
    // Completes a started block exactly as run() does.
    WorkerPoolResult finish(loia::FnRef<bool() const> poll);
    // Stops a started block, waits for its running tasks and drops any error.
    void abandon() noexcept;

    inline bool in_flight() const noexcept { return in_flight_; }

    // Starts up to `requested` workers (clamped to k_max_workers) and returns
    // the total started count (0 if thread creation failed).
    loia::usize ensure_workers(loia::usize requested);

    // Readable from tasks: the only cross-thread cancellation signal.
    inline bool stopping() const noexcept { return stop_.load(loia::MemoryOrder::Relaxed); }

    loia::usize started_threads() const;
private:
    using State = detail::WorkerPoolState;

    void grow_locked(State &state, loia::usize target);
    void loop(loia::usize index);
    loia::Optional<loia::String> end_block_locked(State &state);

    mutable loia::Mutex<State> state_;
    muse::PollWait drained_;
    loia::CondVar work_cv_;
    loia::Atomic<bool> stop_{false};
    // Coordinator-only.
    bool in_flight_ = false;
};
} // namespace muse::audio::engine

// === vorbisdecoder ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

export namespace muse::audio::codec {
int decode_vorbis_memory(const unsigned char *mem, unsigned int len, short **output, unsigned int *channels, unsigned int *sample_rate);
} // namespace muse::audio::codec

// === audiomathutils ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

export namespace muse::audio::dsp {
inline float balance_gain(const balance_t balance, const int audio_channel_number) {
    return (audio_channel_number * 2 - 1) * balance + 1.f;
}

inline float samples_root_mean_square(const float squared_sum, const samples_t sample_count) {
    return loia::sqrt(squared_sum / sample_count);
}

inline float sample_attack_time_coefficient(const unsigned int sample_rate, const float attack_time_in_secs) {
    return loia::exp(-loia::log(9) / (sample_rate * attack_time_in_secs));
}

inline float sample_release_time_coefficient(const unsigned int sample_rate, const float release_time_in_secs) {
    return loia::exp(-loia::log(9) / (sample_rate * release_time_in_secs));
}

inline void multiply_samples(float *buffer, const audioch_t &audio_channels_count, const audioch_t &audio_channel_number,
                             const samples_t &samples_per_channel, const float &multiplier) {
    for (samples_t i = 0; i < samples_per_channel; ++i) {
        int idx = i * audio_channels_count + audio_channel_number;

        buffer[idx] *= multiplier;
    }
}

template <typename T>
constexpr T convert_float_samples(const float value, const int bits) {
    const loia::i64 max_val = (1LL << (bits - 1)) - 1LL;
    const float clamped_value = loia::clamp(value, -1.0f, 1.0f);
    const float scaled_value = clamped_value * max_val;
    return static_cast<T>(loia::round(scaled_value));
}
} // namespace muse::audio::dsp

// === envelopefilterconfig ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

export namespace muse::audio::dsp {
struct EnvelopeFilterConfig {
    inline explicit EnvelopeFilterConfig(
        const unsigned int sample_rate, const float ratio = ::muse::audio::dsp::EnvelopeFilterConfig::default_ratio,
        const volume_db_t logarithmic_threshold = ::muse::audio::dsp::EnvelopeFilterConfig::default_threshold_db,
        const volume_db_t knee_width = ::muse::audio::dsp::EnvelopeFilterConfig::default_knee_width,
        const float attack_time = ::muse::audio::dsp::EnvelopeFilterConfig::default_attack_time,
        const float release_time = ::muse::audio::dsp::EnvelopeFilterConfig::default_release_time,
        const volume_db_t minimum_operable_level = ::muse::audio::dsp::EnvelopeFilterConfig::default_minimum_operable_level,
        const volume_db_t make_up_gain = ::muse::audio::dsp::EnvelopeFilterConfig::default_make_up_gain) {
        sample_rate_ = sample_rate;
        ratio_ = ratio;
        knee_width_ = knee_width;
        logarithmic_threshold_ = logarithmic_threshold;
        attack_time_ = attack_time;
        release_time_ = release_time;

        attack_time_coefficient_ = sample_attack_time_coefficient(sample_rate, attack_time);
        release_time_coefficient_ = sample_release_time_coefficient(sample_rate, release_time);

        minimum_operable_level_ = minimum_operable_level;

        soft_threshold_lower_ = logarithmic_threshold_ - (knee_width_ / 2.f);
        soft_threshold_upper_ = logarithmic_threshold_ + (knee_width_ / 2.f);

        make_up_gain_ = make_up_gain;
    }

    static constexpr float default_knee_width = 6.f; // [0, 20.f]
    static constexpr float default_ratio = 4.f;      // [1, 50.f]
    static constexpr volume_db_t default_threshold_db = volume_dbfs_t::make(-10.f);
    static constexpr float default_attack_time = 0.005f; // [0, 4.f]
    static constexpr float default_release_time = 0.02f; // [0, 4.f]
    static constexpr volume_db_t default_minimum_operable_level = volume_dbfs_t::make(-60.f);
    static constexpr volume_db_t default_make_up_gain = volume_dbfs_t::make(-10.f); // [-10.f, 12.f]

    inline unsigned int sample_rate() const { return sample_rate_; }

    /// Compression ratio is the input/output ratio for signals that overshoot the operation threshold.
    inline float ratio() const { return ratio_; }

    inline volume_db_t knee_width() const { return knee_width_; }

    /// Operation threshold is the level above which gain is applied to the input signal.
    inline volume_db_t logarithmic_threshold() const { return logarithmic_threshold_; }

    inline float attack_time_coefficient() const { return attack_time_coefficient_; }

    inline float release_time_coefficient() const { return release_time_coefficient_; }

    inline volume_db_t minimum_operable_level() const { return minimum_operable_level_; }

    inline volume_db_t soft_threshold_upper() const { return soft_threshold_upper_; }

    inline volume_db_t soft_threshold_lower() const { return soft_threshold_lower_; }

    /// Make-up gain compensates for gain lost during limiting. It is applied at the output of the dynamic range limiter.
    inline volume_db_t make_up_gain() const { return make_up_gain_; }

private:
    unsigned int sample_rate_ = 0;
    float ratio_ = 0.f;
    volume_db_t knee_width_ = 0.f;
    volume_db_t logarithmic_threshold_ = 0.f;
    float attack_time_ = 0.f;
    float release_time_ = 0.f;
    float attack_time_coefficient_ = 0.f;
    float release_time_coefficient_ = 0.f;
    float minimum_operable_level_ = 0.f;

    volume_db_t soft_threshold_upper_ = 0.f;
    volume_db_t soft_threshold_lower_ = 0.f;
    volume_db_t make_up_gain_ = 0.f;
};
} // namespace muse::audio::dsp

// === compressor ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

export namespace muse::audio::dsp {
struct Compressor {
    Compressor(const unsigned int sample_rate);

    bool is_active() const;
    void set_is_active(const bool active);

    void process(const float linear_rms, float *buffer, const audioch_t &audio_channels_count, const samples_t samples_per_channel);
private:
    float attack_time_coefficient() const;
    float release_time_coefficient() const;

    volume_db_t gain_smoothing(const float &new_gain_reduction) const;
    volume_db_t compute_gain(const volume_db_t &logarithm_sample) const;

    EnvelopeFilterConfig filter_config_;

    float soft_threshold_lower_ = 0.f;
    float soft_threshold_upper_ = 0.f;
    float previous_gain_reduction_ = 1.f;

    float feedback_gain_ = 0.f;
    float feedback_factor_ = 0.f;

    bool is_active_ = false;
};

using CompressorPtr = loia::Box<Compressor>;
} // namespace muse::audio::dsp

// === limiter ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

export namespace muse::audio::dsp {
struct Limiter {
    Limiter(const unsigned int sample_rate);

    bool is_active() const;
    void set_is_active(const bool active);

    void process(const float &linear_rms, float *buffer, const audioch_t &audio_channels_count, const samples_t samples_per_channel);

private:
    volume_db_t gain_smoothing(const float new_gain_reduction) const;
    volume_db_t compute_gain(const volume_db_t &logarithm_sample) const;

    EnvelopeFilterConfig filter_config_;

    float previous_gain_reduction_ = 0.f;

    bool is_active_ = false;
};

using LimiterPtr = loia::Box<Limiter>;
} // namespace muse::audio::dsp

// === smoothlinearvalue ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

export namespace muse::audio::dsp {
template <typename ValueT, int _initialSteps = 1024, typename StepT = double>
struct SmoothLinearValue {
    SmoothLinearValue(const ValueT &start_value = ValueT(0)) {
        static_assert(loia::is_floating_point_v<StepT>, "Internal step type needs to be floating point.");
        target_value_ = current_value_ = start_value;
        current_steps_ = (StepT) _initialSteps;
        target_steps_ = 0;
        delta_value_ = 0;
    }

    void set_steps(int steps) { current_steps_ = (StepT) loia::max(1, steps); }

    /** Advance one tick by just adding the delta. Can lead to error accumulation.
     * @return true if target was reached
     */
    bool tick() {
        if (target_steps_ <= 0) {
            current_value_ = target_value_; // get rid of error accumulation
            return true;
        }

        target_steps_--;
        current_value_ += delta_value_;
        return false;
    }

    /** Advance one tick and use multiplication to avoid error accumulation
     * @return true if target was reached
     */
    bool precise_tick() {
        if (target_steps_ <= 0) {
            return true;
        }

        target_steps_--;
        current_value_ = target_value_ - target_steps_ * delta_value_; // if n reaches 0, _value will be exactly targetvalue
        return false;
    }

    /** Advance one tick without checking whether target was reached
     * can lead to error accumulation for large n and small delta
     * warning! will overshoot target if called too many times
     */
    void tick_unchecked() {
        target_steps_--;
        current_value_ += delta_value_;
    }

    /** Advance one tick without checking whether target was reached
     * uses an extra multiplication to avoid error accumulation
     * warning! will overshoot target if called too many times
     */
    void precise_tick_unchecked() {
        target_steps_--;
        current_value_ = target_value_ - target_steps_ * delta_value_;
    }

    /** Advance multiple ticks
     *  @param n num ticks to advance
     */
    void advance_ticks(int n) {
        target_steps_ -= (double) n;
        if (target_steps_ < 0) {
            target_steps_ = 0;
        }
        current_value_ = target_value_ - target_steps_ * delta_value_;
    }

    /// Set the value instantly (for initialization)
    void init_with_value(const ValueT &val) {
        target_value_ = current_value_ = val;
        target_steps_ = 0;
    }

    /// Set value and target instantly
    void init_with_value_and_target(const ValueT &val, const ValueT &target) {
        init_with_value(val);
        set_target_value(target);
    }

    /** Sets the target value which is reached after "steps" calls to smoothTick */
    void set_target_value(const ValueT &val) {
        if (target_value_ != val) {
            target_value_ = val;
            delta_value_ = ValueT((1.0 / current_steps_) * (target_value_ - current_value_));
            target_steps_ = current_steps_;
        }
    }

    /** @returns the value the smoothed value will reach eventually */
    const ValueT &get_target_value() const { return target_value_; }

    /** @return the current (smoothed) value */
    inline const ValueT &get_value() const { return current_value_; }

    /** Go to target immediately.
     * @returns value
     */
    inline const ValueT &set_to_target() {
        current_value_ = target_value_;
        target_steps_ = 0.f;
        return current_value_;
    }

    /// check if the smoothed value isn't moving and has a specific (target)value
    bool is_static_at_value(const ValueT &static_value) const { return is_at_target_value() && (get_target_value() == static_value); }

    inline bool is_at_target_value() const { return target_steps_ <= (StepT) 0; }

    int get_remaining_steps() const { return (int) target_steps_; }

    int smoothing_steps() const { return (int) current_steps_; }

protected:
    ValueT current_value_;
    ValueT target_value_;
    ValueT delta_value_;
    StepT target_steps_;
    StepT current_steps_;
};
} // namespace muse::audio::dsp

// === audioencoder ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

export namespace muse::audio::encode {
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
} // namespace muse::audio::encode

// === wavencoder ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

export namespace muse::audio::encode {
struct WavEncoder {
    WavEncoder(const SoundTrackFormat &, io::IODevice &);
    WavEncoder(const WavEncoder &) = delete;
    WavEncoder &operator=(const WavEncoder &) = delete;

    bool begin(samples_t total_samples_number);
    loia::usize encode(samples_t samples_per_channel, const float *input);
    loia::Expected<void, loia::String> end();

private:
    SoundTrackFormat format_;
    bool write_placeholder_header();
    bool patch_header_sizes();

    muse::io::IODevice *dst_device_ = nullptr;
    bool header_written_ = false;
    loia::usize pcm_start_pos_ = 0;
    loia::Vec<loia::u8> pcm_;
};
} // namespace muse::audio::encode

// === flacencoder ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2022 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

export namespace muse::audio::encode {
struct FlacHandler;

struct FlacEncoder {
    FlacEncoder(const SoundTrackFormat &, io::IODevice &);
    FlacEncoder(const FlacEncoder &) = delete;
    FlacEncoder &operator=(const FlacEncoder &) = delete;

    ~FlacEncoder() noexcept;

    bool begin(samples_t total_samples_number);
    loia::usize encode(samples_t samples_per_channel, const float *input);
    loia::Expected<void, loia::String> end();

private:
    SoundTrackFormat format_;
    loia::Box<FlacHandler> flac_;
};
} // namespace muse::audio::encode

// === mp3encoder ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

struct LameHandler;

export namespace muse::audio::encode {
struct Mp3Encoder {
    Mp3Encoder(const SoundTrackFormat &, io::IODevice &);
    Mp3Encoder(const Mp3Encoder &) = delete;
    Mp3Encoder &operator=(const Mp3Encoder &) = delete;

    ~Mp3Encoder() noexcept;

    bool begin(samples_t total_samples_number);
    loia::usize encode(samples_t samples_per_channel, const float *input);
    loia::Expected<void, loia::String> end();

private:
    SoundTrackFormat format_;
    loia::Vec<loia::u8> output_buffer_;
    loia::Box<LameHandler> handler_;
    io::IODevice *dst_device_ = nullptr;
};
} // namespace muse::audio::encode

// === oggencoder ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

export extern "C" { struct OggOpusEnc; }

export namespace muse::audio::encode {
struct OggEncoder {
    OggEncoder(const SoundTrackFormat &, io::IODevice &);
    OggEncoder(const OggEncoder &) = delete;
    OggEncoder &operator=(const OggEncoder &) = delete;

    ~OggEncoder() noexcept;

    bool begin(samples_t total_samples_number);
    loia::usize encode(samples_t samples_per_channel, const float *input);
    loia::Expected<void, loia::String> end();

private:
    SoundTrackFormat format_;
    OggOpusEnc *opus_encoder_ = nullptr;
    io::IODevice *dst_device_ = nullptr;
};
} // namespace muse::audio::encode

// === soundfontrepository ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

export namespace muse::audio::synth {
struct SoundFontRepository {
    void load_sound_fonts(loia::Span<const SoundFontUri> uris);
    void add_sound_font(const SoundFontUri &uri);
    void add_sound_font_data(const SoundFontUri &uri, loia::Span<const loia::u8> data);

    bool is_sound_font_loaded(loia::StrView name) const;
    bool is_loading_sound_fonts() const;

    const SoundFontsMap &sound_fonts() const;

    // Called synchronously after the SoundFonts changed, where upstream sent
    // soundFontsChanged; the audio services refresh the synth resolvers here.
    void set_on_sound_fonts_changed(loia::UniqueFn<void() const> on_sound_fonts_changed);

private:
    void notify_sound_fonts_changed();

    void do_add_sound_font(const SoundFontUri &uri, const SoundFontsMap *cache = nullptr,
                           loia::Optional<loia::FnRef<void()>> on_finished = loia::nullopt);

    SoundFontsMap sound_fonts_;

    loia::usize loading_sound_font_count_ = 0;
    loia::UniqueFn<void() const> on_sound_fonts_changed_;
};
} // namespace muse::audio::synth

// === sfcachedloader ===
export namespace muse::audio::synth {

struct SoundFontCache {
    SoundFontCache();
    ~SoundFontCache();
    SoundFontCache(const SoundFontCache &) = delete;
    SoundFontCache &operator=(const SoundFontCache &) = delete;

    void clear_unused();

private:
    struct Impl;
    loia::Box<Impl> impl_;
    friend struct SoundFontCacheAccess;
};

SoundFontCache *swap_file_cache_bridge(SoundFontCache *next) noexcept;
void install_cached_sfloader(void *synth, void *settings, SoundFontCache *cache);

} // namespace muse::audio::synth

// === audioresources ===
// SPDX-License-Identifier: GPL-3.0-only

export namespace muse::audio::engine {
// One owner per engine. Services and all render sessions must die before this owner.
struct AudioResources {
    AudioResources();
    ~AudioResources();
    AudioResources(const AudioResources &) = delete;
    AudioResources &operator=(const AudioResources &) = delete;

    struct SoundFontResource {
        loia::String path;
        loia::Optional<midi::Program> preset = loia::nullopt;
        AudioResourceMeta meta;
    };

    synth::SoundFontRepository repository;
    loia::FlatMap<AudioResourceId, SoundFontResource> resources;
    // Committed setup order; index zero is the default, independent of map order.
    loia::Vec<loia::String> soundfont_paths_value;
    loia::Vec<AudioInputParams> font_inputs;
    loia::String soundfont_uri;
    loia::String soundfont_id;
    loia::Optional<loia::Box<synth::SoundFontCache>> cache;
    synth::SoundFontCache *previous_file_cache_bridge_ = nullptr;
};

void refresh_audio_resources(AudioResources &resources);
AudioResourceMetaList audio_resource_list(const AudioResources &resources);
} // namespace muse::audio::engine

// === audioservices ===
// SPDX-License-Identifier: GPL-3.0-only

export namespace muse::audio::engine {
struct AudioServices {
    AudioServices();
    ~AudioServices();
    AudioServices(const AudioServices &) = delete;
    AudioServices &operator=(const AudioServices &) = delete;

    inline AudioEngineConfiguration &configuration() { return configuration_; }

private:
    AudioEngineConfiguration configuration_;
};
} // namespace muse::audio::engine

// === denormalguard ===
export namespace muse::audio {
// Recursive reverb tails otherwise incur subnormal arithmetic traps. Own only
// the denormal bits on the calling thread so callbacks can use and change the
// rest of the FP state. Worker tasks synchronize both denormal bits and the
// coordinator's active rounding mode per block and restore their own state on
// exit, so persistent workers never depend on pool history.
struct ScopedDenormalGuard {
#if defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64)
    using Register = loia::u32;
    static constexpr Register k_denormal_mask = (1U << 15) | (1U << 6); // FTZ and DAZ
    static constexpr Register k_round_mask = 3U << 13;                  // MXCSR RC
    static constexpr Register k_mode_mask = k_denormal_mask | k_round_mask;

    static Register read() noexcept;
    static void write(Register state) noexcept;
#elif defined(__aarch64__)
    using Register = loia::u64;
    static constexpr Register k_fpcr_fz = 1ULL << 24;
    static constexpr Register k_denormal_mask = k_fpcr_fz;
    static constexpr Register k_round_mask = 3ULL << 22; // FPCR RMode
    static constexpr Register k_mode_mask = k_denormal_mask | k_round_mask;

    static Register read() noexcept;
    static void write(Register fpcr) noexcept;
#endif

    struct Mode {
        int rounding = 0;
#if defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64) || defined(__aarch64__)
        Register hw_mode = k_denormal_mask;
#endif
    };

    static Mode capture_mode() noexcept;
    static void apply_mode(const Mode &target, bool force_denormals) noexcept;

    struct WorkerScope {
        inline explicit WorkerScope(const Mode &target) noexcept : entry_(capture_mode()) { apply_mode(target, true); }

        inline ~WorkerScope() { apply_mode(entry_, false); }

        WorkerScope(const WorkerScope &) = delete;
        WorkerScope &operator=(const WorkerScope &) = delete;

    private:
        Mode entry_;
    };

#if defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64) || defined(__aarch64__)
    static void enable() noexcept;
    void restore() const noexcept;
    ScopedDenormalGuard() noexcept;
    ~ScopedDenormalGuard();

    const Register entry_denormal_mode;
#else
    static inline void enable() noexcept {}

    static inline void restore() noexcept {}

    ScopedDenormalGuard() = default;
    ~ScopedDenormalGuard() = default;
#endif

    // Pins the active render FP mode (denormals + rounding) across synthesis and
    // encoding so mid-render callback rounding changes stay visible to callbacks
    // and survive return without altering serial vs. parallel audio output.
    struct RenderModePin {
        inline explicit RenderModePin(ScopedDenormalGuard &owner) noexcept : guard_(owner) {
            guard_.pinned_mode_ = capture_mode();
            guard_.caller_mode_ = guard_.pinned_mode_;
#if defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64) || defined(__aarch64__)
            guard_.caller_mode_.hw_mode = (guard_.caller_mode_.hw_mode & ~k_denormal_mask) | guard_.entry_denormal_mode;
#endif
            guard_.pinned_ = true;
        }

        inline ~RenderModePin() {
            guard_.pinned_ = false;
            apply_mode(guard_.caller_mode_, true);
        }

        RenderModePin(const RenderModePin &) = delete;
        RenderModePin &operator=(const RenderModePin &) = delete;

    private:
        ScopedDenormalGuard &guard_;
    };

    // Hands the caller's own mode back while a user callback runs.
    struct Suspend {
        inline explicit Suspend(ScopedDenormalGuard &owner) noexcept : guard_(owner) {
            if (guard_.pinned_)
                apply_mode(guard_.caller_mode_, false);
            else
                guard_.restore();
        }

        inline ~Suspend() {
            if (guard_.pinned_) {
                guard_.caller_mode_ = capture_mode();
#if defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64) || defined(__aarch64__)
                guard_.caller_mode_.hw_mode = (guard_.caller_mode_.hw_mode & ~k_denormal_mask) | guard_.entry_denormal_mode;
#endif
                apply_mode(guard_.pinned_mode_, true);
            } else {
                guard_.enable();
            }
        }

        Suspend(const Suspend &) = delete;
        Suspend &operator=(const Suspend &) = delete;

    private:
        ScopedDenormalGuard &guard_;
    };

    ScopedDenormalGuard(const ScopedDenormalGuard &) = delete;
    ScopedDenormalGuard &operator=(const ScopedDenormalGuard &) = delete;

private:
    bool pinned_ = false;
    Mode pinned_mode_;
    Mode caller_mode_;
};
} // namespace muse::audio
