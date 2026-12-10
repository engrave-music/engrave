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
#include <loia/string.h>

#include "engraving/dom/interval.h"
#include "engraving/types/types.h"

namespace mu::engraving {
struct Arpeggio;
} // namespace mu::engraving

namespace mu::iex::musicxml {
inline const int max_number_level = 16; // maximum number of overlapping MusicXML objects

enum class MusicXmlExporterSoftware : char { DOLET6, DOLET8, DORICO, FINALE, NOTEFLIGHT, SIBELIUS, OTHER };

//---------------------------------------------------------
//   MusicXmlStartStop
//---------------------------------------------------------

enum class MusicXmlStartStop : char { NONE, START, STOP };

struct MusicXmlArpeggioDesc {
    engraving::Arpeggio *arp;
    int no;

    inline MusicXmlArpeggioDesc(engraving::Arpeggio *arp, int no) : arp(arp), no(no) {}
};

typedef loia::BTreeMultiMap<int, MusicXmlArpeggioDesc> ArpeggioMap;

//---------------------------------------------------------
//   MusicXmlInstrument
//---------------------------------------------------------

/**
 A single instrument in a MusicXML part.
 Used for both a drum part and a (non-drum) multi-instrument part
 */

struct MusicXmlInstrument {
    int unpitched;                     // midi-unpitched read from MusicXML
    loia::String name;                 // instrument-name read from MusicXML
    loia::String sound;                // instrument-sound read from MusicXML
    loia::String virt_lib;             // virtual-library read from MusicXML
    loia::String virt_name;            // virtual-name read from MusicXML
    int midi_channel;                  // midi-channel read from MusicXML
    int midi_port;                     // port read from MusicXML
    int midi_program;                  // midi-program read from MusicXML
    int midi_volume;                   // volume read from MusicXML
    int midi_pan;                      // pan value read from MusicXML
    engraving::NoteHeadGroup notehead; // notehead symbol set
    int line = 0;                      // place notehead onto this line
    engraving::DirectionV stem_direction;

    loia::String to_string() const;

    inline MusicXmlInstrument()
        : unpitched(-1), name(), midi_channel(-1), midi_port(-1), midi_program(-1), midi_volume(100), midi_pan(63),
          notehead(engraving::NoteHeadGroup::HEAD_INVALID), line(0), stem_direction(engraving::DirectionV::AUTO) {}

    inline MusicXmlInstrument(loia::String s)
        : unpitched(-1), name(s), midi_channel(-1), midi_port(-1), midi_program(-1), midi_volume(100), midi_pan(63),
          notehead(engraving::NoteHeadGroup::HEAD_NORMAL), line(0), stem_direction(engraving::DirectionV::AUTO) {}
};

typedef loia::BTreeMap<loia::String, MusicXmlInstrument> MusicXmlInstruments;

struct MusicXmlIntervalList : loia::BTreeMap<engraving::Fraction, engraving::Interval> {
    inline MusicXmlIntervalList() {}

    engraving::Interval interval(const engraving::Fraction f) const;
};

struct MusicXmlInstrList : loia::BTreeMap<engraving::Fraction, loia::String> {
    inline MusicXmlInstrList() {}

    const loia::String instrument(const engraving::Fraction f) const;
    void set_instrument(const loia::String instr, const engraving::Fraction f);
};

struct LyricNumberHandler {
    inline LyricNumberHandler() {}

    void add_number(const loia::String &number);
    loia::String to_string() const;
    int get_lyric_no(const loia::String &number) const;
    void determine_lyric_nos();
private:
    loia::BTreeMap<loia::String, int> number_to_no_;
};
} // namespace mu::iex::musicxml
