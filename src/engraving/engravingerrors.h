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

#ifndef MU_ENGRAVING_ENGRAVINGERRORS_H
#define MU_ENGRAVING_ENGRAVINGERRORS_H

#include <loia/expected.h>
#include <loia/fmt.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/utility.h>

#include "global/types/text_ops.h"
#include "translation.h"

namespace mu::engraving {
enum class Err {
    UNDEFINED = -1,
    NO_ERROR = 0,
    UNKNOWN_ERROR = 2000,

    // file
    FILE_UNKNOWN_ERROR = 2001,
    FILE_NOT_FOUND = 2002,
    FILE_OPEN_ERROR = 2003,
    FILE_BAD_FORMAT = 2004,
    FILE_UNKNOWN_TYPE = 2005,
    FILE_TOO_OLD = 2006,
    FILE_TOO_NEW = 2007,
    FILE_OLD300_FORMAT = 2008,
    FILE_CORRUPTED = 2009,
    FILE_CRITICALLY_CORRUPTED = 2010,

    USER_ABORT = 2011,
    IGNORE_ERROR = 2012
};

struct EngravingError {
    Err code = Err::UNKNOWN_ERROR;
    loia::String message;

    loia::String to_string() const { return loia::format("[{}] {}", static_cast<int>(code), message); }
};

template <typename T = void>
using EngravingResult = loia::Expected<T, EngravingError>;

inline loia::Unexpected<EngravingError> make_error(Err err, loia::String text) {
    return loia::Unexpected(EngravingError{err, loia::move(text)});
}

inline loia::Unexpected<EngravingError> make_error(Err err, loia::StrView file_path = {}) {
    loia::String text;

    switch (err) {
        case Err::NO_ERROR: break;
        case Err::FILE_UNKNOWN_ERROR: text = muse::mtrc("engraving", "Unknown error"); break;
        case Err::FILE_NOT_FOUND:
            text = muse::text_ops::arg(muse::mtrc("engraving", "File “%1” not found"), muse::text_ops::from_utf8(file_path));
            break;
        case Err::FILE_OPEN_ERROR: text = muse::mtrc("engraving", "File open error"); break;
        case Err::FILE_BAD_FORMAT: text = muse::mtrc("engraving", "Bad format"); break;
        case Err::FILE_UNKNOWN_TYPE: text = muse::mtrc("engraving", "Unknown filetype"); break;
        case Err::FILE_TOO_OLD: text = muse::mtrc("engraving", "Scores from before MuseScore 4.6 are not supported"); break;
        case Err::FILE_TOO_NEW:
            text =
                muse::text_ops::arg(muse::mtrc("engraving", "This file was saved using a newer version of MuseScore Studio. "
                                                            "Please visit <a href=\"%1\">MuseScore.org</a> to obtain the latest version."),
                                    "https://musescore.org");
            break;
        case Err::FILE_OLD300_FORMAT: text = muse::mtrc("engraving", "This file was last saved in a development version of 3.0."); break;
        case Err::FILE_CORRUPTED:
            text = muse::text_ops::arg(muse::mtrc("engraving", "File “%1” is corrupted."), muse::text_ops::from_utf8(file_path));
            break;
        case Err::FILE_CRITICALLY_CORRUPTED:
            text = muse::text_ops::arg(muse::mtrc("engraving", "File “%1” is critically corrupted and cannot be processed."),
                                       muse::text_ops::from_utf8(file_path));
            break;
        case Err::UNDEFINED:
        case Err::UNKNOWN_ERROR:
        case Err::IGNORE_ERROR:
        case Err::USER_ABORT: break;
    }

    return make_error(err, loia::move(text));
}
} // namespace mu::engraving

#endif // MU_ENGRAVING_ENGRAVINGERRORS_H
