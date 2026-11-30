// SPDX-License-Identifier: GPL-3.0-only
#include "audioresources.h"

#include <base/sync.h>
#include <base/utility.h>
#include <fluidsynth/engrave_hooks.h>

#include "internal/codecs/vorbisdecoder.h"
#include "internal/offlinecancellation.h"
#include "internal/synthesizers/fluidsynth/sfcachedloader.h"

using namespace muse;
using namespace muse::audio;
using namespace muse::audio::synth;
using namespace muse::audio::engine;

static const AudioResourceVendor fluid_vendor_name = "Fluid";

extern "C" {
// Owner-thread cooperative hook. Never throws through the C sample loader.
static int engrave_fluid_cancelled() { return muse::audio::OfflineCancellation::requested() ? 1 : 0; }

static int engrave_fluid_vorbis_decode(const unsigned char *mem, unsigned int len, short **output, unsigned int *channels,
                                       unsigned int *sample_rate) {
    return muse::audio::codec::decode_vorbis_memory(mem, len, output, channels, sample_rate);
}
} // extern "C"

static base::Mutex s_fluid_hook_mutex;
static int s_fluid_hook_users = 0;

AudioResources::AudioResources() : cache(base::make_box<SoundFontCache>()) {
    {
        base::LockGuard lock(s_fluid_hook_mutex);
        if (s_fluid_hook_users++ == 0) {
            fluid_set_cancel_callback(&engrave_fluid_cancelled);
            fluid_set_vorbis_decoder(&engrave_fluid_vorbis_decode);
        }
    }
    previous_file_cache_bridge_ = file_cache_bridge;
    file_cache_bridge = cache.get();
    repository.set_on_sound_fonts_changed([this] { refresh_audio_resources(*this); });
}

AudioResources::~AudioResources() {
    repository.set_on_sound_fonts_changed({});
    // All render graphs and synthesizers, then the services/resolvers, are already gone.
    // Detach the FluidSynth hooks only when the last live AudioResources instance exits.
    {
        base::LockGuard lock(s_fluid_hook_mutex);
        if (--s_fluid_hook_users == 0) {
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
    file_cache_bridge = previous_file_cache_bridge_;
}

AudioResourceMetaList muse::audio::engine::audio_resource_list(const AudioResources &owner) {
    AudioResourceMetaList result;
    result.reserve(owner.resources.size());
    for (const auto &entry : owner.resources) result.push_back(entry.second.meta);
    return result;
}

static std::string make_id(const std::string &name, int bank, int program) {
    return name + "\\" + std::to_string(bank) + "\\" + std::to_string(program);
}

void muse::audio::engine::refresh_audio_resources(AudioResources &owner) {

    owner.resources.clear();

    for (const auto &pair : owner.repository.sound_fonts()) {
        const SoundFontMeta &sound_font = pair.second;

        {
            AudioResourceId id = sound_font.name;

            AudioResourceMeta choose_automatic_meta;
            choose_automatic_meta.id = id;
            choose_automatic_meta.type = ::muse::audio::fluid_soundfont_type_name;
            choose_automatic_meta.vendor = ::fluid_vendor_name;
            choose_automatic_meta.attributes = {{::muse::audio::playback_setup_data_attribute, muse::mpe::generic_setup_data_string},
                                                {::muse::audio::synth::soundfont_name_attribute, String::from_std_string(sound_font.name)}};

            owner.resources.emplace(id,
                                    AudioResources::SoundFontResource{sound_font.path, base::nullopt, base::move(choose_automatic_meta)});
        }

        for (const SoundFontPreset &preset : sound_font.presets) {
            AudioResourceId id = make_id(sound_font.name, preset.program.bank, preset.program.program);

            AudioResourceMeta meta;
            meta.id = id;
            meta.type = ::muse::audio::fluid_soundfont_type_name;
            meta.vendor = ::fluid_vendor_name;
            meta.attributes = {
                {::muse::audio::playback_setup_data_attribute, muse::mpe::generic_setup_data_string},
                {::muse::audio::synth::soundfont_name_attribute, String::from_std_string(sound_font.name)},
                {::muse::audio::synth::preset_name_attribute, String::from_std_string(preset.name)},
                {::muse::audio::synth::preset_bank_attribute, String::number(preset.program.bank)},
                {::muse::audio::synth::preset_program_attribute, String::number(preset.program.program)},
            };

            owner.resources.emplace(id, AudioResources::SoundFontResource{sound_font.path, preset.program, base::move(meta)});
        }
    }
}
