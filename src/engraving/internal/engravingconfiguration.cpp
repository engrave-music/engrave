module engrave.engraving.dom:impl_engravingconfiguration;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :infra_style;
import :infra_rhythm;
import :infra_harmony;
import :infra_staff;
import :object;
import :item_bases;
import :measure;
import :chord_note;
import :staff;
import :parts;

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

using namespace mu;
using namespace muse;
using namespace muse::draw;
using namespace mu::engraving;

EngravingConfiguration::EngravingConfiguration() = default;

void EngravingConfiguration::init() {}

loia::String EngravingConfiguration::default_style_file_path() const { return {}; }

loia::String EngravingConfiguration::part_style_file_path() const { return {}; }

static bool default_page_size_is_letter() {
    // try PAPERSIZE environment variable
    if (const auto papersize = loia::env::get("PAPERSIZE")) {
        return *papersize == "letter";
    }
    return false;
}

SizeF EngravingConfiguration::default_page_size() const {
    // Needs to be determined only once, therefore static
    static SizeF size = default_page_size_is_letter() ? SizeF(8.5, 11.0) : SizeF(210.0 / 25.4, 297.0 / 25.4);

    return size;
}

Color EngravingConfiguration::default_color() const { return Color::black; }

Color EngravingConfiguration::note_background_color() const { return Color::white; }

bool EngravingConfiguration::dynamics_apply_to_all_voices() const { return true; }

bool EngravingConfiguration::auto_update_fretboard_diagrams() const { return true; }

bool EngravingConfiguration::allow_reading_images_from_outside_mscz() const { return read_external_images; }

bool EngravingConfiguration::guitar_pro_import_experimental() const {
    // The experimental Guitar Pro import is a desktop preference the engine does not offer.
    return false;
}

bool EngravingConfiguration::negative_frets_allowed() const { return guitar_pro_import_experimental(); }

void EngravingConfiguration::set_guitar_pro_multivoice_enabled(bool multi_voice) { multi_voice_ = multi_voice; }

bool EngravingConfiguration::guitar_pro_multivoice_enabled() const { return multi_voice_; }

bool EngravingConfiguration::specific_slurs_layout_workaround() const { return guitar_pro_import_experimental(); }

bool EngravingConfiguration::prefer_same_string_for_transpose() const { return false; }

bool EngravingConfiguration::keep_dead_notes_unchanged_on_transpose() const { return false; }
