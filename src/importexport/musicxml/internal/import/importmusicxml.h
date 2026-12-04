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

#include <loia/span.h>
#include <loia/types.h>

#include "engraving/engravingerrors.h"
#include "types/string.h"

namespace mu::engraving {
struct MasterScore;
struct Score;
} // namespace mu::engraving

namespace mu::iex::musicxml {
struct MusicXmlConfiguration;

engraving::Err import_music_xmlfrom_buffer(engraving::Score *score, const muse::String &, loia::Span<const loia::u8> data,
                                           const MusicXmlConfiguration &configuration);
engraving::Err import_compressed_music_xml(engraving::MasterScore *score, const muse::String &name, bool force_mode,
                                           const MusicXmlConfiguration &configuration);
engraving::Err import_music_xml(engraving::MasterScore *score, const muse::String &name, bool force_mode,
                                const MusicXmlConfiguration &configuration);
} // namespace mu::iex::musicxml
