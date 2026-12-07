// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <loia/box.h>
#include <loia/flat_set.h>
#include <loia/optional.h>
#include <loia/string.h>
#include <loia/vec.h>

#include "audio/common/audiotypes.h"
#include "internal/synthesizers/soundfontrepository.h"

namespace muse::audio::synth {
struct SoundFontCache;
} // namespace muse::audio::synth

namespace muse::audio::engine {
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
