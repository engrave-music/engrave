// SPDX-License-Identifier: GPL-3.0-only
// MuseScore-Studio-CLA-applies
// Copyright (C) 2021-2024 MuseScore Limited and others
module engrave.iex.musicxml:common;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import engrave.engraving.dom;
import engrave.engraving.rw;

namespace engrave::io::musicxml {
inline const int max_number_level = 16; // maximum number of overlapping MusicXML objects

enum class MusicXmlExporterSoftware : char { DOLET6, DOLET8, DORICO, FINALE, NOTEFLIGHT, SIBELIUS, OTHER };

//---------------------------------------------------------
//   MusicXmlStartStop
//---------------------------------------------------------

enum class MusicXmlStartStop : char { NONE, START, STOP };

struct MusicXmlArpeggioDesc {
    engrave::score::Arpeggio *arp;
    int no;

    inline MusicXmlArpeggioDesc(engrave::score::Arpeggio *arp, int no) : arp(arp), no(no) {}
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
    int unpitched;                          // midi-unpitched read from MusicXML
    loia::String name;                      // instrument-name read from MusicXML
    loia::String sound;                     // instrument-sound read from MusicXML
    loia::String virt_lib;                  // virtual-library read from MusicXML
    loia::String virt_name;                 // virtual-name read from MusicXML
    int midi_channel;                       // midi-channel read from MusicXML
    int midi_port;                          // port read from MusicXML
    int midi_program;                       // midi-program read from MusicXML
    int midi_volume;                        // volume read from MusicXML
    int midi_pan;                           // pan value read from MusicXML
    engrave::score::NoteHeadGroup notehead; // notehead symbol set
    int line = 0;                           // place notehead onto this line
    engrave::score::DirectionV stem_direction;

    loia::String to_string() const;

    inline MusicXmlInstrument()
        : unpitched(-1), name(), midi_channel(-1), midi_port(-1), midi_program(-1), midi_volume(100), midi_pan(63),
          notehead(engrave::score::NoteHeadGroup::HEAD_INVALID), line(0), stem_direction(engrave::score::DirectionV::AUTO) {}

    inline MusicXmlInstrument(loia::String s)
        : unpitched(-1), name(s), midi_channel(-1), midi_port(-1), midi_program(-1), midi_volume(100), midi_pan(63),
          notehead(engrave::score::NoteHeadGroup::HEAD_NORMAL), line(0), stem_direction(engrave::score::DirectionV::AUTO) {}
};

typedef loia::BTreeMap<loia::String, MusicXmlInstrument> MusicXmlInstruments;

struct MusicXmlIntervalList : loia::BTreeMap<engrave::score::Fraction, engrave::score::Interval> {
    inline MusicXmlIntervalList() {}

    engrave::score::Interval interval(const engrave::score::Fraction f) const;
};

struct MusicXmlInstrList : loia::BTreeMap<engrave::score::Fraction, loia::String> {
    inline MusicXmlInstrList() {}

    const loia::String instrument(const engrave::score::Fraction f) const;
    void set_instrument(const loia::String instr, const engrave::score::Fraction f);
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

struct MusicXmlLogger {
    enum class Level : char { MXML_TRACE, MXML_INFO, MXML_ERROR };

    inline MusicXmlLogger() {}

    void log_debug_trace(const loia::String &trace, const engrave::base::XmlStreamReader *xmlreader = 0);
    void log_debug_info(const loia::String &info, const engrave::base::XmlStreamReader *xmlreader = 0);
    void log_error(const loia::String &error, const engrave::base::XmlStreamReader *xmlreader = 0);

    inline void set_logging_level(const Level level) { level_ = level; }
private:
    Level level_ = Level::MXML_INFO;
};

//---------------------------------------------------------
//   MusicXmlSupport -- MusicXML import support functions
//---------------------------------------------------------

struct MusicXmlSupport {
    static int string_to_int(const loia::String &s, bool *ok);
    static engrave::score::Fraction note_type_to_fraction(const loia::String &type);
    static engrave::score::Fraction calculate_fraction(const loia::String &type, int dots, int normal_notes, int actual_notes);
};

extern loia::String acc_sym_id2_music_xml_string(const engrave::score::SymId id);
extern loia::String acc_sym_id2_smufl_music_xml_string(const engrave::score::SymId id);
extern loia::String accidental_type2_music_xml_string(const engrave::score::AccidentalType type);
extern loia::String accidental_type2_smufl_music_xml_string(const engrave::score::AccidentalType type);
extern engrave::score::AccidentalType music_xml_string2accidental_type(const loia::String mxml_name, const loia::String smufl);
extern loia::String music_xml_accidental_text_to_char(const loia::String mxml_name);
extern engrave::score::SymId music_xml_string2acc_sym_id(const loia::String mxml_name, const loia::String smufl = {});
extern engrave::score::AccidentalType microtonal_guess(double val);
extern bool is_laissez_vibrer(const engrave::score::SymId id);

extern loia::String error_string_with_location(loia::i64 byte_offset, const loia::String &error);
extern loia::String check_at_end_element(const engrave::base::XmlStreamReader &e, const loia::String &exp_name);

extern loia::String harmony_xml_function(const engrave::score::HarmonyInfo *info, const engrave::score::Harmony *h);
extern loia::String harmony_xml_function(const engrave::score::HarmonyInfo *info, const engrave::score::Harmony *h, engrave::score::Key k);
extern loia::String harmony_xml_kind(const engrave::score::HarmonyInfo *h);
extern loia::String harmony_xml_text(const engrave::score::HarmonyInfo *h);
extern loia::String harmony_xml_symbols(const engrave::score::HarmonyInfo *h);
extern loia::String harmony_xml_parens(const engrave::score::HarmonyInfo *h);
extern loia::Vec<loia::String> harmony_xml_degrees(const engrave::score::HarmonyInfo *h);
extern const engrave::score::ChordDescription *harmony_from_xml(engrave::score::HarmonyInfo *info, engrave::score::Score *score,
                                                                const loia::String &kind, const loia::String &kind_text,
                                                                const loia::String &symbols, const loia::String &parens,
                                                                const loia::Vec<engrave::score::HDegree> &dl);
extern void set_harmony_root_tpc_from_function(engrave::score::HarmonyInfo *info, const engrave::score::Harmony *h, const loia::String &s,
                                               engrave::score::Key key);

enum class MusicXmlTupletFlag : char { NONE = 0, STOP_PREVIOUS = 1, START_NEW = 2, ADD_CHORD = 4, STOP_CURRENT = 8 };
typedef engrave::base::Flags<MusicXmlTupletFlag> MusicXmlTupletFlags;

struct MusicXmlTupletState {
    MusicXmlTupletFlags determine_tuplet_action(const engrave::score::Fraction note_duration, const engrave::score::Fraction time_mod,
                                                const MusicXmlStartStop tuplet_start_stop, const engrave::score::TDuration normal_type,
                                                engrave::score::Fraction &missing_previous_duration,
                                                engrave::score::Fraction &missing_current_duration);
    static void determine_tuplet_fraction_and_full_duration(const engrave::score::Fraction duration, engrave::score::Fraction &fraction,
                                                            engrave::score::Fraction &full_duration);
    static engrave::score::Fraction missing_tuplet_duration(const engrave::score::Fraction duration);
private:
    void add_duration_to_tuplet(const engrave::score::Fraction duration, const engrave::score::Fraction time_mod);
    void smallest_type_and_count(const engrave::score::TDuration dur_type, int &type, int &count);
    void match_type_and_count(int &note_type, int &note_count);
    bool is_tuplet_filled(const engrave::score::TDuration normal_type, const engrave::score::Fraction time_mod);

    bool in_tuplet = false;
    bool implicit = false;
    int actual_notes = 1;
    int normal_notes = 1;
    engrave::score::Fraction duration{0, 1};
    int smallest_note_type = 0;  // smallest note type in the tuplet
    int smallest_note_count = 0; // number of smallest notes in the tuplet
};

using MusicXmlTupletStates = loia::SegmentedHashMap<loia::String, MusicXmlTupletState>;

//---------------------------------------------------------
//   VoiceDesc
//---------------------------------------------------------

/**
 The description of a single voice in a MusicXML part.
*/

struct VoiceDesc {
    VoiceDesc();
    void incr_chord_rests(int s);
    int number_chord_rests() const;

    inline int number_chord_rests(int s) const { return (s >= 0 && s < engrave::score::max_staves) ? chord_rests_[s] : 0; }

    int preferred_staff() const; // Determine preferred staff for this voice

    inline void set_staff(int s) {
        if (s >= 0) {
            staff_ = s;
        }
    }

    inline int staff() const { return staff_; }

    inline void set_voice(int v) {
        if (v >= 0) {
            voice_ = v;
        }
    }

    inline int voice() const { return voice_; }

    inline void set_voice(int s, int v) {
        if (s >= 0 && s < engrave::score::max_staves) {
            voices_[s] = v;
        }
    }

    inline int voice(int s) const { return (s >= 0 && s < engrave::score::max_staves) ? voices_[s] : -1; }

    inline void set_overlap(bool b) { overlaps_ = b; }

    inline bool overlaps() const { return overlaps_; }

    inline void set_staff_alloc(int s, int i) {
        if (s >= 0 && s < engrave::score::max_staves) {
            staff_alloc_[s] = i;
        }
    }

    inline int staff_alloc(int s) const { return (s >= 0 && s < engrave::score::max_staves) ? staff_alloc_[s] : -1; }

    loia::String to_string() const;
private:
    int chord_rests_[engrave::score::max_staves]; // The number of chordrests on each MusicXML staff
    int staff_;                                   // The MuseScore staff allocated
    int voice_;                                   // The MuseScore voice allocated
    bool overlaps_;                               // This voice contains active notes in multiple staves at the same time
    int staff_alloc_
        [engrave::score::max_staves]; // For overlapping voices: voice is allocated on these staves (note: -2=unalloc -1=undef 1=alloc)
    int voices_[engrave::score::max_staves]; // For every voice allocated on the staff, the voice number
};

typedef loia::BTreeMap<int, VoiceDesc> VoiceList;
} // namespace engrave::io::musicxml
