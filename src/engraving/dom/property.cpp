module;
#include <loia/macros/assert.h>

#include "muse/macros/global.h"

module engrave.engraving.types.property;

import loia;
import muse.global;
import muse.draw;
import muse.mpe;
import engrave.engraving.dom;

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

using namespace mu;
using namespace mu::engraving;

namespace mu::engraving {
//---------------------------------------------------------
//   PropertyMetaData
//---------------------------------------------------------

struct PropertyMetaData {
    Pid id;     // associated Pid
    PType type; // associated P_TYPE
    PropertyGroup group;
    bool link;        // link this property for linked elements
    const char *name; // xml name of property
};

//
// always: propertyList[subtype].id == subtype
//
//

/* *INDENT-OFF* */
static constexpr PropertyMetaData property_list[] = {
    {Pid::SUBTYPE, PType::INT, PropertyGroup::APPEARANCE, false, "subtype"},
    {Pid::GENERATED, PType::BOOL, PropertyGroup::NONE, false, "generated"},
    {Pid::COLOR, PType::COLOR, PropertyGroup::APPEARANCE, false, "color"},
    {Pid::VISIBLE, PType::BOOL, PropertyGroup::APPEARANCE, false, "visible"},
    {Pid::Z, PType::INT, PropertyGroup::APPEARANCE, false, "z"},
    {Pid::SMALL, PType::BOOL, PropertyGroup::APPEARANCE, false, "small"},
    {Pid::HIDE_WHEN_EMPTY, PType::AUTO_ON_OFF, PropertyGroup::APPEARANCE, false, "hideWhenEmpty"},
    {Pid::HIDE_STAVES_WHEN_INDIVIDUALLY_EMPTY, PType::BOOL, PropertyGroup::APPEARANCE, false, "hideStavesWhenIndividuallyEmpty"},
    {Pid::SHOW_IF_ENTIRE_SYSTEM_EMPTY, PType::BOOL, PropertyGroup::APPEARANCE, false, "showIfEntireSystemEmpty"},
    {Pid::SHOW_COURTESY, PType::BOOL, PropertyGroup::APPEARANCE, false, "showCourtesySig"},
    {Pid::KEYSIG_MODE, PType::KEY_MODE, PropertyGroup::APPEARANCE, false, "keysig_mode"},
    {Pid::JIANPU_NUMBERING, PType::JIANPU_NUMBERING, PropertyGroup::APPEARANCE, false, "jianpuNumbering"},
    {Pid::JIANPU_TONIC_KEY, PType::KEY, PropertyGroup::APPEARANCE, false, "jianpuTonicKey"},
    {Pid::JIANPU_TONIC_MODE, PType::KEY_MODE, PropertyGroup::APPEARANCE, false, "jianpuTonicMode"},
    {Pid::SLUR_STYLE_TYPE, PType::SLUR_STYLE_TYPE, PropertyGroup::APPEARANCE, false, "lineType"},
    {Pid::PITCH, PType::INT, PropertyGroup::NONE, true, "pitch"},
    {Pid::CENT_OFFSET, PType::REAL, PropertyGroup::NONE, true, "centOffset"},

    {Pid::TPC1, PType::INT, PropertyGroup::NONE, true, "tpc"},
    {Pid::TPC2, PType::INT, PropertyGroup::NONE, true, "tpc2"},
    {Pid::LINE, PType::INT, PropertyGroup::NONE, false, "line"},
    {Pid::FIXED, PType::BOOL, PropertyGroup::APPEARANCE, true, "fixed"},
    {Pid::FIXED_LINE, PType::INT, PropertyGroup::NONE, true, "fixedLine"},
    {Pid::HEAD_TYPE, PType::NOTEHEAD_TYPE, PropertyGroup::APPEARANCE, false, "headType"},
    {Pid::HEAD_GROUP, PType::NOTEHEAD_GROUP, PropertyGroup::APPEARANCE, true, "head"},
    {Pid::VELO_TYPE, PType::VELO_TYPE, PropertyGroup::APPEARANCE, false, "veloType"},
    {Pid::USER_VELOCITY, PType::INT, PropertyGroup::APPEARANCE, false, "velocity"},
    {Pid::ARTICULATION_ANCHOR, PType::INT, PropertyGroup::POSITION, false, "anchor"},

    {Pid::DIRECTION, PType::DIRECTION_V, PropertyGroup::POSITION, false, "direction"},
    {Pid::HORIZONTAL_DIRECTION, PType::DIRECTION_H, PropertyGroup::POSITION, false, "horizontalDirection"},
    {Pid::STEM_DIRECTION, PType::DIRECTION_V, PropertyGroup::APPEARANCE, false, "StemDirection"},
    {Pid::NO_STEM, PType::BOOL, PropertyGroup::APPEARANCE, false, "noStem"},
    {Pid::SLUR_DIRECTION, PType::DIRECTION_V, PropertyGroup::POSITION, false, "up"},
    {Pid::LEADING_SPACE, PType::SPATIUM, PropertyGroup::POSITION, false, "leadingSpace"},
    {Pid::END_OF_MEASURE_CHANGE, PType::BOOL, PropertyGroup::NONE, false, "endOfMeasureChange"},
    {Pid::MIRROR_HEAD, PType::DIRECTION_H, PropertyGroup::POSITION, false, "mirror"},
    {Pid::HAS_PARENTHESES, PType::PARENTHESES_MODE, PropertyGroup::NONE, true, "parentheses"},
    {Pid::HIDE_GENERATED_PARENTHESES, PType::BOOL, PropertyGroup::NONE, false, "hideGeneratedParentheses"},
    {Pid::DOT_POSITION, PType::DIRECTION_V, PropertyGroup::POSITION, false, "dotPosition"},
    {Pid::COMBINE_VOICE, PType::AUTO_ON_OFF, PropertyGroup::POSITION, true, "combineVoice"},
    {Pid::TUNING, PType::REAL, PropertyGroup::APPEARANCE, false, "tuning"},
    {Pid::PAUSE, PType::REAL, PropertyGroup::APPEARANCE, true, "pause"},

    {Pid::BARLINE_TYPE, PType::BARLINE_TYPE, PropertyGroup::APPEARANCE, false, "subtype"},
    {Pid::BARLINE_SPAN, PType::BOOL, PropertyGroup::APPEARANCE, false, "span"},
    {Pid::BARLINE_SPAN_FROM, PType::INT, PropertyGroup::APPEARANCE, false, "spanFromOffset"},
    {Pid::BARLINE_SPAN_TO, PType::INT, PropertyGroup::APPEARANCE, false, "spanToOffset"},
    {Pid::BARLINE_SHOW_TIPS, PType::BOOL, PropertyGroup::APPEARANCE, false, "showTips"},

    {Pid::OFFSET, PType::POINT, PropertyGroup::POSITION, false, "offset"},
    {Pid::FRET, PType::INT, PropertyGroup::APPEARANCE, true, "fret"},
    {Pid::STRING, PType::INT, PropertyGroup::APPEARANCE, true, "string"},
    {Pid::GHOST, PType::BOOL, PropertyGroup::APPEARANCE, true, "ghost"},
    {Pid::DEAD, PType::BOOL, PropertyGroup::APPEARANCE, true, "dead"},
    {Pid::PLAY, PType::BOOL, PropertyGroup::NONE, false, "play"},
    {Pid::TIMESIG_NOMINAL, PType::FRACTION, PropertyGroup::APPEARANCE, false, "timesigNominal"},
    {Pid::TIMESIG_ACTUAL, PType::FRACTION, PropertyGroup::APPEARANCE, true, "timesigActual"},
    {Pid::NUMBER_TYPE, PType::INT, PropertyGroup::APPEARANCE, false, "numberType"},
    {Pid::BRACKET_TYPE, PType::INT, PropertyGroup::APPEARANCE, false, "bracketType"},
    {Pid::NORMAL_NOTES, PType::INT, PropertyGroup::APPEARANCE, false, "normalNotes"},
    {Pid::ACTUAL_NOTES, PType::INT, PropertyGroup::APPEARANCE, false, "actualNotes"},
    {Pid::P1, PType::POINT, PropertyGroup::POSITION, false, "p1"},
    {Pid::P2, PType::POINT, PropertyGroup::POSITION, false, "p2"},
    {Pid::GROW_LEFT, PType::REAL, PropertyGroup::APPEARANCE, false, "growLeft"},
    {Pid::GROW_RIGHT, PType::REAL, PropertyGroup::APPEARANCE, false, "growRight"},

    {Pid::BOX_HEIGHT, PType::SPATIUM, PropertyGroup::APPEARANCE, false, "height"},
    {Pid::BOX_WIDTH, PType::SPATIUM, PropertyGroup::APPEARANCE, false, "width"},
    {Pid::BOX_AUTOSIZE, PType::BOOL, PropertyGroup::APPEARANCE, false, "boxAutoSize"},
    {Pid::TOP_GAP, PType::SPATIUM, PropertyGroup::POSITION, false, "topGap"},
    {Pid::BOTTOM_GAP, PType::SPATIUM, PropertyGroup::POSITION, false, "bottomGap"},
    {Pid::LEFT_MARGIN, PType::REAL, PropertyGroup::APPEARANCE, false, "leftMargin"},
    {Pid::RIGHT_MARGIN, PType::REAL, PropertyGroup::APPEARANCE, false, "rightMargin"},
    {Pid::TOP_MARGIN, PType::REAL, PropertyGroup::APPEARANCE, false, "topMargin"},
    {Pid::BOTTOM_MARGIN, PType::REAL, PropertyGroup::APPEARANCE, false, "bottomMargin"},
    {Pid::PADDING_TO_NOTATION_ABOVE, PType::SPATIUM, PropertyGroup::POSITION, false, "paddingToNotationAbove"},
    {Pid::PADDING_TO_NOTATION_BELOW, PType::SPATIUM, PropertyGroup::POSITION, false, "paddingToNotationBelow"},

    {Pid::LAYOUT_BREAK, PType::LAYOUTBREAK_TYPE, PropertyGroup::APPEARANCE, false, "subtype"},
    {Pid::AUTOSCALE, PType::BOOL, PropertyGroup::APPEARANCE, false, "autoScale"},
    {Pid::SIZE, PType::SIZE, PropertyGroup::APPEARANCE, false, "size"},

    {Pid::IMAGE_HEIGHT, PType::REAL, PropertyGroup::APPEARANCE, false, "imageHeight"},
    {Pid::IMAGE_WIDTH, PType::REAL, PropertyGroup::APPEARANCE, false, "imageWidth"},
    {Pid::IMAGE_FRAMED, PType::BOOL, PropertyGroup::APPEARANCE, false, "imageFramed"},

    {Pid::FRET_FRAME_TEXT_SCALE, PType::REAL, PropertyGroup::APPEARANCE, false, "fretFrameTextScale"},
    {Pid::FRET_FRAME_DIAGRAM_SCALE, PType::REAL, PropertyGroup::APPEARANCE, false, "fretFrameDiagramScale"},
    {Pid::FRET_FRAME_COLUMN_GAP, PType::SPATIUM, PropertyGroup::APPEARANCE, false, "fretFrameColumnGap"},
    {Pid::FRET_FRAME_ROW_GAP, PType::SPATIUM, PropertyGroup::APPEARANCE, false, "fretFrameRowGap"},
    {Pid::FRET_FRAME_CHORDS_PER_ROW, PType::INT, PropertyGroup::APPEARANCE, false, "fretFrameChordsPerRow"},
    {Pid::FRET_FRAME_H_ALIGN, PType::INT, PropertyGroup::APPEARANCE, false, "fretFrameHorizontalAlign"},
    {Pid::FRET_FRAME_DIAGRAMS_ORDER, PType::STRING, PropertyGroup::NONE, false, "fretFrameDiagramsOrder"},

    {Pid::SCALE, PType::SCALE, PropertyGroup::APPEARANCE, false, "scale"},
    {Pid::LOCK_ASPECT_RATIO, PType::BOOL, PropertyGroup::APPEARANCE, false, "lockAspectRatio"},
    {Pid::SIZE_IS_SPATIUM, PType::BOOL, PropertyGroup::APPEARANCE, false, "sizeIsSpatium"},
    {Pid::TEXT, PType::STRING, PropertyGroup::TEXT, false, "text"},
    {Pid::USER_MODIFIED, PType::BOOL, PropertyGroup::APPEARANCE, false, ""},
    {Pid::BEAM_POS, PType::PAIR_REAL, PropertyGroup::POSITION, false, ""},
    {Pid::BEAM_MODE, PType::BEAM_MODE, PropertyGroup::APPEARANCE, true, "BeamMode"},
    {Pid::BEAM_NO_SLOPE, PType::BOOL, PropertyGroup::APPEARANCE, true, "noSlope"},
    {Pid::BEAM_CROSS_STAFF_MOVE, PType::INT, PropertyGroup::APPEARANCE, true, "crossStaffMove"},
    {Pid::USER_LEN, PType::SPATIUM, PropertyGroup::APPEARANCE, false, "userLen"},
    {Pid::SHOW_STEM_SLASH, PType::BOOL, PropertyGroup::APPEARANCE, true, "showStemSlash"},

    {Pid::SPACE, PType::SPATIUM, PropertyGroup::APPEARANCE, false, "space"},
    {Pid::TEMPO, PType::TEMPO, PropertyGroup::APPEARANCE, true, "tempo"},
    {Pid::TEMPO_FOLLOW_TEXT, PType::BOOL, PropertyGroup::APPEARANCE, true, "followText"},
    {Pid::TEMPO_ALIGN_RIGHT_OF_REHEARSAL_MARK, PType::BOOL, PropertyGroup::APPEARANCE, false, "tempoAlignRightOfRehearsalMark"},

    {Pid::ACCIDENTAL_BRACKET, PType::INT, PropertyGroup::APPEARANCE, false, "bracket"},
    {Pid::ACCIDENTAL_TYPE, PType::INT, PropertyGroup::APPEARANCE, true, "subtype"},
    {Pid::ACCIDENTAL_STACKING_ORDER_OFFSET, PType::INT, PropertyGroup::NONE, true, "stackingOrderOffset"},
    {Pid::NUMERATOR_STRING, PType::STRING, PropertyGroup::APPEARANCE, false, "textN"},
    {Pid::DENOMINATOR_STRING, PType::STRING, PropertyGroup::APPEARANCE, false, "textD"},
    {Pid::FBPREFIX, PType::INT, PropertyGroup::APPEARANCE, false, "prefix"},
    {Pid::FBDIGIT, PType::INT, PropertyGroup::APPEARANCE, false, "digit"},
    {Pid::FBSUFFIX, PType::INT, PropertyGroup::APPEARANCE, false, "suffix"},
    {Pid::FBCONTINUATIONLINE, PType::INT, PropertyGroup::APPEARANCE, false, "continuationLine"},

    {Pid::FBPARENTHESIS1, PType::INT, PropertyGroup::APPEARANCE, false, ""},
    {Pid::FBPARENTHESIS2, PType::INT, PropertyGroup::APPEARANCE, false, ""},
    {Pid::FBPARENTHESIS3, PType::INT, PropertyGroup::APPEARANCE, false, ""},
    {Pid::FBPARENTHESIS4, PType::INT, PropertyGroup::APPEARANCE, false, ""},
    {Pid::FBPARENTHESIS5, PType::INT, PropertyGroup::APPEARANCE, false, ""},

    {Pid::OTTAVA_TYPE, PType::INT, PropertyGroup::APPEARANCE, true, "subtype"},
    {Pid::NUMBERS_ONLY, PType::BOOL, PropertyGroup::APPEARANCE, false, "numbersOnly"},
    {Pid::TRILL_TYPE, PType::INT, PropertyGroup::APPEARANCE, false, "subtype"},
    {Pid::VIBRATO_TYPE, PType::INT, PropertyGroup::APPEARANCE, false, "subtype"},
    {Pid::HAIRPIN_CIRCLEDTIP, PType::BOOL, PropertyGroup::APPEARANCE, false, "hairpinCircledTip"},

    {Pid::HAIRPIN_TYPE, PType::INT, PropertyGroup::APPEARANCE, true, "subtype"},
    {Pid::HAIRPIN_HEIGHT, PType::SPATIUM, PropertyGroup::POSITION, false, "hairpinHeight"},
    {Pid::HAIRPIN_CONT_HEIGHT, PType::SPATIUM, PropertyGroup::POSITION, false, "hairpinContHeight"},
    {Pid::VELO_CHANGE, PType::INT, PropertyGroup::APPEARANCE, true, "veloChange"},
    {Pid::VELO_CHANGE_METHOD, PType::CHANGE_METHOD, PropertyGroup::APPEARANCE, true,
     "veloChangeMethod"}, // left as a compatibility property - we need to be able to read it correctly
    {Pid::VELO_CHANGE_SPEED, PType::DYNAMIC_SPEED, PropertyGroup::APPEARANCE, true, "veloChangeSpeed"},
    {Pid::DYNAMIC_TYPE, PType::DYNAMIC_TYPE, PropertyGroup::APPEARANCE, true, "subtype"},

    {Pid::SINGLE_NOTE_DYNAMICS, PType::BOOL, PropertyGroup::APPEARANCE, true, "singleNoteDynamics"},
    {Pid::PLACEMENT, PType::PLACEMENT_V, PropertyGroup::POSITION, false, "placement"},
    {Pid::HPLACEMENT, PType::PLACEMENT_H, PropertyGroup::POSITION, false, "hplacement"},
    {Pid::MMREST_RANGE_BRACKET_TYPE, PType::INT, PropertyGroup::APPEARANCE, false, "mmrestRangeBracketType"},
    {Pid::VELOCITY, PType::INT, PropertyGroup::APPEARANCE, false, "velocity"},
    {Pid::JUMP_TO, PType::STRING, PropertyGroup::APPEARANCE, true, "jumpTo"},
    {Pid::PLAY_UNTIL, PType::STRING, PropertyGroup::APPEARANCE, true, "playUntil"},
    {Pid::CONTINUE_AT, PType::STRING, PropertyGroup::APPEARANCE, true, "continueAt"},
    {Pid::LABEL, PType::STRING, PropertyGroup::APPEARANCE, true, "label"},
    {Pid::MARKER_TYPE, PType::MARKER_TYPE, PropertyGroup::APPEARANCE, true, "markerType"},
    {Pid::MUSIC_SYMBOL_SIZE, PType::REAL, PropertyGroup::APPEARANCE, true, "musicSymbolSize"},
    {Pid::MARKER_CENTER_ON_SYMBOL, PType::BOOL, PropertyGroup::APPEARANCE, true, "markerCenterOnSymbol"},
    {Pid::ARP_USER_LEN1, PType::REAL, PropertyGroup::APPEARANCE, false, "arpUserLen1"},
    {Pid::ARP_USER_LEN2, PType::REAL, PropertyGroup::APPEARANCE, false, "arpUserLen2"},
    {Pid::REPEAT_END, PType::BOOL, PropertyGroup::APPEARANCE, true, "repeatEnd"},
    {Pid::REPEAT_START, PType::BOOL, PropertyGroup::APPEARANCE, true, "repeatStart"},
    {Pid::REPEAT_JUMP, PType::BOOL, PropertyGroup::APPEARANCE, true, "repeatJump"},
    {Pid::MEASURE_NUMBER_MODE, PType::INT, PropertyGroup::APPEARANCE, false, "measureNumberMode"},

    {Pid::GLISS_TYPE, PType::GLISS_TYPE, PropertyGroup::APPEARANCE, false, "subtype"},
    {Pid::GLISS_TEXT, PType::STRING, PropertyGroup::APPEARANCE, false, "text"},
    {Pid::GLISS_SHOW_TEXT, PType::BOOL, PropertyGroup::APPEARANCE, false, "glissandoShowText"},
    {Pid::GLISS_STYLE, PType::GLISS_STYLE, PropertyGroup::APPEARANCE, true, "glissandoStyle"},
    {Pid::GLISS_SHIFT, PType::BOOL, PropertyGroup::APPEARANCE, false, "glissandoShift"},
    {Pid::GLISS_EASEIN, PType::INT, PropertyGroup::APPEARANCE, false, "easeInSpin"},
    {Pid::GLISS_EASEOUT, PType::INT, PropertyGroup::APPEARANCE, false, "easeOutSpin"},
    {Pid::DIAGONAL, PType::BOOL, PropertyGroup::APPEARANCE, false, "diagonal"},
    {Pid::GROUP_NODES, PType::GROUPS, PropertyGroup::NONE, false, ""},
    {Pid::LINE_STYLE, PType::LINE_TYPE, PropertyGroup::APPEARANCE, true, "lineStyle"},
    {Pid::LINE_WIDTH, PType::SPATIUM, PropertyGroup::APPEARANCE, false, "lineWidth"},
    {Pid::TIME_STRETCH, PType::REAL, PropertyGroup::APPEARANCE, true, "timeStretch"},
    {Pid::ORNAMENT_STYLE, PType::ORNAMENT_STYLE, PropertyGroup::APPEARANCE, true, "ornamentStyle"},
    {Pid::INTERVAL_ABOVE, PType::ORNAMENT_INTERVAL, PropertyGroup::APPEARANCE, true, "intervalAbove"},
    {Pid::INTERVAL_BELOW, PType::ORNAMENT_INTERVAL, PropertyGroup::APPEARANCE, true, "intervalBelow"},
    {Pid::ORNAMENT_SHOW_ACCIDENTAL, PType::ORNAMENT_SHOW_ACCIDENTAL, PropertyGroup::APPEARANCE, true, "ornamentShowAccidental"},
    {Pid::ORNAMENT_SHOW_CUE_NOTE, PType::AUTO_ON_OFF, PropertyGroup::APPEARANCE, true, "ornamentShowCueNote"},
    {Pid::START_ON_UPPER_NOTE, PType::BOOL, PropertyGroup::APPEARANCE, true, "startOnUpperNote"},

    {Pid::TIMESIG, PType::FRACTION, PropertyGroup::APPEARANCE, false, "timesig"},
    {Pid::TIMESIG_STRETCH, PType::FRACTION, PropertyGroup::APPEARANCE, false, ""},
    {Pid::TIMESIG_TYPE, PType::INT, PropertyGroup::APPEARANCE, true, "subtype"},
    {Pid::SPANNER_TICK, PType::FRACTION, PropertyGroup::APPEARANCE, true, "tick"},
    {Pid::SPANNER_TICKS, PType::FRACTION, PropertyGroup::APPEARANCE, true, "ticks"},
    {Pid::SPANNER_TRACK2, PType::SIZE_T, PropertyGroup::NONE, false, "track2"},
    {Pid::OFFSET2, PType::POINT, PropertyGroup::POSITION, false, "userOff2"},
    {Pid::BREAK_MMR, PType::BOOL, PropertyGroup::APPEARANCE, false, "breakMultiMeasureRest"},
    {Pid::MMREST_NUMBER_OFFSET, PType::SPATIUM, PropertyGroup::APPEARANCE, false, "mmRestNumberOffset"},
    {Pid::MMREST_NUMBER_VISIBLE, PType::BOOL, PropertyGroup::APPEARANCE, false, "mmRestNumberVisible"},

    {Pid::MEASURE_REPEAT_NUMBER_OFFSET, PType::SPATIUM, PropertyGroup::APPEARANCE, false, "measureRepeatNumberOffset"},
    {Pid::REPEAT_COUNT, PType::INT, PropertyGroup::APPEARANCE, true, "repeatCount"},

    {Pid::USER_STRETCH, PType::REAL, PropertyGroup::NONE, false, "stretch"},
    {Pid::MEASURE_NUMBER_OFFSET, PType::INT, PropertyGroup::APPEARANCE, true, "noOffset"},
    {Pid::EXCLUDE_FROM_NUMBERING, PType::BOOL, PropertyGroup::APPEARANCE, true, "irregular"},
    {Pid::SLUR_UOFF1, PType::POINT, PropertyGroup::POSITION, false, "o1"},
    {Pid::SLUR_UOFF2, PType::POINT, PropertyGroup::POSITION, false, "o2"},
    {Pid::SLUR_UOFF3, PType::POINT, PropertyGroup::POSITION, false, "o3"},
    {Pid::SLUR_UOFF4, PType::POINT, PropertyGroup::POSITION, false, "o4"},
    {Pid::STAFF_MOVE, PType::INT, PropertyGroup::APPEARANCE, true, "staffMove"},
    {Pid::VERSE, PType::INT, PropertyGroup::APPEARANCE, true, "no"},

    {Pid::SYLLABIC, PType::INT, PropertyGroup::APPEARANCE, true, "syllabic"},
    {Pid::LYRIC_TICKS, PType::FRACTION, PropertyGroup::APPEARANCE, true, "ticks_f"},
    {Pid::VOLTA_ENDING, PType::INT_VEC, PropertyGroup::APPEARANCE, true, "endings"},
    {Pid::LINE_VISIBLE, PType::BOOL, PropertyGroup::APPEARANCE, true, "lineVisible"},
    {Pid::MAG, PType::REAL, PropertyGroup::APPEARANCE, false, "mag"},
    {Pid::USE_DRUMSET, PType::BOOL, PropertyGroup::APPEARANCE, false, "useDrumset"},
    {Pid::DURATION, PType::FRACTION, PropertyGroup::APPEARANCE, true, ""},
    {Pid::DURATION_TYPE_WITH_DOTS, PType::DURATION_TYPE_WITH_DOTS, PropertyGroup::APPEARANCE, true, ""},
    {Pid::ACCIDENTAL_ROLE, PType::ACCIDENTAL_ROLE, PropertyGroup::APPEARANCE, false, "role"},
    {Pid::TRACK, PType::SIZE_T, PropertyGroup::NONE, false, ""},

    {Pid::FRET_STRINGS, PType::INT, PropertyGroup::APPEARANCE, true, "strings"},
    {Pid::FRET_FRETS, PType::INT, PropertyGroup::APPEARANCE, true, "frets"},
    {Pid::FRET_NUT, PType::BOOL, PropertyGroup::APPEARANCE, true, "showNut"},
    {Pid::FRET_OFFSET, PType::INT, PropertyGroup::POSITION, true, "fretOffset"},
    {Pid::FRET_NUM_POS, PType::INT, PropertyGroup::POSITION, true, "fretNumPos"},
    {Pid::ORIENTATION, PType::ORIENTATION, PropertyGroup::APPEARANCE, true, "orientation"},
    {Pid::FRET_SHOW_FINGERINGS, PType::BOOL, PropertyGroup::APPEARANCE, true, "fretShowFingering"},
    {Pid::FRET_FINGERING, PType::INT_VEC, PropertyGroup::APPEARANCE, true, "fretFingering"},

    {Pid::HARMONY_VOICE_LITERAL, PType::BOOL, PropertyGroup::APPEARANCE, true, "harmonyVoiceLiteral"},
    {Pid::HARMONY_VOICING, PType::INT, PropertyGroup::APPEARANCE, true, "harmonyVoicing"},
    {Pid::HARMONY_DURATION, PType::INT, PropertyGroup::APPEARANCE, true, "harmonyDuration"},
    {Pid::HARMONY_BASS_SCALE, PType::REAL, PropertyGroup::APPEARANCE, true, "harmonyBassScale"},
    {Pid::HARMONY_DO_NOT_STACK_MODIFIERS, PType::BOOL, PropertyGroup::APPEARANCE, true, "harmonyDoNotStackModifiers"},

    {Pid::SYSTEM_BRACKET, PType::INT, PropertyGroup::APPEARANCE, false, "type"},
    {Pid::GAP, PType::BOOL, PropertyGroup::NONE, false, ""},
    {Pid::AUTOPLACE, PType::BOOL, PropertyGroup::POSITION, false, "autoplace"},
    {Pid::DASH_LINE_LEN, PType::REAL, PropertyGroup::APPEARANCE, false, "dashLineLength"},
    {Pid::DASH_GAP_LEN, PType::REAL, PropertyGroup::APPEARANCE, false, "dashGapLength"},
    {Pid::TICK, PType::FRACTION, PropertyGroup::NONE, false, ""},
    {Pid::PLAYBACK_VOICE1, PType::BOOL, PropertyGroup::APPEARANCE, false, "playbackVoice1"},
    {Pid::PLAYBACK_VOICE2, PType::BOOL, PropertyGroup::APPEARANCE, false, "playbackVoice2"},
    {Pid::PLAYBACK_VOICE3, PType::BOOL, PropertyGroup::APPEARANCE, false, "playbackVoice3"},

    {Pid::PLAYBACK_VOICE4, PType::BOOL, PropertyGroup::APPEARANCE, false, "playbackVoice4"},
    {Pid::SYMBOL, PType::SYMID, PropertyGroup::APPEARANCE, true, "symbol"},
    {Pid::PLAY_REPEATS, PType::BOOL, PropertyGroup::APPEARANCE, true, "playRepeats"},
    {Pid::CREATE_SYSTEM_HEADER, PType::BOOL, PropertyGroup::APPEARANCE, false, "createSystemHeader"},
    {Pid::STAFF_LINES, PType::INT, PropertyGroup::APPEARANCE, true, "lines"},
    {Pid::LINE_DISTANCE, PType::SPATIUM, PropertyGroup::APPEARANCE, true, "lineDistance"},
    {Pid::STEP_OFFSET, PType::INT, PropertyGroup::APPEARANCE, true, "stepOffset"},
    {Pid::STAFF_SHOW_BARLINES, PType::BOOL, PropertyGroup::APPEARANCE, false, ""},
    {Pid::STAFF_SHOW_LEDGERLINES, PType::BOOL, PropertyGroup::APPEARANCE, false, ""},
    {Pid::STAFF_STEMLESS, PType::BOOL, PropertyGroup::APPEARANCE, false, ""},
    {Pid::STAFF_INVISIBLE, PType::BOOL, PropertyGroup::APPEARANCE, false, ""},
    {Pid::STAFF_COLOR, PType::COLOR, PropertyGroup::APPEARANCE, false, "color"},
    {Pid::STAFF_LONG_NAME, PType::STRING, PropertyGroup::APPEARANCE, false, "staffLongName"},
    {Pid::STAFF_SHORT_NAME, PType::STRING, PropertyGroup::APPEARANCE, false, "staffShortName"},

    {Pid::HEAD_SCHEME, PType::NOTEHEAD_SCHEME, PropertyGroup::APPEARANCE, false, "headScheme"},
    {Pid::STAFF_GEN_CLEF, PType::BOOL, PropertyGroup::APPEARANCE, false, ""},
    {Pid::STAFF_GEN_TIMESIG, PType::BOOL, PropertyGroup::APPEARANCE, false, ""},
    {Pid::STAFF_GEN_KEYSIG, PType::BOOL, PropertyGroup::APPEARANCE, false, ""},
    {Pid::STAFF_INSTRUMENT_LABEL_VISIBILITY, PType::INSTRUMENT_LABEL_VISIBILITY, PropertyGroup::APPEARANCE, false, ""},
    {Pid::STAFF_YOFFSET, PType::SPATIUM, PropertyGroup::APPEARANCE, false, ""},
    {Pid::STAFF_USERDIST, PType::SPATIUM, PropertyGroup::APPEARANCE, false, "distOffset"},
    {Pid::STAFF_BARLINE_SPAN, PType::BOOL, PropertyGroup::APPEARANCE, false, "barLineSpan"},
    {Pid::STAFF_BARLINE_SPAN_FROM, PType::INT, PropertyGroup::APPEARANCE, false, "barLineSpanFrom"},
    {Pid::STAFF_BARLINE_SPAN_TO, PType::INT, PropertyGroup::APPEARANCE, false, "barLineSpanTo"},
    {Pid::BRACKET_SPAN, PType::INT, PropertyGroup::APPEARANCE, false, "bracketSpan"},

    {Pid::BRACKET_COLUMN, PType::SIZE_T, PropertyGroup::APPEARANCE, false, "level"},

    {Pid::GROUP_BRACKET_SHOW_TEXT, PType::BOOL, PropertyGroup::NONE, false, "groupBracketShowText"},
    {Pid::GROUP_BRACKET_SHOW_BRACKET, PType::BOOL, PropertyGroup::NONE, false, "groupBracketShowBracket"},

    {Pid::TEXT_STYLE, PType::TEXT_STYLE, PropertyGroup::TEXT, false, "style"},
    {Pid::FONT_FACE, PType::STRING, PropertyGroup::TEXT, false, "family"},
    {Pid::FONT_SIZE, PType::REAL, PropertyGroup::TEXT, false, "size"},
    {Pid::FONT_STYLE, PType::INT, PropertyGroup::TEXT, false, "fontStyle"},
    {Pid::TEXT_LINE_SPACING, PType::REAL, PropertyGroup::TEXT, false, "textLineSpacing"},

    {Pid::FRAME_TYPE, PType::INT, PropertyGroup::APPEARANCE, false, "frameType"},
    {Pid::FRAME_WIDTH, PType::SPATIUM, PropertyGroup::APPEARANCE, false, "frameWidth"},
    {Pid::FRAME_PADDING, PType::SPATIUM, PropertyGroup::APPEARANCE, false, "framePadding"},
    {Pid::FRAME_ROUND, PType::SPATIUM, PropertyGroup::APPEARANCE, false, "frameRound"},
    {Pid::FRAME_FG_COLOR, PType::COLOR, PropertyGroup::APPEARANCE, false, "frameFgColor"},
    {Pid::FRAME_BG_COLOR, PType::COLOR, PropertyGroup::APPEARANCE, false, "frameBgColor"},
    {Pid::SIZE_SPATIUM_DEPENDENT, PType::BOOL, PropertyGroup::APPEARANCE, false, "sizeIsSpatiumDependent"},
    {Pid::TEXT_SIZE_SPATIUM_DEPENDENT, PType::BOOL, PropertyGroup::APPEARANCE, false, "textSizeIsSpatiumDependent"},
    {Pid::MUSICAL_SYMBOLS_SCALE, PType::REAL, PropertyGroup::APPEARANCE, false, "musicalSymbolsScale"},
    {Pid::ALIGN, PType::ALIGN, PropertyGroup::POSITION, false, "align"},
    {Pid::TEXT_SCRIPT_ALIGN, PType::INT, PropertyGroup::POSITION, false, "align"},
    {Pid::SYSTEM_FLAG, PType::BOOL, PropertyGroup::APPEARANCE, false, "systemFlag"},

    {Pid::BEGIN_TEXT, PType::STRING, PropertyGroup::APPEARANCE, true, "beginText"},
    {Pid::BEGIN_TEXT_ALIGN, PType::ALIGN, PropertyGroup::APPEARANCE, false, "beginTextAlign"},
    {Pid::BEGIN_TEXT_POSITION, PType::ALIGN_H, PropertyGroup::APPEARANCE, false, "beginTextPosition"},
    {Pid::BEGIN_TEXT_PLACE, PType::TEXT_PLACE, PropertyGroup::APPEARANCE, false, "beginTextPlace"},
    {Pid::BEGIN_HOOK_TYPE, PType::HOOK_TYPE, PropertyGroup::APPEARANCE, true, "beginHookType"},
    {Pid::BEGIN_HOOK_HEIGHT, PType::SPATIUM, PropertyGroup::APPEARANCE, false, "beginHookHeight"},
    {Pid::BEGIN_LINE_ARROW_HEIGHT, PType::SPATIUM, PropertyGroup::APPEARANCE, false, "beginLineArrowHeight"},
    {Pid::BEGIN_LINE_ARROW_WIDTH, PType::SPATIUM, PropertyGroup::APPEARANCE, false, "beginLineArrowWidth"},
    {Pid::BEGIN_FILLED_ARROW_HEIGHT, PType::SPATIUM, PropertyGroup::APPEARANCE, false, "beginFilledArrowHeight"},
    {Pid::BEGIN_FILLED_ARROW_WIDTH, PType::SPATIUM, PropertyGroup::APPEARANCE, false, "beginFilledArrowWidth"},
    {Pid::BEGIN_FONT_FACE, PType::STRING, PropertyGroup::APPEARANCE, false, "beginFontFace"},
    {Pid::BEGIN_FONT_SIZE, PType::REAL, PropertyGroup::APPEARANCE, false, "beginFontSize"},
    {Pid::BEGIN_FONT_STYLE, PType::INT, PropertyGroup::APPEARANCE, false, "beginFontStyle"},
    {Pid::BEGIN_TEXT_MUSICAL_SYMBOLS_SCALE, PType::REAL, PropertyGroup::APPEARANCE, false, "beginTextMusicalSymbolsScale"},
    {Pid::CONTINUE_TEXT_MUSICAL_SYMBOLS_SCALE, PType::REAL, PropertyGroup::APPEARANCE, false, "continueTextMusicalSymbolsScale"},
    {Pid::END_TEXT_MUSICAL_SYMBOLS_SCALE, PType::REAL, PropertyGroup::APPEARANCE, false, "endTextMusicalSymbolsScale"},
    {Pid::BEGIN_TEXT_MUSIC_SYMBOLS_SIZE, PType::REAL, PropertyGroup::APPEARANCE, false, "beginTextMusicSymbolsSize"},
    {Pid::CONTINUE_TEXT_MUSIC_SYMBOLS_SIZE, PType::REAL, PropertyGroup::APPEARANCE, false, "continueTextMusicSymbolsSize"},
    {Pid::END_TEXT_MUSIC_SYMBOLS_SIZE, PType::REAL, PropertyGroup::APPEARANCE, false, "endTextMusicSymbolsSize"},
    {Pid::BEGIN_TEXT_OFFSET, PType::POINT, PropertyGroup::POSITION, false, "beginTextOffset"},
    {Pid::GAP_BETWEEN_TEXT_AND_LINE, PType::SPATIUM, PropertyGroup::APPEARANCE, false, "gapBetweenTextAndLine"},

    {Pid::CONTINUE_TEXT, PType::STRING, PropertyGroup::APPEARANCE, true, "continueText"},
    {Pid::CONTINUE_TEXT_ALIGN, PType::ALIGN, PropertyGroup::APPEARANCE, false, "continueTextAlign"},
    {Pid::CONTINUE_TEXT_POSITION, PType::ALIGN_H, PropertyGroup::APPEARANCE, false, "continueTextPosition"},
    {Pid::CONTINUE_TEXT_PLACE, PType::TEXT_PLACE, PropertyGroup::APPEARANCE, false, "continueTextPlace"},
    {Pid::CONTINUE_FONT_FACE, PType::STRING, PropertyGroup::APPEARANCE, false, "continueFontFace"},
    {Pid::CONTINUE_FONT_SIZE, PType::REAL, PropertyGroup::APPEARANCE, false, "continueFontSize"},
    {Pid::CONTINUE_FONT_STYLE, PType::INT, PropertyGroup::APPEARANCE, false, "continueFontStyle"},
    {Pid::CONTINUE_TEXT_OFFSET, PType::POINT, PropertyGroup::POSITION, false, "continueTextOffset"},

    {Pid::END_TEXT, PType::STRING, PropertyGroup::APPEARANCE, true, "endText"},
    {Pid::END_TEXT_ALIGN, PType::ALIGN, PropertyGroup::APPEARANCE, false, "endTextAlign"},
    {Pid::END_TEXT_POSITION, PType::ALIGN_H, PropertyGroup::APPEARANCE, false, "endTextPosition"},
    {Pid::END_TEXT_PLACE, PType::TEXT_PLACE, PropertyGroup::APPEARANCE, false, "endTextPlace"},
    {Pid::END_HOOK_TYPE, PType::HOOK_TYPE, PropertyGroup::APPEARANCE, true, "endHookType"},
    {Pid::END_HOOK_HEIGHT, PType::SPATIUM, PropertyGroup::APPEARANCE, false, "endHookHeight"},
    {Pid::END_LINE_ARROW_HEIGHT, PType::SPATIUM, PropertyGroup::APPEARANCE, false, "endLineArrowHeight"},
    {Pid::END_LINE_ARROW_WIDTH, PType::SPATIUM, PropertyGroup::APPEARANCE, false, "endLineArrowWidth"},
    {Pid::END_FILLED_ARROW_HEIGHT, PType::SPATIUM, PropertyGroup::APPEARANCE, false, "endFilledArrowHeight"},
    {Pid::END_FILLED_ARROW_WIDTH, PType::SPATIUM, PropertyGroup::APPEARANCE, false, "endFilledArrowWidth"},
    {Pid::END_FONT_FACE, PType::STRING, PropertyGroup::APPEARANCE, false, "endFontFace"},
    {Pid::END_FONT_SIZE, PType::REAL, PropertyGroup::APPEARANCE, false, "endFontSize"},
    {Pid::END_FONT_STYLE, PType::INT, PropertyGroup::APPEARANCE, false, "endFontStyle"},
    {Pid::END_TEXT_OFFSET, PType::POINT, PropertyGroup::POSITION, false, "endTextOffset"},

    {Pid::NOTELINE_PLACEMENT, PType::NOTELINE_PLACEMENT_TYPE, PropertyGroup::APPEARANCE, false, "noteLinePlacement"},

    {Pid::AVOID_BARLINES, PType::BOOL, PropertyGroup::APPEARANCE, false, "avoidBarLines"},
    {Pid::CENTER_ON_NOTEHEAD, PType::BOOL, PropertyGroup::POSITION, false, "centerOnNotehead"},
    {Pid::ANCHOR_TO_END_OF_PREVIOUS, PType::BOOL, PropertyGroup::NONE, true, "anchorToEndOfPrevious"},

    {Pid::SNAP_TO_DYNAMICS, PType::BOOL, PropertyGroup::POSITION, false, "snapToDynamics"}, // for expressions
    {Pid::SNAP_BEFORE, PType::BOOL, PropertyGroup::POSITION, false, "snapBefore"},          // <
    {Pid::SNAP_AFTER, PType::BOOL, PropertyGroup::POSITION, false, "snapAfter"},            // < for hairpins

    {Pid::VOICE_ASSIGNMENT, PType::VOICE_ASSIGNMENT, PropertyGroup::NONE, true, "voiceAssignment"},
    {Pid::CENTER_BETWEEN_STAVES, PType::AUTO_ON_OFF, PropertyGroup::POSITION, false, "centerBetweenStaves"},

    {Pid::POS_ABOVE, PType::ABSOLUTE, PropertyGroup::POSITION, false, "posAbove"},

    {Pid::LOCATION_STAVES, PType::INT, PropertyGroup::APPEARANCE, false, "staves"},
    {Pid::LOCATION_VOICES, PType::INT, PropertyGroup::APPEARANCE, false, "voices"},
    {Pid::LOCATION_MEASURES, PType::INT, PropertyGroup::APPEARANCE, false, "measures"},
    {Pid::LOCATION_FRACTIONS, PType::FRACTION, PropertyGroup::APPEARANCE, false, "fractions"},
    {Pid::LOCATION_GRACE, PType::INT, PropertyGroup::APPEARANCE, false, "grace"},
    {Pid::LOCATION_NOTE, PType::INT, PropertyGroup::APPEARANCE, false, "note"},

    {Pid::VOICE, PType::SIZE_T, PropertyGroup::NONE, true, "voice"},
    {Pid::POSITION, PType::ALIGN_H, PropertyGroup::POSITION, false, "position"},

    {Pid::CLEF_TYPE_CONCERT, PType::CLEF_TYPE, PropertyGroup::APPEARANCE, true, "concertClefType"},
    {Pid::CLEF_TYPE_TRANSPOSING, PType::CLEF_TYPE, PropertyGroup::APPEARANCE, true, "transposingClefType"},
    {Pid::CLEF_TO_BARLINE_POS, PType::CLEF_TO_BARLINE_POS, PropertyGroup::APPEARANCE, true, "clefToBarlinePos"},
    {Pid::KEY_CONCERT, PType::INT, PropertyGroup::APPEARANCE, true, "concertKey"},
    {Pid::KEY, PType::INT, PropertyGroup::APPEARANCE, true, "actualKey"},
    {Pid::MIN_DISTANCE, PType::SPATIUM, PropertyGroup::POSITION, false, "minDistance"},

    {Pid::ARPEGGIO_TYPE, PType::INT, PropertyGroup::APPEARANCE, true, "subtype"},
    {Pid::CHORD_LINE_TYPE, PType::INT, PropertyGroup::APPEARANCE, true, "subtype"},
    {Pid::CHORD_LINE_STRAIGHT, PType::BOOL, PropertyGroup::APPEARANCE, true, "straight"},
    {Pid::CHORD_LINE_WAVY, PType::BOOL, PropertyGroup::APPEARANCE, true, "wavy"},
    {Pid::TREMOLO_TYPE, PType::INT, PropertyGroup::APPEARANCE, true, "subtype"},
    {Pid::TREMOLO_STYLE, PType::INT, PropertyGroup::APPEARANCE, true, "strokeStyle"},
    {Pid::HARMONY_TYPE, PType::INT, PropertyGroup::APPEARANCE, true, "harmonyType"},

    {Pid::ARPEGGIO_SPAN, PType::INT, PropertyGroup::NONE, true, "arpeggioSpan"},

    {Pid::BRACKET_HOOK_LEN, PType::SPATIUM, PropertyGroup::APPEARANCE, true, "bracketHookLen"},
    {Pid::BRACKET_HOOK_POS, PType::DIRECTION_V, PropertyGroup::NONE, true, "bracketHookPos"},
    {Pid::BRACKET_RIGHT_SIDE, PType::BOOL, PropertyGroup::NONE, true, "bracketRightSide"},

    {Pid::BEND_TYPE, PType::INT, PropertyGroup::APPEARANCE, true, "bendType"},
    {Pid::BEND_CURVE, PType::PITCH_VALUES, PropertyGroup::APPEARANCE, true, "bendCurve"},
    {Pid::BEND_VERTEX_OFF, PType::POINT, PropertyGroup::POSITION, false, "bendVertexOffset"},
    {Pid::BEND_SHOW_HOLD_LINE, PType::INT, PropertyGroup::APPEARANCE, false, "bendShowHoldLine"},
    {Pid::BEND_START_TIME_FACTOR, PType::REAL, PropertyGroup::APPEARANCE, true, "bendStartTimeFactor"},
    {Pid::BEND_TARGET_TIME_FACTOR, PType::REAL, PropertyGroup::APPEARANCE, true, "bendTargetTimeFactor"},
    {Pid::BEND_END_TIME_FACTOR, PType::REAL, PropertyGroup::APPEARANCE, true, "bendEndTimeFactor"},
    {Pid::GUITAR_DIVE_TAB_POS, PType::DIRECTION_V, PropertyGroup::POSITION, true, "guitarDiveTabPos"},
    {Pid::GUITAR_BEND_AMOUNT, PType::INT, PropertyGroup::NONE, true, "guitarBendAmount"},
    {Pid::VIBRATO_LINE_TYPE, PType::INT, PropertyGroup::NONE, true, "guitarDipTremoloLine"},
    {Pid::GUITAR_DIVE_IS_SLACK, PType::BOOL, PropertyGroup::NONE, true, "guitarDiveIsSlack"},

    {Pid::TREMOLOBAR_TYPE, PType::INT, PropertyGroup::APPEARANCE, true, "tremoloBarType"},
    {Pid::TREMOLOBAR_CURVE, PType::PITCH_VALUES, PropertyGroup::APPEARANCE, true, "tremoloBarCurve"},

    {Pid::START_WITH_LONG_NAMES, PType::BOOL, PropertyGroup::APPEARANCE, false, "startWithLongNames"},
    {Pid::START_WITH_MEASURE_ONE, PType::BOOL, PropertyGroup::APPEARANCE, true, "startWithMeasureOne"},
    {Pid::FIRST_SYSTEM_INDENTATION, PType::BOOL, PropertyGroup::APPEARANCE, true, "firstSystemIndentation"},

    {Pid::PATH, PType::DRAW_PATH, PropertyGroup::APPEARANCE, false, "path"},

    {Pid::PREFER_SHARP_FLAT, PType::INT, PropertyGroup::APPEARANCE, true, "preferSharpFlat"},

    {Pid::PLAY_TECH_TYPE, PType::PLAYTECH_TYPE, PropertyGroup::APPEARANCE, true, "playTechType"},

    {Pid::TEMPO_CHANGE_TYPE, PType::TEMPOCHANGE_TYPE, PropertyGroup::APPEARANCE, true, "tempoChangeType"},
    {Pid::TEMPO_EASING_METHOD, PType::CHANGE_METHOD, PropertyGroup::APPEARANCE, true, "tempoEasingMethod"},
    {Pid::TEMPO_CHANGE_FACTOR, PType::REAL, PropertyGroup::APPEARANCE, true, "tempoChangeFactor"},

    {Pid::HARP_IS_DIAGRAM, PType::BOOL, PropertyGroup::APPEARANCE, false, "isDiagram"},

    {Pid::ACTIVE, PType::BOOL, PropertyGroup::APPEARANCE, true, "active"},

    {Pid::CAPO_FRET_POSITION, PType::INT, PropertyGroup::APPEARANCE, true, "fretPosition"},
    {Pid::CAPO_IGNORED_STRINGS, PType::INT_VEC, PropertyGroup::APPEARANCE, true, "ignoredStrings"},
    {Pid::CAPO_GENERATE_TEXT, PType::BOOL, PropertyGroup::APPEARANCE, true, "generateText"},
    {Pid::CAPO_TRANSPOSE_MODE, PType::INT, PropertyGroup::APPEARANCE, true, "transposeMode"},

    {Pid::TIE_PLACEMENT, PType::TIE_PLACEMENT, PropertyGroup::APPEARANCE, true, "tiePlacement"},
    {Pid::MIN_LENGTH, PType::SPATIUM, PropertyGroup::APPEARANCE, true, "minLength"},
    {Pid::MASK_SLURTIE, PType::AUTO_ON_OFF, PropertyGroup::APPEARANCE, true, "maskSlurTie"},
    {Pid::PARTIAL_SPANNER_DIRECTION, PType::PARTIAL_SPANNER_DIRECTION, PropertyGroup::NONE, true, "partialSpannerDirection"},

    {Pid::POSITION_LINKED_TO_MASTER, PType::BOOL, PropertyGroup::NONE, false, "positionLinkedToMaster"},
    {Pid::APPEARANCE_LINKED_TO_MASTER, PType::BOOL, PropertyGroup::NONE, false, "appearanceLinkedToMaster"},
    {Pid::TEXT_LINKED_TO_MASTER, PType::BOOL, PropertyGroup::NONE, false, "textLinkedToMaster"},
    {Pid::EXCLUDE_FROM_OTHER_PARTS, PType::BOOL, PropertyGroup::NONE, false, "excludeFromParts"},

    {Pid::STRINGTUNINGS_STRINGS_COUNT, PType::INT, PropertyGroup::APPEARANCE, true, "stringsCount"},
    {Pid::STRINGTUNINGS_PRESET, PType::STRING, PropertyGroup::APPEARANCE, true, "preset"},
    {Pid::STRINGTUNINGS_VISIBLE_STRINGS, PType::INT_VEC, PropertyGroup::APPEARANCE, true, "visibleStrings"},

    {Pid::SCORE_FONT, PType::STRING, PropertyGroup::APPEARANCE, true, "scoreFont"},
    {Pid::SYMBOLS_SIZE, PType::REAL, PropertyGroup::APPEARANCE, false, "symbolsSize"},
    {Pid::SYMBOL_ANGLE, PType::REAL, PropertyGroup::APPEARANCE, false, "symbolAngle"},

    {Pid::APPLY_TO_ALL_STAVES, PType::BOOL, PropertyGroup::NONE, false, "applyToAllStaves"},
    {Pid::IS_COURTESY, PType::BOOL, PropertyGroup::NONE, false, "isCourtesy"},
    {Pid::EXCLUDE_VERTICAL_ALIGN, PType::BOOL, PropertyGroup::POSITION, false, "excludeVerticalAlign"},

    {Pid::SHOW_MEASURE_NUMBERS, PType::AUTO_ON_OFF, PropertyGroup::NONE, false, "showMeasureNumbers"},
    {Pid::PLAY_COUNT_TEXT_SETTING, PType::AUTO_CUSTOM_HIDE, PropertyGroup::APPEARANCE, false, "playCountTextSetting"},
    {Pid::PLAY_COUNT_TEXT, PType::STRING, PropertyGroup::APPEARANCE, false, "playCountCustomText"},

    {Pid::ALIGN_WITH_OTHER_RESTS, PType::BOOL, PropertyGroup::POSITION, false, "alignWithOtherRests"},

    {Pid::STAFF_CUTAWAY, PType::BOOL, PropertyGroup::APPEARANCE, false, ""},
    {Pid::STAFF_HIDE_SYSTEM_BARLINE, PType::BOOL, PropertyGroup::APPEARANCE, false, ""},
    {Pid::STAFF_MERGE_MATCHING_RESTS, PType::INT, PropertyGroup::APPEARANCE, false, ""},
    {Pid::STAFF_REFLECT_TRANSPOSITION, PType::BOOL, PropertyGroup::APPEARANCE, false, ""},

    {Pid::SHARED_PART_ENABLED, PType::BOOL, PropertyGroup::NONE, false, "sharedPartEnabled"},

    {Pid::END, PType::INT, PropertyGroup::NONE, false, "++end++"}};
/* *INDENT-ON* */

static constexpr bool is_property_list_consistent() {
    for (int i = 0; i <= int(Pid::END); ++i) {
        if (::mu::engraving::property_list[i].id != Pid(i)) {
            return false;
        }
    }
    return true;
}

static_assert(is_property_list_consistent(), "propertyList is not consistent with Pid enum");

//---------------------------------------------------------
//   propertyId
//---------------------------------------------------------

Pid property_id(loia::StrView s) {
    for (const PropertyMetaData &pd : ::mu::engraving::property_list) {
        if (s == pd.name) {
            return pd.id;
        }
    }
    return Pid::END;
}

//---------------------------------------------------------
//   propertyType
//---------------------------------------------------------

PType property_type(Pid id) { return ::mu::engraving::property_list[loia::usize(id)].type; }

PropertyGroup property_group(Pid id) { return ::mu::engraving::property_list[loia::usize(id)].group; }

//---------------------------------------------------------
//   propertyLink
//---------------------------------------------------------

bool property_link(Pid id) { return ::mu::engraving::property_list[loia::usize(id)].link; }

//---------------------------------------------------------
//   propertyLinkSameScore
//---------------------------------------------------------

bool property_link_same_score(Pid id) {
    LOIA_DEBUG_ASSERT(id < Pid::END);
    switch (id) {
        case Pid::JIANPU_NUMBERING:
        case Pid::JIANPU_TONIC_KEY:
        case Pid::JIANPU_TONIC_MODE:
        case Pid::STAFF_BARLINE_SPAN:
        case Pid::STAFF_BARLINE_SPAN_FROM:
        case Pid::STAFF_BARLINE_SPAN_TO: return false;
        default: return true;
    }
}

//---------------------------------------------------------
//   propertyName
//---------------------------------------------------------

const char *property_name(Pid id) { return ::mu::engraving::property_list[loia::usize(id)].name; }

//---------------------------------------------------------
//    propertyFromString
//---------------------------------------------------------

PropertyValue property_from_string(PType type, loia::String) {
    switch (type) {
        case PType::BEAM_MODE: return PropertyValue(int(0));
        case PType::GROUPS:
            // unsupported
            return PropertyValue();
        case PType::DURATION_TYPE_WITH_DOTS:
        case PType::INT_VEC: return PropertyValue();
        default: break;
    }
    return PropertyValue();
}

//---------------------------------------------------------
//   propertyToString
//    Originally extracted from XmlWriter
//---------------------------------------------------------

loia::String property_to_string(Pid id, const PropertyValue &value, bool mscx) {
    if (!value.is_valid()) {
        return loia::String();
    }

    switch (id) {
        case Pid::SYSTEM_BRACKET: // system bracket type
            return muse::text_ops::from_ascii(TConv::to_xml(BracketType(value.to_int())));
        case Pid::ACCIDENTAL_TYPE: return muse::text_ops::from_ascii(Accidental::subtype2name(AccidentalType(value.to_int())));
        case Pid::OTTAVA_TYPE: return muse::text_ops::from_ascii(Ottava::ottava_type_name(OttavaType(value.to_int())));
        case Pid::TREMOLO_TYPE: return muse::text_ops::from_ascii(TConv::to_xml(TremoloType(value.to_int())));
        case Pid::TRILL_TYPE: return muse::text_ops::from_ascii(TConv::to_xml(TrillType(value.to_int())));
        case Pid::VIBRATO_TYPE: return muse::text_ops::from_ascii(TConv::to_xml(VibratoType(value.to_int())));
        default: break;
    }

    switch (property_type(id)) {
        case PType::DURATION_TYPE_WITH_DOTS: ASSERT_X("unknown: TDURATION"); break;
        case PType::TEMPO: ASSERT_X("unknown: TEMPO"); break;
        case PType::GROUPS: ASSERT_X("unknown: GROUPS"); break;
        default: {
            break;
        }
    }

    if (!mscx) {
        // String representation for properties that are written
        // to MSCX in other way (e.g. as XML tag properties).
        switch (value.type()) {
            case PType::POINT: {
                const PointF p(value.value<PointF>());
                return muse::text_ops::arg("%1;%2", muse::text_ops::number(p.x()), muse::text_ops::number(p.y()));
            }
            case PType::SIZE: {
                const SizeF s(value.value<SizeF>());
                return muse::text_ops::arg("%1x%2", muse::text_ops::number(s.width()), muse::text_ops::number(s.height()));
            }
            case PType::STRING: {
                return value.value<loia::String>();
            }
            default: break;
        }
    }

    return loia::String();
}
} // namespace mu::engraving
