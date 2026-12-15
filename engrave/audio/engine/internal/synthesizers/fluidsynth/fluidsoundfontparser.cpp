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

module;

#include <fluidsynth.h>

#include "fluid_defsfont_shim.h"

module engrave.audio;

import loia;
import engrave.base;

using namespace engrave::base;
using namespace engrave::base::audio::synth;

static loia::Atomic<loia::u64> s_parse_count{0};

loia::u64 FluidSoundFontParser::parse_count() { return s_parse_count.load(loia::MemoryOrder::Relaxed); }

loia::Expected<SoundFontMeta, loia::String> FluidSoundFontParser::parse_sound_font(loia::StrView path, loia::StrView resource_id) {
    s_parse_count.fetch_add(1, loia::MemoryOrder::Relaxed);
    fluid_settings_t *settings = nullptr;
    fluid_sfloader_t *loader = nullptr;
    fluid_sfont_t *sfont = nullptr;

    const auto release_fluid = loia::make_defer([&] {
        if (sfont) {
            fluid_defsfont_shim_sfont_delete(sfont);
        }
        if (loader) {
            delete_fluid_sfloader(loader);
        }
        if (settings) {
            delete_fluid_settings(settings);
        }
    });

    settings = new_fluid_settings();
    if (!settings) {
        return loia::Unexpected(loia::String("failed to create FluidSynth settings"));
    }

    fluid_settings_setint(settings, "synth.dynamic-sample-loading", 1);

    loader = new_fluid_defsfloader(settings);
    if (!loader) {
        return loia::Unexpected(loia::String("failed to create FluidSynth SoundFont loader"));
    }

    loia::String path_str(path);
    sfont = fluid_defsfont_shim_loader_load(loader, path_str.c_str());
    if (!sfont) {
        return loia::Unexpected(loia::String("failed to load SoundFont"));
    }

    loia::Vec<SoundFontPreset> presets;

    fluid_defsfont_shim_sfont_iteration_start(sfont);

    fluid_preset_t *fluid_preset;
    while ((fluid_preset = fluid_defsfont_shim_sfont_iteration_next(sfont))) {
        int bank = fluid_defsfont_shim_preset_get_banknum(fluid_preset);
        int program = fluid_defsfont_shim_preset_get_num(fluid_preset);
        const char *name = fluid_defsfont_shim_preset_get_name(fluid_preset);

        SoundFontPreset preset;
        preset.program = midi::Program(bank, program);
        preset.name = name;
        presets.emplace_back(loia::move(preset));
    }

    const auto name = resource_id.empty() ? loia::path::stem(path) : resource_id;
    return SoundFontMeta{loia::String(name), loia::move(path_str), loia::make_arc<const loia::Vec<SoundFontPreset>>(loia::move(presets))};
}
