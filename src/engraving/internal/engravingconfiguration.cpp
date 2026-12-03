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
#include "engravingconfiguration.h"

#include <cstdlib>
#include <cstring>

#include "dom/mscore.h"
#include "draw/types/color.h"

using namespace mu;
using namespace muse;
using namespace muse::draw;
using namespace mu::engraving;

namespace {
const Color k_default_displayed_inverted_color = "#CBCBCD";
const Color k_default_formatting_color = "#C31989";
const Color k_default_frame_color = "#A0A0A4";
const Color k_default_score_grey_color = "#A0A0A4";
const Color k_default_invisible_color = "#808080";
const Color k_default_unlinked_color = "#FF9300";

loia::Array<Color, ::mu::engraving::voices + 1> default_voice_colors() {
    static_assert(::mu::engraving::voices + 1 == 5);
    return {
        Color("#0065BF"), Color("#007F00"), Color("#C53F00"), Color("#C31989"),
        Color("#6038FC"), // "all voices"
    };
}
} // namespace

EngravingConfiguration::EngravingConfiguration()
    : cached_displayed_default_color_(Color::black), cached_inverted_displayed_default_color_(k_default_displayed_inverted_color),
      voice_colors_(default_voice_colors()), formatting_color_(k_default_formatting_color), frame_color_(k_default_frame_color),
      score_grey_color_(k_default_score_grey_color), invisible_color_(k_default_invisible_color),
      unlinked_color_(k_default_unlinked_color) {}

void EngravingConfiguration::init() {
    default_style_file_path_ = muse::io::PathT();
    part_style_file_path_ = muse::io::PathT();
    cached_displayed_default_color_ = default_color();
    cached_inverted_displayed_default_color_ = k_default_displayed_inverted_color;
    voice_colors_ = default_voice_colors();
    dynamics_apply_to_all_voices_ = true;
    auto_update_fretboard_diagrams_ = true;
    formatting_color_ = k_default_formatting_color;
    frame_color_ = k_default_frame_color;
    score_grey_color_ = k_default_score_grey_color;
    invisible_color_ = k_default_invisible_color;
    unlinked_color_ = k_default_unlinked_color;
}

muse::io::PathT EngravingConfiguration::app_data_path() const {
    // The engine has no application data directory.
    return muse::io::PathT();
}

muse::io::PathT EngravingConfiguration::default_style_file_path() const { return default_style_file_path_; }

void EngravingConfiguration::set_default_style_file_path(const muse::io::PathT &path) { default_style_file_path_ = path; }

muse::io::PathT EngravingConfiguration::part_style_file_path() const { return part_style_file_path_; }

void EngravingConfiguration::set_part_style_file_path(const muse::io::PathT &path) { part_style_file_path_ = path; }

static bool default_page_size_is_letter() {
    // try PAPERSIZE environment variable
    const char *papersize = getenv("PAPERSIZE");
    if (papersize) {
        return strcmp(papersize, "letter") == 0;
    }
    return false;
}

SizeF EngravingConfiguration::default_page_size() const {
    // Needs to be determined only once, therefore static
    static SizeF size = default_page_size_is_letter() ? SizeF(8.5, 11.0) : SizeF(210.0 / 25.4, 297.0 / 25.4);

    return size;
}

bool EngravingConfiguration::can_layout_icons() const { return false; }

muse::String EngravingConfiguration::icons_font_family() const { return String(); }

Color EngravingConfiguration::default_color() const { return Color::black; }

Color EngravingConfiguration::displayed_default_color(bool inverted) const {
    if (inverted) {
        return cached_inverted_displayed_default_color_;
    }
    return cached_displayed_default_color_;
}

void EngravingConfiguration::set_displayed_default_color(Color color, bool inverted) {
    if (inverted) {
        cached_inverted_displayed_default_color_ = color;
    } else {
        cached_displayed_default_color_ = color;
    }
}

void EngravingConfiguration::reset_displayed_default_colors() {
    cached_displayed_default_color_ = default_color();
    cached_inverted_displayed_default_color_ = k_default_displayed_inverted_color;
}

Color EngravingConfiguration::indicator_icon_inverted_selection_color() const {
    Color color = voice_color(0);
    color.apply_tint(0.35f);
    return color;
}

Color EngravingConfiguration::warning_color() const { return "#808000"; }

Color EngravingConfiguration::warning_selected_color() const { return "#565600"; }

Color EngravingConfiguration::critical_color() const { return Color::red_color; }

Color EngravingConfiguration::critical_background_color() const { return Color::red_color; }

Color EngravingConfiguration::critical_selected_color() const { return "#8B0000"; }

Color EngravingConfiguration::thumbnail_background_color() const { return Color::white; }

Color EngravingConfiguration::note_background_color() const { return Color::white; }

Color EngravingConfiguration::font_primary_color() const { return Color::black; }

Color EngravingConfiguration::voice_color(voice_idx_t voice_idx) const { return voice_colors_[voice_idx]; }

Color EngravingConfiguration::selection_color(voice_idx_t voice, bool item_visible, bool item_is_unlinked_from_score) const {
    Color color = item_is_unlinked_from_score ? unlinked_color() : voice_colors_[voice];

    if (item_visible) {
        return color;
    }

    constexpr float tint = .6f; // Between 0 and 1. Higher means lighter, lower means darker

    color.apply_tint(tint);

    return color;
}

void EngravingConfiguration::set_selection_color(voice_idx_t voice_index, Color color) { voice_colors_[voice_index] = color; }

Color EngravingConfiguration::highlight_selection_color(voice_idx_t voice) const {
    Color color = selection_color(voice);
    color.apply_tint(0.35f);
    return color;
}

bool EngravingConfiguration::dynamics_apply_to_all_voices() const { return dynamics_apply_to_all_voices_; }

void EngravingConfiguration::set_dynamics_apply_to_all_voices(bool v) { dynamics_apply_to_all_voices_ = v; }

bool EngravingConfiguration::auto_update_fretboard_diagrams() const { return auto_update_fretboard_diagrams_; }

void EngravingConfiguration::set_auto_update_fretboard_diagrams(bool v) { auto_update_fretboard_diagrams_ = v; }

Color EngravingConfiguration::formatting_color() const { return formatting_color_; }

Color EngravingConfiguration::frame_color() const { return frame_color_; }

Color EngravingConfiguration::score_grey_color() const { return score_grey_color_; }

Color EngravingConfiguration::invisible_color() const { return invisible_color_; }

Color EngravingConfiguration::unlinked_color() const { return unlinked_color_; }

const EngravingConfiguration::DebuggingOptions &EngravingConfiguration::debugging_options() const { return debugging_options_; }

void EngravingConfiguration::set_debugging_options(const DebuggingOptions &options) { debugging_options_ = options; }

bool EngravingConfiguration::allow_reading_images_from_outside_mscz() const { return read_external_images; }

bool EngravingConfiguration::guitar_pro_import_experimental() const {
    // The experimental Guitar Pro import is a desktop preference the engine does not offer.
    return false;
}

bool EngravingConfiguration::negative_frets_allowed() const { return guitar_pro_import_experimental(); }

void EngravingConfiguration::set_guitar_pro_multivoice_enabled(bool multi_voice) { multi_voice_ = multi_voice; }

bool EngravingConfiguration::guitar_pro_multivoice_enabled() const { return multi_voice_; }

bool EngravingConfiguration::min_distance_for_partial_skyline_calculated() const { return guitar_pro_import_experimental(); }

bool EngravingConfiguration::specific_slurs_layout_workaround() const { return guitar_pro_import_experimental(); }

bool EngravingConfiguration::prefer_same_string_for_transpose() const { return false; }

void EngravingConfiguration::set_prefer_same_string_for_transpose(bool /*preferSameString*/) {}

bool EngravingConfiguration::keep_dead_notes_unchanged_on_transpose() const { return false; }
