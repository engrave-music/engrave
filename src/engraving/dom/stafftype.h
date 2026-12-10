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

#include <loia/array.h>
#include <loia/string.h>
#include <loia/vec.h>

#include "../style/sid.h"
#include "../types/types.h"
#include "draw/types/font.h"
#include "stafflabel.h"

namespace mu::engraving {
struct Chord;
struct ChordRest;
struct MStyle;
struct Score;
struct Staff;

//---------------------------------------------------------
//   TablatureFont
//---------------------------------------------------------

inline constexpr int num_of_digitfrets = 100;       // the max fret number which can be rendered with numbers
inline constexpr int num_of_letterfrets = 17;       // the max fret number which can be rendered with letters
inline constexpr int num_of_bassstring_slashes = 5; // the max number of slashes supported for French bass strings notation
                                                    // (currently, only 3 slashes are used at most; another two are
                                                    // foreseen for future customizability)

// default values for 'grid'-like beaming to use with value symbols in stemless TAB
inline constexpr Spatium grid_beam_def_width = 0.25_sp; // all values in sp
inline constexpr Spatium grid_stem_def_height = 1.75_sp;
inline constexpr Spatium grid_stem_def_width = 0.125_sp;

struct TablatureFretFont {
    TablatureFretFont();

    loia::String family;                                                              // the family of the physical font to use
    loia::String display_name;                                                        // the name to display to the user
    double def_size = 9.0;                                                            // the default size of the font
    double def_y_offset = 0.0;                                                        // the default Y displacement
    char32_t x_char = U'X';                                                           // the char to use for 'x'
    loia::Array<loia::String, ::mu::engraving::num_of_bassstring_slashes> slash_char; // the char used to draw one or more '/' symbols
    loia::Array<loia::String, ::mu::engraving::num_of_digitfrets> display_digit;      // the string to draw for digit frets
    loia::Array<char32_t, ::mu::engraving::num_of_letterfrets> display_letter;        // the char to use for letter frets
};

enum class TabVal : char {
    VAL_LONGA = 0,
    VAL_BREVIS,
    VAL_SEMIBREVIS,
    VAL_MINIMA,
    VAL_SEMIMINIMA,
    VAL_FUSA,
    VAL_SEMIFUSA,
    VAL_32,
    VAL_64,
    VAL_128,
    VAL_256,
    VAL_512,
    VAL_1024,
    NUM_OF
};

enum class TablatureMinimStyle : char {
    NONE = 0, // do not draw half notes at all
    SHORTER,  // draw half notes with a shorter stem
    SLASHED   // draw half notes with stem with two slashes
};

enum class TablatureSymbolRepeat : char {
    NEVER = 0, // never repeat the same duration symbol
    SYSTEM,    // repeat at the beginning of a new system
    MEASURE,   // repeat at the beginning of a new measure
    ALWAYS     // always repeat
};

struct TablatureDurationFont {
    TablatureDurationFont();

    loia::String family;                                              // the family of the physical font to use
    loia::String display_name;                                        // the name to display to the user
    double def_size = 15.0;                                           // the default size of the font
    double def_y_offset = 0.0;                                        // the default Y displacement
    Spatium grid_beam_width = ::mu::engraving::grid_beam_def_width;   // the width of the 'grid'-style beam (in sp)
    Spatium grid_stem_height = ::mu::engraving::grid_stem_def_height; // the height of the 'grid'-style stem (in sp)
    Spatium grid_stem_width = ::mu::engraving::grid_stem_def_width;   // the width of the 'grid'-style stem (in sp)
    // the note value with no beaming in 'grid'-style beaming
    DurationType zero_beam_level = DurationType::V_QUARTER;
    char32_t display_dot = U'l';                 // the char to use to draw a dot
    char32_t display_value[int(TabVal::NUM_OF)]; // the char to use to draw a duration value
};

enum class ShowTiedFret : unsigned char {
    TIE_AND_FRET,
    TIE,
    NONE,
};

enum class ParenthesizeTiedFret : unsigned char {
    START_OF_SYSTEM,
    START_OF_MEASURE,
    NEVER,
};

//---------------------------------------------------------
//   StaffType
//---------------------------------------------------------

struct StaffType {
private:
    // The default color of a new staff type, set by initStaffTypes().
    static Color s_default_color;

public:
    StaffType();

    StaffType(StaffGroup sg, StaffTypes staff_type, int lines, int stp_off, double line_dist, bool gen_clef, bool show_bar_lines,
              bool stemless, bool gen_time_sig, bool gen_key_sig, bool show_ledger_liness, bool invisible, const Color &color);

    StaffType(StaffGroup sg, StaffTypes staff_type, int lines, int stp_off, double line_dist, bool gen_clef, bool show_bar_lines,
              bool stemless, bool gen_timesig, bool invisible, const Color &color, const loia::String &dur_font_name, double gen_dur,
              bool fret_font_use_text_style, const loia::String &fret_font_name, TablatureSymbolRepeat sym_repeat, bool lines_through,
              TablatureMinimStyle minim_style, bool on_lines, bool show_rests, bool stems_down, bool stem_through, bool upside_down,
              bool show_tab_fingering, bool use_numbers, bool show_back_tied);

    StaffType(const StaffType &) = default;
    StaffType &operator=(const StaffType &) = default;
    StaffType(StaffType &&) noexcept = default;
    StaffType &operator=(StaffType &&) noexcept = default;
    ~StaffType() = default;

    bool operator==(const StaffType &) const;

    const MStyle &style() const;

    inline const Score *score() const { return score_; }

    inline StaffGroup group() const { return group_; }

    inline void set_group(StaffGroup g) { group_ = g; }

    StaffTypes type() const;

    inline void set_type(StaffTypes type) { staff_type_ = type; }

    loia::String xml_name() const;

    inline const StaffLabel &staff_label() const { return staff_label_; }

    inline StaffLabel &staff_label() { return staff_label_; }

    inline const loia::String &long_name() const { return staff_label_.long_name(); }

    inline const loia::String &short_name() const { return staff_label_.short_name(); }

    inline void set_long_name(const loia::String &s) { staff_label_.set_long_name(s); }

    inline void set_short_name(const loia::String &s) { staff_label_.set_short_name(s); }

    inline void set_lines(int val) { lines_ = val; }

    inline int lines() const { return lines_; }

    int middle_line() const;
    int bottom_line() const;

    inline void set_step_offset(int v) { step_offset_ = v; }

    inline int step_offset() const { return step_offset_; }

    inline void set_line_distance(const Spatium &val) { line_distance_ = val; }

    inline Spatium line_distance() const { return line_distance_; }

    inline void set_gen_clef(bool val) { gen_clef_ = val; }

    inline bool gen_clef() const { return gen_clef_; }

    inline void set_show_barlines(bool val) { show_barlines_ = val; }

    inline bool show_barlines() const { return show_barlines_; }

    inline double user_mag() const { return user_mag_; }

    inline bool is_small() const { return small_; }

    inline bool invisible() const { return invisible_; }

    inline const Color &color() const { return color_; }

    inline void set_user_mag(double val) { user_mag_ = val; }

    inline void set_small(bool val) { small_ = val; }

    inline void set_invisible(bool val) { invisible_ = val; }

    inline void set_color(const Color &val) { color_ = val; }

    inline Spatium yoffset() const { return yoffset_; }

    inline void set_yoffset(Spatium val) { yoffset_ = val; }

    double spatium() const;

    inline void set_stemless(bool val) { stemless_ = val; }

    inline bool stemless() const { return stemless_; }

    inline bool gen_timesig() const { return gen_timesig_; }

    inline void set_gen_timesig(bool val) { gen_timesig_ = val; }

    // static function to deal with presets
    static const StaffType *get_default_preset(StaffGroup grp);
    static const StaffType *preset(StaffTypes idx);
    static const StaffType *preset_from_xml_name(const loia::String &xml_name);

    inline void set_gen_keysig(bool val) { gen_keysig_ = val; }

    inline bool gen_keysig() const { return gen_keysig_; }

    inline void set_show_ledger_lines(bool val) { show_ledger_lines_ = val; }

    inline bool show_ledger_lines() const { return show_ledger_lines_; }

    inline void set_note_head_scheme(NoteHeadScheme s) { note_head_scheme_ = s; }

    inline NoteHeadScheme note_head_scheme() const { return note_head_scheme_; }

    inline void set_instrument_label_visibility(InstrumentLabelVisibility v) { instrument_label_visibility_ = v; }

    inline InstrumentLabelVisibility instrument_label_visibility() const { return instrument_label_visibility_; }

    loia::String fret_string(int fret, int string, bool dead_note) const; // returns a string with the text for fret
    loia::String duration_string(DurationType type, int dots) const;

    // functions to cope with historic TAB's peculiarities, like upside-down, bass string notations
    int phys_string_to_visual(int strg) const;       // return the string in visual order from physical string
    int visual_string_to_phys(int line) const;       // return the string in physical order from visual string
    Spatium phys_string_to_y_offset(int strg) const; // return the string Y offset (in sp, chord-relative)
    loia::String tab_bass_string_prefix(int strg,
                                        bool *has_fret) const; // return a string with the prefix, if any, identifying a bass string
    int num_of_tab_ledger_lines(int string) const;

    // properties getters (some getters require updated metrics)
    double duration_box_h() const;
    double duration_box_y() const;

    inline const muse::draw::Font &duration_font() const { return duration_font_; }

    inline const TablatureDurationFont &tab_duration_font() const { return duration_fonts_[duration_font_idx_]; }

    inline const loia::String &duration_font_name() const { return duration_fonts_[duration_font_idx_].display_name; }

    inline double duration_font_size() const { return duration_font_size_; }

    inline double duration_font_user_y() const { return duration_font_user_y_; }

    double duration_font_y_offset() const;

    inline double duration_grid_y_offset() const { return duration_grid_y_offset_; }

    inline double fret_box_h() const { return fret_box_h_; }

    inline double dead_fret_box_h() const { return dead_fret_box_h_; }

    double fret_box_y() const;
    double dead_fret_box_y() const;

    // 2 methods to return the size of a box masking lines under a fret mark
    double fret_mask_h() const;
    double fret_mask_y() const;

    inline const muse::draw::Font &fret_font() const { return fret_font_; }

    inline const loia::String fret_font_name() const { return fret_font_info_.display_name; }

    inline double fret_font_size() const { return fret_font_size_; }

    inline double fret_font_user_y() const { return fret_font_user_y_; }

    double fret_font_y_offset() const;

    inline bool gen_durations() const { return gen_durations_; }

    inline bool lines_through() const { return lines_through_; }

    inline TablatureMinimStyle minim_style() const { return minim_style_; }

    inline TablatureSymbolRepeat sym_repeat() const { return sym_repeat_; }

    inline bool on_lines() const { return on_lines_; }

    inline bool show_rests() const { return show_rests_; }

    inline bool stems_down() const { return stems_down_; }

    inline bool stem_through() const { return stems_through_; }

    inline bool upside_down() const { return upside_down_; }

    inline bool show_tab_fingering() const { return show_tab_fingering_; }

    inline bool use_numbers() const { return use_numbers_; }

    inline bool show_back_tied() const { return show_back_tied_; }

    inline bool fret_use_text_style() const { return fret_use_text_style_; }

    inline TextStyleType fret_text_style() const { return fret_text_style_; }

    inline loia::usize fret_preset_idx() const { return fret_preset_idx_; }

    // properties setters (setting some props invalidates metrics)
    void set_duration_font_name(const loia::String &);
    void set_duration_font_size(double);

    inline void set_duration_font_user_y(double val) { duration_font_user_y_ = val; }

    void set_fret_font_size(double);

    inline void set_fret_font_user_y(double val) { fret_font_user_y_ = val; }

    inline void set_gen_durations(bool val) { gen_durations_ = val; }

    inline void set_lines_through(bool val) { lines_through_ = val; }

    inline void set_minim_style(TablatureMinimStyle val) { minim_style_ = val; }

    inline void set_symbol_repeat(TablatureSymbolRepeat val) { sym_repeat_ = val; }

    void set_on_lines(bool);

    inline void set_show_rests(bool val) { show_rests_ = val; }

    inline void set_stems_down(bool val) { stems_down_ = val; }

    inline void set_stems_through(bool val) { stems_through_ = val; }

    inline void set_upside_down(bool val) { upside_down_ = val; }

    inline void set_show_tab_fingering(bool val) { show_tab_fingering_ = val; }

    void set_use_numbers(bool val);

    inline void set_show_back_tied(bool val) { show_back_tied_ = val; }

    void set_score(Score *score);

    inline void set_fret_use_text_style(bool val) { fret_use_text_style_ = val; }

    void set_fret_text_style(const TextStyleType &val);
    void set_fret_preset_idx(loia::usize idx);
    void set_fret_preset(const loia::String &str);
    void set_jianpu_text_style(const TextStyleType &val);
    void set_jianpu_font_size(double val);

    inline TextStyleType jianpu_text_style() const { return jianpu_text_style_; }

    inline const muse::draw::Font &jianpu_font() const { return jianpu_font_; }

    inline double jianpu_font_size() const { return jianpu_font_size_; }

    inline double jianpu_box_h() const { return jianpu_box_h_; }

    inline bool is_tab_staff() const { return group_ == StaffGroup::TAB; }

    inline bool is_jianpu_staff() const { return group_ == StaffGroup::JIANPU; }

    inline bool is_drum_staff() const { return group_ == StaffGroup::PERCUSSION; }

    bool is_simple_tab_staff() const;
    bool is_common_tab_staff() const;
    bool is_hidden_element_on_tab(Sid common_tab_style, Sid simple_tab_style) const;

    void style_changed();

    // static functions for font config files
    static loia::Vec<loia::String> tab_font_names(bool b_duration);
    static bool tab_font_data(bool b_duration, loia::usize n_idx, double &p_size, double &p_y_off);

    static void init_staff_types(const Color &default_color);

    static inline const loia::Vec<StaffType> &presets() { return presets_; }

private:

    Score *score_ = nullptr;

    double default_spatium() const;
    void set_duration_metrics();
    void set_fret_metrics();
    void set_jianpu_metrics();

    static void init_tab_fonts();

    StaffGroup group_ = StaffGroup::STANDARD;

    StaffTypes staff_type_ = StaffTypes::STANDARD;

    StaffLabel staff_label_;

    double user_mag_ = 1.0; // allowed 0.1 - 10.0
    Spatium yoffset_;
    bool small_ = false;
    bool invisible_ = false;
    Color color_;

    int lines_ = 5;
    int step_offset_ = 0;
    Spatium line_distance_ = 1_sp;

    bool show_barlines_ = true;
    bool show_ledger_lines_ = true;
    bool stemless_ = false; // do not show stems

    bool gen_clef_ = true;    // create clef at beginning of system
    bool gen_timesig_ = true; // whether time signature is shown or not
    bool gen_keysig_ = true;  // create key signature at beginning of system

    // Standard: configurable properties
    NoteHeadScheme note_head_scheme_ = NoteHeadScheme::HEAD_NORMAL;
    InstrumentLabelVisibility instrument_label_visibility_ = InstrumentLabelVisibility::AUTO;

    // TAB: configurable propertiesm
    double duration_font_size_ = 15.0;  // the size (in points) for the duration symbol font
    double duration_font_user_y_ = 0.0; // the vertical offset (spatium units) for the duration symb. font
    // user configurable
    double fret_font_size_ = 10.0;  // the size (in points) for the fret marks font
    double fret_font_user_y_ = 0.0; // additional vert. offset of fret marks with respect to
    // the string line (spatium unit); user configurable
    bool gen_durations_ = false;                                  // whether duration symbols are drawn or not
    bool lines_through_ = false;                                  // whether lines for strings and stems may pass through fret marks or not
    TablatureMinimStyle minim_style_ = TablatureMinimStyle::NONE; // how to draw minim stems (stem-and-beam durations only)
    TablatureSymbolRepeat sym_repeat_ = TablatureSymbolRepeat::NEVER; // if and when to repeat the same duration symbol
    bool on_lines_ = true;                                            // whether fret marks are drawn on the string lines or between them
    bool show_rests_ = false;                                         // whether to draw rests or not
    bool stems_down_ = true;                                          // stems are drawn downward (stem-and-beam durations only)
    bool stems_through_ = true;       // stems are drawn through the staff rather than beside it (stem-and-beam durations only)
    bool upside_down_ = false;        // whether lines are drawn with highest string at top (false) or at bottom (true)
    bool show_tab_fingering_ = false; // Allow fingering in tablature staff (true) or not (false)
    bool use_numbers_ = true;         // true: use numbers ('0' - ...) for frets | false: use letters ('a' - ...)
    bool show_back_tied_ = true;      // whether back-tied notes are shown or not

    // TAB: internally managed variables
    // Note: values in RASTER UNITS are independent from score scaling and
    //    must be multiplied by magS() to be used in contexts using sp units
    double duration_box_h_ = 0.0;
    double duration_box_y_ = 0.0;       // the height and the y rect.coord. (relative to staff top line)
                                        // of a box bounding all duration symbols (raster units) internally computed:
                                        // depends upon _onString and the metrics of the duration font
    muse::draw::Font duration_font_;    // font used to draw dur. symbols; cached for efficiency
    loia::usize duration_font_idx_ = 0; // the index of current dur. font in dur. font array
    double duration_y_offset_ = 0.0;    // the vertical offset to draw duration symbols with respect to the
    // string lines (raster units); internally computed: depends upon _onString and duration font
    double duration_grid_y_offset_ = 0.0; // the vertical offset to draw the bottom of duration grid with respect to the
    // string lines (raster units); internally computed: depends upon _onstring and duration font
    double fret_box_h_ = 0.0;
    double fret_box_y_ = 0.0; // the height and the y rect.coord. (relative to staff line)
    double dead_fret_box_h_ = 0.0;
    double dead_fret_box_y_ = 0.0;
    // of a box bounding all fret characters (raster units) internally computed:
    // depends upon _onString, _useNumbers and the metrics of the fret font
    bool fret_use_text_style_ = false;
    TextStyleType fret_text_style_ = TextStyleType::TAB_FRET_NUMBER;

    // JIANPU: font and digit box height, derived from the text style once a score supplies the style.
    TextStyleType jianpu_text_style_ = TextStyleType::JIANPU_NUMBER;
    muse::draw::Font jianpu_font_;
    double jianpu_font_size_ = 9.0; // points
    double jianpu_box_h_ = 0.0;     // raster units
    muse::draw::Font fret_font_;    // font used to draw fret marks; cached for efficiency
    TablatureFretFont fret_font_info_;
    loia::usize fret_preset_idx_ = 0; // the index of current fret font in fret font array
    double fret_y_offset_ = 0.0;      // the vertical offset to draw fret marks with respect to the string lines;
    double dead_fret_y_offset_ = 0.0;
    // (raster units); internally computed: depends upon _onString, _useNumbers
    // and the metrics of the fret font

    // the array of configured fonts
    static loia::Vec<TablatureFretFont> fret_fonts_;
    static loia::Vec<TablatureDurationFont> duration_fonts_;
    static loia::Vec<StaffType> presets_;
};
} // namespace mu::engraving
