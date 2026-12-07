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

#pragma once

#include <loia/fn.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/types.h>
#include <loia/unique_fn.h>

#include "audio/common/soundfonttypes.h"

namespace muse::audio::synth {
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
