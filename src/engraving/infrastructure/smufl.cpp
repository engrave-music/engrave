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
#include "smufl.h"

#include <stdexcept>
#include <string>

#include <base/json.h>
#include <base/utility.h>

#include "dom/mscore.h"
#include "global/btree.h"
#include "io/file.h"
#include "log.h"
#include "types/symnames.h"

using namespace mu;
using namespace muse;
using namespace muse::io;
using namespace mu::engraving;

base::Array<Smufl::Code, size_t(SymId::LAST_SYM) + 1> Smufl::s_sym_id_codes{{}};
muse::BTreeMap<String, std::vector<SymId>> Smufl::s_ranges;

const Smufl::Code Smufl::code(SymId id) {
    const auto idx = static_cast<size_t>(id);
    if (idx >= s_sym_id_codes.size()) {
        throw std::out_of_range("Smufl::code");
    }
    return s_sym_id_codes[idx];
}

char32_t Smufl::smufl_code(SymId id) {
    const auto idx = static_cast<size_t>(id);
    if (idx >= s_sym_id_codes.size()) {
        throw std::out_of_range("Smufl::smufl_code");
    }
    return s_sym_id_codes[idx].smufl_code;
}

bool Smufl::init() {
    const bool ok = load_glyph_names_json();
    s_ranges = read_smufl_ranges_json();
    return ok;
}

bool Smufl::load_glyph_names_json() {
    s_sym_id_codes.fill({});
    File file(":/fonts/smufl/glyphnames.json");
    if (!file.open(IODevice::READ_ONLY)) {
        LOGE() << "could not open glyph names JSON file.";
        return false;
    }

    const auto bytes = file.read_all();
    file.close();
    const base::StrView source(bytes.const_char(), bytes.size());
    const auto glyph_names = base::parse_json(source, {.sort_keys = true});
    if (!glyph_names) {
        LOGE() << "JSON parse error in glyph names file: " << base::format_json_error(glyph_names.error(), source).view();
        return false;
    }

    IF_ASSERT_FAILED(!glyph_names->members().empty()) {
        LOGE() << "Could not read glyph names JSON";
        return false;
    }

    for (size_t i = 0; i < s_sym_id_codes.size(); ++i) {
        SymId sym = static_cast<SymId>(i);
        if (sym == SymId::NO_SYM || sym == SymId::LAST_SYM) {
            continue;
        }

        std::string name(SymNames::name_for_sym_id(sym).ascii());
        const base::JsonRef glyph = (*glyph_names)[name];
        if (!glyph.is_object()) {
            continue;
        }

        bool ok;
        const base::StrView cp = glyph["codepoint"].str_or();
        char32_t code = String::from_std_string(std::string(cp.data(), cp.size())).mid(2).to_u_int(&ok, 16);
        if (ok) {
            s_sym_id_codes[i].smufl_code = code;
        } else if (MScore::debug_mode) {
            LOGD() << "could not read codepoint for glyph " << name;
        }

        const base::StrView alt_cp = glyph["alternateCodepoint"].str_or();
        char32_t alternate_code = String::from_std_string(std::string(alt_cp.data(), alt_cp.size())).mid(2).to_u_int(&ok, 16);
        if (ok) {
            s_sym_id_codes[i].music_sym_block_code = alternate_code;
        } else if (MScore::debug_mode) {
            LOGD() << "could not read alternate codepoint for glyph " << name;
        }
    }
    return true;
}

const muse::BTreeMap<String, std::vector<SymId>> &Smufl::smufl_ranges() { return s_ranges; }

muse::BTreeMap<String, std::vector<SymId>> Smufl::read_smufl_ranges_json() {
    muse::BTreeMap<String, std::vector<SymId>> ranges;
    std::vector<SymId> all_symbols;

    File fi(":/fonts/smufl/ranges.json");
    if (!fi.open(IODevice::READ_ONLY)) {
        LOGE() << "failed open: " << fi.file_path();
        return ranges;
    }

    const auto bytes = fi.read_all();
    const base::StrView source(bytes.const_char(), bytes.size());
    const auto parsed = base::parse_json(source, {.sort_keys = true});
    if (!parsed) {
        LOGE() << "Failed to parse " << fi.file_path() << ": " << base::format_json_error(parsed.error(), source).view();
        return ranges;
    }

    for (const auto &[name, range] : parsed->members()) {
        base::ignore = name;
        const base::StrView desc_sv = range["description"].str_or();
        const String desc = String::from_std_string(std::string(desc_sv.data(), desc_sv.size()));
        const auto glyphs = range["glyphs"].elements();

        if (glyphs.empty()) {
            continue;
        }
        std::vector<SymId> range_symbols;
        for (const auto &glyph : glyphs) {
            const base::StrView sym_name = glyph.str_or();
            SymId sym_id = SymNames::sym_id_by_name(String::from_std_string(std::string(sym_name.data(), sym_name.size())));
            if (sym_id != SymId::NO_SYM) {
                range_symbols.push_back(sym_id);
                all_symbols.push_back(sym_id);
            }
        }
        ranges.insert({desc, range_symbols});
    }

    ranges.insert(
        {String::from_ascii(::mu::engraving::Smufl::smufl_all_symbols), all_symbols}); // TODO: make translatable as well as ranges.json

    return ranges;
}
