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
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "clef.h"
#include "instrument.h"
#include "mscore.h"
#include "scoreorder.h"
#include "stringdata.h"

namespace mu::engraving {
struct XmlWriter;
struct XmlReader;
struct Part;
struct Staff;
struct StaffType;

//---------------------------------------------------------
//   InstrumentGenre
//---------------------------------------------------------

struct InstrumentGenre {
    loia::String id;
    loia::String name;

    inline InstrumentGenre() {}

    void write(XmlWriter &xml) const;
    void read(XmlReader &);
};

//---------------------------------------------------------
//   InstrumentFamily
//---------------------------------------------------------

struct InstrumentFamily {
    loia::String id;
    loia::String name;

    inline InstrumentFamily() {}

    void write(XmlWriter &xml) const;
    void read(XmlReader &);
};

//---------------------------------------------------------
//   InstrumentTemplate
//---------------------------------------------------------

struct InstrumentTemplate {
    InstrumentTemplate();
    InstrumentTemplate(const InstrumentTemplate &);
    ~InstrumentTemplate();
    InstrumentTemplate &operator=(const InstrumentTemplate &);

    loia::String id;
    loia::String sound_id;
    loia::String track_name;
    InstrumentLabel instrument_name;
    loia::String music_xml_id; ///< used in MusicXML 3.0
    loia::String description;  ///< a longer description of the instrument

    loia::usize staff_count = 0;
    int sequence_order = 0;

    Trait trait;

    int min_pitch_a = 0; // pitch range playable by an amateur
    int max_pitch_a = 0;
    int min_pitch_p = 0; // pitch range playable by professional
    int max_pitch_p = 0;

    Interval transpose; // for transposing instruments

    StaffGroup staff_group;
    const StaffType *staff_type_preset = nullptr;
    bool use_drumset = false;
    Drumset *drumset = nullptr;

    StringData string_data;

    loia::Vec<NamedEventList> midi_actions;
    loia::Vec<MidiArticulation> midi_articulations;
    loia::Vec<InstrChannel> channel;
    loia::Vec<const InstrumentGenre *> genres; //; list of genres this instrument belongs to
    const InstrumentFamily *family = nullptr;  //; family the instrument belongs to

    ClefTypeList clef_types[::mu::engraving::max_staves];
    int staff_lines[::mu::engraving::max_staves];
    BracketType bracket[::mu::engraving::max_staves]; // bracket type (NO_BRACKET)
    int bracket_span[::mu::engraving::max_staves];
    loia::Array<bool, ::mu::engraving::max_staves> barline_span{};
    bool small_staff[::mu::engraving::max_staves];

    bool extended = false; // belongs to extended instrument set if true
    bool single_note_dynamics = false;

    loia::String group_id;

    GlissandoStyle glissando_style = GlissandoStyle::CHROMATIC;

    bool is_valid() const;

    void write(XmlWriter &xml) const;
    void read(XmlReader &);
    ClefTypeList clef_type(staff_idx_t staff_idx) const;
    loia::String family_id() const;
    bool contains_genre(const loia::String &genre_id) const;

private:
    void init(const InstrumentTemplate &);
    void set_pitch_range(const loia::String &s, int &a, int &b) const;
    void link_genre(const loia::String &);
};

//---------------------------------------------------------
//   InstrumentGroup
//---------------------------------------------------------

struct InstrumentGroup {
    loia::String id;
    loia::String name;
    bool extended; // belongs to extended instruments set if true
    loia::Vec<const InstrumentTemplate *> instrument_templates;
    void read(XmlReader &);
    void clear();

    inline InstrumentGroup() { extended = false; }
};

//---------------------------------------------------------
//   InstrumentIndex
//---------------------------------------------------------

struct InstrumentIndex {
    int group_index = 0;
    int instr_index = 0;
    loia::usize template_count = 0;
    const InstrumentTemplate *instr_template = nullptr;

    InstrumentIndex(int g, int i, const InstrumentTemplate *it);
};

struct InstrumentCatalog {
    InstrumentCatalog();
    ~InstrumentCatalog();

    InstrumentCatalog(const InstrumentCatalog &) = delete;
    InstrumentCatalog &operator=(const InstrumentCatalog &) = delete;

    loia::Vec<const InstrumentGroup *> groups;
    loia::Vec<const InstrumentGenre *> genres;
    loia::Vec<const InstrumentFamily *> families;
    loia::Vec<MidiArticulation> articulations;
    loia::Vec<ScoreOrder> orders;
};

InstrumentCatalog &instrument_catalog();
extern bool load_instrument_templates(loia::StrView instr_templates_path);
extern const InstrumentTemplate *combined_template_search(const Instrument &instrument);
extern InstrumentIndex search_template_index_for_track_name(const loia::String &track_name);
extern InstrumentIndex search_template_index_for_id(const loia::String &id);
extern const InstrumentTemplate *search_template(const loia::String &name);
extern const InstrumentTemplate *search_template_for_music_xml_id(const loia::String &mxml_id);
extern const InstrumentTemplate *search_template_for_instr_name_list(const loia::Vec<loia::String> &name_list, bool use_drumset = false,
                                                                     bool case_sensitive = true);
extern const InstrumentTemplate *search_template_for_midi_program(int bank, int program, bool use_drumset = false);
extern const InstrumentGenre *search_instrument_genre(const loia::String &id);

extern void add_template_to_group(const InstrumentTemplate *templ, const loia::String &group_id);

extern ClefType default_clef(int patch);
} // namespace mu::engraving
