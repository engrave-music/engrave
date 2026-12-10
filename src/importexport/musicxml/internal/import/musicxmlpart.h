/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2024 MuseScore Limited and others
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

#include <loia/btree.h>
#include <loia/flat_set.h>
#include <loia/string.h>
#include <loia/vec.h>

#include "../shared/musicxmltypes.h"
#include "musicxmlvoicedesc.h"

namespace mu::iex::musicxml {
struct MusicXmlOctaveShiftList : loia::BTreeMap<engraving::Fraction, int> {
    inline MusicXmlOctaveShiftList() {}

    int octave_shift(const engraving::Fraction f) const;
    void add_octave_shift(const int shift, const engraving::Fraction f);
    void calc_octave_shift_shifts();
};

struct MusicXmlPart {
    MusicXmlPart(loia::String id = {}, loia::String name = {});
    void add_measure_number_and_duration(loia::String measure_number, engraving::Fraction measure_duration);

    inline loia::String get_id() const { return id_; }

    loia::String to_string() const;
    VoiceList voicelist; // the voice map information TODO: make private
    engraving::Fraction measure_duration(loia::usize i) const;

    inline loia::usize n_measures() const { return measure_durations_.size(); }

    MusicXmlInstrList instr_list;   // TODO: make private
    MusicXmlIntervalList intervals; ///< Transpositions
    engraving::Interval interval(const engraving::Fraction f) const;
    int octave_shift(const engraving::staff_idx_t staff, const engraving::Fraction f) const;
    void add_octave_shift(const engraving::staff_idx_t staff, const int shift, const engraving::Fraction f);
    void calc_octave_shifts();

    inline void set_name(loia::String nm) { name_ = nm; }

    inline loia::String get_name() const { return name_; }

    inline void set_print_name(const bool b) { print_name_ = b; }

    inline bool get_print_name() const { return print_name_; }

    inline void set_abbr(loia::String ab) { abbr_ = ab; }

    inline loia::String get_abbr() const { return abbr_; }

    inline void set_print_abbr(const bool b) { print_abbr_ = b; }

    inline bool get_print_abbr() const { return print_abbr_; }

    inline loia::FlatMap<int, int> staff_number_to_index() const { return staff_number_to_index_; }

    int staff_number_to_index(const int staff_number) const;

    inline void insert_staff_number_to_index(const int staff_number, const int staff_index) {
        staff_number_to_index_.insert({staff_number, staff_index});
    }

    inline LyricNumberHandler &lyric_number_handler() { return lyric_number_handler_; }

    inline const LyricNumberHandler &lyric_number_handler() const { return lyric_number_handler_; }

    void set_max_staff(const int staff);

    inline int max_staff() const { return max_staff_; }

    bool is_vocal_staff() const;
    bool is_percussion_staff() const;

    inline void has_lyrics(bool b) { has_lyrics_ = b; }
private:
    loia::String id_;
    loia::String name_;
    bool print_name_ = true;
    loia::String abbr_;
    bool print_abbr_ = true;
    loia::Vec<loia::String> measure_numbers_;          // MusicXML measure number attribute
    loia::Vec<engraving::Fraction> measure_durations_; // duration in fraction for every measure
    loia::Vec<MusicXmlOctaveShiftList> octave_shifts_; // octave shift list for every staff
    LyricNumberHandler lyric_number_handler_;
    int max_staff_ = -1; // maximum staff value found (0 based), -1 = none
    bool has_lyrics_ = false;
    loia::FlatMap<int, int> staff_number_to_index_; // Mapping from staff number to index in staff list.
    // Only for when staves are discarded in MusicXmlParserPass1::attributes.
};
} // namespace mu::iex::musicxml
