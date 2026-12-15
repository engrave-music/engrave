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

module engrave.engraving.types.core;

import loia;
import muse.global;

namespace engrave::score {
loia::Unexpected<EngravingError> make_error(Err err, loia::StrView file_path) {
    loia::String text;

    switch (err) {
        case Err::NO_ERROR: break;
        case Err::FILE_UNKNOWN_ERROR: text = loia::String("Unknown error"); break;
        case Err::FILE_NOT_FOUND:
            text = engrave::base::text_ops::arg("File “%1” not found", engrave::base::text_ops::from_utf8(file_path));
            break;
        case Err::FILE_OPEN_ERROR: text = loia::String("File open error"); break;
        case Err::FILE_BAD_FORMAT: text = loia::String("Bad format"); break;
        case Err::FILE_UNKNOWN_TYPE: text = loia::String("Unknown filetype"); break;
        case Err::FILE_TOO_OLD: text = loia::String("Scores from before MuseScore 4.6 are not supported"); break;
        case Err::FILE_TOO_NEW:
            text = engrave::base::text_ops::arg("This file was saved using a newer version of MuseScore Studio. "
                                                "Please visit <a href=\"%1\">MuseScore.org</a> to obtain the latest version.",
                                                "https://musescore.org");
            break;
        case Err::FILE_OLD300_FORMAT: text = loia::String("This file was last saved in a development version of 3.0."); break;
        case Err::FILE_CORRUPTED:
            text = engrave::base::text_ops::arg("File “%1” is corrupted.", engrave::base::text_ops::from_utf8(file_path));
            break;
        case Err::FILE_CRITICALLY_CORRUPTED:
            text = engrave::base::text_ops::arg("File “%1” is critically corrupted and cannot be processed.",
                                                engrave::base::text_ops::from_utf8(file_path));
            break;
        case Err::UNDEFINED:
        case Err::UNKNOWN_ERROR:
        case Err::IGNORE_ERROR:
        case Err::USER_ABORT: break;
    }

    return make_error(err, loia::move(text));
}
} // namespace engrave::score
