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

module engrave.iex.musicxml;

import :common;
import :pass1;
import :pass2;

import loia;
import muse.global;
import engrave.engraving.types;
import engrave.engraving.dom;

using namespace engrave::base;
using namespace engrave::score;

namespace engrave::io::musicxml {
// Both passes traverse the one parsed document.
Err import_music_xml_document(Score *score, const loia::String & /*name*/, const XmlStreamReader &parsed,
                              const MusicXmlConfiguration &configuration) {
    MusicXmlLogger logger;
    logger.set_logging_level(MusicXmlLogger::Level::MXML_ERROR); // errors only
    //logger.setLoggingLevel(MusicXmlLogger::Level::MXML_INFO);
    //logger.setLoggingLevel(MusicXmlLogger::Level::MXML_TRACE); // also include tracing

    // pass 1
    MusicXmlParserPass1 pass1(score, configuration, &logger);
    Err res = pass1.parse(parsed);
    const loia::String pass1_errors = pass1.errors();

    // pass 2
    MusicXmlParserPass2 pass2(score, pass1, &logger);
    if (res == Err::NO_ERROR) {
        res = pass2.parse(parsed);
    }

    for (const Part *part : score->parts()) {
        for (const auto &pair : part->instruments()) {
            pair.second->update_instrument_id();
        }
    }

    // Hand the parsers' messages to the caller's DiagScope<String>: they explain a
    // failed import, and a caller may also surface them for a partial one.
    loia::String errors = pass1_errors;
    errors += pass2.errors();
    while (!errors.empty() && errors.back() == '\n') errors.pop_back();
    if (!errors.empty()) loia::emit_diag(loia::move(errors));

    return res;
}

//---------------------------------------------------------
//   check assertions for tuplet handling
//---------------------------------------------------------

/**
 Check assertions for tuplet handling. If this fails, MusicXML
 import will almost certainly break in non-obvious ways.
 */

static_assert(int(DurationType::V_BREVE) == int(DurationType::V_LONG) + 1 && int(DurationType::V_WHOLE) == int(DurationType::V_BREVE) + 1 &&
              int(DurationType::V_HALF) == int(DurationType::V_WHOLE) + 1 &&
              int(DurationType::V_QUARTER) == int(DurationType::V_HALF) + 1 &&
              int(DurationType::V_EIGHTH) == int(DurationType::V_QUARTER) + 1 &&
              int(DurationType::V_16TH) == int(DurationType::V_EIGHTH) + 1 && int(DurationType::V_32ND) == int(DurationType::V_16TH) + 1 &&
              int(DurationType::V_64TH) == int(DurationType::V_32ND) + 1 && int(DurationType::V_128TH) == int(DurationType::V_64TH) + 1 &&
              int(DurationType::V_256TH) == int(DurationType::V_128TH) + 1 &&
              int(DurationType::V_512TH) == int(DurationType::V_256TH) + 1 &&
              int(DurationType::V_1024TH) == int(DurationType::V_512TH) + 1);
} // namespace engrave::io::musicxml
