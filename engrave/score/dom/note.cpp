module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.render;
import engrave.score.editing;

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

/**
 \file
 Implementation of class Note.
*/

using namespace engrave::base::draw;
using namespace engrave::score;
using namespace engrave::score::rendering::score;

namespace engrave::score {
//    notehead groups

//int(NoteHeadGroup::HEAD_GROUPS) - 1: "-1" is needed to prevent building CUSTOM_GROUP noteheads set, since it is built by users and keep a specific set of existing noteheads
static const SymId note_heads[2][int(NoteHeadGroup::HEAD_GROUPS) - 1][int(NoteHeadType::HEAD_TYPES)] = {
    {// down stem
     {SymId::NOTEHEAD_WHOLE, SymId::NOTEHEAD_HALF, SymId::NOTEHEAD_BLACK, SymId::NOTEHEAD_DOUBLE_WHOLE},
     {SymId::NOTEHEAD_X_WHOLE, SymId::NOTEHEAD_X_HALF, SymId::NOTEHEAD_X_BLACK, SymId::NOTEHEAD_X_DOUBLE_WHOLE},
     {SymId::NOTEHEAD_PLUS_WHOLE, SymId::NOTEHEAD_PLUS_HALF, SymId::NOTEHEAD_PLUS_BLACK, SymId::NOTEHEAD_PLUS_DOUBLE_WHOLE},
     {SymId::NOTEHEAD_CIRCLE_X_WHOLE, SymId::NOTEHEAD_CIRCLE_X_HALF, SymId::NOTEHEAD_CIRCLE_X, SymId::NOTEHEAD_CIRCLE_X_DOUBLE_WHOLE},
     {SymId::NOTEHEAD_WHOLE_WITH_X, SymId::NOTEHEAD_HALF_WITH_X, SymId::NOTEHEAD_VOID_WITH_X, SymId::NOTEHEAD_DOUBLE_WHOLE_WITH_X},
     {SymId::NOTEHEAD_TRIANGLE_UP_WHOLE, SymId::NOTEHEAD_TRIANGLE_UP_HALF, SymId::NOTEHEAD_TRIANGLE_UP_BLACK,
      SymId::NOTEHEAD_TRIANGLE_UP_DOUBLE_WHOLE},
     {SymId::NOTEHEAD_TRIANGLE_DOWN_WHOLE, SymId::NOTEHEAD_TRIANGLE_DOWN_HALF, SymId::NOTEHEAD_TRIANGLE_DOWN_BLACK,
      SymId::NOTEHEAD_TRIANGLE_DOWN_DOUBLE_WHOLE},
     {SymId::NOTEHEAD_SLASHED_WHOLE1, SymId::NOTEHEAD_SLASHED_HALF1, SymId::NOTEHEAD_SLASHED_BLACK1, SymId::NOTEHEAD_SLASHED_DOUBLE_WHOLE1},
     {SymId::NOTEHEAD_SLASHED_WHOLE2, SymId::NOTEHEAD_SLASHED_HALF2, SymId::NOTEHEAD_SLASHED_BLACK2, SymId::NOTEHEAD_SLASHED_DOUBLE_WHOLE2},
     {SymId::NOTEHEAD_DIAMOND_WHOLE, SymId::NOTEHEAD_DIAMOND_HALF, SymId::NOTEHEAD_DIAMOND_BLACK, SymId::NOTEHEAD_DIAMOND_DOUBLE_WHOLE},
     {SymId::NOTEHEAD_DIAMOND_WHOLE_OLD, SymId::NOTEHEAD_DIAMOND_HALF_OLD, SymId::NOTEHEAD_DIAMOND_BLACK_OLD,
      SymId::NOTEHEAD_DIAMOND_DOUBLE_WHOLE_OLD},
     {SymId::NOTEHEAD_CIRCLED_WHOLE, SymId::NOTEHEAD_CIRCLED_HALF, SymId::NOTEHEAD_CIRCLED_BLACK, SymId::NOTEHEAD_CIRCLED_DOUBLE_WHOLE},
     {SymId::NOTEHEAD_CIRCLED_WHOLE_LARGE, SymId::NOTEHEAD_CIRCLED_HALF_LARGE, SymId::NOTEHEAD_CIRCLED_BLACK_LARGE,
      SymId::NOTEHEAD_CIRCLED_DOUBLE_WHOLE_LARGE},
     {SymId::NOTEHEAD_LARGE_ARROW_UP_WHOLE, SymId::NOTEHEAD_LARGE_ARROW_UP_HALF, SymId::NOTEHEAD_LARGE_ARROW_UP_BLACK,
      SymId::NOTEHEAD_LARGE_ARROW_UP_DOUBLE_WHOLE},
     {SymId::NOTEHEAD_WHOLE, SymId::NOTEHEAD_HALF, SymId::NOTEHEAD_BLACK, SymId::NOTEHEAD_DOUBLE_WHOLE_SQUARE},

     {SymId::NOTEHEAD_SLASH_WHITE_WHOLE, SymId::NOTEHEAD_SLASH_WHITE_HALF, SymId::NOTEHEAD_SLASH_HORIZONTAL_ENDS,
      SymId::NOTEHEAD_SLASH_WHITE_WHOLE},
     {SymId::NOTEHEAD_SLASH_DIAMOND_WHITE, SymId::NOTEHEAD_SLASH_DIAMOND_WHITE, SymId::NOTEHEAD_SLASH_HORIZONTAL_ENDS,
      SymId::NOTEHEAD_SLASH_WHITE_WHOLE},

     {SymId::NOTE_SHAPE_ROUND_WHITE, SymId::NOTE_SHAPE_ROUND_WHITE, SymId::NOTE_SHAPE_ROUND_BLACK, SymId::NOTE_SHAPE_ROUND_DOUBLE_WHOLE},
     {SymId::NOTE_SHAPE_SQUARE_WHITE, SymId::NOTE_SHAPE_SQUARE_WHITE, SymId::NOTE_SHAPE_SQUARE_BLACK,
      SymId::NOTE_SHAPE_SQUARE_DOUBLE_WHOLE},
     {SymId::NOTE_SHAPE_TRIANGLE_RIGHT_WHITE, SymId::NOTE_SHAPE_TRIANGLE_RIGHT_WHITE, SymId::NOTE_SHAPE_TRIANGLE_RIGHT_BLACK,
      SymId::NOTE_SHAPE_TRIANGLE_RIGHT_DOUBLE_WHOLE},
     {SymId::NOTE_SHAPE_DIAMOND_WHITE, SymId::NOTE_SHAPE_DIAMOND_WHITE, SymId::NOTE_SHAPE_DIAMOND_BLACK,
      SymId::NOTE_SHAPE_DIAMOND_DOUBLE_WHOLE},
     {SymId::NOTE_SHAPE_TRIANGLE_UP_WHITE, SymId::NOTE_SHAPE_TRIANGLE_UP_WHITE, SymId::NOTE_SHAPE_TRIANGLE_UP_BLACK,
      SymId::NOTE_SHAPE_TRIANGLE_UP_DOUBLE_WHOLE},
     {SymId::NOTE_SHAPE_MOON_WHITE, SymId::NOTE_SHAPE_MOON_WHITE, SymId::NOTE_SHAPE_MOON_BLACK, SymId::NOTE_SHAPE_MOON_DOUBLE_WHOLE},
     {SymId::NOTE_SHAPE_TRIANGLE_ROUND_WHITE, SymId::NOTE_SHAPE_TRIANGLE_ROUND_WHITE, SymId::NOTE_SHAPE_TRIANGLE_ROUND_BLACK,
      SymId::NOTE_SHAPE_TRIANGLE_ROUND_DOUBLE_WHOLE},

     {SymId::NOTEHEAD_HEAVY_X, SymId::NOTEHEAD_HEAVY_X, SymId::NOTEHEAD_HEAVY_X, SymId::NOTEHEAD_HEAVY_X},
     {SymId::NOTEHEAD_HEAVY_X_HAT, SymId::NOTEHEAD_HEAVY_X_HAT, SymId::NOTEHEAD_HEAVY_X_HAT, SymId::NOTEHEAD_HEAVY_X_HAT},

     {SymId::NOTE_SHAPE_KEYSTONE_WHITE, SymId::NOTE_SHAPE_KEYSTONE_WHITE, SymId::NOTE_SHAPE_KEYSTONE_BLACK,
      SymId::NOTE_SHAPE_KEYSTONE_DOUBLE_WHOLE},
     {SymId::NOTE_SHAPE_QUARTER_MOON_WHITE, SymId::NOTE_SHAPE_QUARTER_MOON_WHITE, SymId::NOTE_SHAPE_QUARTER_MOON_BLACK,
      SymId::NOTE_SHAPE_QUARTER_MOON_DOUBLE_WHOLE},
     {SymId::NOTE_SHAPE_ISOSCELES_TRIANGLE_WHITE, SymId::NOTE_SHAPE_ISOSCELES_TRIANGLE_WHITE, SymId::NOTE_SHAPE_ISOSCELES_TRIANGLE_BLACK,
      SymId::NOTE_SHAPE_ISOSCELES_TRIANGLE_DOUBLE_WHOLE},
     {SymId::NOTE_SHAPE_MOON_LEFT_WHITE, SymId::NOTE_SHAPE_MOON_LEFT_WHITE, SymId::NOTE_SHAPE_MOON_LEFT_BLACK,
      SymId::NOTE_SHAPE_MOON_LEFT_DOUBLE_WHOLE},
     {SymId::NOTE_SHAPE_ARROWHEAD_LEFT_WHITE, SymId::NOTE_SHAPE_ARROWHEAD_LEFT_WHITE, SymId::NOTE_SHAPE_ARROWHEAD_LEFT_BLACK,
      SymId::NOTE_SHAPE_ARROWHEAD_LEFT_DOUBLE_WHOLE},
     {SymId::NOTE_SHAPE_TRIANGLE_ROUND_LEFT_WHITE, SymId::NOTE_SHAPE_TRIANGLE_ROUND_LEFT_WHITE, SymId::NOTE_SHAPE_TRIANGLE_ROUND_LEFT_BLACK,
      SymId::NOTE_SHAPE_TRIANGLE_ROUND_LEFT_DOUBLE_WHOLE},

     {SymId::NOTE_DO_WHOLE, SymId::NOTE_DO_HALF, SymId::NOTE_DO_BLACK, SymId::NO_SYM},
     {SymId::NOTE_DI_WHOLE, SymId::NOTE_DI_HALF, SymId::NOTE_DI_BLACK, SymId::NO_SYM},
     {SymId::NOTE_RA_WHOLE, SymId::NOTE_RA_HALF, SymId::NOTE_RA_BLACK, SymId::NO_SYM},
     {SymId::NOTE_RE_WHOLE, SymId::NOTE_RE_HALF, SymId::NOTE_RE_BLACK, SymId::NO_SYM},
     {SymId::NOTE_RI_WHOLE, SymId::NOTE_RI_HALF, SymId::NOTE_RI_BLACK, SymId::NO_SYM},
     {SymId::NOTE_ME_WHOLE, SymId::NOTE_ME_HALF, SymId::NOTE_ME_BLACK, SymId::NO_SYM},
     {SymId::NOTE_MI_WHOLE, SymId::NOTE_MI_HALF, SymId::NOTE_MI_BLACK, SymId::NO_SYM},
     {SymId::NOTE_FA_WHOLE, SymId::NOTE_FA_HALF, SymId::NOTE_FA_BLACK, SymId::NO_SYM},
     {SymId::NOTE_FI_WHOLE, SymId::NOTE_FI_HALF, SymId::NOTE_FI_BLACK, SymId::NO_SYM},
     {SymId::NOTE_SE_WHOLE, SymId::NOTE_SE_HALF, SymId::NOTE_SE_BLACK, SymId::NO_SYM},
     {SymId::NOTE_SO_WHOLE, SymId::NOTE_SO_HALF, SymId::NOTE_SO_BLACK, SymId::NO_SYM},
     {SymId::NOTE_LE_WHOLE, SymId::NOTE_LE_HALF, SymId::NOTE_LE_BLACK, SymId::NO_SYM},
     {SymId::NOTE_LA_WHOLE, SymId::NOTE_LA_HALF, SymId::NOTE_LA_BLACK, SymId::NO_SYM},
     {SymId::NOTE_LI_WHOLE, SymId::NOTE_LI_HALF, SymId::NOTE_LI_BLACK, SymId::NO_SYM},
     {SymId::NOTE_TE_WHOLE, SymId::NOTE_TE_HALF, SymId::NOTE_TE_BLACK, SymId::NO_SYM},
     {SymId::NOTE_TI_WHOLE, SymId::NOTE_TI_HALF, SymId::NOTE_TI_BLACK, SymId::NO_SYM},
     {SymId::NOTE_SI_WHOLE, SymId::NOTE_SI_HALF, SymId::NOTE_SI_BLACK, SymId::NO_SYM},

     {SymId::NOTE_A_SHARP_WHOLE, SymId::NOTE_A_SHARP_HALF, SymId::NOTE_A_SHARP_BLACK, SymId::NO_SYM},
     {SymId::NOTE_A_WHOLE, SymId::NOTE_A_HALF, SymId::NOTE_A_BLACK, SymId::NO_SYM},
     {SymId::NOTE_A_FLAT_WHOLE, SymId::NOTE_A_FLAT_HALF, SymId::NOTE_A_FLAT_BLACK, SymId::NO_SYM},
     {SymId::NOTE_B_SHARP_WHOLE, SymId::NOTE_B_SHARP_HALF, SymId::NOTE_B_SHARP_BLACK, SymId::NO_SYM},
     {SymId::NOTE_B_WHOLE, SymId::NOTE_B_HALF, SymId::NOTE_B_BLACK, SymId::NO_SYM},
     {SymId::NOTE_B_FLAT_WHOLE, SymId::NOTE_B_FLAT_HALF, SymId::NOTE_B_FLAT_BLACK, SymId::NO_SYM},
     {SymId::NOTE_C_SHARP_WHOLE, SymId::NOTE_C_SHARP_HALF, SymId::NOTE_C_SHARP_BLACK, SymId::NO_SYM},
     {SymId::NOTE_C_WHOLE, SymId::NOTE_C_HALF, SymId::NOTE_C_BLACK, SymId::NO_SYM},
     {SymId::NOTE_C_FLAT_WHOLE, SymId::NOTE_C_FLAT_HALF, SymId::NOTE_C_FLAT_BLACK, SymId::NO_SYM},
     {SymId::NOTE_D_SHARP_WHOLE, SymId::NOTE_D_SHARP_HALF, SymId::NOTE_D_SHARP_BLACK, SymId::NO_SYM},
     {SymId::NOTE_D_WHOLE, SymId::NOTE_D_HALF, SymId::NOTE_D_BLACK, SymId::NO_SYM},
     {SymId::NOTE_D_FLAT_WHOLE, SymId::NOTE_D_FLAT_HALF, SymId::NOTE_D_FLAT_BLACK, SymId::NO_SYM},
     {SymId::NOTE_E_SHARP_WHOLE, SymId::NOTE_E_SHARP_HALF, SymId::NOTE_E_SHARP_BLACK, SymId::NO_SYM},
     {SymId::NOTE_E_WHOLE, SymId::NOTE_E_HALF, SymId::NOTE_E_BLACK, SymId::NO_SYM},
     {SymId::NOTE_E_FLAT_WHOLE, SymId::NOTE_E_FLAT_HALF, SymId::NOTE_E_FLAT_BLACK, SymId::NO_SYM},
     {SymId::NOTE_F_SHARP_WHOLE, SymId::NOTE_F_SHARP_HALF, SymId::NOTE_F_SHARP_BLACK, SymId::NO_SYM},
     {SymId::NOTE_F_WHOLE, SymId::NOTE_F_HALF, SymId::NOTE_F_BLACK, SymId::NO_SYM},
     {SymId::NOTE_F_FLAT_WHOLE, SymId::NOTE_F_FLAT_HALF, SymId::NOTE_F_FLAT_BLACK, SymId::NO_SYM},
     {SymId::NOTE_G_SHARP_WHOLE, SymId::NOTE_G_SHARP_HALF, SymId::NOTE_G_SHARP_BLACK, SymId::NO_SYM},
     {SymId::NOTE_G_WHOLE, SymId::NOTE_G_HALF, SymId::NOTE_G_BLACK, SymId::NO_SYM},
     {SymId::NOTE_G_FLAT_WHOLE, SymId::NOTE_G_FLAT_HALF, SymId::NOTE_G_FLAT_BLACK, SymId::NO_SYM},
     {SymId::NOTE_H_WHOLE, SymId::NOTE_H_HALF, SymId::NOTE_H_BLACK, SymId::NO_SYM},
     {SymId::NOTE_H_SHARP_WHOLE, SymId::NOTE_H_SHARP_HALF, SymId::NOTE_H_SHARP_BLACK, SymId::NO_SYM},

     {SymId::NO_SYM, SymId::SWISS_RUDIMENTS_NOTEHEAD_HALF_FLAM, SymId::SWISS_RUDIMENTS_NOTEHEAD_BLACK_FLAM, SymId::NO_SYM},
     {SymId::NO_SYM, SymId::SWISS_RUDIMENTS_NOTEHEAD_HALF_DOUBLE, SymId::SWISS_RUDIMENTS_NOTEHEAD_BLACK_DOUBLE, SymId::NO_SYM}},
    {// up stem
     {SymId::NOTEHEAD_WHOLE, SymId::NOTEHEAD_HALF, SymId::NOTEHEAD_BLACK, SymId::NOTEHEAD_DOUBLE_WHOLE},
     {SymId::NOTEHEAD_X_WHOLE, SymId::NOTEHEAD_X_HALF, SymId::NOTEHEAD_X_BLACK, SymId::NOTEHEAD_X_DOUBLE_WHOLE},
     {SymId::NOTEHEAD_PLUS_WHOLE, SymId::NOTEHEAD_PLUS_HALF, SymId::NOTEHEAD_PLUS_BLACK, SymId::NOTEHEAD_PLUS_DOUBLE_WHOLE},
     {SymId::NOTEHEAD_CIRCLE_X_WHOLE, SymId::NOTEHEAD_CIRCLE_X_HALF, SymId::NOTEHEAD_CIRCLE_X, SymId::NOTEHEAD_CIRCLE_X_DOUBLE_WHOLE},
     {SymId::NOTEHEAD_WHOLE_WITH_X, SymId::NOTEHEAD_HALF_WITH_X, SymId::NOTEHEAD_VOID_WITH_X, SymId::NOTEHEAD_DOUBLE_WHOLE_WITH_X},
     {SymId::NOTEHEAD_TRIANGLE_UP_WHOLE, SymId::NOTEHEAD_TRIANGLE_UP_HALF, SymId::NOTEHEAD_TRIANGLE_UP_BLACK,
      SymId::NOTEHEAD_TRIANGLE_UP_DOUBLE_WHOLE},
     {SymId::NOTEHEAD_TRIANGLE_DOWN_WHOLE, SymId::NOTEHEAD_TRIANGLE_DOWN_HALF, SymId::NOTEHEAD_TRIANGLE_DOWN_BLACK,
      SymId::NOTEHEAD_TRIANGLE_DOWN_DOUBLE_WHOLE},
     {SymId::NOTEHEAD_SLASHED_WHOLE1, SymId::NOTEHEAD_SLASHED_HALF1, SymId::NOTEHEAD_SLASHED_BLACK1, SymId::NOTEHEAD_SLASHED_DOUBLE_WHOLE1},
     {SymId::NOTEHEAD_SLASHED_WHOLE2, SymId::NOTEHEAD_SLASHED_HALF2, SymId::NOTEHEAD_SLASHED_BLACK2, SymId::NOTEHEAD_SLASHED_DOUBLE_WHOLE2},
     {SymId::NOTEHEAD_DIAMOND_WHOLE, SymId::NOTEHEAD_DIAMOND_HALF, SymId::NOTEHEAD_DIAMOND_BLACK, SymId::NOTEHEAD_DIAMOND_DOUBLE_WHOLE},
     {SymId::NOTEHEAD_DIAMOND_WHOLE_OLD, SymId::NOTEHEAD_DIAMOND_HALF_OLD, SymId::NOTEHEAD_DIAMOND_BLACK_OLD,
      SymId::NOTEHEAD_DIAMOND_DOUBLE_WHOLE_OLD},
     {SymId::NOTEHEAD_CIRCLED_WHOLE, SymId::NOTEHEAD_CIRCLED_HALF, SymId::NOTEHEAD_CIRCLED_BLACK, SymId::NOTEHEAD_CIRCLED_DOUBLE_WHOLE},
     {SymId::NOTEHEAD_CIRCLED_WHOLE_LARGE, SymId::NOTEHEAD_CIRCLED_HALF_LARGE, SymId::NOTEHEAD_CIRCLED_BLACK_LARGE,
      SymId::NOTEHEAD_CIRCLED_DOUBLE_WHOLE_LARGE},
     // different from down, find source?
     {SymId::NOTEHEAD_LARGE_ARROW_DOWN_WHOLE, SymId::NOTEHEAD_LARGE_ARROW_DOWN_HALF, SymId::NOTEHEAD_LARGE_ARROW_DOWN_BLACK,
      SymId::NOTEHEAD_LARGE_ARROW_DOWN_DOUBLE_WHOLE},
     {SymId::NOTEHEAD_WHOLE, SymId::NOTEHEAD_HALF, SymId::NOTEHEAD_BLACK, SymId::NOTEHEAD_DOUBLE_WHOLE_SQUARE},

     {SymId::NOTEHEAD_SLASH_WHITE_WHOLE, SymId::NOTEHEAD_SLASH_WHITE_HALF, SymId::NOTEHEAD_SLASH_HORIZONTAL_ENDS,
      SymId::NOTEHEAD_SLASH_WHITE_DOUBLE_WHOLE},
     {SymId::NOTEHEAD_SLASH_DIAMOND_WHITE, SymId::NOTEHEAD_SLASH_DIAMOND_WHITE, SymId::NOTEHEAD_SLASH_HORIZONTAL_ENDS,
      SymId::NOTEHEAD_SLASH_WHITE_DOUBLE_WHOLE},

     {SymId::NOTE_SHAPE_ROUND_WHITE, SymId::NOTE_SHAPE_ROUND_WHITE, SymId::NOTE_SHAPE_ROUND_BLACK, SymId::NOTE_SHAPE_ROUND_DOUBLE_WHOLE},
     {SymId::NOTE_SHAPE_SQUARE_WHITE, SymId::NOTE_SHAPE_SQUARE_WHITE, SymId::NOTE_SHAPE_SQUARE_BLACK,
      SymId::NOTE_SHAPE_SQUARE_DOUBLE_WHOLE},
     // different from down
     {SymId::NOTE_SHAPE_TRIANGLE_LEFT_WHITE, SymId::NOTE_SHAPE_TRIANGLE_LEFT_WHITE, SymId::NOTE_SHAPE_TRIANGLE_LEFT_BLACK,
      SymId::NOTE_SHAPE_TRIANGLE_LEFT_DOUBLE_WHOLE},
     {SymId::NOTE_SHAPE_DIAMOND_WHITE, SymId::NOTE_SHAPE_DIAMOND_WHITE, SymId::NOTE_SHAPE_DIAMOND_BLACK,
      SymId::NOTE_SHAPE_DIAMOND_DOUBLE_WHOLE},
     {SymId::NOTE_SHAPE_TRIANGLE_UP_WHITE, SymId::NOTE_SHAPE_TRIANGLE_UP_WHITE, SymId::NOTE_SHAPE_TRIANGLE_UP_BLACK,
      SymId::NOTE_SHAPE_TRIANGLE_UP_DOUBLE_WHOLE},
     {SymId::NOTE_SHAPE_MOON_WHITE, SymId::NOTE_SHAPE_MOON_WHITE, SymId::NOTE_SHAPE_MOON_BLACK, SymId::NOTE_SHAPE_MOON_DOUBLE_WHOLE},
     {SymId::NOTE_SHAPE_TRIANGLE_ROUND_WHITE, SymId::NOTE_SHAPE_TRIANGLE_ROUND_WHITE, SymId::NOTE_SHAPE_TRIANGLE_ROUND_BLACK,
      SymId::NOTE_SHAPE_TRIANGLE_ROUND_DOUBLE_WHOLE},

     {SymId::NOTEHEAD_HEAVY_X, SymId::NOTEHEAD_HEAVY_X, SymId::NOTEHEAD_HEAVY_X, SymId::NOTEHEAD_HEAVY_X},
     {SymId::NOTEHEAD_HEAVY_X_HAT, SymId::NOTEHEAD_HEAVY_X_HAT, SymId::NOTEHEAD_HEAVY_X_HAT, SymId::NOTEHEAD_HEAVY_X_HAT},

     {SymId::NOTE_SHAPE_KEYSTONE_WHITE, SymId::NOTE_SHAPE_KEYSTONE_WHITE, SymId::NOTE_SHAPE_KEYSTONE_BLACK,
      SymId::NOTE_SHAPE_KEYSTONE_DOUBLE_WHOLE},
     {SymId::NOTE_SHAPE_QUARTER_MOON_WHITE, SymId::NOTE_SHAPE_QUARTER_MOON_WHITE, SymId::NOTE_SHAPE_QUARTER_MOON_BLACK,
      SymId::NOTE_SHAPE_QUARTER_MOON_DOUBLE_WHOLE},
     {SymId::NOTE_SHAPE_ISOSCELES_TRIANGLE_WHITE, SymId::NOTE_SHAPE_ISOSCELES_TRIANGLE_WHITE, SymId::NOTE_SHAPE_ISOSCELES_TRIANGLE_BLACK,
      SymId::NOTE_SHAPE_ISOSCELES_TRIANGLE_DOUBLE_WHOLE},
     {SymId::NOTE_SHAPE_MOON_LEFT_WHITE, SymId::NOTE_SHAPE_MOON_LEFT_WHITE, SymId::NOTE_SHAPE_MOON_LEFT_BLACK,
      SymId::NOTE_SHAPE_MOON_LEFT_DOUBLE_WHOLE},
     {SymId::NOTE_SHAPE_ARROWHEAD_LEFT_WHITE, SymId::NOTE_SHAPE_ARROWHEAD_LEFT_WHITE, SymId::NOTE_SHAPE_ARROWHEAD_LEFT_BLACK,
      SymId::NOTE_SHAPE_ARROWHEAD_LEFT_DOUBLE_WHOLE},
     {SymId::NOTE_SHAPE_TRIANGLE_ROUND_LEFT_WHITE, SymId::NOTE_SHAPE_TRIANGLE_ROUND_LEFT_WHITE, SymId::NOTE_SHAPE_TRIANGLE_ROUND_LEFT_BLACK,
      SymId::NOTE_SHAPE_TRIANGLE_ROUND_LEFT_DOUBLE_WHOLE},

     {SymId::NOTE_DO_WHOLE, SymId::NOTE_DO_HALF, SymId::NOTE_DO_BLACK, SymId::NO_SYM},
     {SymId::NOTE_DI_WHOLE, SymId::NOTE_DI_HALF, SymId::NOTE_DI_BLACK, SymId::NO_SYM},
     {SymId::NOTE_RA_WHOLE, SymId::NOTE_RA_HALF, SymId::NOTE_RA_BLACK, SymId::NO_SYM},
     {SymId::NOTE_RE_WHOLE, SymId::NOTE_RE_HALF, SymId::NOTE_RE_BLACK, SymId::NO_SYM},
     {SymId::NOTE_RI_WHOLE, SymId::NOTE_RI_HALF, SymId::NOTE_RI_BLACK, SymId::NO_SYM},
     {SymId::NOTE_ME_WHOLE, SymId::NOTE_ME_HALF, SymId::NOTE_ME_BLACK, SymId::NO_SYM},
     {SymId::NOTE_MI_WHOLE, SymId::NOTE_MI_HALF, SymId::NOTE_MI_BLACK, SymId::NO_SYM},
     {SymId::NOTE_FA_WHOLE, SymId::NOTE_FA_HALF, SymId::NOTE_FA_BLACK, SymId::NO_SYM},
     {SymId::NOTE_FI_WHOLE, SymId::NOTE_FI_HALF, SymId::NOTE_FI_BLACK, SymId::NO_SYM},
     {SymId::NOTE_SE_WHOLE, SymId::NOTE_SE_HALF, SymId::NOTE_SE_BLACK, SymId::NO_SYM},
     {SymId::NOTE_SO_WHOLE, SymId::NOTE_SO_HALF, SymId::NOTE_SO_BLACK, SymId::NO_SYM},
     {SymId::NOTE_LE_WHOLE, SymId::NOTE_LE_HALF, SymId::NOTE_LE_BLACK, SymId::NO_SYM},
     {SymId::NOTE_LA_WHOLE, SymId::NOTE_LA_HALF, SymId::NOTE_LA_BLACK, SymId::NO_SYM},
     {SymId::NOTE_LI_WHOLE, SymId::NOTE_LI_HALF, SymId::NOTE_LI_BLACK, SymId::NO_SYM},
     {SymId::NOTE_TE_WHOLE, SymId::NOTE_TE_HALF, SymId::NOTE_TE_BLACK, SymId::NO_SYM},
     {SymId::NOTE_TI_WHOLE, SymId::NOTE_TI_HALF, SymId::NOTE_TI_BLACK, SymId::NO_SYM},
     {SymId::NOTE_SI_WHOLE, SymId::NOTE_SI_HALF, SymId::NOTE_SI_BLACK, SymId::NO_SYM},

     {SymId::NOTE_A_SHARP_WHOLE, SymId::NOTE_A_SHARP_HALF, SymId::NOTE_A_SHARP_BLACK, SymId::NO_SYM},
     {SymId::NOTE_A_WHOLE, SymId::NOTE_A_HALF, SymId::NOTE_A_BLACK, SymId::NO_SYM},
     {SymId::NOTE_A_FLAT_WHOLE, SymId::NOTE_A_FLAT_HALF, SymId::NOTE_A_FLAT_BLACK, SymId::NO_SYM},
     {SymId::NOTE_B_SHARP_WHOLE, SymId::NOTE_B_SHARP_HALF, SymId::NOTE_B_SHARP_BLACK, SymId::NO_SYM},
     {SymId::NOTE_B_WHOLE, SymId::NOTE_B_HALF, SymId::NOTE_B_BLACK, SymId::NO_SYM},
     {SymId::NOTE_B_FLAT_WHOLE, SymId::NOTE_B_FLAT_HALF, SymId::NOTE_B_FLAT_BLACK, SymId::NO_SYM},
     {SymId::NOTE_C_SHARP_WHOLE, SymId::NOTE_C_SHARP_HALF, SymId::NOTE_C_SHARP_BLACK, SymId::NO_SYM},
     {SymId::NOTE_C_WHOLE, SymId::NOTE_C_HALF, SymId::NOTE_C_BLACK, SymId::NO_SYM},
     {SymId::NOTE_C_FLAT_WHOLE, SymId::NOTE_C_FLAT_HALF, SymId::NOTE_C_FLAT_BLACK, SymId::NO_SYM},
     {SymId::NOTE_D_SHARP_WHOLE, SymId::NOTE_D_SHARP_HALF, SymId::NOTE_D_SHARP_BLACK, SymId::NO_SYM},
     {SymId::NOTE_D_WHOLE, SymId::NOTE_D_HALF, SymId::NOTE_D_BLACK, SymId::NO_SYM},
     {SymId::NOTE_D_FLAT_WHOLE, SymId::NOTE_D_FLAT_HALF, SymId::NOTE_D_FLAT_BLACK, SymId::NO_SYM},
     {SymId::NOTE_E_SHARP_WHOLE, SymId::NOTE_E_SHARP_HALF, SymId::NOTE_E_SHARP_BLACK, SymId::NO_SYM},
     {SymId::NOTE_E_WHOLE, SymId::NOTE_E_HALF, SymId::NOTE_E_BLACK, SymId::NO_SYM},
     {SymId::NOTE_E_FLAT_WHOLE, SymId::NOTE_E_FLAT_HALF, SymId::NOTE_E_FLAT_BLACK, SymId::NO_SYM},
     {SymId::NOTE_F_SHARP_WHOLE, SymId::NOTE_F_SHARP_HALF, SymId::NOTE_F_SHARP_BLACK, SymId::NO_SYM},
     {SymId::NOTE_F_WHOLE, SymId::NOTE_F_HALF, SymId::NOTE_F_BLACK, SymId::NO_SYM},
     {SymId::NOTE_F_FLAT_WHOLE, SymId::NOTE_F_FLAT_HALF, SymId::NOTE_F_FLAT_BLACK, SymId::NO_SYM},
     {SymId::NOTE_G_SHARP_WHOLE, SymId::NOTE_G_SHARP_HALF, SymId::NOTE_G_SHARP_BLACK, SymId::NO_SYM},
     {SymId::NOTE_G_WHOLE, SymId::NOTE_G_HALF, SymId::NOTE_G_BLACK, SymId::NO_SYM},
     {SymId::NOTE_G_FLAT_WHOLE, SymId::NOTE_G_FLAT_HALF, SymId::NOTE_G_FLAT_BLACK, SymId::NO_SYM},
     {SymId::NOTE_H_WHOLE, SymId::NOTE_H_HALF, SymId::NOTE_H_BLACK, SymId::NO_SYM},
     {SymId::NOTE_H_SHARP_WHOLE, SymId::NOTE_H_SHARP_HALF, SymId::NOTE_H_SHARP_BLACK, SymId::NO_SYM},

     {SymId::NO_SYM, SymId::SWISS_RUDIMENTS_NOTEHEAD_HALF_FLAM, SymId::SWISS_RUDIMENTS_NOTEHEAD_BLACK_FLAM, SymId::NO_SYM},
     {SymId::NO_SYM, SymId::SWISS_RUDIMENTS_NOTEHEAD_HALF_DOUBLE, SymId::SWISS_RUDIMENTS_NOTEHEAD_BLACK_DOUBLE, SymId::NO_SYM}}};

SymId Note::note_head(int direction, NoteHeadGroup group, NoteHeadType t) {
    return ::engrave::score::note_heads[direction][int(group)][int(t)];
}

SymId Note::note_head(int direction, NoteHeadGroup group, NoteHeadType t, int tpc, Key key, NoteHeadScheme scheme) {
    // shortcut
    if (scheme == NoteHeadScheme::HEAD_NORMAL) {
        return ::engrave::score::note_heads[direction][int(group)][int(t)];
    }
    // other schemes
    if (scheme == NoteHeadScheme::HEAD_PITCHNAME || scheme == NoteHeadScheme::HEAD_PITCHNAME_GERMAN ||
        scheme == NoteHeadScheme::HEAD_PITCHNAME_NO_ACCIDENTALS || scheme == NoteHeadScheme::HEAD_PITCHNAME_GERMAN_NO_ACCIDENTALS) {
        const bool no_accidentals =
            scheme == NoteHeadScheme::HEAD_PITCHNAME_NO_ACCIDENTALS || scheme == NoteHeadScheme::HEAD_PITCHNAME_GERMAN_NO_ACCIDENTALS;
        const bool german =
            scheme == NoteHeadScheme::HEAD_PITCHNAME_GERMAN || scheme == NoteHeadScheme::HEAD_PITCHNAME_GERMAN_NO_ACCIDENTALS;

        if (tpc == Tpc::TPC_A) {
            group = NoteHeadGroup::HEAD_A;
        } else if (tpc == Tpc::TPC_B) {
            if (german) {
                group = NoteHeadGroup::HEAD_H;
            } else {
                group = NoteHeadGroup::HEAD_B;
            }
        } else if (tpc == Tpc::TPC_C) {
            group = NoteHeadGroup::HEAD_C;
        } else if (tpc == Tpc::TPC_D) {
            group = NoteHeadGroup::HEAD_D;
        } else if (tpc == Tpc::TPC_E) {
            group = NoteHeadGroup::HEAD_E;
        } else if (tpc == Tpc::TPC_F) {
            group = NoteHeadGroup::HEAD_F;
        } else if (tpc == Tpc::TPC_G) {
            group = NoteHeadGroup::HEAD_G;
        } else if (tpc == Tpc::TPC_A_S) {
            if (no_accidentals) {
                group = NoteHeadGroup::HEAD_A;
            } else {
                group = NoteHeadGroup::HEAD_A_SHARP;
            }
        } else if (tpc == Tpc::TPC_B_S) {
            if (no_accidentals) {
                if (german) {
                    group = NoteHeadGroup::HEAD_H;
                } else {
                    group = NoteHeadGroup::HEAD_B;
                }
            } else {
                if (german) {
                    group = NoteHeadGroup::HEAD_H_SHARP;
                } else {
                    group = NoteHeadGroup::HEAD_B_SHARP;
                }
            }
        } else if (tpc == Tpc::TPC_C_S) {
            if (no_accidentals) {
                group = NoteHeadGroup::HEAD_C;
            } else {
                group = NoteHeadGroup::HEAD_C_SHARP;
            }
        } else if (tpc == Tpc::TPC_D_S) {
            if (no_accidentals) {
                group = NoteHeadGroup::HEAD_D;
            } else {
                group = NoteHeadGroup::HEAD_D_SHARP;
            }
        } else if (tpc == Tpc::TPC_E_S) {
            if (no_accidentals) {
                group = NoteHeadGroup::HEAD_E;
            } else {
                group = NoteHeadGroup::HEAD_E_SHARP;
            }
        } else if (tpc == Tpc::TPC_F_S) {
            if (no_accidentals) {
                group = NoteHeadGroup::HEAD_F;
            } else {
                group = NoteHeadGroup::HEAD_F_SHARP;
            }
        } else if (tpc == Tpc::TPC_G_S) {
            if (no_accidentals) {
                group = NoteHeadGroup::HEAD_G;
            } else {
                group = NoteHeadGroup::HEAD_G_SHARP;
            }
        } else if (tpc == Tpc::TPC_A_B) {
            if (no_accidentals) {
                group = NoteHeadGroup::HEAD_A;
            } else {
                group = NoteHeadGroup::HEAD_A_FLAT;
            }
        } else if (tpc == Tpc::TPC_B_B) {
            if (no_accidentals) {
                group = NoteHeadGroup::HEAD_B;
            } else {
                if (german) {
                    group = NoteHeadGroup::HEAD_B;
                } else {
                    group = NoteHeadGroup::HEAD_B_FLAT;
                }
            }
        } else if (tpc == Tpc::TPC_C_B) {
            if (no_accidentals) {
                group = NoteHeadGroup::HEAD_C;
            } else {
                group = NoteHeadGroup::HEAD_C_FLAT;
            }
        } else if (tpc == Tpc::TPC_D_B) {
            if (no_accidentals) {
                group = NoteHeadGroup::HEAD_D;
            } else {
                group = NoteHeadGroup::HEAD_D_FLAT;
            }
        } else if (tpc == Tpc::TPC_E_B) {
            if (no_accidentals) {
                group = NoteHeadGroup::HEAD_E;
            } else {
                group = NoteHeadGroup::HEAD_E_FLAT;
            }
        } else if (tpc == Tpc::TPC_F_B) {
            if (no_accidentals) {
                group = NoteHeadGroup::HEAD_F;
            } else {
                group = NoteHeadGroup::HEAD_F_FLAT;
            }
        } else if (tpc == Tpc::TPC_G_B) {
            if (no_accidentals) {
                group = NoteHeadGroup::HEAD_G;
            } else {
                group = NoteHeadGroup::HEAD_G_FLAT;
            }
        } else if (no_accidentals) {
            // for TPCs that don't have their own heads (i.e. with 2 or 3 accidentals),
            // fall back to using the corresponding ones without accidentals
            // rather than using the (smaller!) normal noteheads
            if (tpc == Tpc::TPC_A_SS || tpc == Tpc::TPC_A_SSS) {
                group = NoteHeadGroup::HEAD_A;
            } else if (tpc == Tpc::TPC_B_SS || tpc == Tpc::TPC_B_SSS) {
                if (german) {
                    group = NoteHeadGroup::HEAD_H;
                } else {
                    group = NoteHeadGroup::HEAD_B;
                }
            } else if (tpc == Tpc::TPC_C_SS || tpc == Tpc::TPC_C_SSS) {
                group = NoteHeadGroup::HEAD_C;
            } else if (tpc == Tpc::TPC_D_SS || tpc == Tpc::TPC_D_SSS) {
                group = NoteHeadGroup::HEAD_D;
            } else if (tpc == Tpc::TPC_E_SS || tpc == Tpc::TPC_E_SSS) {
                group = NoteHeadGroup::HEAD_E;
            } else if (tpc == Tpc::TPC_F_SS || tpc == Tpc::TPC_F_SSS) {
                group = NoteHeadGroup::HEAD_F;
            } else if (tpc == Tpc::TPC_G_SS || tpc == Tpc::TPC_G_SSS) {
                group = NoteHeadGroup::HEAD_G;
            } else if (tpc == Tpc::TPC_A_BB || tpc == Tpc::TPC_A_BBB) {
                group = NoteHeadGroup::HEAD_A;
            } else if (tpc == Tpc::TPC_B_BB || tpc == Tpc::TPC_B_BBB) {
                if (german) {
                    group = NoteHeadGroup::HEAD_H;
                } else {
                    group = NoteHeadGroup::HEAD_B;
                }
            } else if (tpc == Tpc::TPC_C_BB || tpc == Tpc::TPC_C_BBB) {
                group = NoteHeadGroup::HEAD_C;
            } else if (tpc == Tpc::TPC_D_BB || tpc == Tpc::TPC_D_BBB) {
                group = NoteHeadGroup::HEAD_D;
            } else if (tpc == Tpc::TPC_E_BB || tpc == Tpc::TPC_E_BBB) {
                group = NoteHeadGroup::HEAD_E;
            } else if (tpc == Tpc::TPC_F_BB || tpc == Tpc::TPC_F_BBB) {
                group = NoteHeadGroup::HEAD_F;
            } else if (tpc == Tpc::TPC_G_BB || tpc == Tpc::TPC_G_BBB) {
                group = NoteHeadGroup::HEAD_G;
            }
        }
    } else if (scheme == NoteHeadScheme::HEAD_SHAPE_NOTE_4) {
        int degree = tpc2degree(tpc, key);
        switch (degree) {
            case 0:
            case 3: group = NoteHeadGroup::HEAD_FA; break;
            case 1:
            case 4: group = NoteHeadGroup::HEAD_SOL; break;
            case 2:
            case 5: group = NoteHeadGroup::HEAD_LA; break;
            case 6: group = NoteHeadGroup::HEAD_MI; break;
        }
    } else if (scheme == NoteHeadScheme::HEAD_SHAPE_NOTE_7_AIKIN || scheme == NoteHeadScheme::HEAD_SHAPE_NOTE_7_FUNK ||
               scheme == NoteHeadScheme::HEAD_SHAPE_NOTE_7_WALKER) {
        int degree = tpc2degree(tpc, key);
        switch (degree) {
            case 0:
                if (scheme == NoteHeadScheme::HEAD_SHAPE_NOTE_7_AIKIN) {
                    group = NoteHeadGroup::HEAD_DO;
                } else if (scheme == NoteHeadScheme::HEAD_SHAPE_NOTE_7_FUNK) {
                    group = NoteHeadGroup::HEAD_DO_FUNK;
                } else if (scheme == NoteHeadScheme::HEAD_SHAPE_NOTE_7_WALKER) {
                    group = NoteHeadGroup::HEAD_DO_WALKER;
                }
                break;
            case 1:
                if (scheme == NoteHeadScheme::HEAD_SHAPE_NOTE_7_AIKIN) {
                    group = NoteHeadGroup::HEAD_RE;
                } else if (scheme == NoteHeadScheme::HEAD_SHAPE_NOTE_7_FUNK) {
                    group = NoteHeadGroup::HEAD_RE_FUNK;
                } else if (scheme == NoteHeadScheme::HEAD_SHAPE_NOTE_7_WALKER) {
                    group = NoteHeadGroup::HEAD_RE_WALKER;
                }
                break;
            case 2: group = NoteHeadGroup::HEAD_MI; break;
            case 3: group = NoteHeadGroup::HEAD_FA; break;
            case 4: group = NoteHeadGroup::HEAD_SOL; break;
            case 5: group = NoteHeadGroup::HEAD_LA; break;
            case 6:
                if (scheme == NoteHeadScheme::HEAD_SHAPE_NOTE_7_AIKIN) {
                    group = NoteHeadGroup::HEAD_TI;
                } else if (scheme == NoteHeadScheme::HEAD_SHAPE_NOTE_7_FUNK) {
                    group = NoteHeadGroup::HEAD_TI_FUNK;
                } else if (scheme == NoteHeadScheme::HEAD_SHAPE_NOTE_7_WALKER) {
                    group = NoteHeadGroup::HEAD_TI_WALKER;
                }
                break;
        }
    } else if (scheme == NoteHeadScheme::HEAD_SOLFEGE) {
        int degree = tpc2degree(tpc, key);
        int alteration = tpc2alter_by_key(tpc, key);
        if (degree == 0 && alteration == 0) {
            group = NoteHeadGroup::HEAD_DO_NAME;
        } else if (degree == 0 && alteration == 1) {
            group = NoteHeadGroup::HEAD_DI_NAME;
        } else if (degree == 1 && alteration == -1) {
            group = NoteHeadGroup::HEAD_RA_NAME;
        } else if (degree == 1 && alteration == 0) {
            group = NoteHeadGroup::HEAD_RE_NAME;
        } else if (degree == 1 && alteration == 1) {
            group = NoteHeadGroup::HEAD_RI_NAME;
        } else if (degree == 2 && alteration == -1) {
            group = NoteHeadGroup::HEAD_ME_NAME;
        } else if (degree == 2 && alteration == 0) {
            group = NoteHeadGroup::HEAD_MI_NAME;
        } else if (degree == 3 && alteration == 0) {
            group = NoteHeadGroup::HEAD_FA_NAME;
        } else if (degree == 3 && alteration == 1) {
            group = NoteHeadGroup::HEAD_FI_NAME;
        } else if (degree == 4 && alteration == -1) {
            group = NoteHeadGroup::HEAD_SE_NAME;
        } else if (degree == 4 && alteration == 0) {
            group = NoteHeadGroup::HEAD_SOL_NAME;
        } else if (degree == 4 && alteration == 1) {
            group = NoteHeadGroup::HEAD_SI_NAME;
        } else if (degree == 5 && alteration == -1) {
            group = NoteHeadGroup::HEAD_LE_NAME;
        } else if (degree == 5 && alteration == 0) {
            group = NoteHeadGroup::HEAD_LA_NAME;
        } else if (degree == 5 && alteration == 1) {
            group = NoteHeadGroup::HEAD_LI_NAME;
        } else if (degree == 6 && alteration == -1) {
            group = NoteHeadGroup::HEAD_TE_NAME;
        } else if (degree == 6 && alteration == 0) {
            group = NoteHeadGroup::HEAD_TI_NAME;
        }
    } else if (scheme == NoteHeadScheme::HEAD_SOLFEGE_FIXED) {
        char step_name = tpc2step_name(tpc);
        if (step_name == 'C') {
            group = NoteHeadGroup::HEAD_DO_NAME;
        } else if (step_name == 'D') {
            group = NoteHeadGroup::HEAD_RE_NAME;
        } else if (step_name == 'E') {
            group = NoteHeadGroup::HEAD_MI_NAME;
        } else if (step_name == 'F') {
            group = NoteHeadGroup::HEAD_FA_NAME;
        } else if (step_name == 'G') {
            group = NoteHeadGroup::HEAD_SOL_NAME;
        } else if (step_name == 'A') {
            group = NoteHeadGroup::HEAD_LA_NAME;
        } else if (step_name == 'B') {
            group = NoteHeadGroup::HEAD_SI_NAME;
        }
    }
    return ::engrave::score::note_heads[direction][int(group)][int(t)];
}

NoteHead::NoteHead(DummyParentOr<Note> parent) : Symbol(ElementType::NOTEHEAD, parent) {}

//   used only when dropping a notehead from the palette
//   they are either half note, either double whole

NoteHeadGroup NoteHead::head_group() const {
    NoteHeadGroup group = NoteHeadGroup::HEAD_INVALID;
    for (int i = 0; i < int(NoteHeadGroup::HEAD_DO_WALKER); ++i) {
        if (::engrave::score::note_heads[0][i][1] == sym_ || ::engrave::score::note_heads[0][i][3] == sym_) {
            group = (NoteHeadGroup) i;
            break;
        }
    }
    return group;
}

Note::Note(DummyParentOr<Chord> ch) : EngravingItem(ElementType::NOTE, ch, ElementFlag::NOTHING) {}

Note::~Note() {
    Accidental *acc = resolve(accidental_);
    accidental_ = {};
    delete acc;

    {
        loia::Vec<ItemId> owned = loia::move(el_);
        el_.clear();
        for (ItemId id : owned) {
            delete resolve(id);
        }
    }

    const ObjectId self_obj_id = dom_handle();

    if (Tie *tf = tie_for()) {
        const TieId tf_id = tie_for_;
        tie_for_ = {};
        if (tf->parent_id() == self_obj_id) {
            if (Note *en = tf->end_note(); en && en->tie_back_ == tf_id) {
                en->tie_back_ = {};
            }
            delete tf;
        } else if (tf->start_element_id() == dom_handle<EngravingItem>()) {
            tf->set_start_note(nullptr);
        }
    }

    if (Tie *tb = tie_back()) {
        const TieId tb_id = tie_back_;
        tie_back_ = {};
        if (tb->parent_id() == self_obj_id) {
            if (Note *sn = tb->start_note(); sn && sn->tie_for_ == tb_id) {
                sn->set_tie_for(nullptr);
            }
            delete tb;
        } else if (tb->end_element_id() == dom_handle<EngravingItem>()) {
            tb->set_end_note(nullptr);
        }
    }

    loia::Vec<SpannerId> outgoing;
    outgoing.swap(spanner_for_);
    for (SpannerId sp_id : outgoing) {
        Spanner *sp = resolve(sp_id);
        if (!sp) {
            continue;
        }
        if (sp->parent_id() == self_obj_id) {
            if (EngravingItem *end_el = sp->end_element(); end_el && end_el->is_note()) {
                engrave::base::remove(to_note(end_el)->spanner_back_, sp_id);
            }
            delete sp;
        } else if (sp->start_element_id() == dom_handle<EngravingItem>()) {
            sp->set_start_element(nullptr);
        }
    }

    for (SpannerId sp_id : spanner_back_) {
        if (Spanner *sp = resolve(sp_id); sp && sp->end_element_id() == dom_handle<EngravingItem>()) {
            sp->set_end_element(nullptr);
        }
    }
    spanner_back_.clear();
}

loia::Vec<Note *> Note::compound_notes() {
    loia::Vec<Note *> elements;
    if (Note *note = first_tied_note()) {
        elements.push_back(note);
    }

    if (Note *note = last_tied_note()) {
        elements.push_back(note);
    }

    for (Spanner *e : spanner_for()) {
        elements.push_back(to_note(e->end_element()));
    }
    for (Spanner *e : spanner_back()) {
        elements.push_back(to_note(e->start_element()));
    }

    Beam *beam = chord()->authored_beam();
    if (beam) {
        for (EngravingItem *e : beam->elements()) {
            if (e && e->is_note() && e != this) {
                elements.push_back(to_note(e));
            }
        }
    }

    return elements;
}

Note::Note(const Note &n, Note *link_source) : EngravingItem(n, link_source != nullptr) {
    const bool link = link_source != nullptr;
    if (is_tx_snapshot_active()) {
        authored_overrides = n.authored_overrides;
        attack_ = n.attack_;
        is_trill_cue_note_ = n.is_trill_cue_note_;
        hidden_ = n.hidden_;
        fret_conflict_ = n.fret_conflict_;
        is_small_ = n.is_small_;
        play_ = n.play_;
        fixed_ = n.fixed_;
        override_bend_visibility_rules_ = n.override_bend_visibility_rules_;
        hide_generated_parens_ = n.hide_generated_parens_;
        slide_to_type_ = n.slide_to_type_;
        slide_from_type_ = n.slide_from_type_;
        user_mirror_ = n.user_mirror_;
        user_dot_position_ = n.user_dot_position_;
        head_scheme_ = n.head_scheme_;
        head_group_ = n.head_group_;
        head_type_ = n.head_type_;
        velo_type_ = n.velo_type_;
        off_time_type_ = n.off_time_type_;
        on_time_type_ = n.on_time_type_;
        subchannel_ = n.subchannel_;
        line_ = n.line_;
        fret_ = n.fret_;
        harmonic_fret_ = n.harmonic_fret_;
        harmonic_pitch_offset_ = n.harmonic_pitch_offset_;
        display_fret_ = n.display_fret_;
        string_ = n.string_;
        tpc_[0] = n.tpc_[0];
        tpc_[1] = n.tpc_[1];
        pitch_ = n.pitch_;
        cent_offset_ = n.cent_offset_;
        user_velocity_ = n.user_velocity_;
        fixed_line_ = n.fixed_line_;
        tuning_ = n.tuning_;
        accidental_ = n.accidental_;
        tie_for_ = n.tie_for_;
        tie_back_ = n.tie_back_;
        harmonic_ = n.harmonic_;
        has_parens_ = n.has_parens_;
        el_ = n.el_;
        play_events_ = n.play_events_;
        implicit_event_ = n.implicit_event_;
        spanner_for_ = n.spanner_for_;
        spanner_back_ = n.spanner_back_;
        jump_points_.copy_from_for_tx(n.jump_points_, this);
        return;
    }

    clone_authored_overrides(authored_overrides, n.authored_overrides, *master_score()->eid_register());
    if (link) {
        mutate_link_objects(this, link_source);
    }
    subchannel_ = n.subchannel_;
    line_ = n.line_;
    fret_ = n.fret_;
    harmonic_fret_ = n.harmonic_fret_;
    display_fret_ = n.display_fret_;
    string_ = n.string_;
    fret_conflict_ = n.fret_conflict_;
    attack_ = n.attack_;
    pitch_ = n.pitch_;
    cent_offset_ = n.cent_offset_;
    tpc_[0] = n.tpc_[0];
    tpc_[1] = n.tpc_[1];
    hidden_ = n.hidden_;
    play_ = n.play_;
    tuning_ = n.tuning_;
    velo_type_ = n.velo_type_;
    user_velocity_ = n.user_velocity_;
    head_scheme_ = n.head_scheme_;
    head_group_ = n.head_group_;
    head_type_ = n.head_type_;
    user_mirror_ = n.user_mirror_;
    is_small_ = n.is_small_;
    user_dot_position_ = n.user_dot_position_;
    fixed_ = n.fixed_;
    fixed_line_ = n.fixed_line_;
    harmonic_ = n.harmonic_;
    has_parens_ = n.has_parens_;
    hide_generated_parens_ = n.hide_generated_parens_;

    if (Accidental *acc = n.accidental()) {
        add(acc->clone());
    }

    // types in _el: SYMBOL, IMAGE, FINGERING, TEXT, BEND
    const Staff *stf = staff();
    bool tab_fingering = stf ? stf->staff_type_for_element(this)->show_tab_fingering() : false;
    for (EngravingItem *e : n.el()) {
        if (e->is_fingering() && staff()->is_tab_staff(tick()) && !tab_fingering) { // tablature has no fingering
            continue;
        }
        EngravingItem *ce = e->clone();
        add(ce);
        if (link) {
            mutate_link_objects(ce, e);
        }
    }

    play_events_ = n.play_events_;
    implicit_event_ = n.implicit_event_;

    if (LaissezVib *src_lv = n.laissez_vib()) {
        Tie *tf = Factory::copy_laissez_vib(score(), *src_lv);
        tf->set_ownership_parent(this);
        tf->set_start_note(this);
        tf->set_tick(tick());
        tie_for_ = dom_handle(tf);
        if (link) {
            mutate_link_objects(tf, src_lv);
        }
    } else if (PartialTie *src_pt = n.outgoing_partial_tie()) {
        Tie *tf = Factory::copy_partial_tie(score(), *src_pt);
        tf->set_ownership_parent(this);
        tf->set_start_note(this);
        tf->set_tick(tick());
        tie_for_ = dom_handle(tf);
        if (link) {
            mutate_link_objects(tf, src_pt);
        }
    } else if (Tie *src_tf = n.tie_for()) {
        Tie *tf = Factory::copy_tie(score(), *src_tf);
        tf->set_start_note(this);
        tf->set_tick(tick());
        tf->set_end_note(0);
        tie_for_ = dom_handle(tf);
    }

    if (PartialTie *src_in_pt = n.incoming_partial_tie()) {
        Tie *tb = Factory::copy_partial_tie(score(), *src_in_pt);
        tb->set_ownership_parent(this);
        tb->set_end_note(this);
        tb->set_tick(tick());
        tie_back_ = dom_handle(tb);
        if (link) {
            mutate_link_objects(tb, src_in_pt);
        }
    }
}

void Note::set_ownership_parent(DummyParentOr<Chord> ch) {
    before_write();
    EngravingItem::set_ownership_parent(ch);
}

inline int Note::concert_pitch_idx() const { return concert_pitch() ? 0 : 1; }

void Note::set_pitch(int val, bool notify_about_changed) {
    LOIA_DEBUG_ASSERT(pitch_is_valid(val));
    if (pitch_ != val) {
        before_write();
        pitch_ = val;

        if (notify_about_changed) {}
    }
}

void Note::set_pitch(int pitch, int tpc1, int tpc2) {
    before_write();
    LOIA_DEBUG_ASSERT(tpc_is_valid(tpc1));
    LOIA_DEBUG_ASSERT(tpc_is_valid(tpc2));
    tpc_[0] = tpc1;
    tpc_[1] = tpc2;
    set_pitch(pitch);
}

int Note::tpc1default(int p) const {
    Key key = Key::C;
    if (staff() && chord()) {
        Fraction tick = chord()->tick();
        key = staff()->concert_key(tick);
    }
    return pitch2tpc(p, key, Prefer::NEAREST);
}

int Note::tpc2default(int p) const {
    Key key = Key::C;
    if (staff() && chord()) {
        Fraction tick = chord()->tick();
        key = staff()->key(tick);
        if (concert_pitch()) {
            Interval interval = origin_part()->instrument(tick)->transpose();
            if (!interval.is_zero()) {
                interval.flip();
                key = Transpose::transpose_key(key, interval);
            }
        }
    }
    return pitch2tpc(p - transposition(), key, Prefer::NEAREST);
}

void Note::set_tpc_from_pitch(Prefer prefer /* = Prefer::NEAREST */) {
    before_write();
    // works best if note is already added to score, otherwise we can't determine transposition or key
    Fraction tick = chord() ? chord()->tick() : Fraction(-1, 1);
    Interval v = staff() ? staff()->transpose(tick) : Interval();
    Key c_key = (staff() && chord()) ? staff()->concert_key(chord()->tick()) : Key::C;
    // set concert pitch tpc
    tpc_[0] = pitch2tpc(pitch_, c_key, prefer);
    // set transposed tpc
    if (v.is_zero()) {
        tpc_[1] = tpc_[0];
    } else {
        v.flip();
        tpc_[1] = Transpose::transpose_tpc(tpc_[0], v, true);
    }
    LOIA_DEBUG_ASSERT(tpc_is_valid(tpc_[0]));
    LOIA_DEBUG_ASSERT(tpc_is_valid(tpc_[1]));
}

void Note::set_tpc(int v) {
    before_write();
    IF_ASSERT_FAILED(tpc_is_valid(v)) { return; }
    tpc_[concert_pitch_idx()] = v;
}

int Note::tpc() const { return tpc_[concert_pitch_idx()]; }

//    return transposed tpc
//    If in concertPitch mode return tpc for transposed view
//    else return tpc for concert pitch view.

int Note::transpose_tpc(int tpc) const {
    Fraction tick = chord() ? chord()->tick() : Fraction(-1, 1);
    Interval v = staff()->transpose(tick);
    if (v.is_zero()) {
        return tpc;
    }
    if (concert_pitch()) {
        v.flip();
        return Transpose::transpose_tpc(tpc, v, true);
    } else {
        return Transpose::transpose_tpc(tpc, v, true);
    }
}

int Note::playing_tpc() const {
    int result = tpc();

    if (!concert_pitch() && transposition()) {
        int tpc1 = this->tpc1();
        if (tpc1 == Tpc::TPC_INVALID) {
            result = transpose_tpc(result);
        } else {
            result = tpc1;
        }
    }

    int steps = ottave_capo_fret();
    if (steps != 0) {
        result = Transpose::transpose_tpc(result, Interval(steps), true);
    }

    return result;
}

NoteHeadGroup Note::head_group() const {
    if (head_group_ != NoteHeadGroup::HEAD_INVALID) return head_group_;
    if (!fixed()) {
        const Chord *ch = chord();
        const Staff *st = ch ? ch->staff() : staff();
        if (ch && st && st->is_drum_staff(ch->tick())) {
            const Part *p = origin_part();
            const Instrument *inst = p ? p->instrument(ch->tick()) : nullptr;
            const Drumset *ds = inst ? inst->drumset() : nullptr;
            if (ds && ds->is_valid(pitch_)) {
                return ds->note_head(pitch_);
            }
        }
    }
    return NoteHeadGroup::HEAD_NORMAL;
}

NoteHeadGroup Note::display_head_group() const { return dead_note() ? NoteHeadGroup::HEAD_CROSS : head_group(); }

bool Note::derived_bend_ghost() const {
    const Chord *ch = chord();
    const StaffType *st = staff_type();
    if (!ch || !st) return false;
    const bool tab = st->is_tab_staff();
    if (!tab) {
        for (const Spanner *sp : spanner_for()) {
            if (!sp->is_guitar_bend()) continue;
            const auto *bend = to_guitar_bend(sp);
            if (!bend->start_element() || !bend->end_element()) continue;
            const auto type = bend->bend_type();
            if (type != GuitarBendType::PRE_BEND && type != GuitarBendType::PRE_DIVE) continue;
            const auto &parens = ch->note_parentheses();
            const bool parenthesized = parentheses_mode() != ParenthesesMode::NONE ||
                                       loia::any_of(parens.begin(), parens.end(),
                                                    [this](const NoteParenthesisInfo &group) noexcept { return group.contains(this); });
            if (!parenthesized) return true;
        }
    } else {
        for (const Spanner *sp : spanner_back()) {
            if (!sp->is_guitar_bend()) continue;
            const auto *bend = to_guitar_bend(sp);
            if (!bend->start_element() || !bend->end_element()) continue;
            if (!bend->is_dive() && bend->bend_type() != GuitarBendType::SLIGHT_BEND && bend->is_release_bend()) {
                return true;
            }
        }
    }
    return false;
}

SymId Note::note_head() const {
    // A detached custom palette head keeps its symbol in display data.
    if (head_group() == NoteHeadGroup::HEAD_CUSTOM && (!chord() || !chord()->staff())) return ldata()->cached_notehead_sym.value();
    return note_head(chord() ? chord()->up_or_default() : 1);
}

SymId Note::note_head(int direction) const {
    NoteHeadType ht = chord() ? chord()->duration_type().head_type() : NoteHeadType::HEAD_QUARTER;
    if (head_type_ != NoteHeadType::HEAD_AUTO) {
        ht = head_type_;
    }

    const Staff *st = chord() ? chord()->staff() : nullptr;

    NoteHeadGroup head_group = dead_note() ? NoteHeadGroup::HEAD_CROSS : harmonic() ? NoteHeadGroup::HEAD_DIAMOND : this->head_group();
    if (head_group == NoteHeadGroup::HEAD_CUSTOM) {
        if (st) {
            if (st->staff_type_for_element(chord())->is_drum_staff()) {
                Fraction t = chord()->tick();
                Instrument *inst = origin_part()->instrument(t);
                Drumset *d = inst->drumset();
                if (d) {
                    return d->note_heads(pitch_, ht);
                } else {
                    LOGD("no drumset");
                    return note_head(direction, NoteHeadGroup::HEAD_NORMAL, ht);
                }
            } else {
                head_group = NoteHeadGroup::HEAD_NORMAL;
            }
        } else {
            head_group = NoteHeadGroup::HEAD_NORMAL;
        }
    }

    Key key = Key::C;
    NoteHeadScheme scheme = head_scheme_;
    if (st) {
        Fraction tick = chord()->tick();
        if (tick >= Fraction(0, 1)) {
            key = st->key(tick);
            if (scheme == NoteHeadScheme::HEAD_AUTO) {
                scheme = st->staff_type_for_element(chord())->note_head_scheme();
            }
        }
    }
    if (scheme == NoteHeadScheme::HEAD_AUTO) {
        scheme = NoteHeadScheme::HEAD_NORMAL;
    }
    SymId t = note_head(direction, head_group, ht, tpc(), key, scheme);
    if (t == SymId::NO_SYM) {
        LOGD("invalid notehead %d/%d", int(head_group), int(ht));
        t = note_head(direction, NoteHeadGroup::HEAD_NORMAL, ht);
    }
    return t;
}

//
//    returns the x of the symbol bbox. It is different from headWidth() because zero point could be different from leftmost bbox position.
double Note::bbox_right_pos() const {
    const auto &bbox = score()->engraving_font()->bbox(note_head(), mag_s());
    return bbox.right();
}

//
//    returns the width of the notehead "body". It is actual for slashed noteheads like -O-, where O is body.
double Note::head_body_width() const {
    const StaffType *st = staff_type();
    if (st && st->is_tab_staff()) {
        return tab_head_width(st);
    }
    return head_width() + 2 * bbox_x_shift();
}

//
//    returns the X-position for tie attachment for this particular notehead
double Note::outside_tie_attach_x(bool up) const {
    double xo = 0;

    // tab staff notes just use center of bounding box
    if (staff_type()->is_tab_staff()) {
        return x() + ((width() / 2) * mag());
    }
    // special cases:
    const NoteHeadGroup effective_head = head_group();
    if (effective_head == NoteHeadGroup::HEAD_SLASH) {
        xo = (up ? head_width() * 0.75 : head_width() * 0.25);
        if (chord()->duration_type().has_stem()) {
            // for quarters and halves, we can safely move a little bit outwards
            xo += spatium() * 0.13 * (chord()->up() ? -mag() : mag());
        }
        return x() + xo;
    }
    if (effective_head == NoteHeadGroup::HEAD_SLASHED1 || effective_head == NoteHeadGroup::HEAD_SLASHED2) {
        // just use the very center of the notehead
        return x() + ((head_body_width() / 2) * mag());
    }
    /* Noteheads do not have optical centers at this time, but here's the code
       to future-proof
    xo = symSmuflAnchor(noteHead(), SmuflAnchorId::opticalCenter).x() * mag();
    if (xo > 0) {
        return x() + xo;
    }
    */
    // try for average of cutouts
    if (up) {
        double x_ne = sym_smufl_anchor(note_head(), SmuflAnchorId::CUT_OUT_NE).x();
        double x_nw = sym_smufl_anchor(note_head(), SmuflAnchorId::CUT_OUT_NW).x();
        xo = ((x_ne + x_nw) / 2);
        if (x_ne < x_nw) {
            // musejazz is busted
            xo = 0;
        }
    } else {
        double x_se = sym_smufl_anchor(note_head(), SmuflAnchorId::CUT_OUT_SE).x();
        double x_sw = sym_smufl_anchor(note_head(), SmuflAnchorId::CUT_OUT_SW).x();
        xo = ((x_se + x_sw) / 2);
        if (x_se < x_sw) {
            xo = 0;
        }
    }
    if (xo > 0) {
        return x() + xo;
    }
    // no cutout, not a slash head, default to middle of notehead
    return x() + (head_width() / 2);
}

void Note::update_head_group(const NoteHeadGroup head_group) {
    NoteHeadGroup group = head_group;

    if (group == NoteHeadGroup::HEAD_INVALID) {
        LOGD("unknown notehead");
        group = NoteHeadGroup::HEAD_NORMAL;
    }

    if (group == this->head_group()) {
        return;
    }

    if (has_links()) {
        for (EngravingObject *score_element : link_list()) {
            score_element->change_property(Pid::HEAD_GROUP, group);
        }
    } else {
        change_property(Pid::HEAD_GROUP, group);
    }
}

//
//    returns the width of the symbol bbox
//    or the width of the string representation of the fret mark

double Note::head_width() const { return sym_width(note_head()); }

//
//    returns the x shift of the notehead bounding box
double Note::bbox_x_shift() const {
    const auto &bbox = score()->engraving_font()->bbox(note_head(), mag_s());
    return bbox.bottom_left().x();
}

//
//    returns the x coordinate of the notehead center related to the basepoint of the notehead bbox
double Note::notehead_center_x() const { return score()->engraving_font()->width(note_head(), mag_s()) / 2 + bbox_x_shift(); }

double Note::tab_head_width(const StaffType *tab) const {
    double val;
    if (tab && tab->is_tab_staff() && fret_ != ::engrave::score::invalid_fret_index && string_ != ::engrave::score::invalid_string_index) {
        Font f = tab->fret_font();
        f.set_point_size_f(tab->fret_font_size());
        val = FontMetrics::width(f, ldata()->fret_string) * mag_s();
    } else {
        val = head_width();
    }
    return val;
}

//
//    returns the height of the notehead symbol
//    or the height of the string representation of the fret mark

double Note::head_height() const { return sym_height(note_head()); }

double Note::tab_head_height(const StaffType *tab) const {
    if (tab && fret_ != ::engrave::score::invalid_fret_index && string_ != ::engrave::score::invalid_string_index) {
        return tab->fret_box_h() * mag_s();
    }
    return head_height();
}

PointF Note::stem_down_nw() const { return sym_smufl_anchor(note_head(), SmuflAnchorId::STEM_DOWN_NW); }

PointF Note::stem_up_se() const { return sym_smufl_anchor(note_head(), SmuflAnchorId::STEM_UP_SE); }

///   Return total tick len of tied notes

int Note::play_ticks() const { return play_ticks_fraction().ticks(); }

///   Return total tick len of tied notes

Fraction Note::play_ticks_fraction() const {
    if (!tie_back() && !tie_for() && chord()) {
        return chord()->actual_ticks();
    }
    return last_tied_note()->chord()->end_tick() - first_tied_note()->chord()->tick();
}

void Note::set_accidental(Accidental *a) {
    before_write();
    Accidental *cur = resolve(accidental_);
    if (cur != a) source_child_removed(*this, cur);
    accidental_ = EngravingObject::dom_handle(a);
    source_child_added(*this, a);
}

loia::SmallVec<Spanner *, 4> Note::spanner_for() const {
    loia::SmallVec<Spanner *, 4> result;
    for (SpannerId id : spanner_for_) {
        if (Spanner *sp = resolve(id)) {
            result.push_back(sp);
        }
    }
    return result;
}

loia::SmallVec<Spanner *, 4> Note::spanner_back() const {
    loia::SmallVec<Spanner *, 4> result;
    for (SpannerId id : spanner_back_) {
        if (Spanner *sp = resolve(id)) {
            result.push_back(sp);
        }
    }
    return result;
}

void Note::add_spanner_back(Spanner *e) {
    before_write();
    if (!e) return;
    LOIA_DEBUG_ASSERT(!e->dom_id().is_null());
    const SpannerId id{e->dom_id()};
    if (!engrave::base::contains(spanner_back_, id)) {
        spanner_back_.push_back(id);
    }
}

bool Note::remove_spanner_back(Spanner *e) {
    before_write();
    if (!e || e->dom_id().is_null()) return false;
    return engrave::base::remove(spanner_back_, SpannerId{e->dom_id()});
}

void Note::add_spanner_for(Spanner *e) {
    before_write();
    if (!e) return;
    LOIA_DEBUG_ASSERT(!e->dom_id().is_null());
    const SpannerId id{e->dom_id()};
    if (!engrave::base::contains(spanner_for_, id)) spanner_for_.push_back(id);
    if (e->anchor() == Spanner::Anchor::NOTE) source_child_added(*this, e);
}

bool Note::remove_spanner_for(Spanner *e) {
    before_write();
    if (!e || e->dom_id().is_null()) return false;
    if (!engrave::base::remove(spanner_for_, SpannerId{e->dom_id()})) return false;
    if (e->anchor() == Spanner::Anchor::NOTE) source_child_removed(*this, e);
    return true;
}

void Note::add_spanner(Spanner *l) {
    before_write();
    EngravingItem *e = l->end_element();
    if (e && e->is_note()) {
        Note *note = to_note(e);
        note->add_spanner_back(l);
    }
    add_spanner_for(l);
}

void Note::remove_spanner(Spanner *l) {
    before_write();
    Note *e = to_note(l->end_element());
    if (e && e->is_note()) {
        if (!e->remove_spanner_back(l)) {
            LOGD("Note::removeSpanner(%p): cannot remove spannerBack %s %p", this, l->type_name(), l);
            // abort();
        }
    }
    if (!remove_spanner_for(l)) {
        LOGD("Note(%p): cannot remove spannerFor %s %p", this, l->type_name(), l);
        // abort();
    }
}

void Note::add_impl(EngravingItem *e) {
    before_write();
    if (e->ownership_parent() != this) {
        e->set_ownership_parent(this);
    }
    e->set_track(track());

    switch (e->type()) {
        case ElementType::BEND:
        case ElementType::FINGERING:
        case ElementType::IMAGE:
        case ElementType::TEXT:
        case ElementType::SYMBOL: {
            LOIA_DEBUG_ASSERT(!e->dom_id().is_null());
            el_.push_back(EngravingObject::dom_handle(e));
        } break;
        case ElementType::LAISSEZ_VIB: {
            LaissezVib *lv = to_laissez_vib(e);
            lv->set_start_note(this);
            lv->set_tick(lv->start_note()->tick());
            set_tie_for(lv);
            break;
        }
        case ElementType::PARTIAL_TIE: {
            PartialTie *pt = to_partial_tie(e);
            pt->set_tick(tick());
            if (pt->is_outgoing()) {
                pt->set_start_note(this);
                set_tie_for(pt);
            } else {
                pt->set_end_note(this);
                set_tie_back(pt);
            }
            break;
        }
        case ElementType::TIE: {
            Tie *tie = to_tie(e);
            tie->set_start_note(this);
            tie->set_tick(tie->start_note()->tick());
            set_tie_for(tie);
            if (tie->end_note()) {
                tie->end_note()->set_tie_back(tie);
            }
        } break;
        case ElementType::ACCIDENTAL:
            accidental_ = EngravingObject::dom_handle(to_accidental(e));
            cent_offset_ = Accidental::subtype2cent_offset(to_accidental(e)->accidental_type());
            break;
        case ElementType::TEXTLINE:
        case ElementType::NOTELINE:
        case ElementType::GLISSANDO:
        case ElementType::GUITAR_BEND: add_spanner(to_spanner(e)); break;
        default: EngravingItem::add_impl(e); break;
    }
    if (!is_layout_copy()) trigger_layout();

    source_child_added(*this, e);

    e->added();
}

void Note::remove_impl(EngravingItem *e) {
    before_write();
    switch (e->type()) {

        case ElementType::BEND:
        case ElementType::TEXT:
        case ElementType::IMAGE:
        case ElementType::FINGERING:
        case ElementType::SYMBOL:
            if (!engrave::base::remove(el_, EngravingObject::dom_handle(e))) {
                LOGD("Note::remove(): cannot find %s", e->type_name());
            }
            break;
        case ElementType::PARTIAL_TIE: {
            PartialTie *pt = to_partial_tie(e);
            LOIA_DEBUG_ASSERT((pt->is_outgoing() ? pt->start_note() : pt->end_note()) == this);
            if (pt->is_outgoing()) {
                set_tie_for(nullptr);
            } else {
                set_tie_back(nullptr);
                pt->set_jump_point(nullptr);
            }
            break;
        }
        case ElementType::LAISSEZ_VIB:
        case ElementType::TIE: {
            Tie *tie = to_tie(e);
            LOIA_DEBUG_ASSERT(tie->start_note() == this);
            set_tie_for(nullptr);
            tie->set_jump_point(nullptr);
            if (tie->end_note()) {
                tie->end_note()->set_tie_back(0);
            }
        } break;

        case ElementType::ACCIDENTAL:
            accidental_ = {};
            cent_offset_ = 0;
            break;

        case ElementType::TEXTLINE:
        case ElementType::NOTELINE:
        case ElementType::GLISSANDO:
        case ElementType::GUITAR_BEND: remove_spanner(to_spanner(e)); break;

        default: EngravingItem::remove_impl(e); break;
    }
    // Layout output can be detached while the score is being destroyed.
    if (!is_layout_copy()) trigger_layout();
    source_child_removed(*this, e);
    e->removed();
}

bool Note::is_note_name() const {
    if (chord() && chord()->staff()) {
        const Staff *st = staff();
        NoteHeadScheme s = head_scheme_;
        if (s == NoteHeadScheme::HEAD_AUTO) {
            s = st->staff_type_for_element(this)->note_head_scheme();
        }
        return s == NoteHeadScheme::HEAD_PITCHNAME || s == NoteHeadScheme::HEAD_PITCHNAME_GERMAN ||
               s == NoteHeadScheme::HEAD_PITCHNAME_NO_ACCIDENTALS || s == NoteHeadScheme::HEAD_PITCHNAME_GERMAN_NO_ACCIDENTALS ||
               s == NoteHeadScheme::HEAD_SOLFEGE || s == NoteHeadScheme::HEAD_SOLFEGE_FIXED;
    }
    return false;
}

void Note::update_fretting_for_ties_and_bends() {
    Note *prev_note = nullptr;
    if (Tie *tb = tie_back()) {
        prev_note = tb->start_note();
    } else {
        GuitarBend *bend = bend_back();
        if (bend) {
            prev_note = bend->start_note();
        }
    }

    if (!prev_note) {
        return;
    }

    set_string(prev_note->string());
    set_fret(prev_note->fret());
}

bool Note::should_hide_fret() const {
    if (!tie_back() || should_force_show_fret() || !staff_type()->is_tab_staff()) {
        return false;
    }

    if (is_continuation_of_bend() && !rtick().is_zero()) {
        return true;
    }

    ShowTiedFret show_tied_fret = static_cast<ShowTiedFret>(style().value(Sid::TAB_SHOW_TIED_FRET).to_int());
    if (show_tied_fret == ShowTiedFret::TIE_AND_FRET) {
        return false;
    }

    ParenthesizeTiedFret parenth_tied_fret = static_cast<ParenthesizeTiedFret>(style().value(Sid::TAB_PARENTHESIZE_TIED_FRET).to_int());
    if (parenth_tied_fret == ParenthesizeTiedFret::NEVER || !rtick().is_zero()) {
        return true;
    }

    if (parenth_tied_fret == ParenthesizeTiedFret::START_OF_MEASURE) {
        return false;
    }

    const Measure *measure = find_measure();
    bool is_start_of_system = measure && measure->system() && measure->is_first_in_system();

    return !is_start_of_system;
}

bool Note::should_force_show_fret() const {
    if (!style().style_b(Sid::PARENTHESIZE_TIED_FRET_IF_ARTICULATION)) {
        return false;
    }

    Chord *ch = chord();
    if (!ch) {
        return false;
    }

    auto has_tremolo_bar = [&]() {
        for (EngravingItem *item : ch->segment()->annotations()) {
            if (item && item->is_tremolo_bar() && item->track() == track()) {
                return true;
            }
        }
        return false;
    };

    auto has_vibrato_line = [&]() {
        auto spanners = score()->spanner_map().find_overlapping(tick().ticks(), ch->end_tick().ticks());
        for (auto interval : spanners) {
            const Spanner *sp = interval.value;
            if (sp->is_vibrato() && sp->start_element() == ch) {
                return true;
            }
        }
        return false;
    };

    const GuitarBend *bend_f = bend_for();
    bool start_unconnected_bend = bend_f && !bend_f->find_preceding_bend();
    bool starts_non_bend_spanner = !spanner_for().empty() && !bend_f;

    bool chord_has_dip = false;
    for (Note *note : chord()->notes()) {
        for (Spanner *sp : note->spanner_for()) {
            if (sp->is_guitar_bend() && to_guitar_bend(sp)->bend_type() == GuitarBendType::DIP) {
                chord_has_dip = true;
                break;
            }
        }
        if (chord_has_dip) {
            break;
        }
    }

    return !ch->articulations().empty() || ch->chord_line() || starts_non_bend_spanner || start_unconnected_bend || has_tremolo_bar() ||
           has_vibrato_line() || chord_has_dip;
}

void Note::set_visible_impl(bool v) {
    before_write();
    EngravingItem::set_visible_impl(v);
    if (!chord() || chord()->note_parentheses().empty()) {
        return;
    }

    const NoteParenthesisInfo *note_paren_info = chord()->find_note_parenthesis_info(this);

    if (!note_paren_info) {
        return;
    }

    const auto notes = note_paren_info->notes();
    bool visible = false;
    for (const Note *note : notes) {
        if (note->visible()) {
            visible = true;
            break;
        }
    }

    const auto index = static_cast<loia::u32>(chord()->parenthesis_group_index(note_paren_info));
    for (auto role : loia::Array{AuthoredChildRole::PAREN_LEFT, AuthoredChildRole::PAREN_RIGHT}) {
        const AuthoredChildKey key{role, index, 0, 1};
        if (auto *session = master_score()->mutation_session(); session && session->is_active())
            session->mutate_authored(*chord(), key, Pid::VISIBLE, visible);
        else
            chord()->authored_overrides.set({key, Pid::VISIBLE, PropertyValue(visible)});
    }
}

bool Note::is_exact_unison(const Note *other) const { return other->pitch() == pitch_ && other->tpc() == tpc(); }

void Note::setup_after_read(const Fraction &ctx_tick, bool repair_pitch, bool legacy_heads) {
    before_write();
    // ensure sane values:
    pitch_ = loia::clamp(pitch_, 0, 127);

    if (!tpc_is_valid(tpc_[0]) && !tpc_is_valid(tpc_[1])) {
        Key key = (staff() && chord()) ? staff()->key(chord()->tick()) : Key::C;
        int tpc = pitch2tpc(pitch_, key, Prefer::NEAREST);
        if (concert_pitch()) {
            tpc_[0] = tpc;
        } else {
            tpc_[1] = tpc;
        }
    }
    if (!(tpc_is_valid(tpc_[0]) && tpc_is_valid(tpc_[1]))) {
        Fraction tick = chord() ? chord()->tick() : Fraction(-1, 1);
        Interval v = staff() ? staff()->transpose(tick) : Interval();
        if (tpc_is_valid(tpc_[0])) {
            v.flip();
            if (v.is_zero()) {
                tpc_[1] = tpc_[0];
            } else {
                tpc_[1] = Transpose::transpose_tpc(tpc_[0], v, true);
            }
        } else {
            if (v.is_zero()) {
                tpc_[0] = tpc_[1];
            } else {
                tpc_[0] = Transpose::transpose_tpc(tpc_[1], v, true);
            }
        }
    }

    // check consistency of pitch, tpc1, tpc2, and transposition
    // see note in InstrumentChange::read() about a known case of tpc corruption produced in 2.0.x
    // but since there are other causes of tpc corruption (eg, https://musescore.org/en/node/74746)
    // including perhaps some we don't know about yet,
    // we will attempt to fix some problems here regardless of version

    if (staff() && !staff()->is_drum_staff(ctx_tick) && repair_pitch) {
        int tpc1_pitch = (tpc2pitch(tpc_[0]) + 12) % 12;
        int tpc2_pitch = (tpc2pitch(tpc_[1]) + 12) % 12;
        int sounding_pitch = pitch_ % 12;
        if (tpc1_pitch != sounding_pitch) {
            LOGD("bad tpc1 - soundingPitch = %d, tpc1 = %d", sounding_pitch, tpc1_pitch);
            pitch_ += tpc1_pitch - sounding_pitch;
        }
        if (staff()) {
            Interval v = staff()->transpose(ctx_tick);
            int written_pitch = (pitch_ - v.chromatic) % 12;
            if (tpc2_pitch != written_pitch) {
                LOGD("bad tpc2 - writtenPitch = %d, tpc2 = %d", written_pitch, tpc2_pitch);
                if (concert_pitch()) {
                    // assume we want to keep sounding pitch
                    // so fix written pitch (tpc only)
                    v.flip();
                    tpc_[1] = Transpose::transpose_tpc(tpc_[0], v, true);
                } else {
                    // assume we want to keep written pitch
                    // so fix sounding pitch (both tpc and pitch)
                    tpc_[0] = Transpose::transpose_tpc(tpc_[1], v, true);
                    pitch_ += tpc2_pitch - written_pitch;
                }
            }
        }
    }

    if (legacy_heads && staff() && staff()->is_drum_staff(ctx_tick) && !fixed() && head_group_ != NoteHeadGroup::HEAD_INVALID) {
        const Part *p = origin_part();
        const Instrument *inst = p ? p->instrument(ctx_tick) : nullptr;
        const Drumset *ds = inst ? inst->drumset() : nullptr;
        if (ds && ds->is_valid(pitch_) && head_group_ == ds->note_head(pitch_)) {
            head_group_ = NoteHeadGroup::HEAD_INVALID;
        }
    }

    const StaffType *st = staff_type();
    if (st && st->is_tab_staff() && st->fret_use_text_style() && color() == configuration()->default_color()) {
        set_color(property_default(Pid::COLOR).value<Color>());
    }
}

int Note::transposition() const {
    Fraction tick = chord() ? chord()->tick() : Fraction(-1, 1);
    Part *origin = origin_part();
    return origin ? origin->instrument(tick)->transpose().chromatic : 0;
}

bool Note::dot_is_up() const {
    if (user_dot_position_ != DirectionV::AUTO) return user_dot_position_ == DirectionV::UP;
    return dots().empty() || dots()[0].effective_pos().y() < spatium() * .1;
}

static bool has_altered_unison(Note *note) {
    const auto &chord_notes = note->chord()->notes();
    AccidentalVal acc_val = tpc2alter(note->tpc());
    int abs_line = abs_step(note->tpc(), note->epitch());
    return loia::find_if(chord_notes.begin(), chord_notes.end(), [note, acc_val, abs_line](Note *n) {
               return n != note && !n->hidden() && abs_step(n->tpc(), n->epitch()) == abs_line && tpc2alter(n->tpc()) != acc_val;
           }) != chord_notes.end();
}

//    set _accidental and _line depending on tpc

void Note::update_accidental(AccidentalState *as) {
    if (dead_note() && configuration()->keep_dead_notes_unchanged_on_transpose()) {
        if (Accidental *acc = accidental()) {
            score()->remove_element_linked(acc);
        }
        int e_abs_line = abs_step(tpc(), epitch());
        as->set_accidental_val(e_abs_line, tpc2alter(tpc()), false);
        update_rel_line(e_abs_line, true);
        return;
    }

    int abs_line = abs_step(tpc(), epitch());

    // Ensure centOffset_ and microtonal accidental match (they can mismatch when switching from TAB)
    if (engrave::base::real_is_null(cent_offset_)) {
        if (Accidental *acc = accidental(); acc && !engrave::base::real_is_null(Accidental::subtype2cent_offset(acc->accidental_type()))) {
            score()->remove_element_linked(acc);
        }
    } else {
        if (Accidental *acc = accidental()) {
            bool correct = engrave::base::real_is_equal(Accidental::subtype2cent_offset(acc->accidental_type()), cent_offset_);
            if (!correct) {
                acc->change_property(Pid::ACCIDENTAL_TYPE, static_cast<int>(Accidental::cent_offset2_subtype(cent_offset_)));
            }
        } else {
            AccidentalType acc_type = Accidental::value2_microtonal_subtype(tpc2alter(tpc()), quarter_tone_offset());
            update_line();
            EditNote::change_accidental(score(), this, acc_type);
        }
    }

    // don't touch accidentals that don't concern tpc such as
    // quarter tones
    Accidental *acc = accidental();
    if (!(acc && Accidental::is_microtonal(acc->accidental_type()))) {
        // calculate accidental
        AccidentalType acci = AccidentalType::NONE;

        AccidentalVal acc_val = tpc2alter(tpc());
        bool error = false;
        int e_abs_line = abs_step(tpc(), epitch());
        AccidentalVal abs_line_acc_val = as->accidental_val(e_abs_line, error);
        if (error) {
            LOGD("error accidentalVal()");
            return;
        }
        if ((acc_val != abs_line_acc_val) || hidden() || as->tie_context(e_abs_line) || as->force_restate_accidental(e_abs_line)) {
            Tie *tb = tie_back();
            as->set_accidental_val(e_abs_line, acc_val, tb != nullptr && acc == nullptr);
            acci = Accidental::value2subtype(acc_val);
            // if previous tied note has same tpc, don't show accidental
            if (tie_back_non_partial() && tb->start_note()->tpc1() == tpc1()) {
                acci = AccidentalType::NONE;
            } else if (acci == AccidentalType::NONE) {
                acci = AccidentalType::NATURAL;
            }
        } else if (has_altered_unison(this)) {
            if ((acci = Accidental::value2subtype(acc_val)) == AccidentalType::NONE) {
                acci = AccidentalType::NATURAL;
            }
        }
        if (acci != AccidentalType::NONE && !hidden_) {
            if (acc == nullptr) {
                Accidental *a = Factory::create_accidental(this);
                a->set_accidental_type(acci);
                a->set_visible(visible());
                score()->add_element_linked(a);
            } else if (acc->accidental_type() != acci) {
                Accidental *a = acc->clone();
                a->set_ownership_parent(this);
                a->set_accidental_type(acci);
                score()->change_element(acc, a);
            }
        } else {
            if (acc) {
                // remove this if it was AUTO:
                if (acc->role() == AccidentalRole::AUTO) {
                    score()->remove_element_linked(acc);
                } else {
                    // keep it, but update type if needed
                    acci = Accidental::value2subtype(acc_val);
                    if (acci == AccidentalType::NONE) {
                        acci = AccidentalType::NATURAL;
                    }
                    if (acc->accidental_type() != acci) {
                        Accidental *a = acc->clone();
                        a->set_ownership_parent(this);
                        a->set_accidental_type(acci);
                        score()->change_element(acc, a);
                    }
                }
            }
        }
    } else {
        // microtonal accidentals playback as naturals
        // in 1.X, they had no effect on accidental state of measure
        // ultimately, they should probably get their own state
        // for now, at least change state to natural, so subsequent notes playback as might be expected
        // this is an incompatible change, but better to break it for 2.0 than wait until later
        AccidentalVal acc_val = Accidental::subtype2value(acc->accidental_type());
        as->set_accidental_val(abs_line, acc_val, tie_back() != nullptr && acc == nullptr);
    }

    as->set_force_restate_accidental(abs_line, false);
    update_rel_line(abs_line, true);
}

NoteType Note::note_type() const { return chord()->note_type(); }

void Note::scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const {
    func(this);

    for (EngravingItem *e : el()) {
        if (e) e->scan_elements(func);
    }
    for (Spanner *sp : spanner_for()) {
        sp->scan_elements(func);
    }

    if (Accidental *acc = accidental()) {
        func(acc);
    }
}

void Note::set_track_impl(track_idx_t val) {
    before_write();
    EngravingItem::set_track_impl(val);
    const auto update_tie_tracks = [val](Tie *tie) {
        if (tie->is_layout_data_current()) {
            for (SlurTieSegmentData &seg : tie->mutldata()->slur_segments) {
                seg.track = val;
            }
        }
    };
    if (Tie *tf = tie_for_non_partial()) {
        tf->set_track(val);
        update_tie_tracks(tf);
    }
    if (Tie *tb = tie_back_non_partial()) {
        tb->set_track2(val);
    }
    if (laissez_vib() || outgoing_partial_tie()) {
        if (Tie *tf = tie_for()) {
            tf->set_track(val);
            tf->set_track2(val);
            update_tie_tracks(tf);
        }
    }
    if (PartialTie *tb = incoming_partial_tie()) {
        tb->set_track(val);
        tb->set_track2(val);
        update_tie_tracks(tb);
    }
    for (Spanner *s : spanner_for()) {
        s->set_track(val);
    }
    for (Spanner *s : spanner_back()) {
        s->set_track2(val);
    }
    for (EngravingItem *e : el()) {
        if (e) e->set_track(val);
    }
    if (Accidental *acc = accidental()) {
        acc->set_track(val);
    }
    if (!chord()) { // if note is dragged with shift+ctrl
        return;
    }
}

void Note::reset_impl() {
    before_write();
    change_property(Pid::OFFSET, PointF());
    reset_property_linked(Pid::LEADING_SPACE);
    chord()->change_property(Pid::OFFSET, PropertyValue::from_value(PointF()));
    chord()->change_property(Pid::STEM_DIRECTION, PropertyValue::from_value<DirectionV>(DirectionV::AUTO));
    set_override_bend_visibility_rules(false);
    set_hide_generated_parens(false);
}

float Note::user_velocity_fraction() const { return user_velocity_ / 127.f; }

double Note::mag_impl() const {
    double m = chord() ? chord()->mag() : 1.0;
    if (is_small_) {
        m *= style().style_d(Sid::SMALL_NOTE_MAG);
    }
    return m;
}

const EngravingItem *Note::element_base_impl() const { return chord(); }

void Note::set_small(bool val) {
    before_write();
    is_small_ = val;
}

GuitarBend *Note::bend_for() const {
    /// Returns bend or dive going forward from this note. In the edge case of having both, returns the bend.
    GuitarBend *dive_for = nullptr;

    for (SpannerId sp_id : spanner_for_) {
        if (sp_id.type() != ElementType::GUITAR_BEND) {
            continue;
        }
        Spanner *sp = resolve(sp_id);
        if (!sp) {
            continue;
        }

        GuitarBend *bend = to_guitar_bend(sp);
        if (bend->bend_type() == GuitarBendType::SCOOP) {
            continue;
        }

        if (!bend->is_dive()) {
            return bend;
        } else {
            dive_for = bend;
        }
    }

    return dive_for;
}

GuitarBend *Note::bend_back() const {
    /// Returns bend or dive going back from this note. In the edge case of having both, returns the bend.
    GuitarBend *dive_back = nullptr;

    for (SpannerId sp_id : spanner_back_) {
        if (sp_id.type() != ElementType::GUITAR_BEND) {
            continue;
        }
        Spanner *sp = resolve(sp_id);
        if (!sp) {
            continue;
        }

        GuitarBend *bend = to_guitar_bend(sp);
        if (bend->bend_type() == GuitarBendType::SLIGHT_BEND || bend->bend_type() == GuitarBendType::DIP) {
            continue;
        }

        if (!bend->is_dive()) {
            return bend;
        } else {
            dive_back = bend;
        }
    }

    return dive_back;
}

GuitarBend *Note::dive_for() const {
    for (SpannerId sp_id : spanner_for_) {
        if (sp_id.type() != ElementType::GUITAR_BEND) {
            continue;
        }
        Spanner *sp = resolve(sp_id);
        if (sp && to_guitar_bend(sp)->is_dive() && to_guitar_bend(sp)->bend_type() != GuitarBendType::SCOOP) {
            return to_guitar_bend(sp);
        }
    }

    return nullptr;
}

GuitarBend *Note::dive_back() const {
    for (SpannerId sp_id : spanner_back_) {
        if (sp_id.type() != ElementType::GUITAR_BEND) {
            continue;
        }
        Spanner *sp = resolve(sp_id);
        if (sp && to_guitar_bend(sp)->is_dive() && to_guitar_bend(sp)->bend_type() != GuitarBendType::DIP) {
            return to_guitar_bend(sp);
        }
    }

    return nullptr;
}

Tie *Note::tie_for_non_partial() const {
    if (tie_for_.is_null() || tie_for_.type() != ElementType::TIE) {
        return nullptr;
    }

    return resolve(tie_for_);
}

Tie *Note::tie_back_non_partial() const {
    if (tie_back_.is_null() || tie_back_.type() != ElementType::TIE) {
        return nullptr;
    }

    return resolve(tie_back_);
}

LaissezVib *Note::laissez_vib() const {
    if (tie_for_.is_null() || tie_for_.type() != ElementType::LAISSEZ_VIB) {
        return nullptr;
    }

    return to_laissez_vib(resolve(tie_for_));
}

PartialTie *Note::incoming_partial_tie() const {
    if (tie_back_.is_null() || tie_back_.type() != ElementType::PARTIAL_TIE) {
        return nullptr;
    }

    return to_partial_tie(resolve(tie_back_));
}

PartialTie *Note::outgoing_partial_tie() const {
    if (tie_for_.is_null() || tie_for_.type() != ElementType::PARTIAL_TIE) {
        return nullptr;
    }

    return to_partial_tie(resolve(tie_for_));
}

Tie *Note::tie_for() const { return resolve(tie_for_); }

Tie *Note::tie_back() const { return resolve(tie_back_); }

void Note::set_tie_for(Tie *t) {
    before_write();
    LOIA_DEBUG_ASSERT(!t || !t->dom_id().is_null());
    Tie *old_tf = tie_for();
    if (old_tf != t) source_child_removed(*this, old_tf);
    if (!t) {
        jump_points_.clear();
    }
    tie_for_ = dom_handle(t);
    source_child_added(*this, t);
    if (source_object(*this) && t && !t->is_laissez_vib()) {
        t->update_possible_jump_points();
    }
}

void Note::set_tie_back(Tie *t) {
    before_write();
    LOIA_DEBUG_ASSERT(!t || !t->dom_id().is_null());
    Tie *old_tb = tie_back();
    if (old_tb != t && old_tb && old_tb->is_partial_tie() && !to_partial_tie(old_tb)->is_outgoing()) source_child_removed(*this, old_tb);
    if (old_tb && t && old_tb->jump_point()) {
        t->set_jump_point(old_tb->jump_point());
        old_tb->set_jump_point(nullptr);
    }
    tie_back_ = dom_handle(t);
    if (t && t->is_partial_tie() && !to_partial_tie(t)->is_outgoing()) source_child_added(*this, t);
}

int Note::line() const {
    if (fixed()) {
        return fixed_line_;
    }
    if (!LayoutReadBarrier::active() && is_layout_data_current()) {
        if (const int ll = ldata()->layout_line; ll != ::engrave::score::invalid_line) {
            return ll;
        }
    }
    return line_;
}

void Note::set_head_scheme(NoteHeadScheme val) {
    before_write();
    IF_ASSERT_FAILED(int(val) >= -1 && int(val) < int(NoteHeadScheme::HEAD_SCHEMES)) { val = NoteHeadScheme::HEAD_AUTO; }
    head_scheme_ = val;
}

void Note::set_head_group(NoteHeadGroup val) {
    before_write();
    LOIA_DEBUG_ASSERT(val == NoteHeadGroup::HEAD_INVALID || (int(val) >= 0 && int(val) < int(NoteHeadGroup::HEAD_GROUPS)));
    head_group_ = val;
}

//    offset added by Ottava's and Capo Fret.

int Note::ottave_capo_fret() const {
    const Chord *ch = chord();
    Fraction segment_tick = ch->segment()->tick();
    const Staff *staff = this->staff();

    const CapoParams &capo = staff->capo(segment_tick);
    int capo_fret = 0;

    using MODE = CapoParams::TransposeMode;
    if (capo.active && MODE::PLAYBACK_ONLY == capo.transpose_mode) {
        if (capo.ignored_strings.empty() || !engrave::base::contains(capo.ignored_strings, static_cast<string_idx_t>(string_))) {
            capo_fret = capo.fret_position;
        }
    }

    return staff->pitch_offset(segment_tick) + capo_fret;
}

//    playback pitch

int Note::ppitch() const {
    const Chord *ch = chord();

    // if staff is drum
    // match tremolo and articulation between variants and chord
    if (play_ && ch) {
        const Staff *staff = ch->staff();
        Fraction tick = ch->tick();

        if (staff && staff->is_drum_staff(tick)) {
            const Drumset *ds = origin_part()->instrument(tick)->drumset();
            if (ds) {
                DrumInstrumentVariant div = ds->find_variant(pitch_, ch->articulations(), ch->tremolo_type());
                if (div.pitch != ::engrave::score::invalid_pitch) {
                    return div.pitch;
                }
            }
        }
    }

    return pitch_ + ottave_capo_fret() + linked_ottava_pitch_offset();
}

//    effective pitch, i.e. a pitch which is visible in the
//    currently used written notation.
//    honours transposing instruments

int Note::epitch() const { return pitch_ - (concert_pitch() ? 0 : transposition()) + linked_ottava_pitch_offset(); }

//    if an ottava exists in another part but has been excluded
//    from this one, this returns the corresponding pitch offset

int Note::linked_ottava_pitch_offset() const {
    int linked_ottava_pitch_offset = 0;
    if (has_links() && staff()->pitch_offset(tick()) == 0) {
        for (const EngravingObject *link : link_list()) {
            int offset = to_note(link)->staff()->pitch_offset(tick());
            if (offset != 0) {
                linked_ottava_pitch_offset = offset;
                break;
            }
        }
    }
    return linked_ottava_pitch_offset;
}

//    compute octave number from note information

int Note::octave() const { return ((epitch() + ottave_capo_fret() - static_cast<int>(tpc2alter(tpc()))) / 12) - 1; }

int Note::playing_octave() const { return engrave::score::playing_octave(ppitch(), tpc1()); }

double Note::playing_tuning() const { return tuning_ + cent_offset_; }

//    calculate the real note line depending on clef,
//    absLine is the absolute line

loia::Optional<int> Note::compute_rel_line(int abs_line) const {
    if (!staff()) {
        return loia::nullopt;
    }
    // int idx      = staffIdx() + chord()->staffMove();
    LOIA_DEBUG_ASSERT(staff_idx() == chord()->staff_idx());
    staff_idx_t idx = chord()->v_staff_idx();

    const Staff *staff = score()->staff(idx);
    const StaffType *st = staff->staff_type_for_element(this);
    if (st->is_tab_staff()) {
        // tab staff is already correct, and the following relStep method doesn't apply whatsoever to tab staves
        return loia::nullopt;
    }
    ClefType clef = is_layout_copy() ? staff->rendered_clef(chord()->tick()) : staff->clef(chord()->tick());
    return rel_step(abs_line, clef);
}

loia::Optional<int> Note::compute_line() const {
    int abs_line = abs_step(tpc(), epitch());
    return compute_rel_line(abs_line);
}

void Note::update_rel_line(int abs_line, bool undoable) {
    const loia::Optional<int> computed = compute_rel_line(abs_line);
    if (!computed) {
        return;
    }
    const int line = *computed;

    if (undoable && (line_ != ::engrave::score::invalid_line) && (line != line_)) {
        change_property(Pid::LINE, line);
    } else {
        set_line(line);
    }
}

void Note::update_line() {
    int abs_line = abs_step(tpc(), epitch());
    update_rel_line(abs_line, false);
}

void Note::update_layout_line() { update_layout_line(ensure_layout_store()); }

void Note::update_layout_line(rendering::score::LayoutDataStore &store) const {
    if (const loia::Optional<int> computed = compute_line()) {
        store.mut_data(*this)->layout_line = *computed;
    }
}

//    set note properties from NoteVal

void Note::set_nval(const NoteVal &nval, Fraction tick) {
    before_write();
    set_pitch(nval.pitch);
    user_velocity_ = nval.velocity_override;
    fret_ = nval.fret;
    string_ = nval.string;

    tpc_[0] = nval.tpc1;
    tpc_[1] = nval.tpc2;

    if (tick == Fraction(-1, 1) && chord()) {
        tick = chord()->tick();
    }
    Interval v = staff()->transpose(tick);
    if (nval.tpc1 == Tpc::TPC_INVALID) {
        if (nval.tpc2 == Tpc::TPC_INVALID) {
            Key key = staff()->concert_key(tick);
            tpc_[0] = pitch2tpc(nval.pitch, key, Prefer::NEAREST);
        } else {
            if (v.is_zero()) {
                tpc_[0] = tpc_[1];
            } else {
                tpc_[0] = Transpose::transpose_tpc(tpc_[1], v, true);
            }
        }
    }
    if (nval.tpc2 == Tpc::TPC_INVALID) {
        if (v.is_zero()) {
            tpc_[1] = tpc_[0];
        } else {
            v.flip();
            tpc_[1] = Transpose::transpose_tpc(tpc_[0], v, true);
        }
    }

    head_group_ = NoteHeadGroup(nval.head_group);
}

void Note::local_spatium_changed_impl(double old_value, double new_value) {
    EngravingItem::local_spatium_changed_impl(old_value, new_value);
    for (EngravingItem *e : el()) {
        e->local_spatium_changed(old_value, new_value);
    }
    for (Spanner *spanner : spanner_back()) {
        if (spanner->is_s_line()) {
            auto *line = static_cast<SLine *>(spanner);
            const double scale = new_value / old_value;
            const loia::usize n = line->value_line_segment_count();
            for (loia::usize i = 0; i < n; ++i) {
                LineSegmentDataBase *seg = line->value_line_segment_at(i);
                seg->offset *= scale;
                seg->offset2 *= scale;
            }
        }
    }
}

PropertyValue Note::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::PITCH: return pitch();
        case Pid::CENT_OFFSET: return cent_offset();
        case Pid::TPC1: return tpc_[0];
        case Pid::TPC2: return tpc_[1];
        case Pid::SMALL: return is_small();
        case Pid::MIRROR_HEAD: return user_mirror();
        case Pid::DOT_POSITION: return PropertyValue::from_value<DirectionV>(user_dot_position());
        case Pid::HEAD_SCHEME: return head_scheme();
        case Pid::HEAD_GROUP: return head_group();
        case Pid::USER_VELOCITY: return user_velocity();
        case Pid::TUNING: return tuning();
        case Pid::FRET: return fret();
        case Pid::STRING: return string();
        case Pid::GHOST: return ghost();
        case Pid::DEAD: return dead_note();
        case Pid::HEAD_TYPE: return head_type();
        case Pid::VELO_TYPE: return velo_type_;
        case Pid::PLAY: return play();
        case Pid::LINE: return line_;
        case Pid::FIXED: return fixed();
        case Pid::FIXED_LINE: return fixed_line();
        case Pid::HAS_PARENTHESES: return has_parens_ ? ParenthesesMode::BOTH : ParenthesesMode::NONE;
        case Pid::HIDE_GENERATED_PARENTHESES: return hide_generated_parens_;
        case Pid::POSITION_LINKED_TO_MASTER:
        case Pid::APPEARANCE_LINKED_TO_MASTER:
            if (chord()) {
                return EngravingItem::get_property_impl(property_id).to_bool() && chord()->get_property(property_id).to_bool();
            }
        default: break;
    }
    return EngravingItem::get_property_impl(property_id);
}

bool Note::set_property_impl(Pid property_id, const PropertyValue &v) {
    before_write();
    Measure *m = chord() ? chord()->measure() : nullptr;
    switch (property_id) {
        case Pid::PITCH: set_pitch(v.to_int()); break;
        case Pid::CENT_OFFSET: set_cent_offset(v.to_double()); break;
        case Pid::TPC1: tpc_[0] = v.to_int(); break;
        case Pid::TPC2: tpc_[1] = v.to_int(); break;
        case Pid::LINE: set_line(v.to_int()); break;
        case Pid::SMALL: set_small(v.to_bool()); break;
        case Pid::MIRROR_HEAD: set_user_mirror(v.value<DirectionH>()); break;
        case Pid::DOT_POSITION: set_user_dot_position(v.value<DirectionV>()); break;
        case Pid::HEAD_SCHEME: set_head_scheme(v.value<NoteHeadScheme>()); break;
        case Pid::HEAD_GROUP: set_head_group(v.value<NoteHeadGroup>()); break;
        case Pid::USER_VELOCITY: set_user_velocity(v.to_int()); break;
        case Pid::TUNING: set_tuning(v.to_double()); break;
        case Pid::FRET: set_fret(v.to_int()); break;
        case Pid::STRING: set_string(v.to_int()); break;
        case Pid::GHOST: set_ghost(v.to_bool()); break;
        case Pid::DEAD: set_dead_note(v.to_bool()); break;
        case Pid::HEAD_TYPE: set_head_type(v.value<NoteHeadType>()); break;
        case Pid::VELO_TYPE: velo_type_ = v.value<VeloType>(); break;
        case Pid::VISIBLE: {
            set_visible(v.to_bool());
            if (m) {
                m->check_multi_voices(chord()->staff_idx());
            }
            break;
        }
        case Pid::PLAY: set_play(v.to_bool()); break;
        case Pid::FIXED: set_fixed(v.to_bool()); break;
        case Pid::FIXED_LINE: set_fixed_line(v.to_int()); break;
        case Pid::HAS_PARENTHESES:
            if (v.value<ParenthesesMode>() != ParenthesesMode::BOTH && v.value<ParenthesesMode>() != ParenthesesMode::NONE) {
                ASSERT_X("Notes cannot set left & right parens individually");
            }
            set_parentheses_flag(v.value<ParenthesesMode>() == ParenthesesMode::BOTH);
            break;
        case Pid::HIDE_GENERATED_PARENTHESES: set_hide_generated_parens(v.to_bool()); break;
        case Pid::POSITION_LINKED_TO_MASTER:
        case Pid::APPEARANCE_LINKED_TO_MASTER:
            if (v.to_bool() == true && chord()) {
                // when re-linking, also re-link the parent chord
                chord()->set_property(property_id, v);
            }
        // fall through
        default:
            if (!EngravingItem::set_property_impl(property_id, v)) {
                return false;
            }
            break;
    }
    trigger_layout();
    return true;
}

PropertyValue Note::property_default_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::CENT_OFFSET: return 0.0;
        case Pid::GHOST:
        case Pid::DEAD:
        case Pid::SMALL: return false;
        case Pid::MIRROR_HEAD: return DirectionH::AUTO;
        case Pid::DOT_POSITION: return DirectionV::AUTO;
        case Pid::HEAD_SCHEME: return NoteHeadScheme::HEAD_AUTO;
        case Pid::HEAD_GROUP: return NoteHeadGroup::HEAD_NORMAL;
        case Pid::USER_VELOCITY: return 0;
        case Pid::TUNING: return 0.0;
        case Pid::FRET:
        case Pid::STRING: return -1;
        case Pid::HEAD_TYPE: return NoteHeadType::HEAD_AUTO;
        case Pid::VELO_TYPE: return VeloType::USER_VAL;
        case Pid::PLAY: return true;
        case Pid::FIXED: return false;
        case Pid::FIXED_LINE: return 0;
        case Pid::TPC2: return get_property(Pid::TPC1);
        case Pid::PITCH:
        case Pid::TPC1: return PropertyValue();
        case Pid::VISIBLE:
            if (staff_type() && staff_type()->is_tab_staff()) {
                GuitarBend *bend = bend_back();
                if (bend && !bend->is_full_release()) {
                    return false;
                }
            }
            return EngravingItem::property_default_impl(property_id);
        case Pid::COLOR: {
            const StaffType *st = staff_type();
            if (st && st->is_tab_staff() && st->fret_use_text_style()) {
                return style().style_v(Sid::TAB_FRET_NUMBER_COLOR);
            }
            return EngravingItem::property_default_impl(property_id);
        }
        case Pid::HIDE_GENERATED_PARENTHESES: return false;
        default: break;
    }
    return EngravingItem::property_default_impl(property_id);
}

void Note::style_changed_impl() {
    const StaffType *st = staff_type();
    if (st && st->is_tab_staff() && st->fret_use_text_style()) {
        set_property(Pid::COLOR, style().style_v(Sid::TAB_FRET_NUMBER_COLOR));
    }
    EngravingItem::style_changed_impl();
}

void Note::set_head_type(NoteHeadType t) {
    before_write();
    head_type_ = t;
}

void Note::set_score_impl(Score *s) {
    Score *old_score = this->score();
    Score *resolver = old_score ? old_score : s;
    Tie *tf = resolve_dom_handle(resolver, tie_for_);
    Accidental *acc = resolve_dom_handle(resolver, accidental_);
    EngravingItem::set_score_impl(s);
    if (tf) {
        tf->set_score(s);
    }
    if (acc) {
        acc->set_score(s);
    }
    for (ItemId id : el_) {
        if (EngravingItem *el = resolve_dom_handle(resolver, id)) {
            el->set_score(s);
        }
    }
}

NoteVal Note::note_val() const {
    NoteVal nval;
    nval.pitch = pitch();
    nval.velocity_override = user_velocity();
    nval.tpc1 = tpc1();
    nval.tpc2 = tpc2();
    nval.fret = fret();
    nval.string = string();
    nval.head_group = head_group_;

    return nval;
}

template <typename N>
static N *tied_endpoint(N *note, bool forward, bool ignore_playback) {
    loia::Vec<const Note *> visited;
    while (auto *tie = forward ? note->tie_for() : note->tie_back()) {
        if (!ignore_playback && !tie->play_spanner()) break;
        visited.push_back(note);
        auto *next = forward ? tie->end_note() : tie->start_note();
        if (!next || loia::find(visited.begin(), visited.end(), next) != visited.end()) break;
        note = next;
    }
    return note;
}

Note *Note::last_tied_note(bool ignore_playback) { return tied_endpoint(this, true, ignore_playback); }

const Note *Note::last_tied_note(bool ignore_playback) const { return tied_endpoint(this, true, ignore_playback); }

Note *Note::first_tied_note(bool ignore_playback) { return tied_endpoint(this, false, ignore_playback); }

const Note *Note::first_tied_note(bool ignore_playback) const { return tied_endpoint(this, false, ignore_playback); }

loia::Vec<Note *> Note::find_tied_notes(Note *start_note, bool follow_partial_ties) {
    // Returns all notes ahead of startNote in a chain of ties
    // Follows partial tie paths recursively
    Note *note = start_note;
    loia::Vec<Note *> notes;
    notes.push_back(note);

    while (note->tie_for()) {
        if (follow_partial_ties) {
            for (auto &point : *note->tie_jump_points()) {
                TieJumpPoint *jump_point = point.get();
                if (!jump_point->active() || jump_point->following_note()) {
                    continue;
                }
                if (!jump_point->note() || loia::find(notes.begin(), notes.end(), jump_point->note()) != notes.end()) {
                    continue;
                }
                // ONLY backtrack when end point is a full tie eg. around a segno
                const bool end_tie_is_full_tie = jump_point->end_tie() && !jump_point->end_tie()->is_partial_tie();
                Note *jump_point_note = end_tie_is_full_tie ? jump_point->end_tie()->start_note()->first_tied_note() : jump_point->note();
                loia::Vec<Note *> partial_tie_notes = find_tied_notes(jump_point_note, !end_tie_is_full_tie);
                notes.append_range(partial_tie_notes.as_span());
            }
        }

        Note *end_note = note->tie_for()->end_note();
        if (!end_note || loia::find(notes.begin(), notes.end(), end_note) != notes.end()) {
            break;
        }
        note = end_note;
        notes.push_back(note);
    }

    return notes;
}

loia::Vec<Note *> Note::tied_notes() {
    // Backtrack to the first tied note in a chain, then return all notes in the chain ahead of it
    Note *note = first_tied_note();

    loia::Vec<Note *> notes = find_tied_notes(note);

    return notes;
}

int Note::unison_index() const {
    int index = 0;
    for (Note *n : chord()->notes()) {
        if (n->pitch() == pitch()) {
            if (n == this) {
                return index;
            } else {
                ++index;
            }
        }
    }
    return 0;
}

void Note::disconnect_tied_notes() {
    if (tie_back() && tie_back()->start_note()) {
        tie_back()->start_note()->remove(tie_back());
    }
    if (tie_for() && tie_for()->end_note()) {
        tie_for()->end_note()->set_tie_back(0);
    }
}

void Note::connect_tied_notes() {
    if (tie_back() && !tie_back()->is_partial_tie()) {
        tie_back()->set_end_note(this);
        if (tie_back()->start_note()) {
            tie_back()->start_note()->add(tie_back());
        }
    }
    if (tie_for() && tie_for()->end_note() && !tie_for()->is_partial_tie()) {
        tie_for()->end_note()->set_tie_back(tie_for());
    }
}

AccidentalType Note::accidental_type() const {
    Accidental *acc = accidental();
    return acc ? acc->accidental_type() : AccidentalType::NONE;
}

void Note::set_accidental_type(AccidentalType type) {
    before_write();
    if (score()) {
        EditNote::change_accidental(score(), this, type);
    }
}

void Note::unlink_tracked_impl() {
    before_write();
    EngravingItem::unlink_tracked_impl();
    for (EngravingItem *e : el()) {
        if (e) e->unlink_tracked();
    }
    for (Spanner *s : spanner_for()) {
        s->unlink_tracked();
    }
    if (Tie *tf = tie_for()) {
        tf->unlink_tracked();
    }
}

static bool is_slide_to(Note::SlideType slide_type) {
    return slide_type == Note::SlideType::UP_TO_NOTE || slide_type == Note::SlideType::DOWN_TO_NOTE;
}

static bool is_slide_from(Note::SlideType slide_type) {
    return slide_type == Note::SlideType::UP_FROM_NOTE || slide_type == Note::SlideType::DOWN_FROM_NOTE;
}

void Note::attach_slide(SlideType slide_type) {
    before_write();
    if (is_slide_to(slide_type)) {
        slide_to_type_ = slide_type;
    } else if (is_slide_from(slide_type)) {
        slide_from_type_ = slide_type;
    }
}

bool Note::has_slide_to_note() const { return slide_to_type_ != SlideType::UNDEFINED; }

bool Note::has_slide_from_note() const { return slide_from_type_ != SlideType::UNDEFINED; }

void Note::set_parentheses_mode_impl(const ParenthesesMode &v, bool add_to_linked, bool generated) {
    before_write();
    IF_ASSERT_FAILED(v == ParenthesesMode::BOTH || v == ParenthesesMode::NONE) {
        LOGE() << "Notes cannot set left & right parens individually";
        return;
    }

    if ((has_parens_ && v == ParenthesesMode::BOTH) || (!has_parens_ && v == ParenthesesMode::NONE)) {
        return;
    }

    const NoteParenthesisInfo *note_paren_info = parenthesis_info();

    const bool has_generated_paren = note_paren_info && note_paren_info->generated();
    const bool has_user_paren = note_paren_info && !note_paren_info->generated();

    bool has_paren = v == ParenthesesMode::BOTH;

    if (generated && has_paren == has_generated_paren) {
        return;
    }

    if (!generated && has_paren == has_user_paren) {
        return;
    }

    has_parens_ = has_paren;

    if (has_paren) {
        EditChord::add_chord_parentheses(chord(), loia::Vec<Note *>::of(this), add_to_linked, generated);
    } else {
        EditChord::remove_chord_parentheses(chord(), loia::Vec<Note *>::of(this), add_to_linked, generated);
    }
}

const NoteParenthesisInfo *Note::parenthesis_info() const { return chord() ? chord()->find_note_parenthesis_info(this) : nullptr; }

bool Note::is_grace() const { return note_type() != NoteType::NORMAL; }

bool Note::is_pre_bend_or_dive_start() const {
    if (!is_grace()) {
        return false;
    }

    const GuitarBend *bend = bend_for();
    if (!bend) {
        return false;
    }

    const GuitarBendType bend_type = bend->bend_type();
    return bend_type == GuitarBendType::PRE_BEND || bend_type == GuitarBendType::PRE_DIVE;
}

bool Note::is_grace_bend_start() const {
    if (!is_grace()) {
        return false;
    }

    const GuitarBend *bend = bend_for();

    return bend && bend->bend_type() == GuitarBendType::GRACE_NOTE_BEND;
}

bool Note::is_continuation_of_bend() const {
    if (bend_back()) {
        return true;
    }

    Tie *tie = tie_back();
    Note *note = nullptr;
    while (tie && tie->start_note()) {
        note = tie->start_note();
        if (note->bend_back()) {
            return true;
        }

        if (tie == note->tie_back()) {
            return false;
        }

        tie = note->tie_back();
    }

    return false;
}

bool Note::has_another_straight_above_or_below(bool above) const {
    if (!chord()) {
        return false;
    }

    const auto notes = chord()->notes();

    if ((above && this == notes.back()) || (!above && this == notes.front())) {
        return false;
    }

    const double limit_diff = 0.5 * spatium();
    for (Note *note : notes) {
        if (note == this) {
            continue;
        }
        if (loia::fabs(note->pos().x() - pos().x()) > limit_diff) {
            return false;
        }
        if ((above && note->line() < line_) || (!above && note->line() > line_)) {
            return true;
        }
    }

    return false;
}

PointF Note::pos_in_staff_coordinates() const {
    double X = x() + chord()->x() + chord()->segment()->x() + chord()->measure()->x();
    return PointF(X, y());
}

void Note::set_is_trill_cue_note(bool v) {
    before_write();
    is_trill_cue_note_ = v;
    if (chord()) {
        chord()->set_is_trill_cue_note(v);
    }
}

void Note::add_line_attach_point(PointF point, const EngravingItem *line, bool start) {
    add_line_attach_point(point, line, start, ensure_layout_store());
}

void Note::add_line_attach_point(PointF point, const EngravingItem *line, bool start, rendering::score::LayoutDataStore &store) const {
    // IMPORTANT: the point is expected in *staff* coordinates
    // We transform into note coordinates by subtracting the note position in staff coordinates
    point -= pos_in_staff_coordinates();
    store.mut_data(*this)->line_attach_points.push_back(LineAttachPoint(line, point.x(), point.y(), start));
}

int Note::string_or_line() const {
    // The number string() returns doesn't count spaces.  This should be used where it is expected even numbers are spaces and odd are lines
    return staff()->staff_type(tick())->is_tab_staff() ? string() * 2 : line();
}

//   Note::transposeDiatonic

bool Note::transpose_diatonic(int interval, bool keep_alterations, bool use_double_accidentals) {
    // compute note current absolute step
    int alter;
    Fraction tick = chord()->segment()->tick();
    Key key = staff() ? staff()->key(tick) : Key::C;
    int abs_step = pitch2abs_step_by_key(epitch(), tpc(), key, alter);

    // get pitch and tcp corresponding to unaltered degree for this key
    int new_pitch = abs_step2pitch_by_key(abs_step + interval, key);
    int new_tpc = step2tpc_by_key((abs_step + interval) % ::engrave::score::step_delta_octave, key);

    if (!pitch_is_valid(new_pitch)) {
        return false;
    }

    // if required, transfer original degree alteration to new pitch and tpc
    if (keep_alterations) {
        new_pitch += alter;
        new_tpc += alter * ::engrave::score::tpc_delta_semitone;
    }

    // transpose appropriately
    int new_tpc1 = TPC_INVALID;
    int new_tpc2 = TPC_INVALID;
    Interval v = staff() ? staff()->transpose(tick) : Interval(0);
    if (concert_pitch()) {
        v.flip();
        new_tpc1 = clamp_enharmonic(new_tpc, use_double_accidentals);
        new_tpc2 = Transpose::transpose_tpc(new_tpc, v, use_double_accidentals);
    } else {
        new_pitch += v.chromatic;
        new_tpc1 = Transpose::transpose_tpc(new_tpc, v, use_double_accidentals);
        new_tpc2 = clamp_enharmonic(new_tpc, use_double_accidentals);
    }

    // check pitch is in range
    new_pitch = clamp_pitch_octaved(new_pitch);

    // store new data
    EditNote::change_pitch(score(), this, new_pitch, new_tpc1, new_tpc2);
    return true;
}

bool Note::transpose(Interval interval, bool use_double_sharps_flats) {
    int npitch = pitch() + interval.chromatic;
    if (!pitch_is_valid(npitch)) {
        return false;
    }
    int ntpc1 = Transpose::transpose_tpc(tpc1(), interval, use_double_sharps_flats);
    int ntpc2 = ntpc1;
    if (transposition()) {
        if (staff()) {
            Interval v = staff()->transpose(tick());
            v.flip();
            ntpc2 = Transpose::transpose_tpc(ntpc1, v, use_double_sharps_flats);
        } else {
            ntpc2 = Transpose::transpose_tpc(tpc2(), interval, use_double_sharps_flats);
        }
    }
    EditNote::change_pitch(score(), this, npitch, ntpc1, ntpc2);
    return true;
}

staff_idx_t Note::v_staff_idx_impl() const {
    const Chord *c = chord();
    return c ? c->v_staff_idx() : EngravingItem::v_staff_idx_impl();
}
} // namespace engrave::score

namespace engrave::score {
const loia::Vec<NoteDotData> &Note::dots() const {
    static const loia::Vec<NoteDotData> empty;
    return has_layout_data() ? ldata()->dots : empty;
}

const loia::Vec<Note::JianpuOctaveDotData> &Note::jianpu_octave_dots() const {
    static const loia::Vec<JianpuOctaveDotData> empty;
    return has_layout_data() ? ldata()->jianpu.read().jianpu_octave_dots : empty;
}
} // namespace engrave::score

bool Note::collect_for_drawing_impl() const { return display_visible(); }
