// SPDX-License-Identifier: GPL-3.0-only
module engrave.audio;

import loia;
import engrave.base;

namespace engrave::base::audio {

loia::String OutputSpec::dump() const {
    return loia::format("sampleRate: {}, samplesPerChannel: {}, audioChannelCount: {}", sample_rate, samples_per_channel,
                        audio_channel_count);
}

namespace {
const loia::HashMap<AudioResourceType, loia::String> &resource_type_names_table() {
    static const auto table = [] {
        using Map = loia::HashMap<AudioResourceType, loia::String>;
        const Map::value_type entries[] = {
            {AudioResourceType::FLUID_SOUNDFONT, loia::String(::engrave::base::audio::fluid_soundfont_type_name)},
            {AudioResourceType::VST_PLUGIN, "VstPlugin"},
            {AudioResourceType::NATIVE_EFFECT, loia::String(::engrave::base::audio::native_effect_type_name)},
            {AudioResourceType::MUSE_SAMPLER_SOUND_PACK, "MuseSamplerSoundPack"},
        };
        return Map::from_span(entries);
    }();
    return table;
}

const loia::HashMap<AudioResourceType, loia::String> &resource_type_map_table() {
    static const auto table = [] {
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
    return table;
}

const loia::HashMap<AudioFxCategory, loia::String> &audio_fx_category_to_string_table() {
    static const auto table = [] {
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
    return table;
}
} // namespace

const loia::String &resource_type_name(AudioResourceType type) {
    const auto &table = resource_type_names_table();
    auto it = table.find(type);
    if (it != table.end()) {
        return it->second;
    }
    static const loia::String empty;
    return empty;
}

AudioResourceType resource_type_from_string(loia::StrView name) {
    for (const auto &kv : resource_type_names_table()) {
        if (kv.second == name) {
            return kv.first;
        }
    }
    return AudioResourceType::UNDEFINED;
}

loia::String to_string(ProcessMode mode) {
    switch (mode) {
        case ProcessMode::UNDEFINED: return "Undefined";
        case ProcessMode::IDLE: return "Idle";
        case ProcessMode::PLAYING: return "Playing";
        case ProcessMode::PLAYING_OFFLINE: return "PlayingOffline";
    }
    return "Unknown";
}

AudioResourceMeta make_reverb_meta() {
    AudioResourceMeta meta;
    meta.id = ::engrave::base::audio::muse_reverb_id;
    meta.type = ::engrave::base::audio::native_effect_type_name;
    meta.vendor = "Muse";
    meta.attributes.emplace(::engrave::base::audio::has_native_editor_support_attribute, "true");
    return meta;
}

loia::String audio_resource_type_to_string(const engrave::base::audioplugins::PluginType &meta_type) {
    AudioResourceType type = resource_type_from_string(meta_type);
    const auto &table = resource_type_map_table();
    auto search = table.find(type);
    if (search != table.end()) {
        return search->second;
    }
    return table.at(AudioResourceType::UNDEFINED);
}

loia::String audio_source_name(const AudioInputParams &params) {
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

loia::String audio_source_pack_name(const AudioInputParams &params) {
    if (params.type() == AudioSourceType::MUSE_SAMPLER) {
        return params.resource_meta.attribute_val("musePack");
    }
    return {};
}

loia::String audio_source_category_name(const AudioInputParams &params) {
    if (params.type() == AudioSourceType::MUSE_SAMPLER) {
        return params.resource_meta.attribute_val("museCategory");
    }

    if (is_resource_type(params.resource_meta, AudioResourceType::FLUID_SOUNDFONT)) {
        return params.resource_meta.attribute_val(synth::soundfont_name_attribute);
    }

    return params.resource_meta.id;
}

AudioFxCategories audio_fx_categories_from_string(loia::StrView str) {
    if (str.empty()) {
        return {};
    }

    loia::Vec<loia::StrView> list = text_ops::split(str, '|');

    AudioFxCategories result;
    const auto &table = audio_fx_category_to_string_table();
    for (const loia::StrView name : list) {
        result.insert(engrave::base::key(table, name, AudioFxCategory::FX_OTHER));
    }

    return result;
}

} // namespace engrave::base::audio

namespace engrave::base::audio::synth {

bool is_sound_font(loia::StrView file_path) {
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

SoundFontUri soundfont_uri_from_local_file(loia::StrView path) {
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

loia::String soundfont_uri_to_local_file(loia::StrView uri) {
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

} // namespace engrave::base::audio::synth
