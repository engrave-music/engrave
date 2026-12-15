// SPDX-License-Identifier: GPL-3.0-only
// MuseScore-Studio-CLA-applies
// Copyright (C) 2021-2024 MuseScore Limited and others
module engrave.iex.musicxml:pass2;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import engrave.engraving.dom;
import engrave.engraving.rw;
import :config;
import :common;
import :pass1;

namespace engrave::io::musicxml {
//---------------------------------------------------------
//   support enums / structs / classes
//---------------------------------------------------------

// One nonempty container, or one existing word-inferred marking. Text contains
// escaped literals and symbol-table-generated markup only; no private metadata.
struct MusicXmlDynamic {
    loia::String text;
    // Escaped literal text with markup-looking content must not be parsed as
    // dynamic symbols. Ranges exist only while importing, not in the score.
    loia::Vec<loia::Pair<loia::usize, loia::usize>> protected_literal_ranges;
    engrave::score::Color color;
    loia::String placement;
    loia::String enclosure;
    bool has_total_y = false;
    double total_y = 0.0;
};

using GraceChordList = loia::Vec<engrave::score::Chord *>;
using FiguredBassList = loia::Vec<engrave::score::FiguredBass *>;
using Tuplets = loia::BTreeMap<loia::String, engrave::score::Tuplet *>;
using Beams = loia::BTreeMap<loia::String, engrave::score::Beam *>;

//---------------------------------------------------------
//   MusicXmlSlash
//---------------------------------------------------------

enum class MusicXmlSlash : unsigned char { NONE, RHYTHM, SLASH };

//---------------------------------------------------------
//   MusicXmlTupletDesc
//---------------------------------------------------------

/**
 Describe the information extracted from
 a single note/notations/tuplet element.
 */

struct MusicXmlTupletDesc {
    MusicXmlTupletDesc();
    MusicXmlStartStop type;
    engrave::score::DirectionV direction;
    engrave::score::TupletBracketType bracket;
    engrave::score::TupletNumberType shownumber;
};

//---------------------------------------------------------
//   SlurDesc
//---------------------------------------------------------

/**
 The description of Slurs being handled
 */

struct SlurDesc {
    enum class State : unsigned char { NONE, START, STOP };

    inline SlurDesc() : slur_(0), state_(State::NONE) {}

    inline engrave::score::Slur *slur() const { return slur_; }

    inline void start(engrave::score::Slur *slur) {
        slur_ = slur;
        state_ = State::START;
    }

    inline void stop(engrave::score::Slur *slur) {
        slur_ = slur;
        state_ = State::STOP;
    }

    inline bool is_start() const { return state_ == State::START; }

    inline bool is_stop() const { return state_ == State::STOP; }
private:
    engrave::score::Slur *slur_ = nullptr;
    State state_;
};

typedef loia::BTreeMap<engrave::score::SLine *, loia::Pair<int, int>> MusicXmlSpannerMap;

//---------------------------------------------------------
//   MusicXmlSpannerDesc
//---------------------------------------------------------

struct MusicXmlSpannerDesc {
    engrave::score::SLine *sp = nullptr;
    engrave::score::ElementType tp = engrave::score::ElementType::INVALID;
    int nr = 0;

    inline MusicXmlSpannerDesc(engrave::score::SLine *sp, engrave::score::ElementType tp, int nr) : sp(sp), tp(tp), nr(nr) {}

    inline MusicXmlSpannerDesc(engrave::score::ElementType tp, int nr) : sp(0), tp(tp), nr(nr) {}
};

//---------------------------------------------------------
//   MusicXmlExtendedSpannerDesc
//---------------------------------------------------------

struct MusicXmlExtendedSpannerDesc {
    engrave::score::SLine *sp = nullptr;
    engrave::score::Fraction tick2{0, 0};
    engrave::score::track_idx_t track2 = 0;
    bool is_started = false;
    bool is_stopped = false;

    inline MusicXmlExtendedSpannerDesc() {}

    loia::String to_string() const;
};

//---------------------------------------------------------
//   HarmonyDesc
//---------------------------------------------------------

/**
 The description of a chord symbol with or without a fret diagram
 */

struct HarmonyDesc {
    engrave::score::track_idx_t track_;
    bool fret_diagram_visible() const;
    engrave::score::Harmony *harmony_;
    engrave::score::FretDiagram *fret_diagram_;

    const engrave::score::ChordDescription *descr() const;

    inline HarmonyDesc(engrave::score::track_idx_t input_track, engrave::score::Harmony *input_harmony,
                       engrave::score::FretDiagram *fret_diagram)
        : track_(input_track), harmony_(input_harmony), fret_diagram_(fret_diagram) {}

    inline HarmonyDesc() : track_(engrave::base::nidx), harmony_(nullptr), fret_diagram_(nullptr) {}
};

using HarmonyMap = loia::BTreeMultiMap<int, HarmonyDesc>;

//---------------------------------------------------------
//   MusicXmlLyricsExtend
//---------------------------------------------------------

struct MusicXmlLyricsExtend {
    inline MusicXmlLyricsExtend() {}

    void init();
    void add_lyric(engrave::score::Lyrics *const lyric);
    void set_extend(const int verse, const engrave::score::track_idx_t track, const engrave::score::Fraction &tick,
                    const engrave::score::Lyrics *prev_added_lyrics);

private:
    loia::BTreeSet<engrave::score::Lyrics *> lyrics_;
};

struct GraceNoteLyrics {
    engrave::score::Lyrics *lyric = nullptr;
    bool extend = false;
    int no = 0;

    inline GraceNoteLyrics(engrave::score::Lyrics *lyric, bool extend, int no) : lyric(lyric), extend(extend), no(no) {}
};

struct InferredPercInstr {
    int pitch;
    engrave::score::track_idx_t track;
    loia::String name;
    engrave::score::Fraction tick;

    inline InferredPercInstr(int pitch, engrave::score::track_idx_t track, loia::String name, engrave::score::Fraction tick)
        : pitch(pitch), track(track), name(name), tick(tick) {}

    inline InferredPercInstr() : pitch(-1), track(engrave::base::nidx), name(""), tick(engrave::score::Fraction(0, -1)) {}
};

typedef loia::Vec<InferredPercInstr> InferredPercList;

//---------------------------------------------------------
//   MusicXmlParserLyric
//---------------------------------------------------------

struct MusicXmlParserLyric {
    MusicXmlParserLyric(const LyricNumberHandler lyric_number_handler, engrave::base::XmlStreamReader &e, engrave::score::Score *score,
                        const MusicXmlConfiguration &configuration, MusicXmlLogger *logger, bool is_voice_staff);

    inline loia::BTreeSet<engrave::score::Lyrics *> extended_lyrics() const { return extended_lyrics_; }

    inline loia::BTreeMap<int, engrave::score::Lyrics *> numbered_lyrics() const { return numbered_lyrics_; }

    inline loia::Vec<engrave::score::Sticking *> inferred_stickings() const { return inferred_stickings_; }

    void parse(bool visibility = true);
private:
    void skip_log_curr_elem();
    void read_elision(loia::String &formatted_text);
    const LyricNumberHandler lyric_number_handler_;
    engrave::base::XmlStreamReader &e_;
    const engrave::score::Score *score_ = nullptr; // the score
    const MusicXmlConfiguration &configuration_;
    MusicXmlLogger *logger_ = nullptr;                              // Error logger
    loia::BTreeMap<int, engrave::score::Lyrics *> numbered_lyrics_; // lyrics with valid number
    loia::BTreeSet<engrave::score::Lyrics *> extended_lyrics_;      // lyrics with the extend flag set
    loia::Vec<engrave::score::Sticking *> inferred_stickings_;      // stickings with valid number
    double default_y_ = 0.0;
    double relative_y_ = 0.0;
    loia::String placement_;
    loia::String placement() const;

    inline double total_y() const { return default_y_ + relative_y_; }

    inline bool has_total_y() const { return !engrave::base::real_is_null(default_y_) || !engrave::base::real_is_null(relative_y_); }

    bool is_likely_sticking(const loia::String &text, const engrave::score::LyricsSyllabic syllabic, const bool has_extend);
    bool is_voice_staff_ = true;
};

//---------------------------------------------------------
//   Notation
//      Most with text base attributes (font-*, placement)
//---------------------------------------------------------

struct Notation {
    inline Notation(const loia::String &name, const loia::String &parent = {},
                    const engrave::score::SymId &sym_id = engrave::score::SymId::NO_SYM) {
        name_ = name;
        parent_ = parent;
        sym_id_ = sym_id;
    }

    void add_attribute(const loia::String &name, const loia::String &value);
    loia::String attribute(const loia::String &name) const;

    inline const loia::BTreeMap<loia::String, loia::String> &attributes() const { return attributes_; }

    inline loia::String name() const { return name_; }

    inline loia::String parent() const { return parent_; }

    inline void set_sym_id(const engrave::score::SymId &sym_id) { sym_id_ = sym_id; }

    inline engrave::score::SymId sym_id() const { return sym_id_; }

    inline void set_sub_type(const loia::String &sub_type) { sub_type_ = sub_type; }

    inline loia::String sub_type() const { return sub_type_; }

    loia::String print() const;

    inline void set_text(const loia::String &text) { text_ = text; }

    inline loia::String text() const { return text_; }

    inline void set_visible(const bool visible) { visible_ = visible; }

    inline bool visible() const { return visible_; }

    static Notation notation_with_attributes(const loia::String &name,
                                             const loia::Vec<engrave::base::XmlStreamReader::Attribute> &attributes,
                                             const loia::String &parent = {},
                                             const engrave::score::SymId &sym_id = engrave::score::SymId::NO_SYM);
private:
    loia::String name_;
    loia::String parent_;
    engrave::score::SymId sym_id_ = engrave::score::SymId::NO_SYM;
    loia::String sub_type_;
    loia::String text_;
    loia::BTreeMap<loia::String, loia::String> attributes_;
    bool visible_ = true;
};

struct DelayedArpeggio {
    loia::String arpeggio_type_ = "";
    int arpeggio_no_ = 0;

    inline DelayedArpeggio(loia::String arp_type, int no) : arpeggio_type_(arp_type), arpeggio_no_(no) {}

    inline DelayedArpeggio() : arpeggio_type_(loia::String("")), arpeggio_no_(0) {}

    inline void clear() {
        arpeggio_type_ = "";
        arpeggio_no_ = 0;
    }
};

//---------------------------------------------------------
//   MusicXmlDelayedDirectionElement
//---------------------------------------------------------
/**
 Helper class to allow Direction elements to be sorted by _totalY
 before being added to the score.
 */

struct MusicXmlDelayedDirectionElement {
    inline MusicXmlDelayedDirectionElement(double total_y, engrave::score::EngravingItem *element, engrave::score::track_idx_t track,
                                           loia::String placement, engrave::score::Measure *measure, engrave::score::Fraction tick)
        : total_y_(total_y), element_(element), track_(track), placement_(placement), measure_(measure), tick_(tick) {}

    inline double total_y() const { return total_y_; }

    inline engrave::score::EngravingItem *element() const { return element_; }

    inline engrave::score::track_idx_t track() const { return track_; }

    inline const engrave::score::Fraction &tick() const { return tick_; }

    inline const loia::String &placement() const { return placement_; }

    inline engrave::score::Measure *measure() const { return measure_; }

private:
    double total_y_ = 0.0;
    engrave::score::EngravingItem *element_ = nullptr;
    engrave::score::track_idx_t track_ = engrave::base::nidx;
    loia::String placement_;
    engrave::score::Measure *measure_ = nullptr;
    engrave::score::Fraction tick_;
};

//---------------------------------------------------------
//   MusicXmlInferredFingering
//---------------------------------------------------------
/**
 Helper class to allow Direction elements to be reinterpreted as fingerings
 */

struct MusicXmlInferredFingering {
    MusicXmlInferredFingering(double total_y, engrave::score::EngravingItem *element, loia::String &text, engrave::score::track_idx_t track,
                              loia::String placement, engrave::score::Measure *measure, engrave::score::Fraction tick,
                              bool need_use_default_font);

    inline double total_y() const { return total_y_; }

    inline engrave::score::Fraction tick() const { return tick_; }

    inline engrave::score::track_idx_t track() const { return track_; }

    inline loia::Vec<loia::String> fingerings() const { return fingerings_; }

    bool find_and_add_to_notes(engrave::score::Measure *measure);
    MusicXmlDelayedDirectionElement *to_delayed_direction();

private:
    double total_y_;
    engrave::score::EngravingItem *element_;
    loia::String text_;
    loia::Vec<loia::String> fingerings_;
    engrave::score::track_idx_t track_;
    loia::String placement_;
    engrave::score::Measure *measure_;
    engrave::score::Fraction tick_;
    bool need_use_default_font_ = false;

    void round_tick(engrave::score::Measure *measure);
    void add_to_notes(loia::Vec<engrave::score::Note *> &notes) const;
};

using DelayedDirectionsList = loia::Vec<MusicXmlDelayedDirectionElement *>;
using InferredFingeringsList = loia::Vec<MusicXmlInferredFingering *>;
using SlurStack = loia::Array<SlurDesc, ::engrave::io::musicxml::max_number_level>;
using TrillStack = loia::Array<engrave::score::Trill *, ::engrave::io::musicxml::max_number_level>;
using BracketsStack = loia::Array<MusicXmlExtendedSpannerDesc, ::engrave::io::musicxml::max_number_level>;
using OttavasStack = loia::Array<MusicXmlExtendedSpannerDesc, ::engrave::io::musicxml::max_number_level>;
using HairpinsStack = loia::Array<MusicXmlExtendedSpannerDesc, ::engrave::io::musicxml::max_number_level>;
using InferredHairpinsStack = loia::Vec<engrave::score::Hairpin *>;
using InferredTempoLineStack = loia::Vec<engrave::score::GradualTempoChange *>;
using SpannerStack = loia::Array<MusicXmlExtendedSpannerDesc, ::engrave::io::musicxml::max_number_level>;
using SpannerSet = loia::BTreeSet<engrave::score::Spanner *>;
using DelayedArpMap = loia::BTreeMap<int, DelayedArpeggio>;
using SegnoStack = loia::BTreeMap<int, engrave::score::Marker *>;
using SystemElements = loia::BTreeMultiMap<int, engrave::score::EngravingItem *>;

// Ties are identified by the pitch and track of their first note
using TieLocation = loia::Pair<int, engrave::score::track_idx_t>;
using MusicXmlTieMap = loia::BTreeMap<TieLocation, engrave::score::Tie *>;

//---------------------------------------------------------
//   MusicXmlParserPass2
//---------------------------------------------------------

struct MusicXmlParserPass2 {
    MusicXmlParserPass2(engrave::score::Score *score, MusicXmlParserPass1 &pass1, MusicXmlLogger *logger);

    inline const MusicXmlConfiguration *configuration() const { return pass1_.configuration(); }

    engrave::score::Err parse(const engrave::base::XmlStreamReader &parsed);

    inline loia::String errors() const { return errors_; }

    // part specific data interface functions
    void add_spanner(const MusicXmlSpannerDesc &desc);
    MusicXmlExtendedSpannerDesc &get_spanner(const MusicXmlSpannerDesc &desc);
    void clear_spanner(const MusicXmlSpannerDesc &desc);
    void delete_handled_spanner(engrave::score::SLine *const &spanner);

    inline int divs() { return divs_; }

    inline engrave::score::SLine *delayed_ottava() { return delayed_ottava_; }

    inline void set_delayed_ottava(engrave::score::SLine *ottava) { delayed_ottava_ = ottava; }

    inline void add_inferred_hairpin(engrave::score::Hairpin *hp) { inferred_hairpins_.push_back(hp); }

    inline const InferredHairpinsStack &get_inferred_hairpins() { return inferred_hairpins_; }

    inline void add_inferred_tempo_line(engrave::score::GradualTempoChange *hp) { inferred_tempo_lines_.push_back(hp); }

    inline const InferredTempoLineStack &get_inferred_tempo_line() { return inferred_tempo_lines_; }

    inline void add_system_element(engrave::score::EngravingItem *el, const engrave::score::Fraction &tick) {
        sys_elements_.emplace(tick.ticks(), el);
    }

    inline const SystemElements system_elements() const { return sys_elements_; }

    InferredPercInstr inferred_perc_instr(const engrave::score::Fraction &tick, const engrave::score::track_idx_t track_idx);

    inline void add_inferred_perc_instr(InferredPercInstr instr) { inferred_perc_.push_back(instr); }

    void add_elem_offset(engrave::score::EngravingItem *el, engrave::score::track_idx_t track, const loia::String &placement,
                         engrave::score::Measure *measure, const engrave::score::Fraction &tick);

private:
    void add_error(const loia::String &error); // Add an error to be shown in the GUI
    void init_part_state(const loia::String &part_id);
    SpannerSet find_incomplete_spanners_at_part_end();
    engrave::score::Err parse();
    void score_partwise();
    void part_list();
    void score_part();
    void part();
    void measure(const loia::String &part_id, const engrave::score::Fraction time);
    void measure_layout(engrave::score::Measure *measure);
    void set_measure_repeats(const engrave::score::staff_idx_t score_rel_staff, engrave::score::Measure *measure);
    void attributes(const loia::String &part_id, engrave::score::Measure *measure, const engrave::score::Fraction &tick);
    void measure_style(engrave::score::Measure *measure);
    void barline(const loia::String &part_id, engrave::score::Measure *measure, const engrave::score::Fraction &tick);
    void key(const loia::String &part_id, engrave::score::Measure *measure, const engrave::score::Fraction &tick);
    void clef(const loia::String &part_id, engrave::score::Measure *measure, const engrave::score::Fraction &tick);
    void time(const loia::String &part_id, engrave::score::Measure *measure, const engrave::score::Fraction &tick);
    void divisions();
    engrave::score::Note *note(const loia::String &part_id, engrave::score::Measure *measure, const engrave::score::Fraction s_time,
                               const engrave::score::Fraction prev_time, engrave::score::Fraction &missing_prev,
                               engrave::score::Fraction &dura, engrave::score::Fraction &missing_curr, loia::String &current_voice,
                               GraceChordList &gcl, loia::usize &gac, Beams &curr_beams, FiguredBassList &fbl, int &alt,
                               MusicXmlTupletStates &tuplet_states, Tuplets &tuplets, ArpeggioMap &arp_map, DelayedArpMap &delayed_arps);
    void note_print_spacing_no(engrave::score::Fraction &dura);
    engrave::score::FiguredBassItem *figure(const int idx, const bool paren, engrave::score::FiguredBass *parent);
    engrave::score::FiguredBass *figured_bass();
    engrave::score::FretDiagram *frame();
    void harmony(const loia::String &part_id, engrave::score::Measure *measure, const engrave::score::Fraction &s_time,
                 HarmonyMap &harmony_map);
    engrave::score::Accidental *accidental();
    void beam(loia::HashMap<int, loia::String> &beam_types);
    void duration(engrave::score::Fraction &dura);
    void forward(engrave::score::Fraction &dura);
    void backup(engrave::score::Fraction &dura);
    void time_modification(engrave::score::Fraction &time_mod, engrave::score::TDuration &normal_type);
    void stem(engrave::score::DirectionV &sd, bool &nost);
    void do_ending(const loia::String &part_id, engrave::score::Measure *measure, const loia::String &number, const loia::String &type,
                   const engrave::score::Color color, const loia::String &text, const bool print);
    void staff_details(const loia::String &part_id, engrave::score::Measure *measure = nullptr);
    void staff_tuning(engrave::score::StringData *t);
    void skip_log_curr_elem();

    // multi-measure rest state handling
    void set_multi_measure_rest_count(int count);
    int get_and_dec_multi_measure_rest_count();

    void xml_set_drumset_pitch(engrave::score::Note *note, const engrave::score::Chord *chord, const engrave::score::Staff *staff, int step,
                               int octave, engrave::score::NoteHeadGroup head_group, engrave::score::DirectionV &stem_dir,
                               engrave::score::Instrument *instrument);

    // generic pass 2 data

    engrave::base::XmlStreamReader e_;
    int divs_ = 0;                           // the current divisions value
    engrave::score::Score *score_ = nullptr; // the score
    MusicXmlParserPass1 &pass1_;             // the pass1 results
    MusicXmlLogger *logger_ = nullptr;       // Error logger
    loia::String errors_;                    // Errors to present to the user

    // part specific data (TODO: move to part-specific class)

    // Measure duration according to last timesig read
    // TODO: store timesigs read in pass 1, use those instead
    // or use score->sigmap() ?
    engrave::score::Fraction time_sig_dura_;

    SlurStack slurs_{{}};
    TrillStack trills_{{}}; // Current trills
    BracketsStack brackets_;
    OttavasStack ottavas_;   // Current ottavas
    HairpinsStack hairpins_; // Current hairpins
    InferredHairpinsStack inferred_hairpins_;
    InferredTempoLineStack inferred_tempo_lines_;
    MusicXmlExtendedSpannerDesc dummy_new_music_xml_spanner_desc_;

    engrave::score::Glissando *glissandi_[::engrave::io::musicxml::max_number_level][2]{{}}; // Current slides ([0]) / glissandi ([1])

    MusicXmlTieMap ties_;
    loia::Vec<engrave::score::Note *> unstarted_tie_notes_;
    loia::Vec<engrave::score::Note *> unended_tie_notes_;
    engrave::score::Volta *last_volta_ = nullptr;
    bool has_drumset_ = false; // drumset defined TODO: move to pass 1

    MusicXmlSpannerMap spanners_;

    MusicXmlExtendedSpannerDesc pedal_;               // Current pedal
    engrave::score::Pedal *pedal_continue_ = nullptr; // Current pedal type="change" requiring fixup
    engrave::score::Harmony *harmony_ = nullptr;      // Current harmony
    engrave::score::Chord *trem_start_ = nullptr;     // Starting chord for current tremolo
    engrave::score::FiguredBass *fig_bass_ = nullptr; // Current figured bass element (to attach to next note)
    engrave::score::SLine *delayed_ottava_ = nullptr; // Current delayed ottava
    SegnoStack segnos_;                               // List of segno markings
    int multi_measure_rest_count_ = 0;
    int measure_number_ = 0;                       // Current measure number as written in the score
    MusicXmlLyricsExtend extended_lyrics_;         // Lyrics with "extend" requiring fixup
    loia::Vec<GraceNoteLyrics> grace_note_lyrics_; // Lyrics to be moved from grace note to main note

    MusicXmlSlash measure_style_slash_ = MusicXmlSlash::NONE; // Are we inside a measure to be displayed as slashes?

    loia::usize nstaves_ = 0; // Number of staves in current part
    loia::Vec<int> measure_repeat_num_measures_;
    loia::Vec<int> measure_repeat_count_;

    SystemElements sys_elements_;
    InferredPercList inferred_perc_;
};

//---------------------------------------------------------
//   MusicXmlParserNotations
//---------------------------------------------------------

struct MusicXmlParserNotations {
    MusicXmlParserNotations(engrave::base::XmlStreamReader &e, engrave::score::Score *score, MusicXmlLogger *logger,
                            MusicXmlParserPass2 &pass2);
    void parse();
    void add_to_score(engrave::score::ChordRest *const cr, engrave::score::Note *const note, const engrave::score::Fraction &tick,
                      SlurStack &slurs, engrave::score::Glissando *glissandi[::engrave::io::musicxml::max_number_level][2],
                      MusicXmlSpannerMap &spanners, TrillStack &trills, MusicXmlTieMap &ties,
                      loia::Vec<engrave::score::Note *> &unstarted_tie_notes, loia::Vec<engrave::score::Note *> &unended_tie_notes,
                      ArpeggioMap &arp_map, DelayedArpMap &delayed_arps);

    inline loia::String errors() const { return errors_; }

    inline MusicXmlTupletDesc tuplet_desc() const { return tuplet_desc_; }

    inline bool has_tremolo() const { return has_tremolo_; }

    inline loia::String tremolo_type() const { return tremolo_type_; }

    inline loia::String tremolo_smufl() const { return tremolo_smufl_; }

    inline engrave::score::Color tremolo_color() const { return tremolo_color_; }

    inline int tremolo_nr() const { return tremolo_nr_; }

    inline bool must_stop_grace_after() const { return (slur_stop_ && !slur_start_) || wavy_line_stop_; }
private:
    void add_error(const loia::String &error); // Add an error to be shown in the GUI
    void add_notation(const Notation &notation, engrave::score::ChordRest *const cr, engrave::score::Note *const note);
    void add_technical(const Notation &notation, engrave::score::Note *note);
    void arpeggio();
    void harmonic();
    void harmon_mute();
    void hole();
    void articulations();
    void dynamics();
    void fermata();
    void glissando_slide();
    void mordent_normal_or_inverted();
    void ornaments();
    void slur();
    void skip_log_curr_elem();
    void technical();
    void other_technical();
    void tied();
    void tuplet();
    void other_notation();
    engrave::base::XmlStreamReader &e_;
    MusicXmlParserPass2 &pass2_;
    engrave::score::Score *score_ = nullptr; // the score
    MusicXmlLogger *logger_ = nullptr;       // the error logger
    loia::String errors_;                    // errors to present to the user
    MusicXmlTupletDesc tuplet_desc_;
    loia::Vec<MusicXmlDynamic> dynamics_list_;
    loia::Vec<Notation> notations_;
    bool has_tremolo_ = false;
    loia::String tremolo_type_;
    int tremolo_nr_ = 0;
    loia::String tremolo_smufl_;
    engrave::score::Color tremolo_color_;
    loia::String wavy_line_type_;
    int wavy_line_no_ = 0;
    loia::String arpeggio_type_;
    int arpeggio_no_ = 0;
    engrave::score::Color arpeggio_color_;
    bool slur_stop_ = false;
    bool slur_start_ = false;
    bool wavy_line_stop_ = false;
    bool visible_ = true;
};

//---------------------------------------------------------
//   MusicXmlParserDirection
//---------------------------------------------------------

struct MusicXmlParserDirection {
    MusicXmlParserDirection(engrave::base::XmlStreamReader &e, engrave::score::Score *score, MusicXmlParserPass1 &pass1,
                            MusicXmlParserPass2 &pass2, MusicXmlLogger *logger);

    inline const MusicXmlConfiguration *configuration() const { return pass1_.configuration(); }

    void direction(const loia::String &part_id, engrave::score::Measure *measure, const engrave::score::Fraction &tick,
                   MusicXmlSpannerMap &spanners, DelayedDirectionsList &delayed_directions, InferredFingeringsList &inferred_fingerings,
                   HarmonyMap &harmony_map, bool &measure_has_coda, SegnoStack &segnos);

    inline double total_y() const { return default_y_ + relative_y_; }

    loia::String placement() const;

    inline void set_bpm(const double bpm) { tpo_sound_ = bpm; }

private:
    void direction_type(loia::Vec<MusicXmlSpannerDesc> &starts, loia::Vec<MusicXmlSpannerDesc> &stops);
    void bracket(const loia::String &type, const int number, loia::Vec<MusicXmlSpannerDesc> &starts, loia::Vec<MusicXmlSpannerDesc> &stops);
    void octave_shift(const loia::String &type, const int number, loia::Vec<MusicXmlSpannerDesc> &starts,
                      loia::Vec<MusicXmlSpannerDesc> &stops);
    void pedal(const loia::String &type, const int number, loia::Vec<MusicXmlSpannerDesc> &starts, loia::Vec<MusicXmlSpannerDesc> &stops);
    void dashes(const loia::String &type, const int number, loia::Vec<MusicXmlSpannerDesc> &starts, loia::Vec<MusicXmlSpannerDesc> &stops);
    void wedge(const loia::String &type, const int number, loia::Vec<MusicXmlSpannerDesc> &starts, loia::Vec<MusicXmlSpannerDesc> &stops);
    loia::String metronome(double &r);
    void sound();
    void play();
    void swing();
    void dynamics();
    void harp_pedal();
    void other_direction();
    void handle_repeats(engrave::score::Measure *measure, const engrave::score::Fraction tick, bool &measure_has_coda, SegnoStack &segnos,
                        DelayedDirectionsList &delayed_directions);
    engrave::score::Marker *find_marker(const loia::String &repeat) const;
    engrave::score::Jump *find_jump(const loia::String &repeat) const;
    void handle_nmi_cmi(engrave::score::Measure *measure, const engrave::score::Fraction &tick, DelayedDirectionsList &delayed_directions);
    void handle_chord_sym(const engrave::score::Fraction &tick, HarmonyMap &harmony_map);
    void handle_tempo(loia::String &words_string);
    loia::String match_repeat(const loia::String &plain_words) const;
    void skip_log_curr_elem();
    bool is_likely_credit(const engrave::score::Fraction &tick) const;
    void text_to_dynamic(loia::String &text);
    void text_to_cresc_line(loia::String &text);
    void add_inferred_hairpin(const engrave::score::Fraction &tick, const bool is_vocal_staff);
    void add_inferred_tempo_line(const engrave::score::Fraction &tick);
    bool is_lyric_bracket() const;
    bool is_likely_subtitle(const engrave::score::Fraction &tick) const;
    bool is_likely_legally_downloaded(const engrave::score::Fraction &tick) const;
    bool is_likely_tempo_text(const engrave::score::track_idx_t track) const;
    void handle_fraction();
    bool is_likely_tempo_line(const engrave::score::track_idx_t track) const;
    engrave::score::Text *add_text_to_header(const engrave::score::TextStyleType text_style_type);
    void hide_redundant_header_text(const engrave::score::Text *inferred_text, const loia::Vec<loia::String> &meta_tags);
    bool is_likely_fingering(const loia::String &fingering_str) const;
    bool is_likely_sticking();
    bool is_likely_dynamic_range() const;
    engrave::score::PlayingTechniqueType get_playing_technique() const;
    void handle_drum_instrument(bool is_perc, engrave::score::Fraction tick) const;

    // void terminateInferredLine(const loia::Vec<TextLineBase*> &lines, const Fraction& tick);

    inline bool has_total_y() const { return has_relative_y_ || has_default_y_; }

    engrave::base::XmlStreamReader &e_;
    engrave::score::Score *score_ = nullptr; // the score
    MusicXmlParserPass1 &pass1_;             // the pass1 results
    MusicXmlParserPass2 &pass2_;             // the pass2 results
    MusicXmlLogger *logger_ = nullptr;       // Error logger

    engrave::score::Color color_;
    engrave::score::Hairpin *inferred_hairpin_start_ = nullptr;
    engrave::score::GradualTempoChange *inferred_tempo_line_start_ = nullptr;
    loia::Vec<MusicXmlDynamic> dynamics_list_;
    loia::String font_family_;
    loia::String enclosure_;
    loia::String words_text_;
    loia::String metro_text_;
    loia::String rehearsal_text_;
    loia::String justify_;
    loia::String dyna_velocity_;
    loia::String snd_coda_;
    loia::String snd_dacapo_;
    loia::String snd_dalsegno_;
    loia::String snd_fine_;
    loia::String snd_segno_;
    loia::String snd_to_coda_;
    loia::String coda_id_;
    loia::String segno_id_;
    loia::String placement_;
    loia::String play_;
    bool has_default_y_ = false;
    double default_y_ = 0.0;
    bool has_relative_y_ = false;
    double relative_y_ = 0.0;
    double relative_x_ = 0.0;
    double tpo_metro_ = 0.0; // tempo according to metronome
    double tpo_sound_ = 0.0; // tempo according to sound
    bool visible_ = true;
    bool system_direction_ = false;
    loia::Pair<int, int> swing_ = {0, 0};
    loia::Vec<engrave::score::EngravingItem *> elems_;
    engrave::score::Fraction offset_;
    engrave::score::track_idx_t track_ = engrave::base::nidx;
};
} // namespace engrave::io::musicxml
