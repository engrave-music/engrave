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
#include "musicxmlconfiguration.h"

using namespace mu::iex::musicxml;

void MusicXmlConfiguration::init() {
    import_breaks_ = true;
    import_layout_ = true;
    export_layout_ = true;
    export_mu3_compat_ = false;
    export_breaks_type_ = MusicXmlExportBreaksType::ALL;
    export_invisible_elements_ = false;
    need_use_default_font_ = false;
    need_ask_about_applying_new_style_ = true;
    infer_text_type_ = false;
}

bool MusicXmlConfiguration::import_breaks() const { return import_breaks_; }

void MusicXmlConfiguration::set_import_breaks(bool value) { import_breaks_ = value; }

bool MusicXmlConfiguration::import_layout() const { return import_layout_; }

void MusicXmlConfiguration::set_import_layout(bool value) { import_layout_ = value; }

bool MusicXmlConfiguration::export_layout() const { return export_layout_; }

void MusicXmlConfiguration::set_export_layout(bool value) { export_layout_ = value; }

bool MusicXmlConfiguration::export_mu3_compat() const { return export_mu3_compat_; }

void MusicXmlConfiguration::set_export_mu3_compat(bool value) { export_mu3_compat_ = value; }

MusicXmlConfiguration::MusicXmlExportBreaksType MusicXmlConfiguration::export_breaks_type() const { return export_breaks_type_; }

void MusicXmlConfiguration::set_export_breaks_type(MusicXmlExportBreaksType breaks_type) { export_breaks_type_ = breaks_type; }

bool MusicXmlConfiguration::export_invisible_elements() const { return export_invisible_elements_; }

void MusicXmlConfiguration::set_export_invisible_elements(bool value) { export_invisible_elements_ = value; }

bool MusicXmlConfiguration::need_use_default_font() const {
    if (need_use_default_font_override_.has_value()) {
        return need_use_default_font_override_.value();
    }

    return need_use_default_font_;
}

void MusicXmlConfiguration::set_need_use_default_font(bool value) { need_use_default_font_ = value; }

void MusicXmlConfiguration::set_need_use_default_font_override(loia::Optional<bool> value) { need_use_default_font_override_ = value; }

bool MusicXmlConfiguration::need_ask_about_applying_new_style() const { return need_ask_about_applying_new_style_; }

void MusicXmlConfiguration::set_need_ask_about_applying_new_style(bool value) { need_ask_about_applying_new_style_ = value; }

bool MusicXmlConfiguration::infer_text_type() const {
    if (infer_text_type_override_.has_value()) {
        return infer_text_type_override_.value();
    }

    return infer_text_type_;
}

void MusicXmlConfiguration::set_infer_text_type(bool value) { infer_text_type_ = value; }

void MusicXmlConfiguration::set_infer_text_type_override(loia::Optional<bool> value) { infer_text_type_override_ = value; }
