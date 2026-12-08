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
#include "soundfontrepository.h"

#include <stdio.h>

#include <loia/expected.h>
#include <loia/path.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/utility.h>

#include "fluidsynth/fluidsoundfontparser.h"
#include "log.h"

using namespace muse;
using namespace muse::audio;
using namespace muse::audio::synth;

bool SoundFontRepository::is_sound_font_loaded(loia::StrView name) const {
    for (const auto &p : sound_fonts_) {
        if (p.second.name == name) {
            return true;
        }
    }
    return false;
}

bool SoundFontRepository::is_loading_sound_fonts() const { return loading_sound_font_count_ > 0; }

const SoundFontsMap &SoundFontRepository::sound_fonts() const { return sound_fonts_; }

void SoundFontRepository::set_on_sound_fonts_changed(loia::UniqueFn<void() const> on_sound_fonts_changed) {
    on_sound_fonts_changed_ = loia::move(on_sound_fonts_changed);
}

void SoundFontRepository::notify_sound_fonts_changed() {
    if (on_sound_fonts_changed_) {
        on_sound_fonts_changed_();
    }
}

void SoundFontRepository::add_sound_font(const SoundFontUri &uri) {

    loading_sound_font_count_++;
    do_add_sound_font(uri, nullptr, [this]() {
        --loading_sound_font_count_;
        notify_sound_fonts_changed();
    });
}

static loia::String file_name_from_uri(const SoundFontUri &uri) {
    loia::String path = soundfont_uri_to_local_file(uri);
    return loia::String(loia::path::filename(path));
}

void SoundFontRepository::add_sound_font_data(const SoundFontUri &uri, loia::Span<const loia::u8> data) {

    LOGI() << "try add sound font uri: " << uri.c_str() << ", size: " << data.size();

    const loia::String file_name = file_name_from_uri(uri);

    {
        FILE *file = fopen(file_name.c_str(), "wb");
        IF_ASSERT_FAILED(file) { return; }
        loia::usize wsize = fwrite(data.data(), sizeof(loia::u8), data.size(), file);
        IF_ASSERT_FAILED(wsize == data.size()) {
            fclose(file);
            return;
        }
        fclose(file);
    }

    loia::Expected<SoundFontMeta, loia::String> meta = FluidSoundFontParser::parse_sound_font(file_name);

    if (meta) {
        sound_fonts_.insert_or_assign(uri, loia::move(*meta));
        LOGI() << "added sound font, uri: " << uri.c_str();
    } else {
        LOGE() << "Failed parse SoundFont presets for " << file_name << ": " << meta.error();
    }

    notify_sound_fonts_changed();
}

void SoundFontRepository::do_add_sound_font(const SoundFontUri &uri, const SoundFontsMap *cache,
                                            loia::Optional<loia::FnRef<void()>> on_finished) {
    if (cache) {
        auto it = cache->find(uri);
        if (it != cache->cend()) {
            sound_fonts_.insert(*it);
            if (on_finished) {
                (*on_finished)();
            }
            return;
        }
    }

    auto parse_and_add = [this, on_finished](const SoundFontUri &uri, loia::StrView path) {
        loia::Expected<SoundFontMeta, loia::String> meta = FluidSoundFontParser::parse_sound_font(path);

        if (meta) {
            sound_fonts_.insert_or_assign(uri, loia::move(*meta));
            LOGI() << "added sound font, uri: " << uri.c_str();
        } else {
            LOGE() << "Failed parse SoundFont presets for " << path << ": " << meta.error();
        }

        if (on_finished) {
            (*on_finished)();
        }
    };

    if (loia::StrView(uri).starts_with("file://")) {
        SoundFontPath path = soundfont_uri_to_local_file(uri);
        parse_and_add(uri, path);
    } else {
        MUSE_NOT_SUPPORTED;
        if (on_finished) {
            (*on_finished)();
        }
    }
}

void SoundFontRepository::load_sound_fonts(const loia::Span<const SoundFontUri> uris) {

    SoundFontsMap cache = loia::move(sound_fonts_);
    sound_fonts_ = {};
    // Native loading is synchronous. Notify once after replacing the repository,
    // including an empty selection; no callback needs to retain the old cache.
    for (const SoundFontUri &uri : uris) {
        do_add_sound_font(uri, &cache);
    }
    notify_sound_fonts_changed();
}
