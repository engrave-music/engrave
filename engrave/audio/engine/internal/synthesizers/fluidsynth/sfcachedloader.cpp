// SPDX-License-Identifier: GPL-3.0-only
module;

#include <stdio.h>

#include <fluidsynth.h>

#include "fluid_defsfont_shim.h"

module engrave.audio;

import :internal_synth;
import loia;

namespace engrave::base::audio::synth {

struct SoundFontData {
    fluid_sfont_t *sound_font_ptr = nullptr;
    FILE *file_stream = nullptr;
};

struct SoundFontCache::Impl : loia::FlatMap<loia::String, SoundFontData> {};

struct SoundFontCacheAccess {
    static SoundFontCache::Impl &impl(SoundFontCache &cache) noexcept { return *cache.impl_; }
};

namespace {

struct FluidLoaderData {
    fluid_settings_t *settings = nullptr;
    SoundFontCache *cache = nullptr;
};

thread_local SoundFontCache *g_file_cache_bridge = nullptr;

void *open_sound_font(const char *filename) {
    SoundFontCache *cache = g_file_cache_bridge;
    if (cache) {
        auto &map = SoundFontCacheAccess::impl(*cache);
        if (auto it = map.find(filename); it != map.end() && it->second.file_stream) {
            rewind(it->second.file_stream);
            return it->second.file_stream;
        }
    }

    FILE *file_stream = fopen(filename, "rb");
    if (cache && file_stream) {
        SoundFontCacheAccess::impl(*cache)[filename].file_stream = file_stream;
    }

    return file_stream;
}

int read_sound_font(void *buf, fluid_long_long_t count, void *handle) {
    if (count < 0) {
        return FLUID_FAILED;
    }
    return fread(buf, 1, static_cast<loia::usize>(count), static_cast<FILE *>(handle)) == static_cast<loia::usize>(count) ? FLUID_OK :
                                                                                                                            FLUID_FAILED;
}

int seek_sound_font(void *handle, fluid_long_long_t offset, int origin) {
#ifdef _WIN32
    return _fseeki64(static_cast<FILE *>(handle), static_cast<long long>(offset), origin);
#else
    return fseek(static_cast<FILE *>(handle), static_cast<long>(offset), origin);
#endif
}

int close_sound_font(void *handle) {
    // Do not close cached file streams here; SoundFontCache::clear_unused() owns their lifetime.
    if (!g_file_cache_bridge && handle) {
        fclose(static_cast<FILE *>(handle));
    }
    return FLUID_OK;
}

fluid_long_long_t tell_sound_font(void *handle) {
#ifdef _WIN32
    return static_cast<fluid_long_long_t>(_ftelli64(static_cast<FILE *>(handle)));
#else
    return static_cast<fluid_long_long_t>(ftell(static_cast<FILE *>(handle)));
#endif
}

int delete_sound_font(fluid_sfont_t *) {
    // Do not delete cached sound-fonts here; SoundFontCache::clear_unused() owns their lifetime.
    return FLUID_OK;
}

const fluid_file_callbacks_t *cached_file_callbacks() {
    static loia::OnceFlag once;
    static const fluid_file_callbacks_t *callbacks = nullptr;
    loia::call_once(once, [] {
        callbacks =
            fluid_defsfont_shim_init_file_callbacks(open_sound_font, read_sound_font, seek_sound_font, close_sound_font, tell_sound_font);
    });
    return callbacks;
}

fluid_sfont_t *load_sound_font(fluid_sfloader_t *loader, const char *filename) {
    auto &data = *static_cast<FluidLoaderData *>(fluid_sfloader_get_data(loader));
    auto &map = SoundFontCacheAccess::impl(*data.cache);

    if (auto it = map.find(filename); it != map.end() && it->second.sound_font_ptr) {
        return it->second.sound_font_ptr;
    }

    fluid_defsfont_t *defsfont = fluid_defsfont_shim_new(data.settings);
    if (!defsfont) {
        return nullptr;
    }

    fluid_sfont_t *result = fluid_defsfont_shim_new_sfont(delete_sound_font);
    if (!result) {
        fluid_defsfont_shim_delete(defsfont);
        return nullptr;
    }

    const fluid_file_callbacks_t *fcbs = cached_file_callbacks();
    fluid_sfont_set_data(result, defsfont);
    fluid_defsfont_shim_bind(defsfont, result, fcbs);

    if (fluid_defsfont_shim_load(defsfont, fcbs, filename) == FLUID_FAILED) {
        fluid_defsfont_shim_sfont_delete(result);
        return nullptr;
    }

    map[filename].sound_font_ptr = result;
    return result;
}

void free_cached_sfloader(fluid_sfloader_t *loader) {
    auto *data = static_cast<FluidLoaderData *>(fluid_sfloader_get_data(loader));
    if (data) {
        loia::destroy_at(data);
        loia::free_bytes(data, sizeof(FluidLoaderData), alignof(FluidLoaderData));
    }
    delete_fluid_sfloader(loader);
}

} // namespace

SoundFontCache::SoundFontCache() : impl_(loia::make_box<Impl>()) {}

SoundFontCache::~SoundFontCache() { clear_unused(); }

static bool release_sound_font(SoundFontData &entry) {
    if (entry.sound_font_ptr) {
        auto *defs_font = static_cast<fluid_defsfont_t *>(fluid_sfont_get_data(entry.sound_font_ptr));
        if (defs_font && fluid_defsfont_shim_delete(defs_font) != FLUID_OK) return false;
        delete_fluid_sfont(entry.sound_font_ptr);
    }
    if (entry.file_stream) fclose(entry.file_stream);
    return true;
}

bool SoundFontCache::evict(loia::StrView path) {
    auto &map = *impl_;
    auto it = map.find(path);
    if (it == map.end()) return true;
    if (!release_sound_font(it->second)) return false;
    map.erase(it);
    return true;
}

void SoundFontCache::clear_unused() {
    auto &map = *impl_;
    for (auto it = map.begin(); it != map.end();) {
        if (release_sound_font(it->second))
            it = map.erase(it);
        else
            ++it;
    }
}

SoundFontCache *swap_file_cache_bridge(SoundFontCache *next) noexcept { return loia::exchange(g_file_cache_bridge, next); }

void install_cached_sfloader(void *synth, void *settings, SoundFontCache *cache) {
    auto *raw = loia::alloc_bytes(sizeof(FluidLoaderData), alignof(FluidLoaderData));
    auto *data = loia::construct_at(static_cast<FluidLoaderData *>(raw), FluidLoaderData{static_cast<fluid_settings_t *>(settings), cache});
    fluid_sfloader_t *sfloader = new_fluid_sfloader(load_sound_font, free_cached_sfloader);
    if (!sfloader) {
        loia::destroy_at(data);
        loia::free_bytes(data, sizeof(FluidLoaderData), alignof(FluidLoaderData));
        return;
    }
    fluid_sfloader_set_data(sfloader, data);
    fluid_synth_add_sfloader(static_cast<fluid_synth_t *>(synth), sfloader);
}

} // namespace engrave::base::audio::synth
