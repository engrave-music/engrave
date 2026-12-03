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
#pragma once

#include <string>

#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/vec.h>

#include "global/flatmap.h"
#include "global/io/path.h"
#include "midi/miditypes.h"

namespace muse::audio::synth {
using SoundFontUri = loia::String;
using SoundFontPath = io::PathT;

inline bool is_sound_font(const io::PathT &file_path) {
    std::string ext = io::suffix(file_path);
    return ext == "sf2" || ext == "sf3";
}

inline SoundFontUri soundfont_uri_from_local_file(const io::PathT &path) {
    std::string absolute_path = io::absolute_file_path(path).to_std_string();
    for (char &c : absolute_path) {
        if (c == '\\') c = '/';
    }

    static constexpr char k_hex[] = "0123456789ABCDEF";
    loia::String encoded;
    encoded.reserve(7 + absolute_path.size());
    encoded.append("file://");
    for (const char c : absolute_path) {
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

inline io::PathT soundfont_uri_to_local_file(loia::StrView uri) {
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
    std::string decoded;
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
    return io::PathT(decoded);
}

struct SoundFontPreset {
    midi::Program program;
    std::string name;
};

struct SoundFontMeta {
    std::string name;
    SoundFontPath path;
    loia::Vec<SoundFontPreset> presets;
};

using SoundFontsMap = FlatMap<SoundFontUri, SoundFontMeta>;

inline const String soundfont_name_attribute(u"soundFontName");
inline const String preset_name_attribute(u"presetName");
inline const String preset_bank_attribute(u"presetBank");
inline const String preset_program_attribute(u"presetProgram");
} // namespace muse::audio::synth
