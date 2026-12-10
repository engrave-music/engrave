// SPDX-License-Identifier: GPL-3.0-only
export module engrave.iex.musicxml;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import engrave.engraving.dom;
import engrave.engraving.rw;

// --- src/importexport/musicxml/internal/export/exportmusicxml.h ---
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

export namespace mu::iex::musicxml {
struct MusicXmlConfiguration;

bool save_mxl(engraving::Score *, muse::io::IODevice *, const MusicXmlConfiguration &configuration);
bool save_mxl(engraving::Score *score, const loia::String &name, const MusicXmlConfiguration &configuration);
bool save_xml(engraving::Score *, muse::io::IODevice *, const MusicXmlConfiguration &configuration);
bool save_xml(engraving::Score *, const loia::String &, const MusicXmlConfiguration &configuration);
} // namespace mu::iex::musicxml

// --- src/importexport/musicxml/internal/import/importmusicxml.h ---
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

export namespace mu::iex::musicxml {
struct MusicXmlConfiguration;

engraving::Err import_music_xmlfrom_buffer(engraving::Score *score, const loia::String &, loia::Span<const loia::u8> data,
                                           const MusicXmlConfiguration &configuration);
engraving::Err import_compressed_music_xml(engraving::MasterScore *score, const loia::String &name, bool force_mode,
                                           const MusicXmlConfiguration &configuration);
engraving::Err import_music_xml(engraving::MasterScore *score, const loia::String &name, bool force_mode,
                                const MusicXmlConfiguration &configuration);
} // namespace mu::iex::musicxml

// --- src/importexport/musicxml/internal/import/importmusicxmllogger.h ---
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

export namespace mu::iex::musicxml {
struct MusicXmlLogger {
    enum class Level : char { MXML_TRACE, MXML_INFO, MXML_ERROR };

    inline MusicXmlLogger() {}

    void log_debug_trace(const loia::String &trace, const muse::XmlStreamReader *xmlreader = 0);
    void log_debug_info(const loia::String &info, const muse::XmlStreamReader *xmlreader = 0);
    void log_error(const loia::String &error, const muse::XmlStreamReader *xmlreader = 0);

    inline void set_logging_level(const Level level) { level_ = level; }
private:
    Level level_ = Level::MXML_INFO;
};
} // namespace mu::iex::musicxml

// --- src/importexport/musicxml/internal/import/importmusicxmlnoteduration.h ---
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

export namespace mu::iex::musicxml {
struct MusicXmlLogger;
struct MusicXmlParserPass1;

//---------------------------------------------------------
//   MusicXmlNoteDuration
//---------------------------------------------------------

/**
 Parse the note time related part of the /score-partwise/part/measure/note node.
 */

struct MusicXmlNoteDuration {
    inline MusicXmlNoteDuration(int divs, MusicXmlLogger *logger, MusicXmlParserPass1 *pass1)
        : divs_(divs), pass1_(pass1), logger_(logger) { /* nothing so far */ }

    loia::String check_timing(const loia::String &type, const bool rest, const bool grace);

    inline engraving::Fraction duration() const { return dura_; } // duration to use

    inline engraving::Fraction calculated_duration() const { return calc_dura_; } // value calculated from note type etcetera

    inline engraving::Fraction specified_duration() const { return spec_dura_; } // value read from the duration element

    inline int dots() const { return dots_; }

    inline engraving::TDuration normal_type() const { return normal_type_; }

    bool read_properties(muse::XmlStreamReader &e);

    inline engraving::Fraction time_mod() const { return time_mod_; }

private:
    void duration(muse::XmlStreamReader &e);
    void time_modification(muse::XmlStreamReader &e);
    const int divs_; // the current divisions value
    int dots_ = 0;
    engraving::Fraction calc_dura_;
    engraving::Fraction spec_dura_;
    engraving::Fraction dura_;
    engraving::TDuration normal_type_;
    engraving::Fraction time_mod_{1, 1}; // default to no time modification
    MusicXmlParserPass1 *pass1_ = nullptr;
    MusicXmlLogger *logger_ = nullptr; ///< Error logger
};
} // namespace mu::iex::musicxml

// --- src/importexport/musicxml/internal/import/importmusicxmlnotepitch.h ---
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

export namespace mu::iex::musicxml {
struct MusicXmlLogger;

//---------------------------------------------------------
//   musicXmlNotePitch
//---------------------------------------------------------

/**
 Parse the note pitch related part of the /score-partwise/part/measure/note node.
 */

struct MusicXmlNotePitch {
    inline MusicXmlNotePitch(MusicXmlLogger *logger) : logger_(logger) { /* nothing so far */ }

    void pitch(muse::XmlStreamReader &e);
    bool read_properties(muse::XmlStreamReader &e, engraving::Score *score);

    inline engraving::Accidental *acc() const { return acc_; }

    inline engraving::AccidentalType acc_type() const { return acc_type_; }

    inline int alter() const { return alter_; }

    inline double tuning() const { return tuning_; }

    inline int display_octave() const { return display_octave_; }

    inline int display_step() const { return display_step_; }

    void display_step_octave(muse::XmlStreamReader &e);

    inline int octave() const { return octave_; }

    inline int step() const { return step_; }

    inline bool unpitched() const { return unpitched_; }

private:
    engraving::Accidental *acc_ = nullptr;                                 // created based on accidental element
    engraving::AccidentalType acc_type_ = engraving::AccidentalType::NONE; // set by pitch() based on alter value (can be microtonal)
    int alter_ = 0;
    double tuning_ = 0.0;
    int display_step_ = -1;   // invalid
    int display_octave_ = -1; // invalid
    int octave_ = -1;
    int step_ = 0;
    bool unpitched_ = false;
    MusicXmlLogger *logger_ = nullptr; // Error logger
};
} // namespace mu::iex::musicxml

// --- src/importexport/musicxml/internal/import/importmusicxmltext.h ---
// SPDX-License-Identifier: GPL-3.0-only

export namespace mu::iex::musicxml {

struct RepeatDirection {
    loia::StrView type;
    loia::StrView segno_name;
    loia::StrView segno_number;
    loia::StrView coda_number;
};

// Numeral extraction historically requires a parenthesis to follow immediately.
RepeatDirection parse_repeat_direction(loia::StrView text, bool allow_space_before_parenthesis = true);
bool matches_fingering(const loia::String &fingering);
loia::Pair<loia::String, loia::String> process_instr_name(const loia::String &name);
loia::Optional<double> substitute_tempo_note(loia::String &words, bool sibelius, const loia::String &font_family);
mu::engraving::PlayingTechniqueType infer_playing_technique(const loia::String &words_text);

} // namespace mu::iex::musicxml

// --- src/importexport/musicxml/internal/import/musicxmltupletstate.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2024 MuseScore Limited and others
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

export namespace mu::iex::musicxml {
enum class MusicXmlStartStop : char;
enum class MusicXmlTupletFlag : char { NONE = 0, STOP_PREVIOUS = 1, START_NEW = 2, ADD_CHORD = 4, STOP_CURRENT = 8 };
typedef muse::Flags<MusicXmlTupletFlag> MusicXmlTupletFlags;

struct MusicXmlTupletState {
    MusicXmlTupletFlags determine_tuplet_action(const engraving::Fraction note_duration, const engraving::Fraction time_mod,
                                                const MusicXmlStartStop tuplet_start_stop, const engraving::TDuration normal_type,
                                                engraving::Fraction &missing_previous_duration,
                                                engraving::Fraction &missing_current_duration);
    static void determine_tuplet_fraction_and_full_duration(const engraving::Fraction duration, engraving::Fraction &fraction,
                                                            engraving::Fraction &full_duration);
    static engraving::Fraction missing_tuplet_duration(const engraving::Fraction duration);
private:
    void add_duration_to_tuplet(const engraving::Fraction duration, const engraving::Fraction time_mod);
    void smallest_type_and_count(const engraving::TDuration dur_type, int &type, int &count);
    void match_type_and_count(int &note_type, int &note_count);
    bool is_tuplet_filled(const engraving::TDuration normal_type, const engraving::Fraction time_mod);

    bool in_tuplet = false;
    bool implicit = false;
    int actual_notes = 1;
    int normal_notes = 1;
    engraving::Fraction duration{0, 1};
    int smallest_note_type = 0;  // smallest note type in the tuplet
    int smallest_note_count = 0; // number of smallest notes in the tuplet
};

using MusicXmlTupletStates = loia::SegmentedHashMap<loia::String, MusicXmlTupletState>;
} // namespace mu::iex::musicxml

// --- src/importexport/musicxml/internal/import/musicxmlvalidation.h ---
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

export namespace mu::iex::musicxml {
struct MusicXmlValidation {

    static engraving::Err validate(const loia::String &name, loia::Span<const loia::u8> data);
};
} // namespace mu::iex::musicxml

// --- src/importexport/musicxml/internal/import/musicxmlvoicedesc.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2024 MuseScore Limited and others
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

export namespace mu::iex::musicxml {
//---------------------------------------------------------
//   VoiceDesc
//---------------------------------------------------------

/**
 The description of a single voice in a MusicXML part.
*/

struct VoiceDesc {
    VoiceDesc();
    void incr_chord_rests(int s);
    int number_chord_rests() const;

    inline int number_chord_rests(int s) const { return (s >= 0 && s < engraving::max_staves) ? chord_rests_[s] : 0; }

    int preferred_staff() const; // Determine preferred staff for this voice

    inline void set_staff(int s) {
        if (s >= 0) {
            staff_ = s;
        }
    }

    inline int staff() const { return staff_; }

    inline void set_voice(int v) {
        if (v >= 0) {
            voice_ = v;
        }
    }

    inline int voice() const { return voice_; }

    inline void set_voice(int s, int v) {
        if (s >= 0 && s < engraving::max_staves) {
            voices_[s] = v;
        }
    }

    inline int voice(int s) const { return (s >= 0 && s < engraving::max_staves) ? voices_[s] : -1; }

    inline void set_overlap(bool b) { overlaps_ = b; }

    inline bool overlaps() const { return overlaps_; }

    inline void set_staff_alloc(int s, int i) {
        if (s >= 0 && s < engraving::max_staves) {
            staff_alloc_[s] = i;
        }
    }

    inline int staff_alloc(int s) const { return (s >= 0 && s < engraving::max_staves) ? staff_alloc_[s] : -1; }

    loia::String to_string() const;
private:
    int chord_rests_[engraving::max_staves]; // The number of chordrests on each MusicXML staff
    int staff_;                              // The MuseScore staff allocated
    int voice_;                              // The MuseScore voice allocated
    bool overlaps_;                          // This voice contains active notes in multiple staves at the same time
    int staff_alloc_
        [engraving::max_staves];        // For overlapping voices: voice is allocated on these staves (note: -2=unalloc -1=undef 1=alloc)
    int voices_[engraving::max_staves]; // For every voice allocated on the staff, the voice number
};

typedef loia::BTreeMap<int, VoiceDesc> VoiceList;
} // namespace mu::iex::musicxml

// --- src/importexport/musicxml/internal/musicxmlconfiguration.h ---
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

// --- src/importexport/musicxml/internal/shared/musicxmlfonthandler.h ---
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

export namespace mu::iex::musicxml {
//---------------------------------------------------------
//   MScoreTextToMXML
//---------------------------------------------------------

struct MScoreTextToMusicXml {
    MScoreTextToMusicXml(const loia::String &tag, const loia::String &attr, const engraving::CharFormat &def_fmt, const loia::String &mtf);
    static loia::String to_plain_text(const loia::String &text);
    static loia::String to_plain_text_plus_symbols(const loia::Vec<engraving::TextFragment> &list);
    static bool split(const loia::Vec<engraving::TextFragment> &in, const int pos, const int len, loia::Vec<engraving::TextFragment> &left,
                      loia::Vec<engraving::TextFragment> &mid, loia::Vec<engraving::TextFragment> &right);
    void write_text_fragments(const loia::Vec<engraving::TextFragment> &fr, engraving::XmlWriter &xml);

private:
    loia::String update_format();
    loia::String attribs;
    loia::String tagname;
    engraving::CharFormat old_format;
    engraving::CharFormat new_format;
    loia::String musical_text_font;
};
} // namespace mu::iex::musicxml

// --- src/importexport/musicxml/internal/shared/musicxmlsupport.h ---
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

export namespace mu::iex::musicxml {
//---------------------------------------------------------
//   MusicXmlSupport -- MusicXML import support functions
//---------------------------------------------------------

struct MusicXmlSupport {
    static int string_to_int(const loia::String &s, bool *ok);
    static engraving::Fraction note_type_to_fraction(const loia::String &type);
    static engraving::Fraction calculate_fraction(const loia::String &type, int dots, int normal_notes, int actual_notes);
};

extern loia::String acc_sym_id2_music_xml_string(const engraving::SymId id);
extern loia::String acc_sym_id2_smufl_music_xml_string(const engraving::SymId id);
extern loia::String accidental_type2_music_xml_string(const engraving::AccidentalType type);
extern loia::String accidental_type2_smufl_music_xml_string(const engraving::AccidentalType type);
extern engraving::AccidentalType music_xml_string2accidental_type(const loia::String mxml_name, const loia::String smufl);
extern loia::String music_xml_accidental_text_to_char(const loia::String mxml_name);
extern engraving::SymId music_xml_string2acc_sym_id(const loia::String mxml_name, const loia::String smufl = {});
extern engraving::AccidentalType microtonal_guess(double val);
extern bool is_laissez_vibrer(const engraving::SymId id);
loia::String strip_formatting_tags(const loia::String &text);

extern loia::String error_string_with_location(loia::i64 byte_offset, const loia::String &error);
extern loia::String check_at_end_element(const muse::XmlStreamReader &e, const loia::String &exp_name);

extern loia::String harmony_xml_function(const engraving::HarmonyInfo *info, const engraving::Harmony *h);
extern loia::String harmony_xml_function(const engraving::HarmonyInfo *info, const engraving::Harmony *h, engraving::Key k);
extern loia::String harmony_xml_kind(const engraving::HarmonyInfo *h);
extern loia::String harmony_xml_text(const engraving::HarmonyInfo *h);
extern loia::String harmony_xml_symbols(const engraving::HarmonyInfo *h);
extern loia::String harmony_xml_parens(const engraving::HarmonyInfo *h);
extern loia::Vec<loia::String> harmony_xml_degrees(const engraving::HarmonyInfo *h);
extern const engraving::ChordDescription *harmony_from_xml(engraving::HarmonyInfo *info, engraving::Score *score, const loia::String &kind,
                                                           const loia::String &kind_text, const loia::String &symbols,
                                                           const loia::String &parens, const loia::Vec<engraving::HDegree> &dl);
extern void set_harmony_root_tpc_from_function(engraving::HarmonyInfo *info, const engraving::Harmony *h, const loia::String &s,
                                               engraving::Key key);
} // namespace mu::iex::musicxml

// --- src/importexport/musicxml/internal/shared/musicxmltypes.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2024 MuseScore Limited and others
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

export namespace mu::iex::musicxml {
inline const int max_number_level = 16; // maximum number of overlapping MusicXML objects

enum class MusicXmlExporterSoftware : char { DOLET6, DOLET8, DORICO, FINALE, NOTEFLIGHT, SIBELIUS, OTHER };

//---------------------------------------------------------
//   MusicXmlStartStop
//---------------------------------------------------------

enum class MusicXmlStartStop : char { NONE, START, STOP };

struct MusicXmlArpeggioDesc {
    engraving::Arpeggio *arp;
    int no;

    inline MusicXmlArpeggioDesc(engraving::Arpeggio *arp, int no) : arp(arp), no(no) {}
};

typedef loia::BTreeMultiMap<int, MusicXmlArpeggioDesc> ArpeggioMap;

//---------------------------------------------------------
//   MusicXmlInstrument
//---------------------------------------------------------

/**
 A single instrument in a MusicXML part.
 Used for both a drum part and a (non-drum) multi-instrument part
 */

struct MusicXmlInstrument {
    int unpitched;                     // midi-unpitched read from MusicXML
    loia::String name;                 // instrument-name read from MusicXML
    loia::String sound;                // instrument-sound read from MusicXML
    loia::String virt_lib;             // virtual-library read from MusicXML
    loia::String virt_name;            // virtual-name read from MusicXML
    int midi_channel;                  // midi-channel read from MusicXML
    int midi_port;                     // port read from MusicXML
    int midi_program;                  // midi-program read from MusicXML
    int midi_volume;                   // volume read from MusicXML
    int midi_pan;                      // pan value read from MusicXML
    engraving::NoteHeadGroup notehead; // notehead symbol set
    int line = 0;                      // place notehead onto this line
    engraving::DirectionV stem_direction;

    loia::String to_string() const;

    inline MusicXmlInstrument()
        : unpitched(-1), name(), midi_channel(-1), midi_port(-1), midi_program(-1), midi_volume(100), midi_pan(63),
          notehead(engraving::NoteHeadGroup::HEAD_INVALID), line(0), stem_direction(engraving::DirectionV::AUTO) {}

    inline MusicXmlInstrument(loia::String s)
        : unpitched(-1), name(s), midi_channel(-1), midi_port(-1), midi_program(-1), midi_volume(100), midi_pan(63),
          notehead(engraving::NoteHeadGroup::HEAD_NORMAL), line(0), stem_direction(engraving::DirectionV::AUTO) {}
};

typedef loia::BTreeMap<loia::String, MusicXmlInstrument> MusicXmlInstruments;

struct MusicXmlIntervalList : loia::BTreeMap<engraving::Fraction, engraving::Interval> {
    inline MusicXmlIntervalList() {}

    engraving::Interval interval(const engraving::Fraction f) const;
};

struct MusicXmlInstrList : loia::BTreeMap<engraving::Fraction, loia::String> {
    inline MusicXmlInstrList() {}

    const loia::String instrument(const engraving::Fraction f) const;
    void set_instrument(const loia::String instr, const engraving::Fraction f);
};

struct LyricNumberHandler {
    inline LyricNumberHandler() {}

    void add_number(const loia::String &number);
    loia::String to_string() const;
    int get_lyric_no(const loia::String &number) const;
    void determine_lyric_nos();
private:
    loia::BTreeMap<loia::String, int> number_to_no_;
};
} // namespace mu::iex::musicxml

// --- src/importexport/musicxml/internal/import/musicxmlpart.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2024 MuseScore Limited and others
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

export namespace mu::iex::musicxml {
struct MusicXmlOctaveShiftList : loia::BTreeMap<engraving::Fraction, int> {
    inline MusicXmlOctaveShiftList() {}

    int octave_shift(const engraving::Fraction f) const;
    void add_octave_shift(const int shift, const engraving::Fraction f);
    void calc_octave_shift_shifts();
};

struct MusicXmlPart {
    MusicXmlPart(loia::String id = {}, loia::String name = {});
    void add_measure_number_and_duration(loia::String measure_number, engraving::Fraction measure_duration);

    inline loia::String get_id() const { return id_; }

    loia::String to_string() const;
    VoiceList voicelist; // the voice map information TODO: make private
    engraving::Fraction measure_duration(loia::usize i) const;

    inline loia::usize n_measures() const { return measure_durations_.size(); }

    MusicXmlInstrList instr_list;   // TODO: make private
    MusicXmlIntervalList intervals; ///< Transpositions
    engraving::Interval interval(const engraving::Fraction f) const;
    int octave_shift(const engraving::staff_idx_t staff, const engraving::Fraction f) const;
    void add_octave_shift(const engraving::staff_idx_t staff, const int shift, const engraving::Fraction f);
    void calc_octave_shifts();

    inline void set_name(loia::String nm) { name_ = nm; }

    inline loia::String get_name() const { return name_; }

    inline void set_print_name(const bool b) { print_name_ = b; }

    inline bool get_print_name() const { return print_name_; }

    inline void set_abbr(loia::String ab) { abbr_ = ab; }

    inline loia::String get_abbr() const { return abbr_; }

    inline void set_print_abbr(const bool b) { print_abbr_ = b; }

    inline bool get_print_abbr() const { return print_abbr_; }

    inline loia::FlatMap<int, int> staff_number_to_index() const { return staff_number_to_index_; }

    int staff_number_to_index(const int staff_number) const;

    inline void insert_staff_number_to_index(const int staff_number, const int staff_index) {
        staff_number_to_index_.insert({staff_number, staff_index});
    }

    inline LyricNumberHandler &lyric_number_handler() { return lyric_number_handler_; }

    inline const LyricNumberHandler &lyric_number_handler() const { return lyric_number_handler_; }

    void set_max_staff(const int staff);

    inline int max_staff() const { return max_staff_; }

    bool is_vocal_staff() const;
    bool is_percussion_staff() const;

    inline void has_lyrics(bool b) { has_lyrics_ = b; }
private:
    loia::String id_;
    loia::String name_;
    bool print_name_ = true;
    loia::String abbr_;
    bool print_abbr_ = true;
    loia::Vec<loia::String> measure_numbers_;          // MusicXML measure number attribute
    loia::Vec<engraving::Fraction> measure_durations_; // duration in fraction for every measure
    loia::Vec<MusicXmlOctaveShiftList> octave_shifts_; // octave shift list for every staff
    LyricNumberHandler lyric_number_handler_;
    int max_staff_ = -1; // maximum staff value found (0 based), -1 = none
    bool has_lyrics_ = false;
    loia::FlatMap<int, int> staff_number_to_index_; // Mapping from staff number to index in staff list.
    // Only for when staves are discarded in MusicXmlParserPass1::attributes.
};
} // namespace mu::iex::musicxml

// --- src/importexport/musicxml/internal/import/importmusicxmlpass1.h ---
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

export namespace mu::iex::musicxml {
struct VoiceOverlapDetector;

//---------------------------------------------------------
//   PageFormat
//---------------------------------------------------------

struct PageFormat {
    engraving::SizeF size;         // automatically initialized (to invalid)
    double printable_width = 5;    // _width - left margin - right margin
    double even_left_margin = 0.2; // values in inch
    double odd_left_margin = 0.2;
    double even_top_margin = 0.2;
    double even_bottom_margin = 0.2;
    double odd_top_margin = 0.2;
    double odd_bottom_margin = 0.2;
    bool twosided = false;
};

typedef loia::Pair<int, int> StartStop;
typedef loia::Vec<StartStop> StartStopList;

//---------------------------------------------------------
//   MusicXmlOctaveShiftDesc
//---------------------------------------------------------

struct MusicXmlOctaveShiftDesc {
    enum class Type : char { UP, DOWN, STOP, NONE };
    Type tp;
    short size;
    engraving::Fraction time;
    short num;

    inline MusicXmlOctaveShiftDesc() : tp(Type::NONE), size(0), num(-1) {}

    inline MusicXmlOctaveShiftDesc(Type input_tp, short input_size, engraving::Fraction tm)
        : tp(input_tp), size(input_size), time(tm), num(-1) {}
};

//---------------------------------------------------------
//   MusicXmlPartGroup
//---------------------------------------------------------

struct MusicXmlPartGroup {
    int span = 0;
    int start = 0;
    engraving::BracketType type = engraving::BracketType::NO_BRACKET;
    bool barline_span = false;
    muse::draw::Color color;
    loia::usize column = 0;
};

using MusicXmlPartGroupList = loia::Vec<MusicXmlPartGroup>;
typedef loia::HashMap<loia::String, engraving::Part *> PartMap;
using MusicXmlPartGroupMap = loia::BTreeMap<int, MusicXmlPartGroup>;

//---------------------------------------------------------
//   CreditWords
//    a single parsed MusicXML credit-words element
//---------------------------------------------------------

struct CreditWords {
    int page = 0;
    loia::String type;
    double default_x = 0.0;
    double default_y = 0.0;
    double font_size = 0.0;
    loia::String justify;
    loia::String h_align;
    loia::String v_align;
    loia::String words;

    inline CreditWords(int p, loia::String tp, double dx, double dy, double fs, loia::String j, loia::String ha, loia::String va,
                       loia::String w) {
        page = p;
        type = tp;
        default_x = dx;
        default_y = dy;
        font_size = fs;
        justify = j;
        h_align = ha;
        v_align = va;
        words = w;
    }
};

typedef loia::Vec<CreditWords *> CreditWordsList;

//---------------------------------------------------------
//   declarations
//---------------------------------------------------------

bool is_likely_credit_text(const loia::String &text, const bool case_insensitive);
bool is_likely_subtitle_text(const loia::String &text, const bool case_insensitive);

//---------------------------------------------------------
//   MusicXmlParserPass1
//---------------------------------------------------------

struct MusicXmlLogger;
struct MusicXmlConfiguration;

struct MusicXmlParserPass1 {
    MusicXmlParserPass1(engraving::Score *score, const MusicXmlConfiguration &configuration, MusicXmlLogger *logger);
    MusicXmlParserPass1(const MusicXmlParserPass1 &) = delete;
    MusicXmlParserPass1 &operator=(const MusicXmlParserPass1 &) = delete;
    ~MusicXmlParserPass1();

    inline const MusicXmlConfiguration *configuration() const { return &configuration_; }

    void init_part_state(const loia::String &part_id);
    engraving::Err parse(loia::Span<const loia::u8> data);
    engraving::Err parse();

    inline loia::String errors() const { return errors_; }

    void score_partwise();
    void identification();
    void credit(CreditWordsList &credits);
    void defaults();
    void page_layout(PageFormat &pf, const double conversion);
    void part_list(MusicXmlPartGroupList &part_group_list);
    void part_group(const int score_parts, MusicXmlPartGroupList &part_group_list, MusicXmlPartGroupMap &part_groups,
                    loia::String &cur_part_group_name);
    void score_part(const loia::String &cur_part_group_name);
    void score_instrument(const loia::String &part_id, const loia::String &cur_part_group_name);
    void set_style(const loia::String &type, const double val);
    void midi_instrument(const loia::String &part_id);
    void part();
    void measure(const loia::String &part_id, const engraving::Fraction c_time, engraving::Fraction &mdur, VoiceOverlapDetector &vod,
                 const int measure_nr);
    void print(const int measure_nr);
    void attributes(const loia::String &part_id, const engraving::Fraction c_time);
    void clef(const loia::String &part_id);
    void time(const engraving::Fraction c_time);
    void transpose(const loia::String &part_id, const engraving::Fraction &tick);
    void divisions();
    void direction(const loia::String &part_id, const engraving::Fraction &c_time);
    void direction_type(const engraving::Fraction c_time, loia::Vec<MusicXmlOctaveShiftDesc> &starts,
                        loia::Vec<MusicXmlOctaveShiftDesc> &stops);
    void handle_octave_shift(const engraving::Fraction &c_time, const loia::String &type, short size, MusicXmlOctaveShiftDesc &desc);
    void notations(MusicXmlStartStop &tuplet_start_stop);
    void note(const loia::String &part_id, const engraving::Fraction &c_time, engraving::Fraction &missing_prev, engraving::Fraction &dura,
              engraving::Fraction &missing_curr, VoiceOverlapDetector &vod, MusicXmlTupletStates &tuplet_states);
    void note_print_spacing_no(engraving::Fraction &dura);
    engraving::Fraction calc_ticks(const int &int_ticks, const int &input_divisions, const muse::XmlStreamReader *xml_reader);

    inline engraving::Fraction calc_ticks(const int &int_ticks) { return calc_ticks(int_ticks, divs_, &e_); }

    void duration(engraving::Fraction &dura, muse::XmlStreamReader &e);

    inline void duration(engraving::Fraction &dura) { duration(dura, e_); }

    void forward(engraving::Fraction &dura);
    void backup(engraving::Fraction &dura);
    void time_modification(engraving::Fraction &time_mod);
    void pitch(int &step, float &alter, int &oct);
    void rest();
    void skip_log_curr_elem();
    bool determine_measure_length(loia::Vec<engraving::Fraction> &ml) const;
    VoiceList get_voice_list(const loia::String &id) const;
    bool determine_staff_move_voice(const loia::String &id, const int mx_staff, const int &mx_voice, int &ms_move, int &ms_track,
                                    int &ms_voice) const;
    int voice_to_int(const loia::String &voice);
    engraving::track_idx_t track_for_part(const loia::String &id) const;
    bool has_part(const loia::String &id) const;

    inline engraving::Part *get_part(const loia::String &id) const { return muse::value(part_map_, id); }

    inline const MusicXmlPart &get_music_xml_part(const loia::String &id) const {
        static const MusicXmlPart empty;
        auto it = parts_.find(id);
        return it != parts_.end() ? it->second : empty;
    }

    inline loia::usize nparts() const { return parts_.size(); }

    inline MusicXmlInstruments get_instruments(const loia::String &id) const { return muse::value(instruments_, id); }

    void set_drumset_default(const loia::String &id, const loia::String &instr_id, const engraving::NoteHeadGroup hg, const int line,
                             const engraving::DirectionV sd);
    MusicXmlInstrList get_instr_list(const loia::String &id) const;
    MusicXmlIntervalList get_intervals(const loia::String &id) const;
    engraving::Fraction get_measure_start(const loia::usize i) const;
    int octave_shift(const loia::String &id, const engraving::staff_idx_t staff, const engraving::Fraction &f) const;

    inline const CreditWordsList &credits() const { return credits_; }

    inline bool has_beaming_info() const { return has_beaming_info_; }

    inline bool is_vocal_staff(const loia::String &part_id) const { return parts_.at(part_id).is_vocal_staff(); }

    inline bool is_percussion_staff(const loia::String &part_id) const { return parts_.at(part_id).is_percussion_staff(); }

    static engraving::VBox *create_and_add_v_box_for_credit_words(engraving::Score *score, engraving::Fraction tick);
    void create_default_header(engraving::Score *const score);
    void create_measures_and_vboxes(engraving::Score *const score, const loia::Vec<engraving::Fraction> &ml,
                                    const loia::Vec<engraving::Fraction> &ms, const loia::HashSet<int> &system_start_measure_nrs,
                                    const loia::HashSet<int> &page_start_measure_nrs, const CreditWordsList &cr_words,
                                    const muse::Size &page_size);

    inline void set_has_inferred_header_text(bool b) { has_inferred_header_text_ = b; }

    inline bool has_inferred_header_text() const { return has_inferred_header_text_; }

    inline int max_diff() const { return max_diff_; }

    inline void insert_adjusted_duration(engraving::Fraction key, engraving::Fraction value) { adjusted_durations_.emplace(key, value); }

    inline loia::BTreeMap<engraving::Fraction, engraving::Fraction> &adjusted_durations() { return adjusted_durations_; }

    inline void insert_seen_denominator(int val) { seen_denominators_.emplace(val); }

    inline MusicXmlExporterSoftware exporter_software() const { return exporter_software_; }

    bool sib_or_dolet() const;
    bool dolet() const;

private:
    // functions
    void add_error(const loia::String &error); // Add an error to be shown in the GUI
    void set_exporter_software(loia::String &exporter);
    void set_exporter_styles();

    // generic pass 1 data
    muse::XmlStreamReader e_;
    MusicXmlExporterSoftware exporter_software_ = MusicXmlExporterSoftware::OTHER; // Software which exported the file
    int divs_ = 0;                                                                 // Current MusicXML divisions value
    loia::SegmentedHashMap<loia::String, MusicXmlPart> parts_;                     // Parts data, mapped on part id
    loia::HashSet<int> system_start_measure_nrs_;                                  // Measure numbers of measures starting a page
    loia::HashSet<int> page_start_measure_nrs_;                                    // Measure numbers of measures starting a page
    loia::Vec<engraving::Fraction> measure_length_;                                // Length of each measure
    loia::Vec<engraving::Fraction> measure_start_;                                 // Start time of each measure
    CreditWordsList credits_;                                                      // All credits collected
    PartMap part_map_;                                                             // TODO merge into MusicXmlPart ??
    loia::SegmentedHashMap<loia::String, MusicXmlInstruments> instruments_;        // instruments for each part, mapped on part id
    engraving::Score *score_ = nullptr;                                            // MuseScore score
    const MusicXmlConfiguration &configuration_;
    MusicXmlLogger *logger_ = nullptr; // Error logger
    loia::String errors_;              // Errors to present to the user
    bool has_beaming_info_ = false;    // Whether the score supports or contains beaming info
    bool has_inferred_header_text_ = false;

    // part specific data (TODO: move to part-specific class)
    engraving::Fraction time_sig_dura_;                         // Measure duration according to last timesig read
    loia::HashMap<int, MusicXmlOctaveShiftDesc> octave_shifts_; // Pending octave-shifts
    muse::Size page_size_;                                      // Page width read from defaults

    const int max_diff_ = 5;                                                      // Duration rounding tick threshold;
    loia::BTreeMap<engraving::Fraction, engraving::Fraction> adjusted_durations_; // Rounded durations
    loia::BTreeSet<int> seen_denominators_;                                       // Denominators seen. Used for rounding errors.
};
} // namespace mu::iex::musicxml

// --- src/importexport/musicxml/internal/import/importmusicxmlpass2.h ---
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

export namespace mu::iex::musicxml {
//---------------------------------------------------------
//   support enums / structs / classes
//---------------------------------------------------------

// One nonempty container, or one existing word-inferred marking. Text contains
// escaped literals and symbol-table-generated markup only; no private metadata.
struct MusicXmlDynamic {
    loia::String text;
    // Escaped literal text with markup-looking content must not be parsed as
    // dynamic symbols. Ranges exist only while importing, not in the score.
    loia::Vec<loia::Pair<loia::usize, loia::usize>> protected_literal_ranges;
    engraving::Color color;
    loia::String placement;
    loia::String enclosure;
    bool has_total_y = false;
    double total_y = 0.0;
};

using GraceChordList = loia::Vec<engraving::Chord *>;
using FiguredBassList = loia::Vec<engraving::FiguredBass *>;
using Tuplets = loia::BTreeMap<loia::String, engraving::Tuplet *>;
using Beams = loia::BTreeMap<loia::String, engraving::Beam *>;

//---------------------------------------------------------
//   MusicXmlSlash
//---------------------------------------------------------

enum class MusicXmlSlash : unsigned char { NONE, RHYTHM, SLASH };

//---------------------------------------------------------
//   MusicXmlTupletDesc
//---------------------------------------------------------

/**
 Describe the information extracted from
 a single note/notations/tuplet element.
 */

struct MusicXmlTupletDesc {
    MusicXmlTupletDesc();
    MusicXmlStartStop type;
    engraving::DirectionV direction;
    engraving::TupletBracketType bracket;
    engraving::TupletNumberType shownumber;
};

//---------------------------------------------------------
//   SlurDesc
//---------------------------------------------------------

/**
 The description of Slurs being handled
 */

struct SlurDesc {
    enum class State : unsigned char { NONE, START, STOP };

    inline SlurDesc() : slur_(0), state_(State::NONE) {}

    inline engraving::Slur *slur() const { return slur_; }

    inline void start(engraving::Slur *slur) {
        slur_ = slur;
        state_ = State::START;
    }

    inline void stop(engraving::Slur *slur) {
        slur_ = slur;
        state_ = State::STOP;
    }

    inline bool is_start() const { return state_ == State::START; }

    inline bool is_stop() const { return state_ == State::STOP; }
private:
    engraving::Slur *slur_ = nullptr;
    State state_;
};

typedef loia::BTreeMap<engraving::SLine *, loia::Pair<int, int>> MusicXmlSpannerMap;

//---------------------------------------------------------
//   MusicXmlSpannerDesc
//---------------------------------------------------------

struct MusicXmlSpannerDesc {
    engraving::SLine *sp = nullptr;
    engraving::ElementType tp = engraving::ElementType::INVALID;
    int nr = 0;

    inline MusicXmlSpannerDesc(engraving::SLine *sp, engraving::ElementType tp, int nr) : sp(sp), tp(tp), nr(nr) {}

    inline MusicXmlSpannerDesc(engraving::ElementType tp, int nr) : sp(0), tp(tp), nr(nr) {}
};

//---------------------------------------------------------
//   MusicXmlExtendedSpannerDesc
//---------------------------------------------------------

struct MusicXmlExtendedSpannerDesc {
    engraving::SLine *sp = nullptr;
    engraving::Fraction tick2{0, 0};
    engraving::track_idx_t track2 = 0;
    bool is_started = false;
    bool is_stopped = false;

    inline MusicXmlExtendedSpannerDesc() {}

    loia::String to_string() const;
};

//---------------------------------------------------------
//   HarmonyDesc
//---------------------------------------------------------

/**
 The description of a chord symbol with or without a fret diagram
 */

struct HarmonyDesc {
    engraving::track_idx_t track_;
    bool fret_diagram_visible() const;
    engraving::Harmony *harmony_;
    engraving::FretDiagram *fret_diagram_;

    const engraving::ChordDescription *descr() const;

    inline HarmonyDesc(engraving::track_idx_t input_track, engraving::Harmony *input_harmony, engraving::FretDiagram *fret_diagram)
        : track_(input_track), harmony_(input_harmony), fret_diagram_(fret_diagram) {}

    inline HarmonyDesc() : track_(muse::nidx), harmony_(nullptr), fret_diagram_(nullptr) {}
};

using HarmonyMap = loia::BTreeMultiMap<int, HarmonyDesc>;

//---------------------------------------------------------
//   MusicXmlLyricsExtend
//---------------------------------------------------------

struct MusicXmlLyricsExtend {
    inline MusicXmlLyricsExtend() {}

    void init();
    void add_lyric(engraving::Lyrics *const lyric);
    void set_extend(const int verse, const engraving::track_idx_t track, const engraving::Fraction &tick,
                    const engraving::Lyrics *prev_added_lyrics);

private:
    loia::BTreeSet<engraving::Lyrics *> lyrics_;
};

struct GraceNoteLyrics {
    engraving::Lyrics *lyric = nullptr;
    bool extend = false;
    int no = 0;

    inline GraceNoteLyrics(engraving::Lyrics *lyric, bool extend, int no) : lyric(lyric), extend(extend), no(no) {}
};

struct InferredPercInstr {
    int pitch;
    engraving::track_idx_t track;
    loia::String name;
    engraving::Fraction tick;

    inline InferredPercInstr(int pitch, engraving::track_idx_t track, loia::String name, engraving::Fraction tick)
        : pitch(pitch), track(track), name(name), tick(tick) {}

    inline InferredPercInstr() : pitch(-1), track(muse::nidx), name(""), tick(engraving::Fraction(0, -1)) {}
};

typedef loia::Vec<InferredPercInstr> InferredPercList;

//---------------------------------------------------------
//   MusicXmlParserLyric
//---------------------------------------------------------

struct MusicXmlParserLyric {
    MusicXmlParserLyric(const LyricNumberHandler lyric_number_handler, muse::XmlStreamReader &e, engraving::Score *score,
                        const MusicXmlConfiguration &configuration, MusicXmlLogger *logger, bool is_voice_staff);

    inline loia::BTreeSet<engraving::Lyrics *> extended_lyrics() const { return extended_lyrics_; }

    inline loia::BTreeMap<int, engraving::Lyrics *> numbered_lyrics() const { return numbered_lyrics_; }

    inline loia::Vec<engraving::Sticking *> inferred_stickings() const { return inferred_stickings_; }

    void parse(bool visibility = true);
private:
    void skip_log_curr_elem();
    void read_elision(loia::String &formatted_text);
    const LyricNumberHandler lyric_number_handler_;
    muse::XmlStreamReader &e_;
    const engraving::Score *score_ = nullptr; // the score
    const MusicXmlConfiguration &configuration_;
    MusicXmlLogger *logger_ = nullptr;                         // Error logger
    loia::BTreeMap<int, engraving::Lyrics *> numbered_lyrics_; // lyrics with valid number
    loia::BTreeSet<engraving::Lyrics *> extended_lyrics_;      // lyrics with the extend flag set
    loia::Vec<engraving::Sticking *> inferred_stickings_;      // stickings with valid number
    double default_y_ = 0.0;
    double relative_y_ = 0.0;
    loia::String placement_;
    loia::String placement() const;

    inline double total_y() const { return default_y_ + relative_y_; }

    inline bool has_total_y() const { return !muse::real_is_null(default_y_) || !muse::real_is_null(relative_y_); }

    bool is_likely_sticking(const loia::String &text, const engraving::LyricsSyllabic syllabic, const bool has_extend);
    bool is_voice_staff_ = true;
};

//---------------------------------------------------------
//   Notation
//      Most with text base attributes (font-*, placement)
//---------------------------------------------------------

struct Notation {
    inline Notation(const loia::String &name, const loia::String &parent = {}, const engraving::SymId &sym_id = engraving::SymId::NO_SYM) {
        name_ = name;
        parent_ = parent;
        sym_id_ = sym_id;
    }

    void add_attribute(const loia::String &name, const loia::String &value);
    loia::String attribute(const loia::String &name) const;

    inline const loia::BTreeMap<loia::String, loia::String> &attributes() const { return attributes_; }

    inline loia::String name() const { return name_; }

    inline loia::String parent() const { return parent_; }

    inline void set_sym_id(const engraving::SymId &sym_id) { sym_id_ = sym_id; }

    inline engraving::SymId sym_id() const { return sym_id_; }

    inline void set_sub_type(const loia::String &sub_type) { sub_type_ = sub_type; }

    inline loia::String sub_type() const { return sub_type_; }

    loia::String print() const;

    inline void set_text(const loia::String &text) { text_ = text; }

    inline loia::String text() const { return text_; }

    inline void set_visible(const bool visible) { visible_ = visible; }

    inline bool visible() const { return visible_; }

    static Notation notation_with_attributes(const loia::String &name, const loia::Vec<muse::XmlStreamReader::Attribute> &attributes,
                                             const loia::String &parent = {}, const engraving::SymId &sym_id = engraving::SymId::NO_SYM);
private:
    loia::String name_;
    loia::String parent_;
    engraving::SymId sym_id_ = engraving::SymId::NO_SYM;
    loia::String sub_type_;
    loia::String text_;
    loia::BTreeMap<loia::String, loia::String> attributes_;
    bool visible_ = true;
};

//---------------------------------------------------------
//   forward references and defines
//---------------------------------------------------------

struct DelayedArpeggio {
    loia::String arpeggio_type_ = "";
    int arpeggio_no_ = 0;

    inline DelayedArpeggio(loia::String arp_type, int no) : arpeggio_type_(arp_type), arpeggio_no_(no) {}

    inline DelayedArpeggio() : arpeggio_type_(loia::String("")), arpeggio_no_(0) {}

    inline void clear() {
        arpeggio_type_ = "";
        arpeggio_no_ = 0;
    }
};

struct MusicXmlLogger;
struct MusicXmlDelayedDirectionElement;
struct MusicXmlInferredFingering;
struct MusicXmlParserPass2;

using DelayedDirectionsList = loia::Vec<MusicXmlDelayedDirectionElement *>;
using InferredFingeringsList = loia::Vec<MusicXmlInferredFingering *>;
using SlurStack = loia::Array<SlurDesc, ::mu::iex::musicxml::max_number_level>;
using TrillStack = loia::Array<engraving::Trill *, ::mu::iex::musicxml::max_number_level>;
using BracketsStack = loia::Array<MusicXmlExtendedSpannerDesc, ::mu::iex::musicxml::max_number_level>;
using OttavasStack = loia::Array<MusicXmlExtendedSpannerDesc, ::mu::iex::musicxml::max_number_level>;
using HairpinsStack = loia::Array<MusicXmlExtendedSpannerDesc, ::mu::iex::musicxml::max_number_level>;
using InferredHairpinsStack = loia::Vec<engraving::Hairpin *>;
using InferredTempoLineStack = loia::Vec<engraving::GradualTempoChange *>;
using SpannerStack = loia::Array<MusicXmlExtendedSpannerDesc, ::mu::iex::musicxml::max_number_level>;
using SpannerSet = loia::BTreeSet<engraving::Spanner *>;
using DelayedArpMap = loia::BTreeMap<int, DelayedArpeggio>;
using SegnoStack = loia::BTreeMap<int, engraving::Marker *>;
using SystemElements = loia::BTreeMultiMap<int, engraving::EngravingItem *>;

// Ties are identified by the pitch and track of their first note
using TieLocation = loia::Pair<int, engraving::track_idx_t>;
using MusicXmlTieMap = loia::BTreeMap<TieLocation, engraving::Tie *>;

//---------------------------------------------------------
//   MusicXmlParserNotations
//---------------------------------------------------------

struct MusicXmlParserNotations {
    MusicXmlParserNotations(muse::XmlStreamReader &e, engraving::Score *score, MusicXmlLogger *logger, MusicXmlParserPass2 &pass2);
    void parse();
    void add_to_score(engraving::ChordRest *const cr, engraving::Note *const note, const engraving::Fraction &tick, SlurStack &slurs,
                      engraving::Glissando *glissandi[::mu::iex::musicxml::max_number_level][2], MusicXmlSpannerMap &spanners,
                      TrillStack &trills, MusicXmlTieMap &ties, loia::Vec<engraving::Note *> &unstarted_tie_notes,
                      loia::Vec<engraving::Note *> &unended_tie_notes, ArpeggioMap &arp_map, DelayedArpMap &delayed_arps);

    inline loia::String errors() const { return errors_; }

    inline MusicXmlTupletDesc tuplet_desc() const { return tuplet_desc_; }

    inline bool has_tremolo() const { return has_tremolo_; }

    inline loia::String tremolo_type() const { return tremolo_type_; }

    inline loia::String tremolo_smufl() const { return tremolo_smufl_; }

    inline engraving::Color tremolo_color() const { return tremolo_color_; }

    inline int tremolo_nr() const { return tremolo_nr_; }

    inline bool must_stop_grace_after() const { return (slur_stop_ && !slur_start_) || wavy_line_stop_; }
private:
    void add_error(const loia::String &error); // Add an error to be shown in the GUI
    void add_notation(const Notation &notation, engraving::ChordRest *const cr, engraving::Note *const note);
    void add_technical(const Notation &notation, engraving::Note *note);
    void arpeggio();
    void harmonic();
    void harmon_mute();
    void hole();
    void articulations();
    void dynamics();
    void fermata();
    void glissando_slide();
    void mordent_normal_or_inverted();
    void ornaments();
    void slur();
    void skip_log_curr_elem();
    void technical();
    void other_technical();
    void tied();
    void tuplet();
    void other_notation();
    muse::XmlStreamReader &e_;
    MusicXmlParserPass2 &pass2_;
    engraving::Score *score_ = nullptr; // the score
    MusicXmlLogger *logger_ = nullptr;  // the error logger
    loia::String errors_;               // errors to present to the user
    MusicXmlTupletDesc tuplet_desc_;
    loia::Vec<MusicXmlDynamic> dynamics_list_;
    loia::Vec<Notation> notations_;
    bool has_tremolo_ = false;
    loia::String tremolo_type_;
    int tremolo_nr_ = 0;
    loia::String tremolo_smufl_;
    engraving::Color tremolo_color_;
    loia::String wavy_line_type_;
    int wavy_line_no_ = 0;
    loia::String arpeggio_type_;
    int arpeggio_no_ = 0;
    engraving::Color arpeggio_color_;
    bool slur_stop_ = false;
    bool slur_start_ = false;
    bool wavy_line_stop_ = false;
    bool visible_ = true;
};

//---------------------------------------------------------
//   MusicXmlParserPass2
//---------------------------------------------------------

struct MusicXmlParserPass2 {
    MusicXmlParserPass2(engraving::Score *score, MusicXmlParserPass1 &pass1, MusicXmlLogger *logger);

    inline const MusicXmlConfiguration *configuration() const { return pass1_.configuration(); }

    engraving::Err parse(loia::Span<const loia::u8> data);

    inline loia::String errors() const { return errors_; }

    // part specific data interface functions
    void add_spanner(const MusicXmlSpannerDesc &desc);
    MusicXmlExtendedSpannerDesc &get_spanner(const MusicXmlSpannerDesc &desc);
    void clear_spanner(const MusicXmlSpannerDesc &desc);
    void delete_handled_spanner(engraving::SLine *const &spanner);

    inline int divs() { return divs_; }

    inline engraving::SLine *delayed_ottava() { return delayed_ottava_; }

    inline void set_delayed_ottava(engraving::SLine *ottava) { delayed_ottava_ = ottava; }

    inline void add_inferred_hairpin(engraving::Hairpin *hp) { inferred_hairpins_.push_back(hp); }

    inline const InferredHairpinsStack &get_inferred_hairpins() { return inferred_hairpins_; }

    inline void add_inferred_tempo_line(engraving::GradualTempoChange *hp) { inferred_tempo_lines_.push_back(hp); }

    inline const InferredTempoLineStack &get_inferred_tempo_line() { return inferred_tempo_lines_; }

    inline void add_system_element(engraving::EngravingItem *el, const engraving::Fraction &tick) {
        sys_elements_.emplace(tick.ticks(), el);
    }

    inline const SystemElements system_elements() const { return sys_elements_; }

    InferredPercInstr inferred_perc_instr(const engraving::Fraction &tick, const engraving::track_idx_t track_idx);

    inline void add_inferred_perc_instr(InferredPercInstr instr) { inferred_perc_.push_back(instr); }

    void add_elem_offset(engraving::EngravingItem *el, engraving::track_idx_t track, const loia::String &placement,
                         engraving::Measure *measure, const engraving::Fraction &tick);

private:
    void add_error(const loia::String &error); // Add an error to be shown in the GUI
    void init_part_state(const loia::String &part_id);
    SpannerSet find_incomplete_spanners_at_part_end();
    engraving::Err parse();
    void score_partwise();
    void part_list();
    void score_part();
    void part();
    void measure(const loia::String &part_id, const engraving::Fraction time);
    void measure_layout(engraving::Measure *measure);
    void set_measure_repeats(const engraving::staff_idx_t score_rel_staff, engraving::Measure *measure);
    void attributes(const loia::String &part_id, engraving::Measure *measure, const engraving::Fraction &tick);
    void measure_style(engraving::Measure *measure);
    void barline(const loia::String &part_id, engraving::Measure *measure, const engraving::Fraction &tick);
    void key(const loia::String &part_id, engraving::Measure *measure, const engraving::Fraction &tick);
    void clef(const loia::String &part_id, engraving::Measure *measure, const engraving::Fraction &tick);
    void time(const loia::String &part_id, engraving::Measure *measure, const engraving::Fraction &tick);
    void divisions();
    engraving::Note *note(const loia::String &part_id, engraving::Measure *measure, const engraving::Fraction s_time,
                          const engraving::Fraction prev_time, engraving::Fraction &missing_prev, engraving::Fraction &dura,
                          engraving::Fraction &missing_curr, loia::String &current_voice, GraceChordList &gcl, loia::usize &gac,
                          Beams &curr_beams, FiguredBassList &fbl, int &alt, MusicXmlTupletStates &tuplet_states, Tuplets &tuplets,
                          ArpeggioMap &arp_map, DelayedArpMap &delayed_arps);
    void note_print_spacing_no(engraving::Fraction &dura);
    engraving::FiguredBassItem *figure(const int idx, const bool paren, engraving::FiguredBass *parent);
    engraving::FiguredBass *figured_bass();
    engraving::FretDiagram *frame();
    void harmony(const loia::String &part_id, engraving::Measure *measure, const engraving::Fraction &s_time, HarmonyMap &harmony_map);
    engraving::Accidental *accidental();
    void beam(loia::HashMap<int, loia::String> &beam_types);
    void duration(engraving::Fraction &dura);
    void forward(engraving::Fraction &dura);
    void backup(engraving::Fraction &dura);
    void time_modification(engraving::Fraction &time_mod, engraving::TDuration &normal_type);
    void stem(engraving::DirectionV &sd, bool &nost);
    void do_ending(const loia::String &part_id, engraving::Measure *measure, const loia::String &number, const loia::String &type,
                   const engraving::Color color, const loia::String &text, const bool print);
    void staff_details(const loia::String &part_id, engraving::Measure *measure = nullptr);
    void staff_tuning(engraving::StringData *t);
    void skip_log_curr_elem();

    // multi-measure rest state handling
    void set_multi_measure_rest_count(int count);
    int get_and_dec_multi_measure_rest_count();

    void xml_set_drumset_pitch(engraving::Note *note, const engraving::Chord *chord, const engraving::Staff *staff, int step, int octave,
                               engraving::NoteHeadGroup head_group, engraving::DirectionV &stem_dir, engraving::Instrument *instrument);

    // generic pass 2 data

    muse::XmlStreamReader e_;
    int divs_ = 0;                      // the current divisions value
    engraving::Score *score_ = nullptr; // the score
    MusicXmlParserPass1 &pass1_;        // the pass1 results
    MusicXmlLogger *logger_ = nullptr;  // Error logger
    loia::String errors_;               // Errors to present to the user

    // part specific data (TODO: move to part-specific class)

    // Measure duration according to last timesig read
    // TODO: store timesigs read in pass 1, use those instead
    // or use score->sigmap() ?
    engraving::Fraction time_sig_dura_;

    SlurStack slurs_{{}};
    TrillStack trills_{{}}; // Current trills
    BracketsStack brackets_;
    OttavasStack ottavas_;   // Current ottavas
    HairpinsStack hairpins_; // Current hairpins
    InferredHairpinsStack inferred_hairpins_;
    InferredTempoLineStack inferred_tempo_lines_;
    MusicXmlExtendedSpannerDesc dummy_new_music_xml_spanner_desc_;

    engraving::Glissando *glissandi_[::mu::iex::musicxml::max_number_level][2]{{}}; // Current slides ([0]) / glissandi ([1])

    MusicXmlTieMap ties_;
    loia::Vec<engraving::Note *> unstarted_tie_notes_;
    loia::Vec<engraving::Note *> unended_tie_notes_;
    engraving::Volta *last_volta_ = nullptr;
    bool has_drumset_ = false; // drumset defined TODO: move to pass 1

    MusicXmlSpannerMap spanners_;

    MusicXmlExtendedSpannerDesc pedal_;          // Current pedal
    engraving::Pedal *pedal_continue_ = nullptr; // Current pedal type="change" requiring fixup
    engraving::Harmony *harmony_ = nullptr;      // Current harmony
    engraving::Chord *trem_start_ = nullptr;     // Starting chord for current tremolo
    engraving::FiguredBass *fig_bass_ = nullptr; // Current figured bass element (to attach to next note)
    engraving::SLine *delayed_ottava_ = nullptr; // Current delayed ottava
    SegnoStack segnos_;                          // List of segno markings
    int multi_measure_rest_count_ = 0;
    int measure_number_ = 0;                       // Current measure number as written in the score
    MusicXmlLyricsExtend extended_lyrics_;         // Lyrics with "extend" requiring fixup
    loia::Vec<GraceNoteLyrics> grace_note_lyrics_; // Lyrics to be moved from grace note to main note

    MusicXmlSlash measure_style_slash_ = MusicXmlSlash::NONE; // Are we inside a measure to be displayed as slashes?

    loia::usize nstaves_ = 0; // Number of staves in current part
    loia::Vec<int> measure_repeat_num_measures_;
    loia::Vec<int> measure_repeat_count_;

    SystemElements sys_elements_;
    InferredPercList inferred_perc_;
};

//---------------------------------------------------------
//   MusicXmlParserDirection
//---------------------------------------------------------

struct MusicXmlParserDirection {
    MusicXmlParserDirection(muse::XmlStreamReader &e, engraving::Score *score, MusicXmlParserPass1 &pass1, MusicXmlParserPass2 &pass2,
                            MusicXmlLogger *logger);

    inline const MusicXmlConfiguration *configuration() const { return pass1_.configuration(); }

    void direction(const loia::String &part_id, engraving::Measure *measure, const engraving::Fraction &tick, MusicXmlSpannerMap &spanners,
                   DelayedDirectionsList &delayed_directions, InferredFingeringsList &inferred_fingerings, HarmonyMap &harmony_map,
                   bool &measure_has_coda, SegnoStack &segnos);

    inline double total_y() const { return default_y_ + relative_y_; }

    loia::String placement() const;

    inline void set_bpm(const double bpm) { tpo_sound_ = bpm; }

private:
    void direction_type(loia::Vec<MusicXmlSpannerDesc> &starts, loia::Vec<MusicXmlSpannerDesc> &stops);
    void bracket(const loia::String &type, const int number, loia::Vec<MusicXmlSpannerDesc> &starts, loia::Vec<MusicXmlSpannerDesc> &stops);
    void octave_shift(const loia::String &type, const int number, loia::Vec<MusicXmlSpannerDesc> &starts,
                      loia::Vec<MusicXmlSpannerDesc> &stops);
    void pedal(const loia::String &type, const int number, loia::Vec<MusicXmlSpannerDesc> &starts, loia::Vec<MusicXmlSpannerDesc> &stops);
    void dashes(const loia::String &type, const int number, loia::Vec<MusicXmlSpannerDesc> &starts, loia::Vec<MusicXmlSpannerDesc> &stops);
    void wedge(const loia::String &type, const int number, loia::Vec<MusicXmlSpannerDesc> &starts, loia::Vec<MusicXmlSpannerDesc> &stops);
    loia::String metronome(double &r);
    void sound();
    void play();
    void swing();
    void dynamics();
    void harp_pedal();
    void other_direction();
    void handle_repeats(engraving::Measure *measure, const engraving::Fraction tick, bool &measure_has_coda, SegnoStack &segnos,
                        DelayedDirectionsList &delayed_directions);
    engraving::Marker *find_marker(const loia::String &repeat) const;
    engraving::Jump *find_jump(const loia::String &repeat) const;
    void handle_nmi_cmi(engraving::Measure *measure, const engraving::Fraction &tick, DelayedDirectionsList &delayed_directions);
    void handle_chord_sym(const engraving::Fraction &tick, HarmonyMap &harmony_map);
    void handle_tempo(loia::String &words_string);
    loia::String match_repeat(const loia::String &plain_words) const;
    void skip_log_curr_elem();
    bool is_likely_credit(const engraving::Fraction &tick) const;
    void text_to_dynamic(loia::String &text);
    void text_to_cresc_line(loia::String &text);
    void add_inferred_hairpin(const engraving::Fraction &tick, const bool is_vocal_staff);
    void add_inferred_tempo_line(const engraving::Fraction &tick);
    bool is_lyric_bracket() const;
    bool is_likely_subtitle(const engraving::Fraction &tick) const;
    bool is_likely_legally_downloaded(const engraving::Fraction &tick) const;
    bool is_likely_tempo_text(const engraving::track_idx_t track) const;
    void handle_fraction();
    bool is_likely_tempo_line(const engraving::track_idx_t track) const;
    engraving::Text *add_text_to_header(const engraving::TextStyleType text_style_type);
    void hide_redundant_header_text(const engraving::Text *inferred_text, const loia::Vec<loia::String> &meta_tags);
    bool is_likely_fingering(const loia::String &fingering_str) const;
    bool is_likely_sticking();
    bool is_likely_dynamic_range() const;
    engraving::PlayingTechniqueType get_playing_technique() const;
    void handle_drum_instrument(bool is_perc, engraving::Fraction tick) const;

    // void terminateInferredLine(const loia::Vec<TextLineBase*> &lines, const Fraction& tick);

    inline bool has_total_y() const { return has_relative_y_ || has_default_y_; }

    muse::XmlStreamReader &e_;
    engraving::Score *score_ = nullptr; // the score
    MusicXmlParserPass1 &pass1_;        // the pass1 results
    MusicXmlParserPass2 &pass2_;        // the pass2 results
    MusicXmlLogger *logger_ = nullptr;  // Error logger

    engraving::Color color_;
    engraving::Hairpin *inferred_hairpin_start_ = nullptr;
    engraving::GradualTempoChange *inferred_tempo_line_start_ = nullptr;
    loia::Vec<MusicXmlDynamic> dynamics_list_;
    loia::String font_family_;
    loia::String enclosure_;
    loia::String words_text_;
    loia::String metro_text_;
    loia::String rehearsal_text_;
    loia::String justify_;
    loia::String dyna_velocity_;
    loia::String snd_coda_;
    loia::String snd_dacapo_;
    loia::String snd_dalsegno_;
    loia::String snd_fine_;
    loia::String snd_segno_;
    loia::String snd_to_coda_;
    loia::String coda_id_;
    loia::String segno_id_;
    loia::String placement_;
    loia::String play_;
    bool has_default_y_ = false;
    double default_y_ = 0.0;
    bool has_relative_y_ = false;
    double relative_y_ = 0.0;
    double relative_x_ = 0.0;
    double tpo_metro_ = 0.0; // tempo according to metronome
    double tpo_sound_ = 0.0; // tempo according to sound
    bool visible_ = true;
    bool system_direction_ = false;
    loia::Pair<int, int> swing_ = {0, 0};
    loia::Vec<engraving::EngravingItem *> elems_;
    engraving::Fraction offset_;
    engraving::track_idx_t track_ = muse::nidx;
};

//---------------------------------------------------------
//   MusicXmlDelayedDirectionElement
//---------------------------------------------------------
/**
 Helper class to allow Direction elements to be sorted by _totalY
 before being added to the score.
 */

struct MusicXmlDelayedDirectionElement {
    inline MusicXmlDelayedDirectionElement(double total_y, engraving::EngravingItem *element, engraving::track_idx_t track,
                                           loia::String placement, engraving::Measure *measure, engraving::Fraction tick)
        : total_y_(total_y), element_(element), track_(track), placement_(placement), measure_(measure), tick_(tick) {}

    inline double total_y() const { return total_y_; }

    inline engraving::EngravingItem *element() const { return element_; }

    inline engraving::track_idx_t track() const { return track_; }

    inline const engraving::Fraction &tick() const { return tick_; }

    inline const loia::String &placement() const { return placement_; }

    inline engraving::Measure *measure() const { return measure_; }

private:
    double total_y_ = 0.0;
    engraving::EngravingItem *element_ = nullptr;
    engraving::track_idx_t track_ = muse::nidx;
    loia::String placement_;
    engraving::Measure *measure_ = nullptr;
    engraving::Fraction tick_;
};

//---------------------------------------------------------
//   MusicXmlInferredFingering
//---------------------------------------------------------
/**
 Helper class to allow Direction elements to be reinterpreted as fingerings
 */

struct MusicXmlInferredFingering {
    MusicXmlInferredFingering(double total_y, engraving::EngravingItem *element, loia::String &text, engraving::track_idx_t track,
                              loia::String placement, engraving::Measure *measure, engraving::Fraction tick, bool need_use_default_font);

    inline double total_y() const { return total_y_; }

    inline engraving::Fraction tick() const { return tick_; }

    inline engraving::track_idx_t track() const { return track_; }

    inline loia::Vec<loia::String> fingerings() const { return fingerings_; }

    bool find_and_add_to_notes(engraving::Measure *measure);
    MusicXmlDelayedDirectionElement *to_delayed_direction();

private:
    double total_y_;
    engraving::EngravingItem *element_;
    loia::String text_;
    loia::Vec<loia::String> fingerings_;
    engraving::track_idx_t track_;
    loia::String placement_;
    engraving::Measure *measure_;
    engraving::Fraction tick_;
    bool need_use_default_font_ = false;

    void round_tick(engraving::Measure *measure);
    void add_to_notes(loia::Vec<engraving::Note *> &notes) const;
};
} // namespace mu::iex::musicxml
