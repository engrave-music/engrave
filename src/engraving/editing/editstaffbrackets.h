/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

#include "../dom/staff.h"

namespace mu::engraving {
struct Score;

struct EditStaffBrackets {
    static void add_bracket_tracked(Score *score, Staff *staff, size_t level, BracketType type, size_t span);
    static void remove_bracket_tracked(Score *score, Bracket *bracket);

    static void fill_brackets(Score *score, staff_idx_t staff_idx, size_t idx);
    static void clean_brackets(Score *score, staff_idx_t staff_idx);

    static void adjust_brackets_del(Score *score, size_t sidx, size_t eidx);

    static void set_bracket_type(Score *score, staff_idx_t staff_idx, size_t idx, BracketType val);
    static void set_bracket_span(Score *score, staff_idx_t staff_idx, size_t idx, size_t val);
    static void set_bracket_visible(Score *score, staff_idx_t staff_idx, size_t idx, bool v);
    static void change_bracket_column(Score *score, staff_idx_t staff_idx, size_t old_column, size_t new_column);
    static void add_bracket(Score *score, staff_idx_t staff_idx, BracketItem *);
    static void insert_bracket(Score *score, staff_idx_t staff_idx, BracketItem *b);
};

} // namespace mu::engraving
