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

module;

#include "muse/macros/global.h"

module engrave.iex.musicxml;

import :common;
import :pass1;
import :pass2;

import loia;
import muse.global;
import engrave.engraving.types;
import engrave.engraving.dom;

using namespace muse;
using namespace mu::engraving;

namespace mu::iex::musicxml {
//---------------------------------------------------------
//   musicXmlImportErrorDialog
//---------------------------------------------------------

/**
 Show a dialog displaying the MusicXML import error(s).
 */

//---------------------------------------------------------
//   importMusicXmlfromBuffer
//---------------------------------------------------------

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

Err import_music_xmlfrom_buffer(Score *score, const loia::String &name, loia::Span<const loia::u8> data,
                                const MusicXmlConfiguration &configuration) {
    const XmlStreamReader parsed(data);
    return import_music_xml_document(score, name, parsed, configuration);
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

//---------------------------------------------------------
//   extractRootfile
//---------------------------------------------------------

/**
Extract rootfile from compressed MusicXML file \a qf, return true if OK and false on error.
*/

static bool extract_rootfile(const loia::String &name, loia::Vec<loia::u8> &data) {
    ZipReader zip(name);

    loia::Vec<loia::u8> ba = zip.file_data("META-INF/container.xml");

    XmlStreamReader e(ba);

    loia::String rootfile;
    while (e.read_next_start_element()) {
        if (e.name() != "container") {
            break;
        }
        while (e.read_next_start_element()) {
            if (e.name() != "rootfiles") {
                break;
            }
            while (e.read_next_start_element()) {
                if (e.name() == "rootfile") {
                    rootfile = e.attribute("full-path");
                    break;
                }
            }
        }
    }

    data = zip.file_data(rootfile.view());
    return true;
}

//---------------------------------------------------------
//   doValidateAndImport
//---------------------------------------------------------

/**
 Validate and import MusicXML data from file \a name contained in \a data into score \a score.
 */

static Err do_validate_and_import(Score *score, const loia::String &name, loia::Span<const loia::u8> data, bool force_mode,
                                  const MusicXmlConfiguration &configuration) {
    Err res;

    if (!force_mode) {
        // Validate the file
        res = MusicXmlValidation::validate(name, data);
        if (res != Err::NO_ERROR) {
            return res;
        }
    }

    // actually do the import
    res = import_music_xmlfrom_buffer(score, name, data, configuration);
    //LOGD("res %d", static_cast<int>(res));
    return res;
}

//---------------------------------------------------------
//   importMusicXml
//    return Err::File* errors
//---------------------------------------------------------

Err import_music_xml(MasterScore *score, const loia::String &name, bool force_mode, const MusicXmlConfiguration &configuration) {
    ScoreLoad sl; // suppress warnings for undo push/pop

    if (!io::file_system()->exists(name)) {
        return Err::FILE_NOT_FOUND;
    }

    const auto data = io::file_system()->read_file(name);
    if (!data) {
        LOGE() << "could not open MusicXML file: " << name;
        return Err::FILE_OPEN_ERROR;
    }

    // and import it
    return do_validate_and_import(score, name, *data, force_mode, configuration);
}

//---------------------------------------------------------
//   importCompressedMusicXml
//    return false on error
//---------------------------------------------------------

/**
 Import compressed MusicXML file \a name into the Score.
 */

Err import_compressed_music_xml(MasterScore *score, const loia::String &name, bool force_mode, const MusicXmlConfiguration &configuration) {
    if (!io::file_system()->exists(name)) {
        return Err::FILE_NOT_FOUND;
    }

    // extract the root file
    loia::Vec<loia::u8> data;
    if (!extract_rootfile(name, data)) {
        return Err::FILE_BAD_FORMAT; // appropriate error message has been printed by extractRootfile
    }

    // and import it
    return do_validate_and_import(score, name, data, force_mode, configuration);
}
} // namespace mu::iex::musicxml
