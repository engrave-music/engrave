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

#include <loia/json.h>

#include "dom/mscore.h"
#include "engrave/src/runtime/resource_filesystem.h"
#include "log.h"
#include "types/string.h"
#include "types/symnames.h"

using namespace mu;
using namespace muse;
using namespace muse::io;
using namespace mu::engraving;

loia::Array<Smufl::Code, size_t(SymId::LAST_SYM) + 1> Smufl::s_sym_id_codes{{}};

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

bool Smufl::init() { return load_glyph_names_json(); }

bool Smufl::load_glyph_names_json() {
    s_sym_id_codes.fill({});
    const auto bytes = muse::io::file_system()->read_file(":/fonts/smufl/glyphnames.json");
    if (!bytes) {
        LOGE() << "could not open glyph names JSON file.";
        return false;
    }

    const loia::StrView source(reinterpret_cast<const char *>(bytes->data()), bytes->size());
    const auto glyph_names = loia::parse_json(source, {.sort_keys = true});
    if (!glyph_names) {
        LOGE() << "JSON parse error in glyph names file: " << loia::format_json_error(glyph_names.error(), source).view();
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

        const loia::StrView name = SymNames::name_for_sym_id(sym);
        const loia::JsonRef glyph = (*glyph_names)[name];
        if (!glyph.is_object()) {
            continue;
        }

        bool ok;
        const loia::StrView cp = glyph["codepoint"].str_or();
        char32_t code = String::from_std_string(std::string(cp.data(), cp.size())).mid(2).to_u_int(&ok, 16);
        if (ok) {
            s_sym_id_codes[i].smufl_code = code;
        } else if (MScore::debug_mode) {
            LOGD() << "could not read codepoint for glyph " << name;
        }

        const loia::StrView alt_cp = glyph["alternateCodepoint"].str_or();
        char32_t alternate_code = String::from_std_string(std::string(alt_cp.data(), alt_cp.size())).mid(2).to_u_int(&ok, 16);
        if (ok) {
            s_sym_id_codes[i].music_sym_block_code = alternate_code;
        } else if (MScore::debug_mode) {
            LOGD() << "could not read alternate codepoint for glyph " << name;
        }
    }
    return true;
}
