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
#include <loia/types.h>
#include <loia/vec.h>

#include "../types/types.h"

namespace mu::engraving {
struct Score;

enum class AccidentalVal : signed char;

//---------------------------------------------------------
//   KeySym
//    position of one symbol in KeySig
//---------------------------------------------------------

struct KeySym {
    SymId sym = SymId::NO_SYM;
    int line = 0;           // relative line position (first staffline: line == 0, first gap: line == 1, ...)
    Spatium x_pos = 0.0_sp; // x position in staff spatium units
};

//---------------------------------------------------------
//   CustDef
//    definition of one symbol in Custom KeySig
//---------------------------------------------------------

struct CustDef {
    int degree = 0; // scale degree
    SymId sym = SymId::NO_SYM;
    Spatium x_alt = 0.0_sp; // x position alteration in spatium units (default symbol position is based on index)
    int oct_alt = 0;        // octave alteration
};

//---------------------------------------------------------
//   KeySigEvent
//---------------------------------------------------------

struct KeySigEvent {
    KeySigEvent() = default;

    bool operator==(const KeySigEvent &e) const;

    void set_concert_key(Key v);
    void set_key(Key v);
    void set_custom(bool val);
    void print() const;

    inline Key concert_key() const { return concert_key_; }

    inline Key key() const { return key_; }

    inline KeyMode mode() const { return mode_; }

    inline void set_mode(KeyMode m) { mode_ = m; }

    inline bool custom() const { return custom_; }

    // Per key signature override of the Jianpu digit and mode mapping.
    inline JianpuNumbering jianpu_numbering() const { return jianpu_numbering_; }

    inline void set_jianpu_numbering(JianpuNumbering v) { jianpu_numbering_ = v; }

    inline Key jianpu_tonic_key() const { return jianpu_tonic_key_; }

    inline void set_jianpu_tonic_key(Key v) { jianpu_tonic_key_ = v; }

    inline KeyMode jianpu_tonic_mode() const { return jianpu_tonic_mode_; }

    inline void set_jianpu_tonic_mode(KeyMode v) { jianpu_tonic_mode_ = v; }

    inline bool is_valid() const { return key_ != Key::INVALID; }

    inline bool is_atonal() const { return mode_ == KeyMode::NONE; }

    inline void set_for_instrument_change(bool for_instrument_change) { for_instrument_change_ = for_instrument_change; }

    inline bool for_instrument_change() const { return for_instrument_change_; }

    void init_from_subtype(int);      // for backward compatibility
    int deg_in_key(int degree) const; // return "absolute degree"
    SymId sym_in_key(SymId sym, int degree) const;

    inline loia::Vec<CustDef> &custom_key_defs() { return custom_key_defs_; }

    inline const loia::Vec<CustDef> &custom_key_defs() const { return custom_key_defs_; }

private:

    void enforce_limits(bool transposing = false); // if true, enforce only trnasposing, otherways both

    Key concert_key_ = Key::INVALID; // -7 -> +7
    Key key_ = Key::INVALID;         // actual key, depends on staff transposition
    KeyMode mode_ = KeyMode::UNKNOWN;
    bool custom_ = false;
    bool for_instrument_change_ = false;
    loia::Vec<CustDef> custom_key_defs_;

    JianpuNumbering jianpu_numbering_ = JianpuNumbering::FOLLOW_SCORE_KEY;
    Key jianpu_tonic_key_ = Key::C;
    KeyMode jianpu_tonic_mode_ = KeyMode::MAJOR;
};

//---------------------------------------------------------
//   AccidentalState
///   Contains a state for every absolute staff line.
//---------------------------------------------------------

inline const int tie_context_constant = 0x10;
inline const int min_acc_state = 0;
inline const int max_acc_state = 75;

struct AccidentalState {
    inline AccidentalState() {}

    void init(Key key);
    void init(const KeySigEvent &);
    AccidentalVal accidental_val(int line, bool &error) const;
    AccidentalVal accidental_val(int line) const;
    bool force_restate_accidental(int line) const;
    bool tie_context(int line) const;
    void set_accidental_val(int line, AccidentalVal val, bool input_tie_context = false);
    void set_force_restate_accidental(int line, bool force_restate);

private:

    loia::u8 state_[::mu::engraving::max_acc_state] = {}; // (0 -- 4) | TIE_CONTEXT
    loia::Array<bool, ::mu::engraving::max_acc_state> force_restate_accidental_;
};

struct Interval;

enum class PreferSharpFlat : char;
extern Interval calculate_interval(Key key1, Key key2);
} // namespace mu::engraving
