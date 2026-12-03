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

#include "engraving/types/types.h"
#include "io/path.h"

namespace mu::engraving {
struct EngravingConfiguration {
    bool read_external_images = false;

    EngravingConfiguration();

    void init();

    muse::io::PathT default_style_file_path() const;
    muse::io::PathT part_style_file_path() const;

    SizeF default_page_size() const;

    Color default_color() const;
    Color note_background_color() const;

    bool dynamics_apply_to_all_voices() const;
    bool auto_update_fretboard_diagrams() const;

    bool allow_reading_images_from_outside_mscz() const;

    bool guitar_pro_import_experimental() const;
    bool negative_frets_allowed() const;
    void set_guitar_pro_multivoice_enabled(bool multi_voice);
    bool guitar_pro_multivoice_enabled() const;
    bool specific_slurs_layout_workaround() const;
    bool prefer_same_string_for_transpose() const;
    bool keep_dead_notes_unchanged_on_transpose() const;

private:
    bool multi_voice_ = false;
};
} // namespace mu::engraving
