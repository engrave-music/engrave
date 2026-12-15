// SPDX-License-Identifier: GPL-3.0-only

module;

#include <fluidsynth/engrave_hooks.h>

module engrave.audio;

import :dsp;
import :internal_synth;
import loia;
import engrave.base;
import engrave.mpe;

using namespace engrave::base;
using namespace engrave::base::audio;
using namespace engrave::base::audio::synth;
using namespace engrave::base::audio::engine;

static const AudioResourceVendor fluid_vendor_name = "Fluid";

extern "C" {
// Owner-thread cooperative hook. Never throws through the C sample loader.
static int engrave_fluid_cancelled() { return engrave::base::audio::OfflineCancellation::requested() ? 1 : 0; }

static int engrave_fluid_vorbis_decode(const unsigned char *mem, unsigned int len, short **output, unsigned int *channels,
                                       unsigned int *sample_rate) {
    return engrave::base::audio::codec::decode_vorbis_memory(mem, len, output, channels, sample_rate);
}
} // extern "C"

static loia::Mutex<int> s_fluid_hook_users{0};

AudioResources::AudioResources() : cache(loia::make_box<SoundFontCache>()) {
    {
        auto users = s_fluid_hook_users.lock();
        if ((*users)++ == 0) {
            fluid_set_cancel_callback(&engrave_fluid_cancelled);
            fluid_set_vorbis_decoder(&engrave_fluid_vorbis_decode);
        }
    }
    previous_file_cache_bridge_ = swap_file_cache_bridge(cache->get());
    repository.set_on_sound_fonts_changed([this] { refresh_audio_resources(*this); });
}

AudioResources::~AudioResources() {
    repository.set_on_sound_fonts_changed({});
    // All render graphs and synthesizers, then the services/resolvers, are already gone.
    // Detach the FluidSynth hooks only when the last live AudioResources instance exits.
    {
        auto users = s_fluid_hook_users.lock();
        if (--(*users) == 0) {
            fluid_set_vorbis_decoder(nullptr);
            fluid_set_cancel_callback(nullptr);
        }
    }
    resources.clear();
    repository.load_sound_fonts({});
    // Fluid instances deliberately leave fonts and file streams open in the cache.
    // Only after the synths have released their references may the cached defsfonts
    // be deleted, followed by their sfont wrappers and finally their file streams.
    cache.reset();
    loia::ignore = swap_file_cache_bridge(previous_file_cache_bridge_);
}

bool AudioResources::evict_sound_font(loia::StrView path) {
    if (!(*cache)->evict(path)) return false;
    // A partial setup must never pass the unchanged-setup fast path. Invalidate
    // the ordered inputs together, leaving unrelated live defsfonts cached.
    if (loia::any_of(soundfont_paths_value.begin(), soundfont_paths_value.end(), [&](const auto &p) { return p == path; })) {
        soundfont_paths_value.clear();
        font_inputs.clear();
        soundfont_id.clear();
        soundfont_uri.clear();
        repository.install_sound_fonts({});
    }
    return true;
}

AudioResourceMetaList engrave::base::audio::engine::audio_resource_list(const AudioResources &owner) {
    AudioResourceMetaList result;
    result.reserve(owner.resources.size());
    for (const auto &entry : owner.resources) result.push_back(entry.second.meta);
    return result;
}

static loia::String make_id(loia::StrView name, int bank, int program) { return loia::format("{}\\{}\\{}", name, bank, program); }

void engrave::base::audio::engine::refresh_audio_resources(AudioResources &owner) {

    owner.resources.clear();

    for (const auto &pair : owner.repository.sound_fonts()) {
        const SoundFontMeta &sound_font = *pair.second;

        {
            AudioResourceId id = sound_font.name;

            AudioResourceMeta choose_automatic_meta;
            choose_automatic_meta.id = id;
            choose_automatic_meta.type = ::engrave::base::audio::fluid_soundfont_type_name;
            choose_automatic_meta.vendor = ::fluid_vendor_name;
            choose_automatic_meta.attributes.emplace(::engrave::base::audio::playback_setup_data_attribute,
                                                     engrave::base::mpe::generic_setup_data_string);
            choose_automatic_meta.attributes.emplace(::engrave::base::audio::synth::soundfont_name_attribute, sound_font.name);

            owner.resources.emplace(id,
                                    AudioResources::SoundFontResource{sound_font.path, loia::nullopt, loia::move(choose_automatic_meta)});
        }

        for (const SoundFontPreset &preset : *sound_font.presets) {
            AudioResourceId id = make_id(sound_font.name, preset.program.bank, preset.program.program);

            AudioResourceMeta meta;
            meta.id = id;
            meta.type = ::engrave::base::audio::fluid_soundfont_type_name;
            meta.vendor = ::fluid_vendor_name;
            meta.attributes.emplace(::engrave::base::audio::playback_setup_data_attribute, engrave::base::mpe::generic_setup_data_string);
            meta.attributes.emplace(::engrave::base::audio::synth::soundfont_name_attribute, sound_font.name);
            meta.attributes.emplace(::engrave::base::audio::synth::preset_name_attribute, preset.name);
            meta.attributes.emplace(::engrave::base::audio::synth::preset_bank_attribute, text_ops::number(preset.program.bank));
            meta.attributes.emplace(::engrave::base::audio::synth::preset_program_attribute, text_ops::number(preset.program.program));

            owner.resources.emplace(id, AudioResources::SoundFontResource{sound_font.path, preset.program, loia::move(meta)});
        }
    }
}
