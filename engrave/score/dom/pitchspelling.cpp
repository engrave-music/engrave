module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

module engrave.engraving.dom:impl_pitchspelling;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :infra_style;
import :infra_rhythm;
import :infra_harmony;
import :infra_staff;
import :object;
import :item_bases;
import :measure;
import :chord_note;
import :slurs;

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

//  This file contains the implementation of an pitch spelling
//  algorithmus from Emilios Cambouropoulos as published in:
//  "Automatic Pitch Spelling: From Numbers to Sharps and Flats"

namespace engrave::score {
//---------------------------------------------------------
//   tpcIsValid
//---------------------------------------------------------

bool tpc_is_valid(int val) { return val >= Tpc::TPC_MIN && val <= Tpc::TPC_MAX; }

//---------------------------------------------------------
//   step2tpc
//---------------------------------------------------------

int step2tpc(int step, AccidentalVal alter) {
    //    TPC - tonal pitch classes
    //    "line of fifth's" LOF

    static const int spellings[] = {
        // bbb  bb  b   -   #  ##  ###
        -7, 0,  7,  14, 21, 28, 35, // C
        -5, 2,  9,  16, 23, 30, 37, // D
        -3, 4,  11, 18, 25, 32, 39, // E
        -8, -1, 6,  13, 20, 27, 34, // F
        -6, 1,  8,  15, 22, 29, 36, // G
        -4, 3,  10, 17, 24, 31, 38, // A
        -2, 5,  12, 19, 26, 33, 40, // B
    };

    constexpr int spellings_count = static_cast<int>(sizeof(spellings) / sizeof(*spellings));
    int i = (step * ::engrave::score::tpcs_per_step) + (int(alter) - int(AccidentalVal::MIN));
    LOIA_DEBUG_ASSERT(step >= 0 && step < ::engrave::score::step_delta_octave && i >= 0 && i < spellings_count);
    if (step < 0 || step >= ::engrave::score::step_delta_octave || i < 0 || i >= spellings_count) {
        return Tpc::TPC_INVALID;
    }
    return spellings[i];
}

static const int tpc_by_step_and_key[int(Key::NUM_OF)][::engrave::score::step_delta_octave] = {
    // step          C             D             E             F             G             A             B        Key
    {Tpc::TPC_C_B, Tpc::TPC_D_B, Tpc::TPC_E_B, Tpc::TPC_F_B, Tpc::TPC_G_B, Tpc::TPC_A_B, Tpc::TPC_B_B}, // Cb
    {Tpc::TPC_C_B, Tpc::TPC_D_B, Tpc::TPC_E_B, Tpc::TPC_F, Tpc::TPC_G_B, Tpc::TPC_A_B, Tpc::TPC_B_B},   // Gb
    {Tpc::TPC_C, Tpc::TPC_D_B, Tpc::TPC_E_B, Tpc::TPC_F, TPC_G_B, Tpc::TPC_A_B, Tpc::TPC_B_B},          // Db
    {Tpc::TPC_C, Tpc::TPC_D_B, Tpc::TPC_E_B, Tpc::TPC_F, Tpc::TPC_G, Tpc::TPC_A_B, Tpc::TPC_B_B},       // Ab
    {Tpc::TPC_C, Tpc::TPC_D, Tpc::TPC_E_B, Tpc::TPC_F, Tpc::TPC_G, Tpc::TPC_A_B, Tpc::TPC_B_B},         // Eb
    {Tpc::TPC_C, Tpc::TPC_D, Tpc::TPC_E_B, Tpc::TPC_F, Tpc::TPC_G, Tpc::TPC_A, Tpc::TPC_B_B},           // B
    {Tpc::TPC_C, Tpc::TPC_D, Tpc::TPC_E, Tpc::TPC_F, Tpc::TPC_G, Tpc::TPC_A, Tpc::TPC_B_B},             // F
    {Tpc::TPC_C, Tpc::TPC_D, Tpc::TPC_E, Tpc::TPC_F, Tpc::TPC_G, Tpc::TPC_A, Tpc::TPC_B},               // C
    {Tpc::TPC_C, Tpc::TPC_D, Tpc::TPC_E, Tpc::TPC_F_S, Tpc::TPC_G, Tpc::TPC_A, Tpc::TPC_B},             // G
    {Tpc::TPC_C_S, Tpc::TPC_D, Tpc::TPC_E, Tpc::TPC_F_S, Tpc::TPC_G, Tpc::TPC_A, Tpc::TPC_B},           // D
    {Tpc::TPC_C_S, Tpc::TPC_D, Tpc::TPC_E, Tpc::TPC_F_S, Tpc::TPC_G_S, Tpc::TPC_A, Tpc::TPC_B},         // A
    {Tpc::TPC_C_S, Tpc::TPC_D_S, Tpc::TPC_E, Tpc::TPC_F_S, Tpc::TPC_G_S, Tpc::TPC_A, Tpc::TPC_B},       // E
    {Tpc::TPC_C_S, Tpc::TPC_D_S, Tpc::TPC_E, Tpc::TPC_F_S, Tpc::TPC_G_S, Tpc::TPC_A_S, Tpc::TPC_B},     // H
    {Tpc::TPC_C_S, Tpc::TPC_D_S, Tpc::TPC_E_S, Tpc::TPC_F_S, Tpc::TPC_G_S, Tpc::TPC_A_S, Tpc::TPC_B},   // F#
    {Tpc::TPC_C_S, Tpc::TPC_D_S, Tpc::TPC_E_S, Tpc::TPC_F_S, Tpc::TPC_G_S, Tpc::TPC_A_S, Tpc::TPC_B_S}, // C#
};

int step2tpc_by_key(int step, Key key) {
    while (step < 0) {
        step += ::engrave::score::step_delta_octave;
    }

    return ::engrave::score::tpc_by_step_and_key[int(clamp_key(key)) - int(Key::MIN)][step % ::engrave::score::step_delta_octave];
}

//---------------------------------------------------------
//   tpc2step
//---------------------------------------------------------

int tpc2step(int tpc) {
    // 14 - C
    // 15 % 7 = 1
    //                                            f  c  g  d  a  e  b
    static const int steps[::engrave::score::step_delta_octave] = {3, 0, 4, 1, 5, 2, 6};
    // TODO: optimize -TCP_MIN
    return steps[(tpc - Tpc::TPC_MIN) % ::engrave::score::step_delta_octave];
    // without a table, could also be rendered as:
    //      return ((tpc-Tpc::TPC_MIN) * STEP_DELTA_TPC) / STEP_DELTA_OCTAVE + TPC_FIRST_STEP;
}

//---------------------------------------------------------
//   tpc2stepByKey
//---------------------------------------------------------

int tpc2step_by_key(int tpc, Key key, int &alter) {
    alter = tpc2alter_by_key(tpc, key);
    return tpc2step(tpc);
}

//---------------------------------------------------------
//   step2tpc
//---------------------------------------------------------

int step2tpc(const loia::String &step_name, AccidentalVal alter) {
    if (step_name.empty()) {
        return Tpc::TPC_INVALID;
    }
    int r;
    switch (engrave::base::text_ops::ascii_lower(step_name[0])) {
        case 'c': r = 0; break;
        case 'd': r = 1; break;
        case 'e': r = 2; break;
        case 'f': r = 3; break;
        case 'g': r = 4; break;
        case 'a': r = 5; break;
        case 'b': r = 6; break;
        default: return Tpc::TPC_INVALID;
    }
    return step2tpc(r, alter);
}

//---------------------------------------------------------
//   step2deltaPitchByKey
//
// returns the delta pitch above natural C for the given step in the given key
// step: 0 - 6
// key: -7 - +7
//---------------------------------------------------------

static const int pitch_by_step_and_key[int(Key::NUM_OF)][::engrave::score::step_delta_octave] = {
    // step  C   D   E   F   G   A   B           Key
    {-1, 1, 3, 4, 6, 8, 10}, // Cb
    {-1, 1, 3, 5, 6, 8, 10}, // Gb
    {0, 1, 3, 5, 6, 8, 10},  // Db
    {0, 1, 3, 5, 7, 8, 10},  // Ab
    {0, 2, 3, 5, 7, 8, 10},  // Eb
    {0, 2, 3, 5, 7, 9, 10},  // B
    {0, 2, 4, 5, 7, 9, 10},  // F
    {0, 2, 4, 5, 7, 9, 11},  // C
    {0, 2, 4, 6, 7, 9, 11},  // G
    {1, 2, 4, 6, 7, 9, 11},  // D
    {1, 2, 4, 6, 8, 9, 11},  // A
    {1, 3, 4, 6, 8, 9, 11},  // E
    {1, 3, 4, 6, 8, 10, 11}, // H
    {1, 3, 5, 6, 8, 10, 11}, // F#
    {1, 3, 5, 6, 8, 10, 12}, // C#
};

int step2delta_pitch_by_key(int step, Key key) {
    while (step < ::engrave::score::min_step) {
        step += ::engrave::score::step_delta_octave;
    }
    return ::engrave::score::pitch_by_step_and_key[int(clamp_key(key)) - int(Key::MIN)][step % ::engrave::score::step_delta_octave];
}

//---------------------------------------------------------
//   tpc2pitch
//---------------------------------------------------------

int tpc2pitch(int tpc) {
    LOIA_DEBUG_ASSERT(tpc_is_valid(tpc));

    static int pitches[] = {
        //step: F   C   G   D   A   E   B
        2, -3, 4,  -1, 6,  1, 8,  // bbb
        3, -2, 5,  0,  7,  2, 9,  // bb
        4, -1, 6,  1,  8,  3, 10, // b
        5, 0,  7,  2,  9,  4, 11, // -
        6, 1,  8,  3,  10, 5, 12, // #
        7, 2,  9,  4,  11, 6, 13, // ##
        8, 3,  10, 5,  12, 7, 14  // ###
    };
    return pitches[tpc - Tpc::TPC_MIN];
}

//---------------------------------------------------------
//   tpc2alterByKey
//
// returns the alteration (-3 to 3) of a given tpc in the given key
// to understand the formula:
//    in the highest key (C#Maj), each of the first 7 tpcs (Fbb to Bbb; tpc-Tpc::TPC_MIN: 0 to 7)
//          is 3 semitones below its key degree (alter = -3)
//    the second 7 tpcs (Fb to Bb; tpc-Tpc::TPC_MIN: 8 to 13) are 2 semitones below (alter = -2) and so on up to 1
//    thus, for C#Maj:
// (1)      (tpc-Tpc::TPC_MIN) - 0         =  0 to 34 (for tcp-TCP_MIN from 0 to 34)
// (2)      (tpc-Tpc::TPC_MIN) - 0) / 7    =  0 to 4  (for each settuple of tcp's) and finally
// (3)      (tcp-Tpc::TPC_MIN) - 0) / 7 -3 = -3 to 1  (for each settuple of tcp's)
//          where 0 = Key::C_S - Key::MAX
//    for each previous key, the result of (1) increases by 1 and the classes of alter are shifted 1 TPC 'up':
//          F#Maj: Fbb-Ebb => -3, Bbb to Eb => -2 and so on
//          BMaj:  Fbb-Abb => -3, Ebb to Ab => -2 and so on
//          and so on
//    thus, for any 'key', the formula is:
//          ((tcp-Tpc::TPC_MIN) - (key-Key::MAX)) / TCP_DELTA_SEMITONE - 3
//---------------------------------------------------------

int tpc2alter_by_key(int tpc, Key key) {
    return (tpc - int(key) - int(Tpc::TPC_MIN) + int(Key::MAX)) / ::engrave::score::tpc_delta_semitone - (int(AccidentalVal::MAX) + 1);
}

//---------------------------------------------------------
//   tpc2name
//    return note name
//---------------------------------------------------------

loia::String tpc2name(int tpc, NoteSpellingType note_spelling, NoteCaseType note_case, bool explicit_accidental, bool full) {
    loia::String s;
    loia::String acc;
    tpc2name(tpc, note_spelling, note_case, s, acc, explicit_accidental, full);
    return s + (explicit_accidental ? " " : "") + acc;
}

//---------------------------------------------------------
//   tpc2name
//---------------------------------------------------------

void tpc2name(int tpc, NoteSpellingType note_spelling, NoteCaseType note_case, loia::String &s, loia::String &acc, bool explicit_accidental,
              bool full) {
    AccidentalVal acc_val;
    tpc2name(tpc, note_spelling, note_case, s, acc_val);
    switch (acc_val) {
        case AccidentalVal::FLAT3:
            if (explicit_accidental) {
                acc = full ? "triple flat" : "triple ♭";
            } else if (note_spelling == NoteSpellingType::GERMAN_PURE) {
                switch (tpc) {
                    case TPC_A_BBB: acc = "sasas"; break;
                    case TPC_E_BBB: acc = "seses"; break;
                    default: acc = "eseses";
                }
            } else {
                acc = "bbb";
            }
            break;
        case AccidentalVal::FLAT2:
            if (explicit_accidental) {
                acc = full ? "double flat" : "double ♭";
            } else if (note_spelling == NoteSpellingType::GERMAN_PURE) {
                switch (tpc) {
                    case TPC_A_BB: acc = "sas"; break;
                    case TPC_E_BB: acc = "ses"; break;
                    default: acc = "eses";
                }
            } else {
                acc = "bb";
            }
            break;
        case AccidentalVal::FLAT:
            if (explicit_accidental) {
                acc = full ? "flat" : "♭";
            } else if (note_spelling == NoteSpellingType::GERMAN_PURE) {
                acc = (tpc == TPC_A_B || tpc == TPC_E_B) ? "s" : "es";
            } else {
                acc = "b";
            }
            break;
        case AccidentalVal::NATURAL: acc = ""; break;
        case AccidentalVal::SHARP:
            if (explicit_accidental) {
                acc = full ? "sharp" : "♯";
            } else {
                acc = (note_spelling == NoteSpellingType::GERMAN_PURE) ? "is" : "#";
            }
            break;
        case AccidentalVal::SHARP2:
            if (explicit_accidental) {
                acc = full ? "double sharp" : "double ♯";
            } else {
                acc = (note_spelling == NoteSpellingType::GERMAN_PURE) ? "isis" : "##";
            }
            break;
        case AccidentalVal::SHARP3:
            if (explicit_accidental) {
                acc = full ? "triple sharp" : "triple ♯";
            } else {
                acc = (note_spelling == NoteSpellingType::GERMAN_PURE) ? "isisis" : "###";
            }
            break;
        default:
            LOGD("tpc2name(%d): acc %d", tpc, static_cast<int>(acc_val));
            acc = "";
            break;
    }
}

//---------------------------------------------------------
//   tpc2name
//---------------------------------------------------------

void tpc2name(int tpc, NoteSpellingType note_spelling, NoteCaseType note_case, loia::String &s, AccidentalVal &acc) {
    const char names[] = "FCGDAEB";
    const char gnames[] = "FCGDAEH";
    const loia::String snames[] = {"Fa", "Do", "Sol", "Re", "La", "Mi", "Si"};

    acc = tpc2alter(tpc);
    int idx = (tpc - Tpc::TPC_MIN) % ::engrave::score::tpc_delta_semitone;
    switch (note_spelling) {
        case NoteSpellingType::GERMAN:
        case NoteSpellingType::GERMAN_PURE:
            s = loia::String(&gnames[idx], 1);
            if (s == "H" && acc == AccidentalVal::FLAT) {
                s = "B";
                if (note_spelling == NoteSpellingType::GERMAN_PURE) {
                    acc = AccidentalVal::NATURAL;
                }
            }
            break;
        case NoteSpellingType::SOLFEGGIO: s = snames[idx]; break;
        case NoteSpellingType::FRENCH:
            s = snames[idx];
            if (s == "Re") {
                s = "Ré";
            }
            break;
        default: s = loia::String(&names[idx], 1); break;
    }
    switch (note_case) {
        case NoteCaseType::LOWER: s = engrave::base::text_ops::to_lower(s); break;
        case NoteCaseType::UPPER: s = engrave::base::text_ops::to_upper(s); break;
        case NoteCaseType::CAPITAL:
        case NoteCaseType::AUTO:
        default: break;
    }
}

//---------------------------------------------------------
//   tpc2stepName
//---------------------------------------------------------

char tpc2step_name(int tpc) {
    static constexpr loia::StrView names = "FCGDAEB";
    return names.get(static_cast<loia::usize>((tpc - Tpc::TPC_MIN) % 7)).value_or('\0');
}

loia::String tpc_user_name(int tpc, int pitch, bool explicit_accidental, bool full) {
    loia::String pitch_str = tpc2name(tpc, NoteSpellingType::STANDARD, NoteCaseType::AUTO, explicit_accidental, full);
    if (!explicit_accidental) {
        engrave::base::text_ops::replace_in_place(pitch_str, "b", "♭");
        engrave::base::text_ops::replace_in_place(pitch_str, "#", "♯");
    }

    const loia::String octave_str =
        engrave::base::text_ops::number(((pitch - static_cast<int>(tpc2alter(tpc))) / ::engrave::score::pitch_delta_octave) - 1);

    return pitch_str + octave_str;
}

//---------------------------------------------------------
//   pitch2tpc2
//---------------------------------------------------------

// pitch2tpc2(pitch, false) replaced by pitch2tpc(pitch, Key::C, Prefer::FLATS)
// pitch2tpc2(pitch, true) replaced by pitch2tpc(pitch, Key::C, Prefer::SHARPS)

//---------------------------------------------------------
//   pitch2tpc
//    preferred pitch spelling depending on key
//    key -7 to +7
//
// The value of prefer sets the preferred mix of flats and sharps
// for pitches that are non-diatonic in the key specified, by
// positioning the window along the tpc sequence.
//
// Scale tones are the range shown in [ ].
// A value of 8 (Prefer::FLATS) specifies 5b 2b 6b 3b 7b [4 1 5 2 6 3 7]
// A value of 11 (Prefer::NEAREST) specifies 3b 7b [4 1 5 2 6 3 7] 4# 1# 5#
// A value of 13 (Prefer::SHARPS) specifies [4 1 5 2 6 3 7] 4# 1# 5# 2# 6#
//
// Examples for Prefer::NEAREST (n indicates explicit natural):
// C major will use Eb Bb [F C G D A E B] F# C# G#.
// E major will use Gn Dn [A E B F# C# G# D#] A# E# B#.
// F# major will use An En [B F# C# G# D# A# E#] B# Fx Cx.
// Eb major will use Gb Db [Ab Eb Bb F C G D] An En Bn.
// Gb major will use Bbb Fb [Cb Gb Db Ab Eb Bb F] Cn Gn Dn.
//---------------------------------------------------------

int pitch2tpc(int pitch, Key key, Prefer prefer) { return (pitch * 7 + 26 - (int(prefer) + int(key))) % 12 + (int(prefer) + int(key)); }

//---------------------------------------------------------
//   pitch2absStepByKey
//    absolute step (C0 = 0, D0 = 1, ... C1 = 7, D2 = 8, ...) for a pitch/tpc according to key
//    if pAlter not null, returns in it the alteration with respect to the corresponding key degree (-3 to 3)
//    (for instance, an F in GMaj yields alteration -1 i.e. 1 semitone below corresp. deg. of GMaj which is F#)
//    key: between Key::MIN and Key::MAX
//---------------------------------------------------------

int pitch2abs_step_by_key(int pitch, int tpc, Key key, int &alter) {
    // sanitize input data
    pitch = clamp_pitch_octaved(pitch);
    tpc = clamp_enharmonic(tpc);
    key = clamp_key(key);

    int octave = (pitch - int(tpc2alter(tpc))) / ::engrave::score::pitch_delta_octave;
    int step = tpc2step(tpc);
    alter = tpc2alter_by_key(tpc, key);
    return octave * ::engrave::score::step_delta_octave + step;
}

namespace {
int jianpu_mode_degree_offset(KeyMode mode) {
    switch (mode) {
        case KeyMode::DORIAN: return 1;
        case KeyMode::PHRYGIAN: return 2;
        case KeyMode::LYDIAN: return 3;
        case KeyMode::MIXOLYDIAN: return 4;
        case KeyMode::AEOLIAN:
        case KeyMode::MINOR: return 5;
        case KeyMode::LOCRIAN: return 6;
        case KeyMode::UNKNOWN:
        case KeyMode::NONE:
        case KeyMode::MAJOR:
        case KeyMode::IONIAN: return 0;
    }
    return 0;
}

const loia::Array<int, 7> &jianpu_mode_intervals(KeyMode mode) {
    static constexpr loia::Array<int, 7> ionian = {0, 2, 4, 5, 7, 9, 11};
    static constexpr loia::Array<int, 7> dorian = {0, 2, 3, 5, 7, 9, 10};
    static constexpr loia::Array<int, 7> phrygian = {0, 1, 3, 5, 7, 8, 10};
    static constexpr loia::Array<int, 7> lydian = {0, 2, 4, 6, 7, 9, 11};
    static constexpr loia::Array<int, 7> mixolydian = {0, 2, 4, 5, 7, 9, 10};
    static constexpr loia::Array<int, 7> aeolian = {0, 2, 3, 5, 7, 8, 10};
    static constexpr loia::Array<int, 7> locrian = {0, 1, 3, 5, 6, 8, 10};

    switch (mode) {
        case KeyMode::DORIAN: return dorian;
        case KeyMode::PHRYGIAN: return phrygian;
        case KeyMode::LYDIAN: return lydian;
        case KeyMode::MIXOLYDIAN: return mixolydian;
        case KeyMode::AEOLIAN:
        case KeyMode::MINOR: return aeolian;
        case KeyMode::LOCRIAN: return locrian;
        case KeyMode::UNKNOWN:
        case KeyMode::NONE:
        case KeyMode::MAJOR:
        case KeyMode::IONIAN: return ionian;
    }
    return ionian;
}

constexpr loia::Array<int, 7> major_scale_semitones = {0, 2, 4, 5, 7, 9, 11};

int normalize_jianpu_alteration(int alteration) {
    while (alteration > 6) {
        alteration -= 12;
    }
    while (alteration < -6) {
        alteration += 12;
    }
    return alteration;
}

// An unset (INVALID) or out-of-range key numbers from C, as a staff without a key signature does.
Key jianpu_valid_key(Key key) { return key >= Key::MIN && key <= Key::MAX ? key : Key::C; }

int floor_div(int value, int divisor) { return value >= 0 ? value / divisor : (value - divisor + 1) / divisor; }
} // namespace

int jianpu_tonic_tpc(Key relative_major_key, KeyMode mode) {
    const int degree_offset = jianpu_mode_degree_offset(mode);
    const int relative_major_tpc = key2_tpc(jianpu_valid_key(relative_major_key));
    const int relative_major_step = tpc2step(relative_major_tpc);
    const int tonic_step = (relative_major_step + degree_offset) % ::engrave::score::step_delta_octave;
    const int relative_major_pitch = (major_scale_semitones[relative_major_step] + int(tpc2alter(relative_major_tpc)) + 12) % 12;
    const int tonic_pitch = (relative_major_pitch + major_scale_semitones[degree_offset]) % 12;
    const int tonic_alteration = normalize_jianpu_alteration(tonic_pitch - major_scale_semitones[tonic_step]);

    return step2tpc(tonic_step, AccidentalVal(tonic_alteration));
}

JianpuSpelling tpc2_jianpu(int tpc, int tonic_tpc, KeyMode mode) {
    static constexpr loia::StrView step_names = "1234567";

    tpc = clamp_enharmonic(tpc);
    tonic_tpc = clamp_enharmonic(tonic_tpc);
    const int tonic_step = tpc2step(tonic_tpc);
    const int note_step = tpc2step(tpc);
    const int scale_degree = (note_step - tonic_step + ::engrave::score::step_delta_octave) % ::engrave::score::step_delta_octave;
    const int jianpu_degree = (jianpu_mode_degree_offset(mode) + scale_degree) % ::engrave::score::step_delta_octave;

    const int tonic_pitch = (major_scale_semitones[tonic_step] + int(tpc2alter(tonic_tpc)) + 12) % 12;
    const int expected_pitch = (tonic_pitch + jianpu_mode_intervals(mode)[scale_degree]) % 12;
    const int expected_alteration = normalize_jianpu_alteration(expected_pitch - major_scale_semitones[note_step]);
    const int alteration = int(tpc2alter(tpc)) - expected_alteration;

    JianpuSpelling spelling;
    spelling.step_name = loia::String::repeated(step_names[jianpu_degree], 1);
    const char accidental = alteration < 0 ? 'b' : '#';
    for (int i = 0; i < loia::abs(alteration); ++i) {
        spelling.accidental.push_back(accidental);
    }
    return spelling;
}

int pitch2_jianpu_octave(int pitch, int tpc, int tonic_tpc, KeyMode mode) {
    tonic_tpc = clamp_enharmonic(tonic_tpc);
    tpc = clamp_enharmonic(tpc);
    // A sharp spelling of a low pitch (B sharp of pitch 0) belongs to the octave below.
    const int note_octave = floor_div(clamp_pitch_octaved(pitch) - int(tpc2alter(tpc)), ::engrave::score::pitch_delta_octave);
    const int abs_step = note_octave * ::engrave::score::step_delta_octave + tpc2step(tpc);
    // Undotted digits start at the tonic's step in the C3 octave (pitch / 12 == 4).
    const int tonic_abs_step = 4 * ::engrave::score::step_delta_octave + tpc2step(tonic_tpc);
    const int degree_one_offset =
        (::engrave::score::step_delta_octave - jianpu_mode_degree_offset(mode)) % ::engrave::score::step_delta_octave;
    return floor_div(abs_step - tonic_abs_step - degree_one_offset, ::engrave::score::step_delta_octave);
}

int pitch2_jianpu_octave(int pitch, int tpc, Key key, KeyMode mode) {
    return pitch2_jianpu_octave(pitch, tpc, key2_tpc(jianpu_valid_key(key)), mode);
}

static KeyMode canonical_jianpu_mode(KeyMode mode) {
    switch (mode) {
        case KeyMode::UNKNOWN:
        case KeyMode::NONE:
        case KeyMode::IONIAN: return KeyMode::MAJOR;
        case KeyMode::AEOLIAN: return KeyMode::MINOR;
        default: return mode;
    }
}

JianpuKeyMapping jianpu_key_mapping(const KeySigEvent &ks) {
    if (ks.jianpu_numbering() == JianpuNumbering::CUSTOM) {
        return {canonical_jianpu_mode(ks.jianpu_tonic_mode()), key2_tpc(jianpu_valid_key(ks.jianpu_tonic_key()))};
    }
    const KeyMode mode = canonical_jianpu_mode(ks.mode());
    return {mode, jianpu_tonic_tpc(ks.key(), mode)};
}

loia::String jianpu_accidental_mark(const loia::String &acc_name) {
    loia::String mark = acc_name;
    engrave::base::text_ops::replace_in_place(mark, "b", "♭");
    engrave::base::text_ops::replace_in_place(mark, "#", "♯");
    return mark;
}

// An UNKNOWN or atonal (NONE) mode under score-key numbering maps like major, as the
// note digits do: a key signature alone cannot tell a major key from its relative minor.
loia::String jianpu_key_label(const KeySigEvent &ks) {
    const JianpuKeyMapping mapping = jianpu_key_mapping(ks);
    const int degree = jianpu_mode_degree_offset(mapping.mode) + 1;
    const loia::String tonic_name = jianpu_accidental_mark(tpc2name(mapping.tonic_tpc, NoteSpellingType::STANDARD, NoteCaseType::AUTO));
    return engrave::base::text_ops::arg("%1=%2", engrave::base::text_ops::number(degree), tonic_name);
}

//---------------------------------------------------------
//   absStep2pitchByKey
//    the default pitch for the given absolute step in the given key
//---------------------------------------------------------

int abs_step2pitch_by_key(int step, Key key) {
    // sanitize input data
    if (step < ::engrave::score::min_step) {
        step += ::engrave::score::step_delta_octave;
    }
    if (step > ::engrave::score::max_step) {
        step -= ::engrave::score::step_delta_octave;
    }
    key = clamp_key(key);

    int octave = step / ::engrave::score::step_delta_octave;
    int delta_pitch = step2delta_pitch_by_key(step % ::engrave::score::step_delta_octave, key);
    return octave * ::engrave::score::pitch_delta_octave + delta_pitch;
}

//---------------------------------------------------------
//   tpc2degree
//    the scale degree of a TPC for a given Key
//---------------------------------------------------------

int tpc2degree(int tpc, Key key) {
    static constexpr loia::StrView names("CDEFGAB");
    static constexpr loia::StrView scales("CGDAEBFCGDAEBFC");
    const char scale = scales.get(static_cast<loia::usize>(int(key) + 7)).value_or('\0');
    const char step_name = tpc2step_name(tpc);
    return static_cast<int>((names.find(step_name).value_or(engrave::base::nidx) - names.find(scale).value_or(engrave::base::nidx) + 28) %
                            7);
}

//---------------------------------------------------------
//   tpcInterval
///   Finds tpc of a note based on an altered interval
///   from a starting note
//---------------------------------------------------------

int tpc_interval(int start_tpc, int interval, int alter) {
    LOIA_DEBUG_ASSERT(interval > 0);
    static const int intervals[7] = {//          1  2  3   4  5  6  7
                                     0, 2, 4, -1, 1, 3, 5};

    //ensure that we don't have anything more than double sharp or double flat
    //(I know, breaking some convention, but it's the best we can do for now)
    return clamp_enharmonic(start_tpc + intervals[(interval - 1) % 7] + alter * ::engrave::score::tpc_delta_semitone);
}

//---------------------------------------------------------
//   step2pitchInterval
///   Finds pitch between notes a specified altered interval away
///
///   For example:
///         step = 3, alter = 0 means major 3rd
///         step = 5, alter = -1 means diminished 5
///         step = 6, alter = 2 means augmented sixth
//---------------------------------------------------------

int step2pitch_interval(int step, int alter) {
    LOIA_DEBUG_ASSERT(step > 0);
    static const int intervals[7] = {//          1  2  3  4  5  6  7
                                     0, 2, 4, 5, 7, 9, 11};

    return intervals[(step - 1) % 7] + alter;
}

void tpc2_function(int tpc, Key key, loia::String &acc_name, loia::String &step_name) {
    if (key == Key::INVALID) {
        LOGD() << "Invalid key";
        return;
    }
    int step = tpc2degree(tpc, key);
    static constexpr loia::StrView step_names = "1234567";
    LOIA_DEBUG_ASSERT(step < (int) step_names.size());
    step_name = loia::String::repeated(step_names.get(static_cast<loia::usize>(step)).value_or('\0'), 1);

    int alter = tpc2alter_by_key(tpc, key);
    int accidental_no = loia::abs(alter);
    acc_name = loia::String();
    bool flat = alter < 0;
    for (int i = 0; i < accidental_no; i++) {
        acc_name.append(flat ? "b" : "#");
    }
}

loia::String tpc2_function(int tpc, Key key) {
    loia::String acc_str;
    loia::String step_str;
    tpc2_function(tpc, key, acc_str, step_str);
    return acc_str + step_str;
}

//----------------------------------------------
//   function2Tpc
///   might be temporary, just used to parse nashville notation now
///
//----------------------------------------------

int function2_tpc(const loia::String &s, Key key) {
    loia::usize idx = 0;
    return function2_tpc(s, key, idx);
}

int function2_tpc(const loia::String &s, Key key, loia::usize &idx) {
    // Parse an optional leading ASCII or Unicode accidental longest-first, followed
    // by a scale-degree digit, keeping idx on an exact UTF-8 scalar boundary.
    int alter = 0;
    loia::usize acc_len = 0;
    const loia::StrView view = s.view();
    if (view.starts_with("bb")) {
        alter = -2;
        acc_len = 2;
    } else if (view.starts_with("\u266D\u266D")) {
        alter = -2;
        acc_len = 6;
    } else if (view.starts_with("b")) {
        alter = -1;
        acc_len = 1;
    } else if (view.starts_with("\u266D")) {
        alter = -1;
        acc_len = 3;
    } else if (view.starts_with("##")) {
        alter = 2;
        acc_len = 2;
    } else if (view.starts_with("\u266F\u266F")) {
        alter = 2;
        acc_len = 6;
    } else if (view.starts_with("#")) {
        alter = 1;
        acc_len = 1;
    } else if (view.starts_with("\u266F")) {
        alter = 1;
        acc_len = 3;
    }

    if (acc_len >= s.size() || !engrave::base::text_ops::is_unicode_digit(static_cast<unsigned char>(s[acc_len]))) {
        idx = 0;
        return Tpc::TPC_INVALID;
    }

    const int step = engrave::base::text_ops::digit_value(static_cast<unsigned char>(s[acc_len]));
    if (step <= 0) {
        idx = 0;
        return Tpc::TPC_INVALID;
    }

    idx = acc_len + 1;
    int key_tpc = int(key) + 14; // tpc of key (ex. F# major would be Tpc::F_S)
    return tpc_interval(key_tpc, step, alter);
}

//---------------------------------------------------------
//   convertNote
//    convert something like "C#" into tpc 21
//---------------------------------------------------------
int convert_note(const loia::String &s, NoteSpellingType note_spelling, NoteCaseType &note_case, loia::usize &idx) {
    bool use_german = false;
    bool use_solfeggio = false;
    static const int spellings[] = {
        // bb  b   -   #  ##
        0,  7,  14, 21, 28, // C
        2,  9,  16, 23, 30, // D
        4,  11, 18, 25, 32, // E
        -1, 6,  13, 20, 27, // F
        1,  8,  15, 22, 29, // G
        3,  10, 17, 24, 31, // A
        5,  12, 19, 26, 33, // B
    };
    if (s.empty()) {
        return Tpc::TPC_INVALID;
    }
    const auto first = engrave::base::text_ops::decode_at(s, 0);
    note_case = engrave::base::text_ops::is_lower_char(first.cp) ? NoteCaseType::LOWER : NoteCaseType::CAPITAL;
    loia::usize acci;
    switch (note_spelling) {
        case NoteSpellingType::SOLFEGGIO:
        case NoteSpellingType::FRENCH:
            use_solfeggio = true;
            if (engrave::base::text_ops::starts_with_ignore_case(s, "sol")) {
                acci = 3;
            } else if (engrave::base::text_ops::starts_with_ignore_case(s, "ré")) {
                acci = loia::StrView("ré").size();
            } else {
                acci = 2;
            }
            break;
        case NoteSpellingType::GERMAN:
        case NoteSpellingType::GERMAN_PURE: use_german = true;
        // fall through
        default: acci = 1;
    }
    idx = acci;
    int alter = 0;
    loia::usize n = s.size();
    loia::StrView acc = n > acci ? engrave::base::text_ops::mid(s, acci) : loia::StrView();
    if (!acc.empty()) {
        if (acc.starts_with("bb")) {
            alter = -2;
            idx += 2;
        } else if (acc.starts_with("b")) {
            alter = -1;
            idx += 1;
        } else if (use_german && acc.starts_with("eses")) {
            alter = -2;
            idx += 4;
        } else if (use_german && (acc.starts_with("ses") || acc.starts_with("sas"))) {
            alter = -2;
            idx += 3;
        } else if (use_german && acc.starts_with("es")) {
            alter = -1;
            idx += 2;
        } else if (use_german && acc.starts_with("s") && !acc.starts_with("su")) {
            alter = -1;
            idx += 1;
        } else if (acc.starts_with("##")) {
            alter = 2;
            idx += 2;
        } else if (acc.starts_with("x")) {
            alter = 2;
            idx += 1;
        } else if (acc.starts_with("#")) {
            alter = 1;
            idx += 1;
        } else if (use_german && acc.starts_with("isis")) {
            alter = 2;
            idx += 4;
        } else if (use_german && acc.starts_with("is")) {
            alter = 1;
            idx += 2;
        }
    }
    int r;
    if (use_german) {
        switch (engrave::base::text_ops::to_ascii_char(engrave::base::text_ops::to_lower_char(first.cp))) {
            case 'c': r = 0; break;
            case 'd': r = 1; break;
            case 'e': r = 2; break;
            case 'f': r = 3; break;
            case 'g': r = 4; break;
            case 'a': r = 5; break;
            case 'h': r = 6; break;
            case 'b':
                if (alter && alter != -1) {
                    return Tpc::TPC_INVALID;
                }
                r = 6;
                alter = -1;
                break;
            default: return Tpc::TPC_INVALID;
        }
    } else if (use_solfeggio) {
        const auto second = engrave::base::text_ops::decode_at(s, first.len);
        if (second.len == 0) {
            return Tpc::TPC_INVALID;
        }
        if (engrave::base::text_ops::is_upper_char(second.cp)) {
            note_case = NoteCaseType::UPPER;
        }
        if (engrave::base::text_ops::starts_with_ignore_case(s, "do")) {
            r = 0;
        } else if (engrave::base::text_ops::starts_with_ignore_case(s, "re") || engrave::base::text_ops::starts_with_ignore_case(s, "ré")) {
            r = 1;
        } else if (engrave::base::text_ops::starts_with_ignore_case(s, "mi")) {
            r = 2;
        } else if (engrave::base::text_ops::starts_with_ignore_case(s, "fa")) {
            r = 3;
        } else if (engrave::base::text_ops::starts_with_ignore_case(s, "so")) { // sol, but only check first 2 characters
            r = 4;
        } else if (engrave::base::text_ops::starts_with_ignore_case(s, "la")) {
            r = 5;
        } else if (engrave::base::text_ops::starts_with_ignore_case(s, "si")) {
            r = 6;
        } else {
            return Tpc::TPC_INVALID;
        }
    } else {
        switch (engrave::base::text_ops::to_ascii_char(engrave::base::text_ops::to_lower_char(first.cp))) {
            case 'c': r = 0; break;
            case 'd': r = 1; break;
            case 'e': r = 2; break;
            case 'f': r = 3; break;
            case 'g': r = 4; break;
            case 'a': r = 5; break;
            case 'b': r = 6; break;
            default: return Tpc::TPC_INVALID;
        }
    }
    r = spellings[r * 5 + alter + 2];
    return r;
}

int clamp_enharmonic(int tpc, bool use_double_sharps_flats) {
    while (tpc > (use_double_sharps_flats ? Tpc::TPC_MAX : Tpc::TPC_B_S)) {
        tpc -= ::engrave::score::tpc_delta_enharmonic;
    }
    while (tpc < (use_double_sharps_flats ? Tpc::TPC_MIN : Tpc::TPC_F_B)) {
        tpc += ::engrave::score::tpc_delta_enharmonic;
    }
    return tpc;
}

int clamp_pitch(int pitch) { return loia::clamp(pitch, ::engrave::score::min_pitch, ::engrave::score::max_pitch); }

int clamp_pitch_octaved(int pitch) {
    while (pitch > ::engrave::score::max_pitch) {
        pitch -= ::engrave::score::pitch_delta_octave;
    }
    while (pitch < ::engrave::score::min_pitch) {
        pitch += ::engrave::score::pitch_delta_octave;
    }
    return pitch;
}

Key clamp_key(Key key, PreferSharpFlat prefer) {
    Key smallest = Key::G_B;
    Key largest = Key::F_S;

    if (prefer != PreferSharpFlat::AUTO) {
        smallest = (prefer == PreferSharpFlat::SHARPS) ? Key::A_B : Key::MIN;
        largest = (prefer == PreferSharpFlat::FLATS) ? Key::E : Key::MAX;
    }

    while (key < smallest) {
        key += Key::DELTA_ENHARMONIC;
    }
    while (key > largest) {
        key -= Key::DELTA_ENHARMONIC;
    }

    return key;
}

int key2_tpc(Key key) { return (int) key + ::engrave::score::key_to_tpc_offset; }

Key tpc2_key(int tpc) { return Key(tpc - ::engrave::score::key_to_tpc_offset); }
} // namespace engrave::score
