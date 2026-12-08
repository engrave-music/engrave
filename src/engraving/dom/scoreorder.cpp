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
#include "scoreorder.h"

#include <loia/algo.h>
#include <loia/types.h>
#include <loia/utility.h>

#include "../editing/editstaffbrackets.h"
#include "dom/bracketitem.h"
#include "dom/instrtemplate.h"
#include "dom/part.h"
#include "dom/score.h"
#include "dom/staff.h"
#include "editing/mutationsession.h"
#include "global/types/text_ops.h"
#include "log.h"
#include "rw/xmlreader.h"
#include "rw/xmlwriter.h"

using namespace mu;

namespace mu::engraving {
static const loia::String soloists_id("<soloists>");
static const loia::String unsorted_id("<unsorted>");

//---------------------------------------------------------
//   clone
//---------------------------------------------------------

ScoreOrder ScoreOrder::clone() const {
    ScoreOrder new_order;

    new_order.id = id;
    new_order.name = name;
    new_order.customized = customized;
    new_order.instrument_map = instrument_map;

    for (const ScoreGroup &sg : groups) {
        ScoreGroup new_group;

        new_group.family = sg.family;
        new_group.section = sg.section;
        new_group.unsorted = sg.unsorted;
        new_group.not_unsorted = sg.not_unsorted;
        new_group.bracket = sg.bracket;
        new_group.bar_line_span = sg.bar_line_span;
        new_group.thin_bracket = sg.thin_bracket;

        new_order.groups.push_back(new_group);
    }

    return new_order;
}

//---------------------------------------------------------
//   readBoolAttribute
//---------------------------------------------------------

bool ScoreOrder::operator==(const ScoreOrder &order) const { return id == order.id; }

bool ScoreOrder::operator!=(const ScoreOrder &order) const { return !(*this == order); }

bool ScoreOrder::read_bool_attribute(XmlReader &reader, const char *attr_name, bool defvalue) {
    if (!reader.has_attribute(attr_name)) {
        return defvalue;
    }
    loia::String attr{reader.attribute(attr_name)};
    if (muse::text_ops::to_lower(attr) == "false") {
        return false;
    } else if (muse::text_ops::to_lower(attr) == "true") {
        return true;
    }
    LOGD("invalid value \"%s\" for attribute \"%s\", using default \"%d\"", attr.c_str(), attr_name, defvalue);
    return defvalue;
}

//---------------------------------------------------------
//   readInstrument
//---------------------------------------------------------

void ScoreOrder::read_instrument(XmlReader &reader) {
    loia::String instrument_id{reader.attribute("id")};
    if (!mu::engraving::search_template(instrument_id)) {
        LOGD("cannot find instrument templates for <%s>", instrument_id.c_str());
        reader.skip_current_element();
        return;
    }
    while (reader.read_next_start_element()) {
        if (reader.name() == "family") {
            InstrumentOverwrite io;
            io.id = reader.attribute("id");
            io.name = reader.read_text();
            instrument_map.insert({instrument_id, io});
        } else {
            reader.unknown();
        }
    }
}

//---------------------------------------------------------
//   readSoloists
//---------------------------------------------------------

void ScoreOrder::read_soloists(XmlReader &reader, const loia::String section) {
    reader.skip_current_element();
    if (has_group(::mu::engraving::soloists_id)) {
        return;
    }
    ScoreGroup sg;
    sg.family = loia::String(::mu::engraving::soloists_id);
    sg.section = section;
    groups.push_back(sg);
}

//---------------------------------------------------------
//   readSection
//---------------------------------------------------------

void ScoreOrder::read_section(XmlReader &reader) {
    loia::String section_id{reader.attribute("id")};
    bool bar_line_span = read_bool_attribute(reader, "barLineSpan", true);
    bool thin_brackets = read_bool_attribute(reader, "thinBrackets", true);
    while (reader.read_next_start_element()) {
        if (reader.name() == "family") {
            ScoreGroup sg;
            sg.family = reader.read_text();
            sg.section = section_id;
            sg.bracket = true;
            sg.bar_line_span = bar_line_span;
            sg.thin_bracket = thin_brackets;
            groups.push_back(sg);
        } else if (reader.name() == "unsorted") {
            loia::String group{reader.attribute("group", loia::String())};

            if (has_group(::mu::engraving::unsorted_id, group)) {
                reader.skip_current_element();
                return;
            }

            ScoreGroup sg;
            sg.family = loia::String(::mu::engraving::unsorted_id);
            sg.section = section_id;
            sg.unsorted = group;
            sg.not_unsorted = false;
            sg.bracket = true;
            sg.bar_line_span = read_bool_attribute(reader, "barLineSpan", true);
            sg.thin_bracket = read_bool_attribute(reader, "thinBrackets", true);
            groups.push_back(sg);
            reader.skip_current_element();
        } else {
            reader.unknown();
        }
    }
}

//---------------------------------------------------------
//   hasGroup
//---------------------------------------------------------

bool ScoreOrder::has_group(const loia::String &family_id, const loia::String &group) const {
    for (const ScoreGroup &sg : groups) {
        if ((sg.family == family_id) && (group == sg.unsorted)) {
            return true;
        }
    }
    return false;
}

//---------------------------------------------------------
//   isValid
//---------------------------------------------------------

bool ScoreOrder::is_valid() const { return !id.empty(); }

//---------------------------------------------------------
//   isCustom
//---------------------------------------------------------

bool ScoreOrder::is_custom() const { return id == loia::String("custom"); }

//---------------------------------------------------------
//   getName
//---------------------------------------------------------

loia::String ScoreOrder::get_name() const { return customized ? muse::text_ops::arg("%1 (Customized)", name) : name; }

//---------------------------------------------------------
//   getFamilyName
//---------------------------------------------------------

loia::String ScoreOrder::get_family_name(const InstrumentTemplate *instr_template, bool soloist) const {
    if (!instr_template) {
        return loia::String("<unsorted>");
    }

    if (soloist) {
        return loia::String("<soloists>");
    } else if (muse::contains(instrument_map, instr_template->id)) {
        return instrument_map.at(instr_template->id).id;
    } else if (instr_template->family) {
        return instr_template->family->id;
    }
    return loia::String("<unsorted>");
}

//---------------------------------------------------------
//   newUnsortedGroup
//---------------------------------------------------------

ScoreGroup ScoreOrder::new_unsorted_group(const loia::String group, const loia::String section) const {
    ScoreGroup sg;
    sg.family = loia::String(::mu::engraving::unsorted_id);
    sg.section = section;
    sg.unsorted = group;
    sg.not_unsorted = false;
    sg.bracket = false;
    sg.bar_line_span = false;
    sg.thin_bracket = false;
    return sg;
}

//---------------------------------------------------------
//   getGroup
//---------------------------------------------------------

ScoreGroup ScoreOrder::get_group(const loia::String family, const loia::String instrument_group) const {
    static const loia::String unsorted_value = loia::String("<unsorted>");

    ScoreGroup unsorted_score_group;
    for (const ScoreGroup &sg : groups) {
        if ((sg.family == unsorted_value) && sg.unsorted.empty()) {
            unsorted_score_group = sg;
            break;
        }
    }

    if (family.empty()) {
        return unsorted_score_group;
    }

    for (const ScoreGroup &sg : groups) {
        if (sg.family == family) {
            return sg;
        }
        if ((sg.family == unsorted_value) && (sg.unsorted == instrument_group)) {
            unsorted_score_group = sg;
        }
    }
    return unsorted_score_group;
}

//---------------------------------------------------------
//   instrumentSortingIndex
//---------------------------------------------------------

int ScoreOrder::instrument_sorting_index(const loia::String &instrument_id, bool is_soloist) const {
    static const loia::String soloists_group("<soloists>");
    static const loia::String unsorted_group("<unsorted>");

    enum class Priority : unsigned char { UNDEFINED, UNSORTED, UNSORTED_GROUP, FAMILY, SOLOIST };

    InstrumentIndex ii{search_template_index_for_id(instrument_id)};
    if (!ii.instr_template) {
        return 0;
    }

    loia::String family =
        muse::contains(instrument_map, instrument_id) ? instrument_map.at(instrument_id).id : ii.instr_template->family_id();

    loia::usize index = groups.size();

    auto calculate_index = [instrument_id, &ii](loia::usize index) {
        return index * ii.template_count + ii.instr_template->sequence_order;
    };

    Priority priority = Priority::UNDEFINED;

    for (loia::usize i = 0; i < groups.size(); ++i) {
        const ScoreGroup &sg = groups[i];

        if ((sg.family == soloists_group) && is_soloist) {
            return static_cast<int>(calculate_index(i));
        } else if ((priority < Priority::FAMILY) && (sg.family == family)) {
            index = i;
            priority = Priority::FAMILY;
        } else if ((priority < Priority::UNSORTED_GROUP) && (sg.family == unsorted_group) && (sg.unsorted == ii.instr_template->group_id)) {
            index = i;
            priority = Priority::UNSORTED_GROUP;
        } else if ((priority < Priority::UNSORTED) && (sg.family == unsorted_group) && (sg.unsorted.empty())) {
            index = i;
            priority = Priority::UNSORTED;
        }
    }

    return static_cast<int>(calculate_index(index));
}

//---------------------------------------------------------
//   isScoreOrder
//---------------------------------------------------------

bool ScoreOrder::is_score_order(const loia::Vec<int> &indices) const {
    if (is_custom()) {
        return true;
    }

    int prv_index{-1};
    for (int cur_index : indices) {
        if (cur_index < prv_index) {
            return false;
        }
        prv_index = cur_index;
    }
    return true;
}

bool ScoreOrder::is_score_order(const Score *score) const {
    loia::Vec<int> indices;
    indices.reserve(score->parts().size());
    for (const Part *part : score->parts()) {
        indices.push_back(instrument_sorting_index(part->instrument()->id(), part->soloist()));
    }

    return is_score_order(indices);
}

//---------------------------------------------------------
//   setBracketsAndBarlines
//---------------------------------------------------------

void ScoreOrder::set_brackets_and_barlines(Score *score) {
    if (groups.size() <= 0) {
        return;
    }

    bool prv_thn_bracket{false};
    bool prv_bar_line_span{false};
    loia::String prv_section;
    int prv_instrument{-1};
    Staff *prv_staff{nullptr};

    Staff *thk_bracket_staff{nullptr};
    Staff *thn_bracket_staff{nullptr};
    int thk_bracket_span{0};
    int thn_bracket_span{0};

    for (Part *part : score->parts()) {
        InstrumentIndex ii = search_template_index_for_id(part->instrument()->id());
        const InstrumentTemplate *instr_template = ii.instr_template;
        if (!instr_template) {
            continue;
        }

        loia::String family{get_family_name(instr_template, part->soloist())};
        const ScoreGroup sg = get_group(family, instrument_catalog().groups[ii.group_index]->id);

        staff_idx_t staff_idx{0};
        const bool is_multi_staff_instrument = instr_template->staff_count > 1;
        const loia::usize part_staff_count = part->nstaves();

        int template_bracket_span = 0;
        for (loia::usize i = 0; i < ::mu::engraving::max_staves; ++i) {
            template_bracket_span += instr_template->bracket_span[i];
        }
        const bool bracket_spans_all_staves = template_bracket_span == (int) instr_template->staff_count;
        const int template_barline_span = static_cast<int>(
            loia::count_if(instr_template->barline_span.begin(), instr_template->barline_span.end(), [](bool v) noexcept { return v; }));
        const bool barline_spans_all_staves = template_barline_span == (int) instr_template->staff_count - 1;
        for (Staff *staff : part->staves()) {
            // Create copy, because the original is modified while we are iterating over it
            loia::Vec<BracketItem *> brackets = score->brackets(staff->idx()).to_vec();

            for (BracketItem *bi : brackets) {
                if (bi->bracket_type() == BracketType::GROUP) {
                    continue;
                }
                mutate_staff_brackets(staff, bi->column(), BracketType::NO_BRACKET, 0, false);
            }
            staff->change_property(Pid::STAFF_BARLINE_SPAN, false);

            // Reset template braces & barline spans
            // The number of staves could differ from the template
            // Use template spans if span doesn't cover whole set of staves (eg. organ), otherwise cover all staves
            if (part_staff_count > 1) {
                loia::usize bracket_span = bracket_spans_all_staves ? part_staff_count : instr_template->bracket_span[staff_idx];
                EditStaffBrackets::add_bracket_tracked(score, staff, 0, instr_template->bracket[staff_idx], bracket_span);

                int barline_span = instr_template->barline_span[barline_spans_all_staves - 1 ? 0 : staff_idx];
                staff->change_property(Pid::STAFF_BARLINE_SPAN, barline_span);
            }

            if ((prv_section.empty() || (sg.section != prv_section)) && score->parts().size() > 1) {
                if (thk_bracket_staff && (thk_bracket_span > 1)) {
                    EditStaffBrackets::add_bracket_tracked(score, thk_bracket_staff, 0, BracketType::NORMAL, thk_bracket_span);
                }
                if (!staff_idx) {
                    thk_bracket_staff = sg.bracket ? staff : nullptr;
                    thk_bracket_span = 0;
                }
            }
            if (sg.bracket && !staff_idx) {
                thk_bracket_span += static_cast<int>(part->nstaves());
            }

            if (prv_instrument == -1 || (ii.instr_index != prv_instrument) || is_multi_staff_instrument) {
                if (thn_bracket_staff && (thn_bracket_span > 1)) {
                    EditStaffBrackets::add_bracket_tracked(score, thn_bracket_staff, 1, BracketType::SQUARE, thn_bracket_span);
                }
                if (ii.instr_index != prv_instrument || is_multi_staff_instrument) {
                    thn_bracket_staff = nullptr;
                    thn_bracket_span = 0;
                }
            }
            if (!thn_bracket_staff && sg.thin_bracket && !is_multi_staff_instrument && !staff_idx) {
                thn_bracket_staff = staff;
                thn_bracket_span = 0;
            }

            if (is_multi_staff_instrument) {
                if (staff_idx < instr_template->staff_count) {
                    ++staff_idx;
                }
                prv_staff = nullptr;
            } else {
                if (sg.thin_bracket && !staff_idx) {
                    thn_bracket_span += static_cast<int>(part->nstaves());
                }
                if (prv_staff) {
                    const bool new_barline_span = prv_bar_line_span && (!prv_section.empty() && (sg.section == prv_section));
                    prv_staff->change_property(Pid::STAFF_BARLINE_SPAN, new_barline_span);
                }
                prv_staff = staff;
                ++staff_idx;
            }
            prv_section = sg.section;
            prv_bar_line_span = sg.bar_line_span;
            prv_thn_bracket = sg.thin_bracket;
        }

        prv_instrument = ii.instr_index;
    }

    if (thk_bracket_staff && (thk_bracket_span > 1)) {
        EditStaffBrackets::add_bracket_tracked(score, thk_bracket_staff, 0, BracketType::NORMAL, thk_bracket_span);
    }
    if (thn_bracket_staff && (thn_bracket_span > 1) && prv_thn_bracket) {
        EditStaffBrackets::add_bracket_tracked(score, thn_bracket_staff, 1, BracketType::SQUARE, thn_bracket_span);
    }
}

//---------------------------------------------------------
//   read
//---------------------------------------------------------

void ScoreOrder::read(XmlReader &reader) {
    id = reader.attribute("id");
    const loia::String section_id;
    while (reader.read_next_start_element()) {
        if (reader.name() == "name") {
            name = reader.read_text();
        } else if (reader.name() == "section") {
            read_section(reader);
        } else if (reader.name() == "instrument") {
            read_instrument(reader);
        } else if (reader.name() == "family") {
            ScoreGroup sg;
            sg.family = reader.read_text();
            sg.section = section_id;
            sg.bracket = false;
            sg.bar_line_span = false;
            sg.thin_bracket = false;
            groups.push_back(sg);
        } else if (reader.name() == "soloists") {
            read_soloists(reader, section_id);
        } else if (reader.name() == "unsorted") {
            loia::String group{reader.attribute("group", loia::String())};

            if (!has_group(::mu::engraving::unsorted_id, group)) {
                groups.push_back(new_unsorted_group(group, section_id));
            }

            reader.skip_current_element();
        } else {
            reader.unknown();
        }
    }

    loia::String group;
    if (!has_group(::mu::engraving::unsorted_id, group)) {
        groups.push_back(new_unsorted_group(group, id));
    }
}

//---------------------------------------------------------
//   write
//---------------------------------------------------------

void ScoreOrder::write(XmlWriter &xml) const {
    if (!is_valid()) {
        return;
    }

    xml.start_element("Order", {{"id", id}});
    xml.tag("name", name);

    for (const auto &p : instrument_map) {
        xml.start_element("instrument", {{"id", p.first}});
        xml.tag("family", {{"id", p.second.id}}, p.second.name);
        xml.end_element();
    }

    loia::String section{""};
    for (const ScoreGroup &sg : groups) {
        if (sg.section != section) {
            if (!section.empty()) {
                xml.end_element();
            }
            if (!sg.section.empty()) {
                xml.start_element("section", {{"id", sg.section},
                                              {"brackets", sg.bracket ? "true" : "false"},
                                              {"barLineSpan", sg.bar_line_span ? "true" : "false"},
                                              {"thinBrackets", sg.thin_bracket ? "true" : "false"}});
            }
            section = sg.section;
        }
        if (sg.family == ::mu::engraving::soloists_id) {
            xml.tag("soloists");
        } else if (sg.not_unsorted) {
            xml.tag("family", sg.family);
        } else if (sg.unsorted.empty()) {
            xml.tag("unsorted");
        } else {
            xml.tag("unsorted", {{"group", sg.unsorted}});
        }
    }
    if (!section.empty()) {
        xml.end_element();
    }
    xml.end_element();
}

//---------------------------------------------------------
//   updateInstruments
//---------------------------------------------------------

void ScoreOrder::update_instruments(const Score *score) {
    for (const Part *part : score->parts()) {
        InstrumentIndex ii = search_template_index_for_id(part->instrument()->id());
        if (!ii.instr_template || !ii.instr_template->family) {
            continue;
        }

        InstrumentOverwrite io;
        io.id = ii.instr_template->family->id;
        io.name = ii.instr_template->family->name;
        instrument_map.emplace(ii.instr_template->id, loia::move(io));
    }
}
} // namespace mu::engraving
