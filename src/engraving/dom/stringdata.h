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

#include <loia/flat_set.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "../types/fraction.h"
#include "../types/types.h"

namespace mu::engraving {
struct Chord;
struct Note;

struct Staff;

//---------------------------------------------------------
//   StringData
//---------------------------------------------------------

// defines the string of an instrument
struct InstrString {
    inline InstrString(int p = 0, bool o = false, int s = 0) : pitch(p), open(o), start_fret(s) {}

    int pitch = 0;      // the pitch of the string
    bool open = false;  // true: string is open | false: string is fretted
    int start_fret = 0; // banjo 5th string starts on 5th fret
    bool use_flat = false;

    inline bool operator==(const InstrString &d) const noexcept { return d.pitch == pitch && d.open == open; }
};

struct StringData {
    inline StringData() {}

    StringData(int num_frets, int num_strings, int strings[], bool use_flats = false);
    StringData(int num_frets, loia::Vec<InstrString> &strings);

    bool is_null() const;

    void set(const StringData &src);
    bool convert_pitch(int pitch, int pitch_offset, int *string, int *fret, const CapoParams &capo = {}) const;
    bool convert_pitch(int pitch, const Staff *staff, int *string, int *fret) const;
    bool convert_pitch(int pitch, const Staff *staff, const Fraction &tick, int *string, int *fret) const;
    int fret(int pitch, int string, const Staff *staff) const;
    int fret(int pitch, int string, const Staff *staff, const Fraction &tick) const;
    void fret_chords(Chord *chord) const;
    int get_pitch(int string, int fret, int pitch_offset) const;
    int get_pitch(int string, int fret, const Staff *staff) const;
    int get_pitch(int string, int fret, const Staff *staff, const Fraction &tick) const;
    static int pitch_offset_at(const Staff *staff);
    static int pitch_offset_at(const Staff *staff, const Fraction &tick);
    static int pitch_offset_at(const Staff *staff, const Fraction &tick, int string);

    inline loia::usize strings() const { return string_table_.size(); }

    int fretted_strings() const;

    inline const loia::Vec<InstrString> &string_list() const { return string_table_; }

    inline loia::Vec<InstrString> &string_list() { return string_table_; }

    inline int frets() const { return frets_; }

    inline void set_frets(int val) { frets_ = val; }

    inline bool operator==(const StringData &d) const noexcept { return d.frets_ == frets_ && d.string_table_ == string_table_; }

    void config_banjo5th_string();
    int adjust_banjo5th_fret(int fret) const;
    bool is_five_string_banjo() const;

    inline bool use_flats() const { return use_flats_; }

private:

    int fret(int pitch, int string, int pitch_offset) const;
    void sort_chord_notes(loia::FlatMap<int, Note *> &sorted_notes, const Chord *chord, int *count) const;
    void sort_chord_notes_use_same_string(const Chord *chord) const;
    bool has_pending_pitch_change(const Chord *chord) const;
    void update_frets_on_same_strings(const Chord *chord) const;
    void prefer_bass_string_for_negative_fret(const Chord *chord) const;
    void reassign_negative_fret_notes(const Chord *chord) const;
    bool try_resolve_string_conflict_with_out_of_range_fret(const Note *note, int num_strings, loia::Vec<int> &b_used, int &n_new_string,
                                                            int &n_new_fret) const;

    loia::Vec<InstrString> string_table_; // no strings by default
    int frets_ = 0;

    static bool b_fretting;
    bool use_flats_ = false;
};
} // namespace mu::engraving
