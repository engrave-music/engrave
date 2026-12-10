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
#include <loia/box.h>
#include <loia/expected.h>
#include <loia/hash_map.h>
#include <loia/optional.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "continiouselementsbuilder.h"
#include "engraving/dom/measurebase.h"
#include "engraving/dom/stringdata.h"
#include "engraving/engravingerrors.h"
#include "engraving/internal/engravingconfiguration.h"
#include "engraving/types/types.h"
#include "guitarbendimport/guitarbendimporter.h"
#include "importexport/guitarpro/internal/gtp/gp67dombuilder.h"
#include "io/iodevice.h"

namespace mu::engraving {
struct Chord;
struct ChordRest;
struct Drumset;
struct Instrument;
struct LetRing;
struct Measure;
struct Note;
struct PalmMute;
struct Score;
struct Segment;
struct Tuplet;
struct Vibrato;
struct Volta;
struct MasterScore;
struct Ottava;
struct Hairpin;
struct Bend;
struct Slur;
} // namespace mu::engraving

namespace mu::iex::guitarpro {
inline constexpr int gp_max_lyric_lines = 5;
inline constexpr int gp_max_track_number = 32;
inline constexpr int gp_max_string_number = 7;
inline constexpr int gp_default_percussion_channel = 9;
inline constexpr int gp_invalid_keysig = 127;
inline constexpr int gp_volta_binary = 1;
inline constexpr int gp_volta_flags = 2;

mu::engraving::Err import_gtp(mu::engraving::MasterScore *score, muse::io::IODevice *io, bool experimental);

enum class Repeat : char;

struct GpTrack {
    int patch;
    loia::u8 volume, pan, chorus, reverb, phase, tremolo;
};

struct GPVolta {
    int volta_type;
    loia::Vec<int> volta_info;
};

/* How the fermatas are represented in Guitar Pro is two integers, the
 * first is an index value and the second is the time division that
 * index value refers to, and they are givin with respect to a
 * measure. Time division 0 means a minim, 1 is a crotchet, 2 is a
 * quaver and so on, with the index (counting from 0) referring to how
 * many time divisions occur before the fermata. These numbers are
 * separated in GP6 with a '/' character. For example, a note
 * occurring on the third beat of a measure in a 4/4 bar would be
 * represented as 2/1.
 */

struct GPFermata {
    int index;
    int time_division;
    loia::String type;
};

struct GPLyrics {
    loia::Vec<loia::String> lyrics;
    loia::Vec<mu::engraving::Segment *> segments;
    loia::Vec<loia::usize> lyric_pos;
    loia::usize from_beat = 0;
    loia::usize beat_counter_value = 0;
    loia::usize lyric_track = 0;
};

struct GpBar {
    mu::engraving::Fraction timesig = mu::engraving::Fraction(4, 4);
    bool free_time = false;
    int keysig = ::mu::iex::guitarpro::gp_invalid_keysig;
    loia::String marker;
    mu::engraving::BarLineType bar_line = mu::engraving::BarLineType::NORMAL;
    mu::engraving::Repeat repeat_flags = mu::engraving::Repeat::NONE;
    int repeats = 2;
    GPVolta volta;
    loia::String direction;
    loia::String direction_style;
    loia::String section[2];
    loia::Vec<loia::String> directions;
};

//---------------------------------------------------------
//   GuitarPro
//---------------------------------------------------------

struct GuitarPro {
    mu::engraving::EngravingConfiguration *engraving_configuration() const;

protected:

    using staff_idx_t = mu::engraving::staff_idx_t;
    using track_idx_t = mu::engraving::track_idx_t;
    using Fraction = mu::engraving::Fraction;
    using Measure = mu::engraving::Measure;
    using ChordRest = mu::engraving::ChordRest;
    using Chord = mu::engraving::Chord;
    using Note = mu::engraving::Note;

    enum class TabImportOption { STANDARD = 1, TAB = 2, BOTH = 3 };

    struct GPProperties {
        loia::Vec<TabImportOption> parts_import_options;
    };

    struct ReadNoteResult {
        bool slur = false;
        bool hammer_on_pull_off = false;
        bool let_ring = false;
        bool palm_mute = false;
        bool trill = false;
        bool vibrato = false;

        /// harmonic marks
        bool harmonic_artificial = false;
        bool harmonic_pinch = false;
        bool harmonic_tap = false;
        bool harmonic_semi = false;
    };

    GPProperties properties_;

    loia::Vec<Note *> slide_list; //list of start slide notes

    // note effect bit masks
    static const loia::u8 effect_bend = 0x1;
    static const loia::u8 effect_staccato = 0x1;
    static const loia::u8 effect_hammer = 0x2;
    static const loia::u8 effect_palm_mute = 0x2;
    static const loia::u8 effect_tremolo = 0x4;
    static const loia::u8 effect_let_ring = 0x8;
    static const loia::u8 effect_slide_old = 0x4;
    static const loia::u8 effect_slide = 0x8;
    static const loia::u8 effect_grace = 0x10;
    static const loia::u8 effect_artificial_harmonic = 0x10;
    static const loia::u8 effect_trill = 0x20;
    static const loia::u8 effect_ghost = 0x01;
    static const loia::u8 effect_vibrato = 0x40;

    // arpeggio direction masks
    static const loia::u8 arpeggio_up = 0xa;
    static const loia::u8 arpeggio_down = 0x2;

    // note bit masks
    static const loia::u8 note_ghost = 0x04;       // 2
    static const loia::u8 note_dead = 0x20;        //5
    static const loia::u8 note_dynamic = 0x10;     // 4
    static const loia::u8 note_fret = 0x20;        //5
    static const loia::u8 note_fingering = 0x80;   //7
    static const loia::u8 note_marcato = 0x02;     //1
    static const loia::u8 note_sforzato = 0x40;    //6
    static const loia::u8 note_slur = 0x8;         //3
    static const loia::u8 note_appogiatura = 0x02; //1

    // beat bit masks
    static const loia::u8 beat_rasgueado = 0x01;
    static const loia::u8 beat_vibrato_tremolo = 0x02;
    static const loia::u8 beat_fade = 0x10;
    static const loia::u8 beat_effect = 0x20;
    static const loia::u8 beat_tremolo = 0x04;
    static const loia::u8 beat_arpeggio = 0x40;
    static const loia::u8 beat_stroke_dir = 0x02;
    static const loia::u8 beat_dotted = 0x01;
    static const loia::u8 beat_pause = 0x40;
    static const loia::u8 beat_tuplet = 0x20;
    static const loia::u8 beat_lyrics = 0x4;
    static const loia::u8 beat_effects_value = 0x8;
    static const loia::u8 beat_mix_change = 0x10;
    static const loia::u8 beat_chord = 0x2;

    // score bit masks
    static const loia::u8 score_timesig_numerator = 0x1;
    static const loia::u8 score_timesig_denominator = 0x2;
    static const loia::u8 score_repeat_start = 0x4;
    static const loia::u8 score_repeat_end = 0x8;
    static const loia::u8 score_marker = 0x20;
    static const loia::u8 score_volta = 0x10;
    static const loia::u8 score_keysig = 0x40;
    static const loia::u8 score_double_bar = 0x80;

    // slide kinds
    static const int shift_slide = 1;
    static const int legato_slide = 2;
    static const int slide_out_down = 4;
    static const int slide_out_up = 8;
    static const int slide_in_above = 16;
    static const int slide_in_below = 32;

    // harmonic mark types
    static const int harmonic_mark_natural = 1;
    static const int harmonic_mark_artificial = 2;
    static const int harmonic_mark_tap = 3;
    static const int harmonic_mark_pinch = 4;
    static const int harmonic_mark_semi = 5;

    static const int max_pitch = 127;
    static const char *const errmsg[];
    int version = 0;
    int key = 0;

    mu::engraving::Segment *last_segment = nullptr;
    Measure *last_measure = nullptr;
    int last_tempo = -1;

    loia::Vec<mu::engraving::Ottava *> ottava;   /// will be removed
    mu::engraving::Hairpin **hairpins = nullptr; /// will be removed
    mu::engraving::MasterScore *score = nullptr;
    muse::io::IODevice *f = nullptr;
    int cur_pos = 0;
    int previous_tempo = -1;
    loia::Vec<int> previous_dynamic_by_track;
    constexpr static int invalid_dynamic = -1;
    constexpr static int default_dynamic = 0;
    int tempo = -1;
    loia::HashMap<int, int> slides;

    GPLyrics gp_lyrics;
    int slide = 0;
    int volta_sequence = 0;
    loia::Vec<mu::engraving::Slur *> slurs;
    loia::Optional<loia::String> read_error_;

    void set_read_error(loia::StrView msg);
    void skip(loia::i64 len);
    void read(void *p, loia::i64 len);
    loia::u8 read_u_int8();
    int read_char();
    loia::String read_pascal_string(int);

    loia::String read_word_pascal_string();
    loia::String read_byte_pascal_string();
    int read_int();
    loia::String read_delphi_string();
    void read_volta(GPVolta *, Measure *);
    void read_bend(Note *);
    loia::Vec<mu::engraving::PitchValue> read_bend_data_from_file();
    void create_bend(Note *note, loia::Vec<mu::engraving::PitchValue> &bend_data);
    virtual bool read_mix_change(Measure *measure);
    virtual int read_beat_effects(int track, mu::engraving::Segment *) = 0;
    void read_lyrics();
    void read_channels();
    void set_tuplet(mu::engraving::Tuplet *tuplet, int tuple);
    void setup_tuplet_style(mu::engraving::Tuplet *tuplet);
    Fraction len2fraction(int len);
    void add_dynamic(Note *, int d);
    void create_measures();
    void apply_beat_effects(mu::engraving::Chord *, int input_beat_effects, bool &has_vibrato_left_hand, bool &has_vibrato_w_trem_bar);
    void read_tremolo_bar(int track, mu::engraving::Segment *);
    void read_chord(mu::engraving::Segment *seg, int track, int num_strings, loia::String name, bool gp_header);
    void rests_for_empty_beats(mu::engraving::Segment *seg, Measure *measure, ChordRest *cr, Fraction &l, int track, const Fraction &tick);
    void create_slur(bool has_slur, staff_idx_t staff_idx, ChordRest *cr);
    void create_slide(int slide, ChordRest *cr, int staff_idx, Note *note = nullptr);
    /// GP4 and GP5 store a shift or legato slide on its start note only. It ends on the note on
    /// the same string in one of the next max_chords chords of the start's track; rests and
    /// barlines in between do not stop it.
    static Note *slide_end_note(const Note &start, loia::usize max_chords);
    void add_text_to_note(loia::String text, Note *note);
    void add_text_articulation(Note *note, mu::engraving::ArticulationTextType type);
    void add_palm_mute(ChordRest *cr, bool has_palm_mute);
    void add_let_ring(ChordRest *cr, bool has_palm_mute);
    void add_trill(ChordRest *cr, bool has_trill);
    void add_hammer_on_pull_off(ChordRest *cr, bool has_hammer_on_pull_off);
    void add_rasgueado(ChordRest *cr, bool has_rasgueado);
    void add_vibrato_left_hand(ChordRest *cr, bool has_vibrato_left_hand);
    void add_vibrato_w_trem_bar(ChordRest *cr, bool has_vibrato_w_trem_bar);
    void add_harmonic_marks(ChordRest *cr, bool has_harmonic_artificial, bool has_harmonic_pinch, bool has_harmonic_tap,
                            bool has_harmonic_semi);
    void add_tap(Chord *);
    void add_slap(Note *);
    void add_pop(Note *);
    bool create_tuning_string(int strings, int tuning[]); // returns useFlats

    virtual inline loia::Optional<loia::Box<GP67DomBuilder>> create_gp_dom_builder() const { return loia::nullopt; }

    [[nodiscard]] bool init_dynamics(loia::usize staves_num);
    void add_tunings();

public:
    loia::Vec<loia::String> tunings;

    void set_tempo(int n, Measure *measure);
    loia::String title, subtitle, artist, album, composer, poet;
    loia::Vec<loia::String> comments;
    loia::Array<GpTrack, ::mu::iex::guitarpro::gp_max_track_number * 2> channel_defaults;
    loia::usize staves = 0;
    loia::usize measures = 0;
    loia::Vec<GpBar> bars;
    loia::Optional<loia::Box<ContiniousElementsBuilder>> continious_elements_builder_;
    loia::Optional<loia::Box<GuitarBendImporter>> guitar_bend_importer_;

    enum class GuitarProError : char { GP_NO_ERROR, GP_UNKNOWN_FORMAT, GP_EOF, GP_BAD_NUMBER_OF_STRINGS };

    GuitarPro(mu::engraving::MasterScore *, int v);

    virtual inline ~GuitarPro() {}

    virtual bool read(muse::io::IODevice *) = 0;

    inline bool has_read_error() const { return read_error_.has_value(); }

    inline const loia::Optional<loia::String> &read_error() const { return read_error_; }

    inline loia::String error(GuitarProError n) const { return muse::text_ops::from_utf8(errmsg[int(n)]); }
};

//---------------------------------------------------------
//   GuitarPro1
//---------------------------------------------------------

struct GuitarPro1 : GuitarPro {
protected:
    ReadNoteResult read_note(int string, mu::engraving::Note *note);
    int read_beat_effects(int track, mu::engraving::Segment *) override;

public:
    inline GuitarPro1(mu::engraving::MasterScore *s, int v) : GuitarPro(s, v) {}

    bool read(muse::io::IODevice *) override;
};

//---------------------------------------------------------
//   GuitarPro2
//---------------------------------------------------------

struct GuitarPro2 : GuitarPro1 {
    inline GuitarPro2(mu::engraving::MasterScore *s, int v) : GuitarPro1(s, v) {}

    bool read(muse::io::IODevice *) override;
};

//---------------------------------------------------------
//   GuitarPro3
//---------------------------------------------------------

struct GuitarPro3 : GuitarPro1 {
private:
    int read_beat_effects(int track, mu::engraving::Segment *segment) override;

public:
    inline GuitarPro3(mu::engraving::MasterScore *s, int v) : GuitarPro1(s, v) {}

    bool read(muse::io::IODevice *) override;
};

//---------------------------------------------------------
//   GuitarPro4
//---------------------------------------------------------

struct GuitarPro4 : GuitarPro {
private:
    loia::Vec<int> cur_dynam;
    loia::Vec<int> tuple_kind;
    void read_info();
    ReadNoteResult read_note(int string, int staff_idx, Note *note);
    int read_beat_effects(int track, mu::engraving::Segment *segment) override;
    bool read_mix_change(mu::engraving::Measure *measure) override;
    int convert_g_p4_slide_num(int slide);

public:
    inline GuitarPro4(mu::engraving::MasterScore *s, int v) : GuitarPro(s, v) {}

    bool read(muse::io::IODevice *) override;
};

//---------------------------------------------------------
//   GuitarPro5
//---------------------------------------------------------

struct GuitarPro5 : GuitarPro {
private:
    loia::HashMap<loia::Pair<int, int>, bool> dead_end;
    int beat_counter_value{0};
    loia::HashMap<mu::engraving::Chord *, mu::engraving::TremoloType> tremolos_in_chords_; // for adding tremolo for tied notes
    loia::HashMap<Note *, Note *> harmonic_notes_;                                         // for adding ties for harmonic notes
    bool current_beat_has_rasgueado_ = false;
    loia::HashSet<ChordRest *> let_ring_for_chords_; // fixing gp5 bug with no storing let ring for tied notes
    loia::Vec<loia::Pair<Note *, Note *>> glissando_note_pairs_;

    void read_info();
    void read_page_setup();
    int read_beat_effects(int track, mu::engraving::Segment *segment) override;
    ReadNoteResult read_note(int string, Note *note);
    bool read_mix_change(Measure *measure) override;
    void read_measure(Measure *measure, int staff_idx, mu::engraving::Tuplet *[], bool mix_change);
    bool read_tracks();
    void read_measures(int starting_tempo);
    Fraction read_beat(const Fraction &tick, int voice, Measure *measure, int staff_idx, mu::engraving::Tuplet **tuplets, bool mix_change);
    ReadNoteResult read_note_effects(Note *);
    float natural_harmonic_from_fret(int fret);
    void add_glissandos();

public:
    inline GuitarPro5(mu::engraving::MasterScore *s, int v) : GuitarPro(s, v) {}

    bool read(muse::io::IODevice *) override;
};

//---------------------------------------------------------
//   GuitarPro6
//---------------------------------------------------------

struct GuitarPro6 : GuitarPro {
private:
    // an integer stored in the header indicating that the file is not compressed (BCFS).
    const int gpx_header_uncompressed = 1397113666;
    // an integer stored in the header indicating that the file is not compressed (BCFZ).
    const int gpx_header_compressed = 1514554178;
    int position = 0;
    // a constant storing the amount of bits per byte
    const int bits_in_byte = 8;
    bool gpx_eof_ = false;

    loia::Expected<void, loia::String> parse_file(loia::StrView filename, loia::Vec<loia::u8> *data);

    loia::Optional<int> try_read_bit(loia::Vec<loia::u8> *buffer);
    loia::Expected<loia::Vec<loia::u8>, loia::String> get_bytes(loia::Vec<loia::u8> *buffer, int offset, int length);
    loia::Expected<void, loia::String> read_gpx(loia::Vec<loia::u8> *buffer);
    loia::Expected<void, loia::String> read_gpx(loia::Vec<loia::u8> *buffer, int depth);
    loia::Expected<int, loia::String> read_integer(loia::Vec<loia::u8> *buffer, int offset);
    loia::Expected<loia::Vec<loia::u8>, loia::String> read_string(loia::Vec<loia::u8> *buffer, int offset, int length);
    loia::Optional<int> try_read_bits(loia::Vec<loia::u8> *buffer, int bits_to_read);
    loia::Optional<int> try_read_bits_reversed(loia::Vec<loia::u8> *buffer, int bits_to_read);
    void read_drum_note(Note *note, int element, int variation);
    void make_tie(Note *note);

    inline int read_beat_effects(int /*track*/, mu::engraving::Segment *) override { return 0; }

    loia::HashMap<loia::Pair<int, int>, Note *> slide_map;

protected:
    bool gpif_read_ = false;
    const static loia::HashMap<loia::String, loia::String> instrument_mapping;
    void read_gpif(loia::Vec<loia::u8> *data);

    virtual loia::Optional<loia::Box<GP67DomBuilder>> create_gp_dom_builder() const override;

public:
    inline GuitarPro6(mu::engraving::MasterScore *s) : GuitarPro(s, 6) {}

    inline GuitarPro6(mu::engraving::MasterScore *s, int v) : GuitarPro(s, v) {}

    bool read(muse::io::IODevice *) override;
};

struct GuitarPro7 : GuitarPro6 {
private:
    virtual loia::Optional<loia::Box<GP67DomBuilder>> create_gp_dom_builder() const override;

public:
    inline GuitarPro7(mu::engraving::MasterScore *s) : GuitarPro6(s, 7) {}

    bool read(muse::io::IODevice *) override;
    GPProperties read_properties(loia::Vec<loia::u8> *data);
};
} // namespace mu::iex::guitarpro
