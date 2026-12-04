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

#include "instrtemplate.h"

#include <loia/algo.h>
#include <loia/hash_map.h>
#include <loia/limits.h>
#include <loia/str_view.h>
#include <loia/vec.h>

#include "bracket.h"
#include "containers.h"
#include "drumset.h"
#include "engrave/src/runtime/resource_filesystem.h"
#include "global/types/text_ops.h"
#include "log.h"
#include "rw/read/tread.h"
#include "rw/write/twrite.h"
#include "rw/xmlreader.h"
#include "rw/xmlwriter.h"
#include "scoreorder.h"
#include "stafftype.h"
#include "stringdata.h"
#include "translation.h"
#include "types/typesconv.h"
#include "utils.h"

using namespace mu;
using namespace mu::engraving;

namespace mu::engraving {
namespace {
constinit InstrumentCatalog *s_instrument_catalog = nullptr;

size_t levenshtein_distance(loia::StrView s1, loia::StrView s2) {
    const size_t n1 = s1.size();
    const size_t n2 = s2.size();
    loia::Vec<size_t> v;
    v.resize(n2 + 1);

    for (size_t j = 0; j <= n2; ++j) {
        v[j] = j;
    }

    for (size_t i = 0; i < n1; ++i) {
        v[0] = i + 1;
        size_t corner = i;
        for (size_t j = 0; j < n2; ++j) {
            const size_t upper = v[j + 1];
            if (s1[i] == s2[j]) {
                v[j + 1] = corner;
            } else {
                v[j + 1] = loia::min(v[j], loia::min(upper, corner)) + 1;
            }
            corner = upper;
        }
    }
    return v[n2];
}
} // namespace

InstrumentCatalog::InstrumentCatalog() { s_instrument_catalog = this; }

InstrumentCatalog &instrument_catalog() { return *s_instrument_catalog; }

InstrumentIndex::InstrumentIndex(int g, int i, const InstrumentTemplate *it) : group_index{g}, instr_index{i}, instr_template{it} {
    template_count = 0;
    for (const InstrumentGroup *ig : instrument_catalog().groups) {
        template_count += ig->instrument_templates.size();
    }
}

const InstrumentGenre *search_instrument_genre(const loia::String &id) {
    for (const InstrumentGenre *ig : instrument_catalog().genres) {
        if (ig->id == id) {
            return ig;
        }
    }
    return nullptr;
}

static const InstrumentFamily *search_instrument_family(const loia::String &name) {
    for (const InstrumentFamily *fam : instrument_catalog().families) {
        if (fam->id == name) {
            return fam;
        }
    }
    return nullptr;
}

static InstrumentGroup *search_instrument_group(const loia::String &id) {
    for (const InstrumentGroup *g : instrument_catalog().groups) {
        if (g->id == id) {
            return const_cast<InstrumentGroup *>(g);
        }
    }
    return nullptr;
}

static MidiArticulation search_articulation(const loia::String &name) {
    for (MidiArticulation a : instrument_catalog().articulations) {
        if (a.name == name) {
            return a;
        }
    }
    return MidiArticulation();
}

static int read_staff_idx(XmlReader &e) {
    int idx = e.int_attribute("staff", 1) - 1;
    if (idx >= ::mu::engraving::max_staves) {
        idx = ::mu::engraving::max_staves - 1;
    }
    if (idx < 0) {
        idx = 0;
    }
    return idx;
}

static TraitType trait_type_from_string(const loia::String &str) {
    static const loia::HashMap<loia::String, TraitType> types = [] {
        const loia::Pair<loia::String, TraitType> vals[] = {
            {"transposition", TraitType::TRANSPOSITION},
            {"tuning", TraitType::TUNING},
            {"course", TraitType::COURSE},
        };
        return loia::HashMap<loia::String, TraitType>::from_span(vals);
    }();

    return muse::value(types, muse::text_ops::to_lower(str), TraitType::UNKNOWN);
}

//---------------------------------------------------------
//   read InstrumentGroup
//---------------------------------------------------------

void InstrumentGroup::read(XmlReader &e) {
    id = e.attribute("id");
    name = muse::mtrc("engraving/instruments/group", e.attribute("name"));
    extended = e.int_attribute("extended", 0);

    while (e.read_next_start_element()) {
        const loia::StrView tag(e.name());
        if (tag == "instrument" || tag == "Instrument") {
            loia::String sid = e.attribute("id");
            InstrumentTemplate *t = const_cast<InstrumentTemplate *>(search_template(sid));
            if (t == 0) {
                t = new InstrumentTemplate;
                // init with global articulation
                t->midi_articulations.append_range(instrument_catalog().articulations.as_span());
                t->sequence_order = static_cast<int>(instrument_templates.size());
                instrument_templates.push_back(t);
            }
            t->read(e);
        } else if (tag == "ref") {
            const InstrumentTemplate *ttt = search_template(e.read_text());
            if (ttt) {
                InstrumentTemplate *t = new InstrumentTemplate(*ttt);
                instrument_templates.push_back(t);
            } else {
                LOGD("instrument reference not found <%s>", e.text().c_str());
            }
        } else if (tag == "name") {
            name = muse::mtrc("engraving/instruments/group", muse::text_ops::from_ascii(e.read_ascii_text()));
        } else if (tag == "extended") {
            extended = e.read_int();
        } else {
            e.unknown();
        }
    }
    if (id.empty()) {
        id = muse::text_ops::to_lower(name);
        muse::text_ops::replace_in_place(id, " ", "-");
    }

    for (const InstrumentTemplate *templ : instrument_templates) {
        const_cast<InstrumentTemplate *>(templ)->group_id = id;
    }
}

//---------------------------------------------------------
//   clear InstrumentGroup
//---------------------------------------------------------

void InstrumentGroup::clear() {
    muse::delete_all(instrument_templates);
    instrument_templates.clear();
}

//---------------------------------------------------------
//   InstrumentTemplate
//---------------------------------------------------------

InstrumentTemplate::InstrumentTemplate() {
    staff_count = 1;
    min_pitch_a = ::mu::engraving::min_pitch;
    max_pitch_a = ::mu::engraving::max_pitch;
    min_pitch_p = ::mu::engraving::min_pitch;
    max_pitch_p = ::mu::engraving::max_pitch;
    staff_group = StaffGroup::STANDARD;
    staff_type_preset = 0;
    use_drumset = false;
    drumset = 0;
    extended = false;
    single_note_dynamics = true;
    family = nullptr;

    for (int i = 0; i < ::mu::engraving::max_staves; ++i) {
        clef_types[i].concert_clef = ClefType::G;
        clef_types[i].transposing_clef = ClefType::G;
        staff_lines[i] = 5;
        small_staff[i] = false;
        bracket[i] = BracketType::NO_BRACKET;
        bracket_span[i] = 0;
    }
    transpose.diatonic = 0;
    transpose.chromatic = 0;
}

InstrumentTemplate::InstrumentTemplate(const InstrumentTemplate &t) { init(t); }

//---------------------------------------------------------
//   init
//---------------------------------------------------------

void InstrumentTemplate::init(const InstrumentTemplate &t) {
    id = t.id;
    sound_id = t.sound_id;
    track_name = t.track_name;
    instrument_name = t.instrument_name;
    description = t.description;
    music_xml_id = t.music_xml_id;
    staff_count = t.staff_count;
    extended = t.extended;
    min_pitch_a = t.min_pitch_a;
    max_pitch_a = t.max_pitch_a;
    min_pitch_p = t.min_pitch_p;
    max_pitch_p = t.max_pitch_p;
    transpose = t.transpose;
    staff_group = t.staff_group;
    staff_type_preset = t.staff_type_preset;
    use_drumset = t.use_drumset;
    drumset = t.drumset ? new Drumset(*t.drumset) : nullptr;
    string_data = t.string_data;
    midi_actions = t.midi_actions;
    genres = t.genres;
    channel = t.channel;
    family = t.family;
    single_note_dynamics = t.single_note_dynamics;
    sequence_order = t.sequence_order;
    trait = t.trait;
    group_id = t.group_id;
    glissando_style = t.glissando_style;
    barline_span = t.barline_span;

    for (int i = 0; i < ::mu::engraving::max_staves; ++i) {
        clef_types[i] = t.clef_types[i];
        staff_lines[i] = t.staff_lines[i];
        small_staff[i] = t.small_staff[i];
        bracket[i] = t.bracket[i];
        bracket_span[i] = t.bracket_span[i];
    }
}

InstrumentTemplate::~InstrumentTemplate() {
    delete drumset;
    drumset = nullptr;
}

InstrumentTemplate &InstrumentTemplate::operator=(const InstrumentTemplate &templ) {
    init(templ);
    return *this;
}

bool InstrumentTemplate::is_valid() const { return !id.empty(); }

//---------------------------------------------------------
//   write
//---------------------------------------------------------

void InstrumentTemplate::write(XmlWriter &xml) const {
    xml.start_element("Instrument", {{"id", id}});

    if (!sound_id.empty()) {
        xml.tag("soundId", sound_id);
    }

    write::TWrite::write(instrument_name, xml);

    if (!instrument_name.long_name().empty()) {
        xml.tag("trackName", instrument_name.long_name());
    }
    xml.tag("description", description);
    xml.tag("musicXMLid", music_xml_id);
    if (extended) {
        xml.tag("extended", extended);
    }
    write::TWrite::write(&string_data, xml);
    if (staff_count > 1) {
        xml.tag("staves", static_cast<int>(staff_count));
    }
    for (staff_idx_t i = 0; i < staff_count; ++i) {
        if (clef_types[i].concert_clef == clef_types[i].transposing_clef) {
            if (i) {
                xml.tag("clef", {{"staff", i + 1}}, TConv::to_xml(clef_types[i].concert_clef));
            } else {
                xml.tag("clef", TConv::to_xml(clef_types[i].concert_clef));
            }
        } else {
            if (i) {
                xml.tag("concertClef", {{"staff", i + 1}}, TConv::to_xml(clef_types[i].concert_clef));
                xml.tag("transposingClef", {{"staff", i + 1}}, TConv::to_xml(clef_types[i].transposing_clef));
            } else {
                xml.tag("concertClef", TConv::to_xml(clef_types[i].concert_clef));
                xml.tag("transposingClef", TConv::to_xml(clef_types[i].transposing_clef));
            }
        }
        if (staff_lines[i] != 5) {
            if (i) {
                xml.tag("stafflines", {{"staff", i + 1}}, staff_lines[i]);
            } else {
                xml.tag("stafflines", staff_lines[i]);
            }
        }
        if (small_staff[i]) {
            if (i) {
                xml.tag("smallStaff", {{"staff", i + 1}}, small_staff[i]);
            } else {
                xml.tag("smallStaff", small_staff[i]);
            }
        }

        if (bracket[i] != BracketType::NO_BRACKET) {
            if (i) {
                xml.tag("bracket", {{"staff", i + 1}}, int(bracket[i]));
            } else {
                xml.tag("bracket", int(bracket[i]));
            }
        }
        if (bracket_span[i] != 0) {
            if (i) {
                xml.tag("bracketSpan", {{"staff", i + 1}}, bracket_span[i]);
            } else {
                xml.tag("bracketSpan", bracket_span[i]);
            }
        }
        if (barline_span[i]) {
            if (i > 0) {
                xml.tag("barlineSpan", {{"staff", i + 1}}, int{barline_span[i]});
            } else {
                xml.tag("barlineSpan", int{barline_span[i]});
            }
        }
    }
    if (min_pitch_a != ::mu::engraving::min_pitch || max_pitch_a != ::mu::engraving::max_pitch) {
        xml.tag("aPitchRange", muse::text_ops::arg("%1-%2", min_pitch_a, max_pitch_a));
    }
    if (min_pitch_p != ::mu::engraving::min_pitch || max_pitch_p != ::mu::engraving::max_pitch) {
        xml.tag("pPitchRange", muse::text_ops::arg("%1-%2", min_pitch_p, max_pitch_p));
    }
    if (transpose.diatonic) {
        xml.tag("transposeDiatonic", transpose.diatonic);
    }
    if (transpose.chromatic) {
        xml.tag("transposeChromatic", transpose.chromatic);
    }
    if (use_drumset) {
        xml.tag("drumset", int(use_drumset));
    }
    if (drumset) {
        drumset->save(xml);
    }

    if (!single_note_dynamics) { // default is true
        xml.tag("singleNoteDynamics", single_note_dynamics);
    }

    xml.tag("glissandoStyle", TConv::to_xml(glissando_style));

    for (const NamedEventList &a : midi_actions) {
        write::TWrite::write(&a, xml, "MidiAction");
    }
    for (const InstrChannel &a : channel) {
        write::TWrite::write(&a, xml, nullptr);
    }
    for (const MidiArticulation &ma : midi_articulations) {
        bool is_global = false;
        for (const MidiArticulation &ga : instrument_catalog().articulations) {
            if (ma == ga) {
                is_global = true;
                break;
            }
        }
        if (!is_global) {
            write::TWrite::write(&ma, xml);
        }
    }
    if (family) {
        xml.tag("family", family->id);
    }

    xml.end_element();
}

//---------------------------------------------------------
//   read
//---------------------------------------------------------

loia::String translate_instrument_name(const loia::String &instrument_id, const loia::String &name_type, const loia::String &text) {
    loia::String disambiguation = instrument_id + ' ' + name_type;
    return muse::mtrc("engraving/instruments", text, disambiguation);
}

void InstrumentTemplate::read(XmlReader &e) {
    id = e.attribute("id");

    while (e.read_next_start_element()) {
        const loia::StrView tag(e.name());

        if (tag == "soundId") {
            sound_id = e.read_text();
        } else if (tag == "longName" || tag == "name") { // "name" is obsolete
            [[maybe_unused]] int pos = e.int_attribute("pos", 0);
            instrument_name.set_long_name(translate_instrument_name(id, "longName", e.read_text()));
        } else if (tag == "shortName" || tag == "short-name") { // "short-name" is obsolete
            [[maybe_unused]] int pos = e.int_attribute("pos", 0);
            instrument_name.set_short_name(translate_instrument_name(id, "shortName", e.read_text()));
        } else if (tag == "trackName") {
            track_name = translate_instrument_name(id, "trackName", e.read_text());
        } else if (tag == "description") {
            description = translate_instrument_name(id, "description", e.read_text());
        } else if (tag == "extended") {
            extended = e.read_int();
        } else if (tag == "staves") {
            staff_count = e.read_int();
            bracket_span[0] = static_cast<int>(staff_count);
            //                  for (int i = 0; i < staves-1; ++i)
            //                        barlineSpan[i] = true;
        } else if (tag == "clef") { // sets both transposing and concert clef
            int idx = read_staff_idx(e);
            ClefType ct = TConv::from_xml(e.read_ascii_text(), ClefType::G);
            clef_types[idx].concert_clef = ct;
            clef_types[idx].transposing_clef = ct;
        } else if (tag == "concertClef") {
            int idx = read_staff_idx(e);
            clef_types[idx].concert_clef = TConv::from_xml(e.read_ascii_text(), ClefType::G);
        } else if (tag == "transposingClef") {
            int idx = read_staff_idx(e);
            clef_types[idx].transposing_clef = TConv::from_xml(e.read_ascii_text(), ClefType::G);
        } else if (tag == "stafflines") {
            int idx = read_staff_idx(e);
            staff_lines[idx] = e.read_int();
        } else if (tag == "smallStaff") {
            int idx = read_staff_idx(e);
            small_staff[idx] = e.read_int();
        } else if (tag == "bracket") {
            int idx = read_staff_idx(e);
            bracket[idx] = BracketType(e.read_int());
        } else if (tag == "bracketSpan") {
            int idx = read_staff_idx(e);
            bracket_span[idx] = e.read_int();
        } else if (tag == "barlineSpan") {
            int idx = read_staff_idx(e);
            int span = e.read_int();
            for (int i = 0; i < span - 1; ++i) {
                barline_span[idx + i] = true;
            }
        } else if (tag == "aPitchRange") {
            set_pitch_range(e.read_text(), min_pitch_a, max_pitch_a);
        } else if (tag == "pPitchRange") {
            set_pitch_range(e.read_text(), min_pitch_p, max_pitch_p);
        } else if (tag == "transposition") { // obsolete
            int i = e.read_int();
            transpose.chromatic = i;
            transpose.diatonic = Interval::chromatic2diatonic(i);
        } else if (tag == "transposeChromatic") {
            transpose.chromatic = e.read_int();
        } else if (tag == "transposeDiatonic") {
            transpose.diatonic = e.read_int();
        } else if (tag == "traitName") {
            trait.type = trait_type_from_string(e.attribute("type"));
            loia::String trait_name = translate_instrument_name(id, "traitName", e.read_text());
            trait.is_default = trait_name.contains('*');
            trait.is_hidden_on_score = trait_name.contains('(') && trait_name.contains(')');
            muse::text_ops::remove_first_char(trait_name, U'*');
            muse::text_ops::remove_first_char(trait_name, U'(');
            muse::text_ops::remove_first_char(trait_name, U')');
            trait.name = loia::move(trait_name);
        } else if (tag == "StringData") {
            read::TRead::read(&string_data, e);
        } else if (tag == "drumset") {
            use_drumset = e.read_int();
        } else if (tag == "Drum") {
            // if we see one of these tags, a custom drumset will be created
            if (!drumset) {
                drumset = new Drumset(*sm_drumset);
                drumset->clear();
            }
            drumset->load_drum(e);
        } else if (tag == "percussionPanelColumns") {
            // if we see one of these tags, a custom drumset will be created
            if (!drumset) {
                drumset = new Drumset(*sm_drumset);
                drumset->clear();
            }
            drumset->set_percussion_panel_columns(e.read_int());
        } else if (tag == "MidiAction") {
            NamedEventList a;
            read::TRead::read(&a, e);
            midi_actions.push_back(a);
        } else if (tag == "Channel" || tag == "channel") {
            InstrChannel a;
            read::TRead::read(&a, e, nullptr);
            channel.push_back(a);
        } else if (tag == "Articulation") {
            MidiArticulation a;
            read::TRead::read(&a, e);
            size_t n = midi_articulations.size();
            size_t i;
            for (i = 0; i < n; ++i) {
                if (midi_articulations[i].name == a.name) {
                    midi_articulations[i] = a;
                    break;
                }
            }
            if (i == n) {
                midi_articulations.push_back(a);
            }
        } else if (tag == "stafftype") {
            int staff_idx = read_staff_idx(e);
            loia::String xml_preset_name = e.attribute("staffTypePreset");
            loia::String stf_group = e.read_text();
            if (stf_group == "percussion") {
                staff_group = StaffGroup::PERCUSSION;
            } else if (stf_group == "tablature") {
                staff_group = StaffGroup::TAB;
            } else {
                staff_group = StaffGroup::STANDARD;
            }
            staff_type_preset = 0;
            if (!xml_preset_name.empty()) {
                staff_type_preset = StaffType::preset_from_xml_name(xml_preset_name);
            }
            if (!staff_type_preset || staff_type_preset->group() != staff_group) {
                staff_type_preset = StaffType::get_default_preset(staff_group);
            }
            if (staff_type_preset) {
                staff_lines[staff_idx] = staff_type_preset->lines();
            }
        } else if (tag == "init") {
            loia::String val(e.read_text());
            const InstrumentTemplate *ttt = search_template(val);
            if (ttt) {
                loia::String id_value = id;
                init(*ttt);
                id = id_value;
            } else {
                LOGD("InstrumentTemplate:: init instrument <%s> not found", val.c_str());
            }
        } else if (tag == "musicXMLid") {
            music_xml_id = e.read_text();
        } else if (tag == "family") {
            family = search_instrument_family(e.read_text());
        } else if (tag == "genre") {
            loia::String val(e.read_text());
            link_genre(val);
        } else if (tag == "singleNoteDynamics") {
            single_note_dynamics = e.read_bool();
        } else if (tag == "glissandoStyle") {
            glissando_style = TConv::from_xml(e.read_ascii_text(), GlissandoStyle::CHROMATIC);
        } else {
            e.unknown();
        }
    }
    if (channel.empty()) {
        InstrChannel a;
        a.set_chorus(0);
        a.set_reverb(0);
        a.set_name(loia::String(InstrChannel::default_name));
        a.set_program(0);
        a.set_bank(0);
        a.set_volume(90);
        a.set_pan(0);
        channel.push_back(a);
    }

    if (track_name.empty() && !instrument_name.long_name().empty()) {
        track_name = instrument_name.long_name();
    }
    if (description.empty() && !instrument_name.short_name().empty()) {
        description = instrument_name.short_name();
    }
    if (id.empty()) {
        id = muse::text_ops::to_lower(track_name);
        muse::text_ops::replace_char(id, U' ', U'-');
    }

    if (staff_count == 0) {
        LOGD(" 2Instrument: staves == 0 <%s>", id.c_str());
    }
}

//---------------------------------------------------------
//   setPitchRange
//---------------------------------------------------------

void InstrumentTemplate::set_pitch_range(const loia::String &s, int &a, int &b) const {
    loia::Vec<loia::StrView> sl = muse::text_ops::split(s, '-');
    if (sl.size() != 2) {
        a = ::mu::engraving::min_pitch;
        b = ::mu::engraving::max_pitch;
        return;
    }
    a = muse::text_ops::to_int(sl[0]);
    b = muse::text_ops::to_int(sl[1]);
}

InstrumentCatalog::~InstrumentCatalog() {
    for (const InstrumentGroup *group : groups) {
        const_cast<InstrumentGroup *>(group)->clear();
    }
    muse::delete_all(groups);
    muse::delete_all(genres);
    muse::delete_all(families);
    s_instrument_catalog = nullptr;
}

//---------------------------------------------------------
//   loadInstrumentTemplates
//---------------------------------------------------------

bool load_instrument_templates(loia::StrView instr_templates_path) {
    auto data = muse::io::file_system()->read_file(instr_templates_path);
    if (!data) {
        LOGE() << "Could not load instrument templates from " << instr_templates_path << ": " << data.error().message;
        return false;
    }

    XmlReader e(*data);
    while (e.read_next_start_element()) {
        if (e.name() == "museScore") {
            while (e.read_next_start_element()) {
                const loia::StrView tag(e.name());
                if (tag == "instrument-group" || tag == "InstrumentGroup") {
                    loia::String id_group(e.attribute("id"));
                    InstrumentGroup *group = search_instrument_group(id_group);
                    if (group == 0) {
                        group = new InstrumentGroup;
                        instrument_catalog().groups.push_back(group);
                    }
                    group->read(e);
                } else if (tag == "Articulation") {
                    // read global articulation
                    loia::String name(e.attribute("name"));
                    MidiArticulation a = search_articulation(name);
                    read::TRead::read(&a, e);
                    instrument_catalog().articulations.push_back(a);
                } else if (tag == "Genre") {
                    loia::String id_genre(e.attribute("id"));
                    InstrumentGenre *genre = const_cast<InstrumentGenre *>(search_instrument_genre(id_genre));
                    if (!genre) {
                        genre = new InstrumentGenre;
                        instrument_catalog().genres.push_back(genre);
                    }
                    genre->read(e);
                } else if (tag == "Family") {
                    loia::String id_family(e.attribute("id"));
                    InstrumentFamily *fam = const_cast<InstrumentFamily *>(search_instrument_family(id_family));
                    if (!fam) {
                        fam = new InstrumentFamily;
                        instrument_catalog().families.push_back(fam);
                    }
                    fam->read(e);
                } else if (tag == "Order") {
                    ScoreOrder order;
                    order.read(e);
                    instrument_catalog().orders.push_back(order);
                } else {
                    e.unknown();
                }
            }
        }
    }

    return true;
}

const InstrumentTemplate *search_template(const loia::String &name) {
    for (const InstrumentGroup *g : instrument_catalog().groups) {
        for (const InstrumentTemplate *it : g->instrument_templates) {
            if (it->id == name) {
                return it;
            }
        }
    }
    return 0;
}

// Given an unknown instrument (i.e. one that lacks a valid MuseScore ID),
// compare it to each of our built-in instruments and return the strongest
// available match, or `nullptr` if no match is found.
//
// Match strength is determined according to multiple factors (see code). Feel
// free to add more factors to this function. Please don't create new functions
// that only consider a subset of factors. You can disable matching against a
// specific factor by setting it to its default value in the input instrument.
//
// Use this to recognize instruments in pre-3.6 score files, and in non-native
// formats like MIDI and MusicXML (e.g. see importmusicxmlpass2.cpp). This
// ensures the correct sound and engraving properties are loaded.

const InstrumentTemplate *combined_template_search(const Instrument &instrument) {
    const InstrChannel *const channel = instrument.channel(0);
    const int bank = channel->bank();
    const int program = channel->program();
    const int transpose_chromatic = instrument.transpose().chromatic;
    const int transpose_key = (transpose_chromatic % 12) + (transpose_chromatic < 0 ? 12 : 0); // 0=C, 1=C#/Db, 2=D...
    const loia::String &track_name = instrument.track_name();
    const loia::String &trait_name = instrument.trait().name;
    loia::String music_xml_id = instrument.music_xml_id();

    if (music_xml_id.empty() && track_name.empty() && bank == 0 && program == -1) {
        return nullptr; // Not enough information to find a matching template.
    }

    if (music_xml_id.empty()) {
        if (muse::text_ops::contains_ignore_case(track_name, "drum")) {
            music_xml_id = "drum.group.set";
        } else if (track_name == "MusicXML Part" || muse::text_ops::contains_ignore_case(track_name, "piano")) {
            music_xml_id = "keyboard.piano";
        }
    } else {
        // Workaround for old generic instrument templates.
        if ((music_xml_id == "wind.reed.clarinet" || music_xml_id == "brass.trumpet") && (trait_name == "B♭" || transpose_key == 10)) {
            music_xml_id.append(".bflat");
        }
    }

    // Perform a weighted search over instrument names. Current limitations:
    // * We only check in the Preferences language. (Ideally we'd check English, German & Italian.)
    // * We don't consider aliases (e.g. we look for "Violoncello" but not "Double Bass").
    static constexpr int track_name_weight = 128;
    static constexpr int long_name_weight = 64;
    static constexpr int short_name_weight = 16; // Not standardized outside MuseScore.
    static constexpr int trait_name_weight = 4;  // More reliable than transposition interval.

    // Also search over these parameters, which don't depend on the language.
    static constexpr int musicxml_id_weight = 32;      // Not unique. Newer, more specialist IDs aren't in old files.
    static constexpr int midi_weight = 8;              // Standardization limited to General MIDI Level 2.
    static constexpr int transposition_key_weight = 2; // Unreliable (e.g. in concert-pitch MusicXML).
    static constexpr int transposition_octave_weight = 1;

    // Optimize performance: Ignore low-strength matches.
    static constexpr int min_match_strength = midi_weight;

    // Also consider name almost-matches (i.e. fuzzy text search).
    static constexpr size_t initial_levenshtein_distance = loia::max_value<size_t>();

    const InstrumentTemplate *best_match = nullptr;
    int best_match_strength = min_match_strength;
    auto best_match_lev_dist = initial_levenshtein_distance;

    for (const InstrumentGroup *group : instrument_catalog().groups) {
        for (const InstrumentTemplate *templ : group->instrument_templates) {
            if (templ->trait.name == "[hide]") {
                continue;
            }

            int match_strength = 0;

            if (!track_name.empty() && track_name == templ->track_name) {
                match_strength += track_name_weight;
            }

            if (!instrument.long_name().empty() && instrument.long_name() == templ->instrument_name.long_name()) {
                match_strength += long_name_weight;
            }

            if (!instrument.short_name().empty() && instrument.short_name() == templ->instrument_name.short_name()) {
                match_strength += short_name_weight;
            }

            if (!trait_name.empty() && trait_name == templ->trait.name) {
                match_strength += trait_name_weight;
            }

            if (!music_xml_id.empty() && music_xml_id == templ->music_xml_id) {
                match_strength += musicxml_id_weight;
            }

            for (const InstrChannel &templ_channel : templ->channel) {
                if (bank == templ_channel.bank() && program == templ_channel.program()) {
                    match_strength += midi_weight;
                    break;
                }
            }

            const int chromatic_diff = std::abs(transpose_chromatic - templ->transpose.chromatic);

            if (chromatic_diff % 12 == 0) { // Same key.
                match_strength += transposition_key_weight;
            }

            if (chromatic_diff < 12) { // Same octave.
                match_strength += transposition_octave_weight;
            }

            if (match_strength < best_match_strength) {
                continue; // Keep looking.
            }

            if (match_strength > best_match_strength) {
                best_match = templ;
                best_match_strength = match_strength;
                best_match_lev_dist = initial_levenshtein_distance; // Reset.
            }

            // Find smallest lev. dist. among templates with match strength equal to best.
            auto lev_dist = initial_levenshtein_distance;

            if (!track_name.empty()) {
                lev_dist = levenshtein_distance(track_name.view(), templ->track_name.view());
            }

            lev_dist = loia::min(lev_dist, levenshtein_distance(instrument.long_name().view(), templ->instrument_name.long_name().view()));

            if (lev_dist < best_match_lev_dist) {
                best_match = templ;
                best_match_lev_dist = lev_dist;
            }
        }
    }

    return best_match;
}

const InstrumentTemplate *search_template_for_music_xml_id(const loia::String &mxml_id) {
    for (const InstrumentGroup *g : instrument_catalog().groups) {
        for (const InstrumentTemplate *it : g->instrument_templates) {
            if (it->music_xml_id == mxml_id) {
                return it;
            }
        }
    }
    return 0;
}

const InstrumentTemplate *search_template_for_instr_name_list(const loia::Vec<loia::String> &name_list, bool use_drumset,
                                                              bool case_sensitive) {
    const InstrumentTemplate *best_match = nullptr; // default if no matches
    int best_match_strength = 0;                    // higher for better matches

    for (const loia::String &name : name_list) {
        if (name.empty()) {
            continue;
        }

        const auto string_equals_name = [&](const loia::String &s) {
            return case_sensitive ? s == name : muse::text_ops::equals_ignore_case(s, name);
        };

        for (const InstrumentGroup *g : instrument_catalog().groups) {
            for (const InstrumentTemplate *it : g->instrument_templates) {
                if (it->use_drumset != use_drumset) {
                    continue;
                }

                int match_strength =
                    0 + (4 * (string_equals_name(it->track_name) ? 1 : 0)) // most weight to track name since there are fewer duplicates
                    + (2 * (string_equals_name(it->instrument_name.long_name()) ? 1 : 0)) +
                    (1 * (string_equals_name(it->instrument_name.short_name()) ? 1 : 0)); // least weight to short name
                const int perfect_match_strength = 7;
                assert(match_strength <= perfect_match_strength);
                if (match_strength > best_match_strength) {
                    best_match = it;
                    best_match_strength = match_strength;
                    if (best_match_strength == perfect_match_strength) {
                        break; // stop looking for matches
                    }
                }
            }
        }
    }

    if (!best_match) {
        for (const loia::String &name : name_list) {
            const auto text = name.view();
            const auto is_drumset = [&] {
                for (size_t i = 0; i + 7 <= text.size(); ++i) {
                    auto tail = text.substr(i);
                    if (!muse::text_ops::starts_with_ignore_case(tail, "drum")) {
                        continue;
                    }
                    tail.remove_prefix(tail[4] == ' ' ? 5 : 4);
                    if (muse::text_ops::starts_with_ignore_case(tail, "set") || muse::text_ops::starts_with_ignore_case(tail, "kit")) {
                        return true;
                    }
                }
                return false;
            };
            if (is_drumset()) {
                return search_template("drumset"); // Large Drum Kit
            }

            if (muse::text_ops::contains_ignore_case(name, "drum") || muse::text_ops::contains_ignore_case(name, "percussion")) {
                return search_template("percussion-synthesizer"); // General MIDI percussion
            }

            if (muse::text_ops::contains_ignore_case(name, "piano")) {
                return search_template("piano");
            }
        }
    }

    return best_match; // nullptr if no matches found
}

const InstrumentTemplate *search_template_for_midi_program(int bank, int program, bool use_drumset) {
    for (const InstrumentGroup *g : instrument_catalog().groups) {
        for (const InstrumentTemplate *it : g->instrument_templates) {
            if (it->use_drumset != use_drumset) {
                continue;
            }

            for (const InstrChannel &channel : it->channel) {
                if (channel.bank() == bank && channel.program() == program) {
                    return it;
                }
            }
        }
    }

    return nullptr;
}

void add_template_to_group(const InstrumentTemplate *templ, const loia::String &group_id) {
    IF_ASSERT_FAILED(templ) { return; }

    InstrumentGroup *group = search_instrument_group(group_id);
    if (group) {
        group->instrument_templates.push_back(templ);
    }
}

//---------------------------------------------------------
//   searchTemplateIndexForTrackName
//---------------------------------------------------------

InstrumentIndex search_template_index_for_track_name(const loia::String &track_name) {
    int inst_index = 0;
    int grp_index = 0;
    for (const InstrumentGroup *g : instrument_catalog().groups) {
        for (const InstrumentTemplate *it : g->instrument_templates) {
            if (it->track_name == track_name) {
                return InstrumentIndex(grp_index, inst_index, it);
            }
            ++inst_index;
        }
        ++grp_index;
    }
    return InstrumentIndex(-1, -1, nullptr);
}

//---------------------------------------------------------
//   searchTemplateIndexForId
//---------------------------------------------------------

InstrumentIndex search_template_index_for_id(const loia::String &id) {
    int inst_index = 0;
    int grp_index = 0;
    for (const InstrumentGroup *g : instrument_catalog().groups) {
        for (const InstrumentTemplate *it : g->instrument_templates) {
            if (it->id == id) {
                return InstrumentIndex(grp_index, inst_index, it);
            }
            ++inst_index;
        }
        ++grp_index;
    }
    return InstrumentIndex(-1, inst_index, nullptr);
}

//---------------------------------------------------------
//   linkGenre
//      link the current instrument template to the genre list specified by "genre"
//      Each genre is a list of pointers to instrument templates
//      The list of genres is at application level
//---------------------------------------------------------

void InstrumentTemplate::link_genre(const loia::String &genre) {
    const InstrumentGenre *ig = search_instrument_genre(genre);
    if (ig) {
        genres.push_back(ig);
    }
}

void InstrumentGenre::write(XmlWriter &xml) const {
    xml.start_element("Genre", {{"id", id}});
    xml.tag("name", name);
    xml.end_element();
}

void InstrumentGenre::read(XmlReader &e) {
    id = e.attribute("id");
    while (e.read_next_start_element()) {
        const loia::StrView tag(e.name());
        if (tag == "name") {
            name = muse::mtrc("engraving/instruments/genre", e.read_text());
        } else {
            e.unknown();
        }
    }
}

void InstrumentFamily::write(XmlWriter &xml) const {
    xml.start_element("Family", {{"id", id}});
    xml.tag("name", name);
    xml.end_element();
}

void InstrumentFamily::read(XmlReader &e) {
    id = e.attribute("id");
    while (e.read_next_start_element()) {
        const loia::StrView tag(e.name());
        if (tag == "name") {
            name = muse::mtrc("engraving/instruments/family", e.read_text());
        } else {
            e.unknown();
        }
    }
}

//---------------------------------------------------------
//   clefType
//---------------------------------------------------------

ClefTypeList InstrumentTemplate::clef_type(staff_idx_t staff_idx) const {
    if (staff_idx < staff_count) {
        return clef_types[staff_idx];
    }
    return clef_types[0];
}

loia::String InstrumentTemplate::family_id() const { return family ? family->id : loia::String(); }

bool InstrumentTemplate::contains_genre(const loia::String &genre_id) const {
    for (const InstrumentGenre *genre : genres) {
        if (genre->id == genre_id) {
            return true;
        }
    }

    return false;
}

//---------------------------------------------------------
//   defaultClef
//    traverse the instrument list for first instrument
//    with midi patch 'program'. Return the default clef
//    for this instrument.
//---------------------------------------------------------

ClefType default_clef(int program) {
    if (program >= 24 && program < 32) { // this are guitars
        return ClefType::G8_VB;
    } else if (program >= 32 && program < 40) { // this is bass
        return ClefType::F8_VB;
    }

    for (const InstrumentGroup *g : instrument_catalog().groups) {
        for (const InstrumentTemplate *it : g->instrument_templates) {
            if (it->channel[0].bank() == 0 && it->channel[0].program() == program) {
                return it->clef_types[0].concert_clef;
            }
        }
    }
    return ClefType::G;
}
} // namespace mu::engraving
