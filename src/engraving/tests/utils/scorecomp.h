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
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "engrave/src/runtime/resource_filesystem.h"
#include "engraving/dom/score.h"

namespace mu::engraving {
struct ScoreComp {
    static loia::Vec<loia::u8> canonical_ids(loia::Span<const loia::u8> xml);
    static bool save_compare_score(Score *, const loia::String &save_name, const loia::String &compare_with_local_path);
    static bool save_compare_mime_data(loia::Span<const loia::u8> mime_data, const loia::String &save_name,
                                       const loia::String &compare_with_local_path);
    static bool compare_files(const loia::String &full_path1, const loia::String &full_path2);
};
} // namespace mu::engraving
