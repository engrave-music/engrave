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

using namespace engrave::io::musicxml;

bool MusicXmlConfiguration::import_breaks() const { return import_breaks_; }

bool MusicXmlConfiguration::import_layout() const { return import_layout_; }

bool MusicXmlConfiguration::export_layout() const { return export_layout_; }

bool MusicXmlConfiguration::export_mu3_compat() const { return export_mu3_compat_; }

MusicXmlConfiguration::MusicXmlExportBreaksType MusicXmlConfiguration::export_breaks_type() const { return export_breaks_type_; }

bool MusicXmlConfiguration::export_invisible_elements() const { return export_invisible_elements_; }

bool MusicXmlConfiguration::need_use_default_font() const { return need_use_default_font_; }

bool MusicXmlConfiguration::infer_text_type() const {
    if (infer_text_type_override_.has_value()) {
        return infer_text_type_override_.value();
    }

    return infer_text_type_;
}

void MusicXmlConfiguration::set_infer_text_type_override(loia::Optional<bool> value) { infer_text_type_override_ = value; }
