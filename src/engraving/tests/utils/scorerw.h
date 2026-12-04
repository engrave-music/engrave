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

#ifndef MU_ENGRAVING_SCORERW_H
#define MU_ENGRAVING_SCORERW_H

#include <loia/span.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "engraving/dom/masterscore.h"
#include "engraving/engravingerrors.h"

namespace mu::engraving {
struct ScoreRW {
    ScoreRW() = default;

    static void set_root_path(const loia::String &path);
    static loia::String root_path();

    // The engine services the test scores are built with; the test environment
    // sets them for the lifetime of its engine context.
    static void set_services(const EngravingServices *services);
    static const EngravingServices &services();

    using ImportFunc = Err (*)(MasterScore *score, loia::StrView path);
    using ExportFunc = Err (*)(Score *score, loia::StrView path);

    static MasterScore *read_score(const loia::String &path, bool is_absolute_path = false, ImportFunc import_func = nullptr);
    // Save names are file names, not paths: a relative name resolves into a private
    // scratch directory (created on first use, removed by clear_scratch()) so tests
    // never write into the working directory. An absolute name is used as given.
    static bool save_score(Score *score, const loia::String &name);
    // Explicit source-snapshot serialization: deliberately does not request geometry.
    static bool save_source_score(Score *score, const loia::String &name);
    static bool save_score(Score *score, const loia::String &name, ExportFunc export_func);
    static loia::Vec<loia::u8> write_element(const EngravingItem *element);
    static EngravingItem *write_read_element(EngravingItem *element);
    static bool save_mime_data(loia::Span<const loia::u8> mime_data, const loia::String &save_name);

    // The path a save name resolves to; callers that read a saved file back use this.
    static loia::String scratch_path(const loia::String &name);
    // Removes the scratch directory and everything under it; the next save recreates it.
    static void clear_scratch();

private:
    static loia::String root_path_;
    static const EngravingServices *services_;
};
} // namespace mu::engraving

#endif // MU_ENGRAVING_SCORERW_H
