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

#include "io/iodevice.h"

namespace mu::engraving {
struct Score;
} // namespace mu::engraving

namespace mu::iex::musicxml {
struct MusicXmlConfiguration;

bool save_mxl(engraving::Score *, muse::io::IODevice *, const MusicXmlConfiguration &configuration);
bool save_mxl(engraving::Score *score, const loia::String &name, const MusicXmlConfiguration &configuration);
bool save_xml(engraving::Score *, muse::io::IODevice *, const MusicXmlConfiguration &configuration);
bool save_xml(engraving::Score *, const loia::String &, const MusicXmlConfiguration &configuration);
} // namespace mu::iex::musicxml
