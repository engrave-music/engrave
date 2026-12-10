// SPDX-License-Identifier: GPL-3.0-only
// MuseScore-Studio-CLA-applies
// Copyright (C) 2021-2024 MuseScore Limited and others
export module engrave.iex.musicxml:config;

import loia;

export namespace mu::iex::musicxml {
struct MusicXmlConfiguration {
    enum class MusicXmlExportBreaksType { ALL, MANUAL, NO };

    void init();

    bool import_breaks() const;
    void set_import_breaks(bool value);

    bool import_layout() const;
    void set_import_layout(bool value);

    bool export_layout() const;
    void set_export_layout(bool value);

    bool export_mu3_compat() const;
    void set_export_mu3_compat(bool value);

    MusicXmlExportBreaksType export_breaks_type() const;
    void set_export_breaks_type(MusicXmlExportBreaksType breaks_type);

    bool export_invisible_elements() const;
    void set_export_invisible_elements(bool value);

    bool need_use_default_font() const;
    void set_need_use_default_font(bool value);
    void set_need_use_default_font_override(loia::Optional<bool> value);

    bool need_ask_about_applying_new_style() const;
    void set_need_ask_about_applying_new_style(bool value);

    bool infer_text_type() const;
    void set_infer_text_type(bool value);
    void set_infer_text_type_override(loia::Optional<bool> value);

private:
    bool import_breaks_ = true;
    bool import_layout_ = true;
    bool export_layout_ = true;
    bool export_mu3_compat_ = false;
    MusicXmlExportBreaksType export_breaks_type_ = MusicXmlExportBreaksType::ALL;
    bool export_invisible_elements_ = false;
    bool need_use_default_font_ = false;
    bool need_ask_about_applying_new_style_ = true;
    bool infer_text_type_ = false;
    loia::Optional<bool> need_use_default_font_override_;
    loia::Optional<bool> infer_text_type_override_;
};
} // namespace mu::iex::musicxml
