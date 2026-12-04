/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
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
#ifndef MU_ENGRAVING_MSCIO_H
#define MU_ENGRAVING_MSCIO_H

#include <vector>

#include <loia/fs.h>
#include <loia/path.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "types/string.h"

namespace mu::engraving {
//! NOTE The main format is MuseScore, is a zip archive with a specific structure
inline constexpr loia::StrView mscz = "mscz";

//! NOTE This is the automatically generated backup file.
inline constexpr loia::StrView mscz_backup = "mscz~";

//! NOTE Before MuseScore 4, MuseScore could save data in one xml file (excluding binary) with `.mscx` extension.
//! Starting from MuseScore 4, only the score domain model store to the `.mscx` file,
//! and other data, such as styles, chordlist, synthesizer settings, etc. are stored in separate files.
//! We can choose to save a `.mscx` file, in this case a folder with the same structure
//! as a zip container will be created (i.e. an unpacked zip container)
//! We can select `.mscx` to open, in this case it is now expected that it is in a folder
//! in which there are also other data, structured as in a zip container.
inline constexpr loia::StrView mscx = "mscx";

//! NOTE For testing purposes and some workflows of work with score, there is a need to store all data in one text file.
//! Therefore, a new file type has been introduced for this.
//! This is a XML file that stores all files from the ZIP container by concatenation (excluding binaries)
inline constexpr loia::StrView mscs = "mscs";

inline bool is_muse_score_file(loia::StrView suffix) {
    return suffix == ::mu::engraving::mscz || suffix == ::mu::engraving::mscx || suffix == ::mu::engraving::mscs ||
           suffix == ::mu::engraving::mscz_backup;
}

enum class MscIoMode : unsigned char { UNKNOWN = 0, ZIP, DIR, XML_FILE, MEMORY };

struct MscMemoryArchive {
    struct Entry {
        muse::String name;
        loia::Vec<loia::u8> data;
    };

    std::vector<Entry> entries;

    std::size_t total_bytes() const noexcept {
        std::size_t total = 0;
        for (const auto &entry : entries) total += entry.data.size();
        return total;
    }
};

inline MscIoMode msc_io_mode_by_suffix(loia::StrView suffix) {
    if (suffix == ::mu::engraving::mscz || suffix == ::mu::engraving::mscz_backup) {
        return MscIoMode::ZIP;
    } else if (suffix == ::mu::engraving::mscx) {
        return MscIoMode::DIR;
    } else if (suffix == ::mu::engraving::mscs) {
        return MscIoMode::XML_FILE;
    }
    return MscIoMode::UNKNOWN;
}

inline loia::String suffix_lower(loia::StrView path) {
    const auto extension = loia::path::extension(path);
    if (extension.empty()) return {};
    loia::String suffix(extension.substr(1));
    for (char &c : suffix) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    }
    return suffix;
}

inline loia::String container_path(loia::StrView path) {
    if (suffix_lower(path) != mscx) return loia::String(path);
    const auto absolute = loia::fs::absolute(path);
    if (!absolute) return {};
    return loia::String(loia::path::parent(loia::path::lexically_normal(*absolute)));
}
} // namespace mu::engraving

#endif // MU_ENGRAVING_MSCIO_H
