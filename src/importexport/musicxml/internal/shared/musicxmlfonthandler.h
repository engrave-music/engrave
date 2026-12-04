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

#pragma once

#include <loia/string.h>
#include <loia/vec.h>

#include "engraving/dom/textbase.h"
#include "engraving/rw/xmlwriter.h"

namespace mu::iex::musicxml {
//---------------------------------------------------------
//   MScoreTextToMXML
//---------------------------------------------------------

struct MScoreTextToMusicXml {
    MScoreTextToMusicXml(const loia::String &tag, const loia::String &attr, const engraving::CharFormat &def_fmt, const loia::String &mtf);
    static loia::String to_plain_text(const loia::String &text);
    static loia::String to_plain_text_plus_symbols(const loia::Vec<engraving::TextFragment> &list);
    static bool split(const loia::Vec<engraving::TextFragment> &in, const int pos, const int len, loia::Vec<engraving::TextFragment> &left,
                      loia::Vec<engraving::TextFragment> &mid, loia::Vec<engraving::TextFragment> &right);
    void write_text_fragments(const loia::Vec<engraving::TextFragment> &fr, engraving::XmlWriter &xml);

private:
    loia::String update_format();
    loia::String attribs;
    loia::String tagname;
    engraving::CharFormat old_format;
    engraving::CharFormat new_format;
    loia::String musical_text_font;
};
} // namespace mu::iex::musicxml
