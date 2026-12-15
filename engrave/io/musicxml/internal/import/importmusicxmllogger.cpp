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

#include "engrave/base/macros/global.h"

module engrave.iex.musicxml;

import :common;

import loia;
import muse.global;

using namespace engrave::base;

namespace engrave::io::musicxml {
//---------------------------------------------------------
//   xmlLocation
//---------------------------------------------------------

static loia::String xml_location(const engrave::base::XmlStreamReader *xmlreader) {
    loia::String loc;
    if (xmlreader) {
        loc = engrave::base::text_ops::arg(" at byte offset %1", loia::usize(xmlreader->byte_offset()));
    }
    return loc;
}

//---------------------------------------------------------
//   logDebugTrace
//---------------------------------------------------------
static void to_xml_log(MusicXmlLogger::Level level, const loia::String &text, const XmlStreamReader *xmlreader) {
    loia::String str;
    switch (level) {
        case MusicXmlLogger::Level::MXML_TRACE: str = "Trace"; break;
        case MusicXmlLogger::Level::MXML_INFO: str = "Info"; break;
        case MusicXmlLogger::Level::MXML_ERROR: str = "Error"; break;
        default: str = "Unknown"; break;
    }

    str += xml_location(xmlreader);
    str += ": ";
    str += text;

    LOGD() << str;
}

//---------------------------------------------------------
//   logDebugTrace
//---------------------------------------------------------

/**
 Log debug (function) trace.
 */

void MusicXmlLogger::log_debug_trace(const loia::String &trace, const engrave::base::XmlStreamReader *xmlreader) {
    if (level_ <= Level::MXML_TRACE) {
        to_xml_log(Level::MXML_TRACE, trace, xmlreader);
    }
}

//---------------------------------------------------------
//   logDebugInfo
//---------------------------------------------------------

/**
 Log debug \a info (non-fatal events relevant for debugging).
 */

void MusicXmlLogger::log_debug_info(const loia::String &info, const XmlStreamReader *xmlreader) {
    if (level_ <= Level::MXML_INFO) {
        to_xml_log(Level::MXML_INFO, info, xmlreader);
    }
}

//---------------------------------------------------------
//   logError
//---------------------------------------------------------

/**
 Log \a error (possibly non-fatal but to be reported to the user anyway).
 */

void MusicXmlLogger::log_error(const loia::String &error, const XmlStreamReader *xmlreader) {
    if (level_ <= Level::MXML_ERROR) {
        to_xml_log(Level::MXML_ERROR, error, xmlreader);
    }
}
} // namespace engrave::io::musicxml
