module engrave.engraving.rw;

import loia;
import engrave;
import engrave.testing;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import engrave.engraving.dom;

/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

using namespace mu::engraving::rw;

loia::HashMap<loia::String, HarmonyToDiagramReader::FretDiagramInfo> HarmonyToDiagramReader::read(XmlReader &reader) {
    loia::HashMap<loia::String, HarmonyToDiagramReader::FretDiagramInfo> result;

    while (reader.read_next_start_element()) {
        if (reader.name() != "Data") {
            break;
        }

        while (reader.read_next_start_element()) {
            if (reader.name() == "HarmonyToDiagram") {
                loia::String harmony;
                loia::String diagram;
                loia::String pattern;
                while (reader.read_next_start_element()) {
                    if (reader.name() == "Harmony") {
                        while (reader.read_next_start_element()) {
                            if (reader.name() == "name") {
                                harmony = reader.read_text();
                            } else {
                                reader.unknown();
                            }
                        }
                    } else if (reader.name() == "FretDiagram") {
                        diagram = reader.read_body();
                        reader.skip_current_element();
                    } else if (reader.name() == "pattern") {
                        pattern = reader.read_text();
                    } else {
                        reader.unknown();
                    }
                }

                if (!harmony.empty() && !diagram.empty()) {
                    result.insert({loia::move(harmony), {loia::move(diagram), loia::move(pattern)}});
                }
            } else {
                reader.unknown();
            }
        }
    }

    return result;
}
