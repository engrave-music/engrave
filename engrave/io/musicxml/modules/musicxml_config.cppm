// SPDX-License-Identifier: GPL-3.0-only
// MuseScore-Studio-CLA-applies
// Copyright (C) 2021-2024 MuseScore Limited and others
export module engrave.iex.musicxml:config;

import loia;

export namespace engrave::io::musicxml {
struct MusicXmlConfiguration {
    enum class MusicXmlExportBreaksType { ALL, MANUAL, NO };

    bool import_breaks() const;
    bool import_layout() const;
    bool export_layout() const;
    bool export_mu3_compat() const;
    MusicXmlExportBreaksType export_breaks_type() const;
    bool export_invisible_elements() const;
    bool need_use_default_font() const;
    bool infer_text_type() const;
    // Test override for infer_text_type(); nullopt restores the default.
    void set_infer_text_type_override(loia::Optional<bool> value);

private:
    bool import_breaks_ = true;
    bool import_layout_ = true;
    bool export_layout_ = true;
    bool export_mu3_compat_ = false;
    MusicXmlExportBreaksType export_breaks_type_ = MusicXmlExportBreaksType::ALL;
    bool export_invisible_elements_ = false;
    bool need_use_default_font_ = false;
    bool infer_text_type_ = false;
    loia::Optional<bool> infer_text_type_override_;
};
} // namespace engrave::io::musicxml
