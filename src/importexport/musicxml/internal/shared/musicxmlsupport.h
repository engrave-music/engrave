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

#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "serialization/xmlstreamreader.h"

namespace mu::engraving {
enum class AccidentalType : unsigned char;
struct Articulation;
struct Chord;
struct ChordDescription;
struct Fraction;
struct Harmony;
struct HarmonyInfo;
struct HDegree;
struct Score;
enum class SymId;
enum class Key : signed char;
} // namespace mu::engraving

namespace mu::iex::musicxml {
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
