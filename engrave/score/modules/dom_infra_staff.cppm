/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021-2026 MuseScore Limited and others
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

export module engrave.score.dom:infra_staff;

import loia;
import engrave.base;
import engrave.draw;
import engrave.mpe;
import engrave.score.types;
import :fwd;
import :infra_id;
import :infra_rhythm;

export namespace engrave::score {

//---------------------------------------------------------
//   ScoreGroup
//---------------------------------------------------------

struct ScoreGroup {
    loia::String family;
    loia::String section;
    loia::String unsorted;    // empty()  : equal to <unsorted/>
                              // !empty() : equal to <unsorted group="unsorted"/>
    bool not_unsorted = true; // not an unsorted group

    bool bracket = false;
    bool bar_line_span = true;
    bool thin_bracket = true;
};

//---------------------------------------------------------
//   InstrumentOverwrite
//---------------------------------------------------------

struct InstrumentOverwrite {
    loia::String id;
    loia::String name;
};

//---------------------------------------------------------
//   ScoreOrder
//---------------------------------------------------------

struct ScoreOrder {
    loia::String id;
    loia::String name;
    loia::BTreeMap<loia::String, InstrumentOverwrite> instrument_map;
    loia::Vec<ScoreGroup> groups;
    bool customized = false;

    ScoreOrder() = default;

    ScoreOrder clone() const;
    bool operator==(const ScoreOrder &order) const;

    bool read_bool_attribute(XmlReader &reader, const char *name, bool def_value);
    void read_instrument(XmlReader &reader);
    void read_soloists(XmlReader &reader, const loia::String section);
    void read_section(XmlReader &reader);
    bool has_group(const loia::String &id, const loia::String &group = loia::String()) const;

    bool is_valid() const;
    bool is_custom() const;
    loia::String get_name() const;
    loia::String get_family_name(const InstrumentTemplate *instr_template, bool soloist) const;
    ScoreGroup new_unsorted_group(const loia::String group, const loia::String section) const;
    ScoreGroup get_group(const loia::String family, const loia::String instrument_group) const;
    int instrument_sorting_index(const loia::String &instrument_id, bool is_soloist) const;
    bool is_score_order(const loia::Vec<int> &indices) const;
    bool is_score_order(const Score *score) const;

    void set_brackets_and_barlines(Score *score);

    void read(XmlReader &reader);
    void write(XmlWriter &xml) const;

    void update_instruments(const Score *score);
};
} // namespace engrave::score

export namespace engrave::score {
struct StaffLabel {
    StaffLabel() = default;

    inline StaffLabel(const loia::String &long_name, const loia::String &short_name) : long_name_(long_name), short_name_(short_name) {}

    inline bool operator==(const StaffLabel &i) const { return long_name_ == i.long_name_ && short_name_ == i.short_name_; }

    inline const loia::String &long_name() const { return long_name_; }

    inline const loia::String &short_name() const { return short_name_; }

    inline void set_long_name(const loia::String &s) { long_name_ = s; }

    inline void set_short_name(const loia::String &s) { short_name_ = s; }

    inline bool empty() const { return long_name_.empty() && short_name_.empty(); }

private:
    loia::String long_name_;
    loia::String short_name_;
};

struct InstrumentLabel : StaffLabel {
    bool operator==(const InstrumentLabel &i) const;

    inline int number() const { return number_; }

    inline void set_number(int v) { number_ = v; }

    inline const loia::String &transposition() const { return transposition_; }

    inline void set_transposition(const loia::String &s) { transposition_ = s; }

    inline bool show_number_long() const { return show_number_long_; }

    inline void set_show_number_long(bool v) { show_number_long_ = v; }

    inline bool show_number_short() const { return show_number_short_; }

    inline void set_show_number_short(bool v) { show_number_short_ = v; }

    inline bool show_transposition_long() const { return show_transposition_long_; }

    inline void set_show_transposition_long(bool v) { show_transposition_long_ = v; }

    inline bool show_transposition_short() const { return show_transposition_short_; }

    inline void set_show_transposition_short(bool v) { show_transposition_short_ = v; }

    inline bool use_custom_name() const { return use_custom_name_; }

    inline void set_use_custom_name(bool v) { use_custom_name_ = v; }

    inline loia::String custom_name_long() const { return custom_name_long_; }

    inline void set_custom_name_long(const loia::String &v) { custom_name_long_ = v; }

    inline loia::String custom_name_short() const { return custom_name_short_; }

    inline void set_custom_name_short(const loia::String &v) { custom_name_short_ = v; }

    inline bool allow_group_name() const { return allow_group_name_; }

    inline void set_allow_group_name(bool v) { allow_group_name_ = v; }

    inline loia::String custom_name_long_group() const { return custom_name_long_group_; }

    inline void set_custom_name_long_group(const loia::String &v) { custom_name_long_group_ = v; }

    inline loia::String custom_name_short_group() const { return custom_name_short_group_; }

    inline void set_custom_name_short_group(const loia::String &v) { custom_name_short_group_ = v; }

    inline bool use_custom_group_name() const { return use_custom_group_name_; }

    inline void set_use_custom_group_name(bool v) { use_custom_group_name_ = v; }

    inline loia::String custom_name_long_individual() const { return custom_name_long_individual_; }

    inline void set_custom_name_long_individual(const loia::String &v) { custom_name_long_individual_ = v; }

    inline loia::String custom_name_short_individual() const { return custom_name_short_individual_; }

    inline void set_custom_name_short_individual(const loia::String &v) { custom_name_short_individual_ = v; }

    inline bool use_custom_individual_name() const { return use_custom_individual_name_; }

    inline void set_use_custom_individual_name(bool v) { use_custom_individual_name_ = v; }

    bool empty() const;

private:
    int number_ = 0;
    bool show_number_long_ = true;
    bool show_number_short_ = true;

    loia::String transposition_;
    bool show_transposition_long_ = true;
    bool show_transposition_short_ = true;

    bool use_custom_name_ = false;
    loia::String custom_name_long_;
    loia::String custom_name_short_;

    bool allow_group_name_ = true;

    loia::String custom_name_long_group_;
    loia::String custom_name_short_group_;
    bool use_custom_group_name_ = false;

    loia::String custom_name_long_individual_;
    loia::String custom_name_short_individual_;
    bool use_custom_individual_name_ = false;
};

inline bool InstrumentLabel::operator==(const InstrumentLabel &i) const {
    return StaffLabel::operator==(i) && number_ == i.number_ && transposition_ == i.transposition_ &&
           show_number_long_ == i.show_number_long_ && show_number_short_ == i.show_number_short_ &&
           use_custom_name_ == i.use_custom_name_ && custom_name_long_ == i.custom_name_long_ &&
           custom_name_short_ == i.custom_name_short_ && show_transposition_long_ == i.show_transposition_long_ &&
           show_transposition_short_ == i.show_transposition_short_ && allow_group_name_ == i.allow_group_name_ &&
           custom_name_long_group_ == i.custom_name_long_group_ && custom_name_short_group_ == i.custom_name_short_group_ &&
           use_custom_group_name_ == i.use_custom_group_name_ && custom_name_long_individual_ == i.custom_name_long_individual_ &&
           custom_name_short_individual_ == i.custom_name_short_individual_ && use_custom_individual_name_ == i.use_custom_individual_name_;
}

inline bool InstrumentLabel::empty() const {
    static const InstrumentLabel empty_label = InstrumentLabel();

    return *this == empty_label;
}
} // namespace engrave::score

export namespace engrave::score {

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

    bool use_flats_ = false;
};
} // namespace engrave::score

export namespace engrave::score {

//---------------------------------------------------------
//   IdValue
//---------------------------------------------------------

struct IdValue {
    int id = 0;
    loia::String data;

    inline IdValue() {}

    inline IdValue(int input_id, const loia::String &input_data) : id(input_id), data(input_data) {}
};

//---------------------------------------------------------
//   SynthesizerGroup
//---------------------------------------------------------

struct SynthesizerGroup : loia::Vec<IdValue> {

public:
    inline const loia::String &name() const { return name_; }

    inline void set_name(const loia::String &s) { name_ = s; }

    inline SynthesizerGroup() : loia::Vec<IdValue>() {}

    inline SynthesizerGroup(const char *n, loia::Vec<IdValue> l)
        : loia::Vec<IdValue>(loia::move(l)), name_(engrave::base::text_ops::from_utf8(n)) {}

private:
    loia::String name_;
};

//---------------------------------------------------------
//   SynthesizerState
//---------------------------------------------------------

struct SynthesizerState : loia::Vec<SynthesizerGroup> {

public:
    inline SynthesizerState() : loia::Vec<SynthesizerGroup>() {}

    void write(XmlWriter &, bool force = false) const;
    void read(XmlReader &);
    SynthesizerGroup group(const loia::String &name) const;
    bool is_default_synth_soundfont();
    int cc_to_use() const;
    int method() const;

    inline bool is_default() const { return is_default_; }

    inline void set_is_default(bool val) { is_default_ = val; }

private:

    bool is_default_ = true;
};
} // namespace engrave::score

export namespace engrave::score {

struct Excerpt {
    explicit Excerpt(MasterScore *master_score = nullptr);

    Excerpt(const Excerpt &) = delete;
    Excerpt &operator=(const Excerpt &) = delete;

    ~Excerpt();

    bool inited() const;

    bool custom() const;
    void mark_as_custom();

    const ID &initial_part_id() const;
    void set_initial_part_id(const ID &id);

    inline MasterScore *master_score() { return master_score_; }

    inline const MasterScore *master_score() const { return master_score_; }

    inline Score *excerpt_score() { return excerpt_score_ ? excerpt_score_->get() : nullptr; }

    inline const Score *excerpt_score() const { return excerpt_score_ ? excerpt_score_->get() : nullptr; }

    void set_excerpt_score(loia::Box<Score> score);

    const loia::String &name() const;
    void set_name(const loia::String &name, bool save_and_notify = true);

    // The name used to store this excerpt in the msc file/folder.
    // When reading/writing, the engraving module sets this value, so that other
    // modules can also read/write data about this excerpt using the correct name.
    bool has_file_name() const;
    loia::String file_name() const;
    loia::String generated_file_name(loia::usize index) const;
    void set_file_name(const loia::String &file_name);
    void update_file_name(loia::usize index = engrave::base::nidx);

    loia::Vec<Part *> parts() const;

    inline const loia::Vec<PartId> &part_ids() const noexcept { return parts_; }

    void set_parts(const loia::Vec<Part *> &parts);
    void append_part(Part *part);
    void remove_part(const Part *part);

    bool contains_part(const Part *part) const;

    void remove_part(const ID &id);

    loia::usize nstaves() const;
    bool is_empty() const;

    TracksMap compute_tracks_mapping() const;
    const TracksMap &tracks_mapping();
    void set_tracks_mapping(const TracksMap &tracks_mapping);

    void set_voice_visible(Staff *staff, voice_idx_t voice_index, bool visible);

    static loia::Vec<OwnedPtr<Excerpt>> create_excerpts_from_parts(const loia::Vec<Part *> &parts, MasterScore *score);

    static void create_excerpt(Excerpt *);
    static void clone_staves(Score *source_score, Score *dst_score, const loia::Vec<staff_idx_t> &source_staves_indexes,
                             const TracksMap &all_tracks);
    static void link_measures(Score *excerpt_score, Score *master_score);
    static void clone_staff(Staff *ostaff, Staff *nstaff, bool clone_spanners = true);
    static void clone_staff2(Staff *ostaff, Staff *nstaff, const Fraction &start_tick, const Fraction &end_tick);
    static void clone_spanner(Spanner *s, Score *score, track_idx_t dst_track, track_idx_t dst_track2);

private:
    friend struct CheckpointAccess;
    friend struct MasterScore;

    static void promote_gap_rests_to_real_rests(const Measure *measure, staff_idx_t staff_idx);

    void set_inited(bool inited);
    void write_name_to_meta_tags();

    void update_tracks_mapping();
    void sync_voice_visibility();

    MasterScore *master_score_ = nullptr;
    loia::Optional<loia::Box<Score>> excerpt_score_;
    loia::String name_;
    loia::String file_name_;
    loia::Vec<PartId> parts_;
    TracksMap tracks_mapping_;
    bool inited_ = false;
    ID initial_part_id_;
};
} // namespace engrave::score

export namespace engrave::score {

struct DrumInstrumentVariant {
    int pitch = ::engrave::score::invalid_pitch;
    TremoloType tremolo = TremoloType::INVALID_TREMOLO;
    loia::String articulation_name;

    inline bool operator==(const DrumInstrumentVariant &other) const noexcept {
        return pitch == other.pitch && tremolo == other.tremolo && articulation_name == other.articulation_name;
    }
};

//---------------------------------------------------------
//   DrumInstrument
//---------------------------------------------------------

struct DrumInstrument {
    loia::String name;

    // if notehead = HEAD_CUSTOM, custom, use noteheads
    NoteHeadGroup notehead = NoteHeadGroup::HEAD_INVALID; ///< notehead symbol set
    loia::Array<SymId, int(NoteHeadType::HEAD_TYPES)> noteheads = {SymId::NOTEHEAD_WHOLE, SymId::NOTEHEAD_HALF, SymId::NOTEHEAD_BLACK,
                                                                   SymId::NOTEHEAD_DOUBLE_WHOLE};

    int line = 0; ///< place notehead onto this line
    DirectionV stem_direction = DirectionV::AUTO;

    int panel_row = -1;
    int panel_column = -1;

    int voice = 0;
    loia::String shortcut;
    loia::Vec<DrumInstrumentVariant> variants;

    inline DrumInstrument() {}

    inline DrumInstrument(const loia::String &n, NoteHeadGroup nh, int l, DirectionV d, int pr = -1, int pc = -1, int v = 0,
                          loia::String sc = loia::String())
        : name(n), notehead(nh), line(l), stem_direction(d), panel_row(pr), panel_column(pc), voice(v), shortcut(sc) {}

    inline void add_variant(DrumInstrumentVariant v) { variants.push_back(v); }

    inline bool operator==(const DrumInstrument &other) const noexcept {
        return name == other.name && notehead == other.notehead && noteheads == other.noteheads && line == other.line &&
               stem_direction == other.stem_direction && voice == other.voice && shortcut == other.shortcut && variants == other.variants &&
               panel_row == other.panel_row && panel_column == other.panel_column;
    }
};

inline const int drum_instruments = 128;

//---------------------------------------------------------
//   Drumset
//    defines noteheads and line position for all
//    possible midi notes in a drumset
//---------------------------------------------------------

struct Drumset {
    bool is_valid(int pitch) const;

    inline NoteHeadGroup note_head(int pitch) const { return drums_[pitch].notehead; }

    inline SymId note_heads(int pitch, NoteHeadType t) const { return drums_[pitch].noteheads[int(t)]; }

    inline int line(int pitch) const { return drums_[pitch].line; }

    inline int voice(int pitch) const { return drums_[pitch].voice; }

    inline DirectionV stem_direction(int pitch) const { return drums_[pitch].stem_direction; }

    inline const loia::String &name(int pitch) const { return drums_[pitch].name; }

    loia::String translated_name(int pitch) const;

    inline loia::String shortcut(int pitch) const { return drums_[pitch].shortcut; }

    inline const loia::Vec<DrumInstrumentVariant> &variants(int pitch) const { return drums_[pitch].variants; }

    inline int panel_row(int pitch) const { return drums_[pitch].panel_row; }

    inline int panel_column(int pitch) const { return drums_[pitch].panel_column; }

    inline loia::usize percussion_panel_columns() const { return percussion_panel_columns_; }

    inline void set_percussion_panel_columns(loia::usize columns) { percussion_panel_columns_ = columns; }

    int pitch_for_shortcut(const loia::String &shortcut) const;

    // defaultPitchForLine tries to find the pitch of a normal notehead at "line". If a normal notehead can't be found it will
    // instead return the "first valid pitch" (i.e. the lowest used midi note)
    int default_pitch_for_line(int line) const;

    void save(XmlWriter &) const;
    void load_drum(XmlReader &);
    bool read_drum_properties(XmlReader &, int);
    void clear();
    int next_pitch(int) const;
    int prev_pitch(int) const;

    inline DrumInstrument &drum(int i) { return drums_[i]; }

    inline const DrumInstrument &drum(int i) const { return drums_[i]; }

    inline void set_drum(int pitch, const DrumInstrument &di) { drums_[pitch] = di; }

    DrumInstrumentVariant find_variant(int pitch, DomHandleRange<Articulation> articulations, TremoloType trem_type) const;

    static void init_drumset();

    inline bool operator==(const Drumset &other) const {
        for (int pitch = 0; pitch < ::engrave::score::drum_instruments; ++pitch) {
            if (drums_[pitch] == other.drums_[pitch]) {
                continue;
            }
            return false;
        }
        return percussion_panel_columns_ == other.percussion_panel_columns_;
    }

private:
    DrumInstrument drums_[::engrave::score::drum_instruments];
    loia::usize percussion_panel_columns_ = 8;
};

extern Drumset *sm_drumset;
} // namespace engrave::score

export namespace engrave::score {

//---------------------------------------------------------
//   TablatureFont
//---------------------------------------------------------

inline constexpr int num_of_digitfrets = 100;       // the max fret number which can be rendered with numbers
inline constexpr int num_of_letterfrets = 17;       // the max fret number which can be rendered with letters
inline constexpr int num_of_bassstring_slashes = 5; // the max number of slashes supported for French bass strings notation
                                                    // (currently, only 3 slashes are used at most; another two are
                                                    // foreseen for future customizability)

// default values for 'grid'-like beaming to use with value symbols in stemless TAB
inline constexpr Spatium grid_beam_def_width = 0.25_sp; // all values in sp
inline constexpr Spatium grid_stem_def_height = 1.75_sp;
inline constexpr Spatium grid_stem_def_width = 0.125_sp;

struct TablatureFretFont {
    TablatureFretFont();

    loia::String family;                                                               // the family of the physical font to use
    loia::String display_name;                                                         // the name to display to the user
    double def_size = 9.0;                                                             // the default size of the font
    double def_y_offset = 0.0;                                                         // the default Y displacement
    char32_t x_char = U'X';                                                            // the char to use for 'x'
    loia::Array<loia::String, ::engrave::score::num_of_bassstring_slashes> slash_char; // the char used to draw one or more '/' symbols
    loia::Array<loia::String, ::engrave::score::num_of_digitfrets> display_digit;      // the string to draw for digit frets
    loia::Array<char32_t, ::engrave::score::num_of_letterfrets> display_letter;        // the char to use for letter frets
};

enum struct TabVal : char {
    VAL_LONGA = 0,
    VAL_BREVIS,
    VAL_SEMIBREVIS,
    VAL_MINIMA,
    VAL_SEMIMINIMA,
    VAL_FUSA,
    VAL_SEMIFUSA,
    VAL_32,
    VAL_64,
    VAL_128,
    VAL_256,
    VAL_512,
    VAL_1024,
    NUM_OF
};

enum struct TablatureMinimStyle : char {
    NONE = 0, // do not draw half notes at all
    SHORTER,  // draw half notes with a shorter stem
    SLASHED   // draw half notes with stem with two slashes
};

enum struct TablatureSymbolRepeat : char {
    NEVER = 0, // never repeat the same duration symbol
    SYSTEM,    // repeat at the beginning of a new system
    MEASURE,   // repeat at the beginning of a new measure
    ALWAYS     // always repeat
};

struct TablatureDurationFont {
    TablatureDurationFont();

    loia::String family;                                               // the family of the physical font to use
    loia::String display_name;                                         // the name to display to the user
    double def_size = 15.0;                                            // the default size of the font
    double def_y_offset = 0.0;                                         // the default Y displacement
    Spatium grid_beam_width = ::engrave::score::grid_beam_def_width;   // the width of the 'grid'-style beam (in sp)
    Spatium grid_stem_height = ::engrave::score::grid_stem_def_height; // the height of the 'grid'-style stem (in sp)
    Spatium grid_stem_width = ::engrave::score::grid_stem_def_width;   // the width of the 'grid'-style stem (in sp)
    // the note value with no beaming in 'grid'-style beaming
    DurationType zero_beam_level = DurationType::V_QUARTER;
    char32_t display_dot = U'l';                 // the char to use to draw a dot
    char32_t display_value[int(TabVal::NUM_OF)]; // the char to use to draw a duration value
};

enum struct ShowTiedFret : unsigned char {
    TIE_AND_FRET,
    TIE,
    NONE,
};

enum struct ParenthesizeTiedFret : unsigned char {
    START_OF_SYSTEM,
    START_OF_MEASURE,
    NEVER,
};

//---------------------------------------------------------
//   StaffType
//---------------------------------------------------------

struct StaffType {
private:
    // The default color of a new staff type, set by initStaffTypes().
    static Color s_default_color;

public:
    StaffType();

    StaffType(StaffGroup sg, StaffTypes staff_type, int lines, int stp_off, double line_dist, bool gen_clef, bool show_bar_lines,
              bool stemless, bool gen_time_sig, bool gen_key_sig, bool show_ledger_liness, bool invisible, const Color &color);

    StaffType(StaffGroup sg, StaffTypes staff_type, int lines, int stp_off, double line_dist, bool gen_clef, bool show_bar_lines,
              bool stemless, bool gen_timesig, bool invisible, const Color &color, const loia::String &dur_font_name, double gen_dur,
              bool fret_font_use_text_style, const loia::String &fret_font_name, TablatureSymbolRepeat sym_repeat, bool lines_through,
              TablatureMinimStyle minim_style, bool on_lines, bool show_rests, bool stems_down, bool stem_through, bool upside_down,
              bool show_tab_fingering, bool use_numbers, bool show_back_tied);

    StaffType(const StaffType &) = default;
    StaffType &operator=(const StaffType &) = default;
    StaffType(StaffType &&) noexcept = default;
    StaffType &operator=(StaffType &&) noexcept = default;
    ~StaffType() = default;

    bool operator==(const StaffType &) const;

    const MStyle &style() const;

    inline const Score *score() const { return score_; }

    inline StaffGroup group() const { return group_; }

    inline void set_group(StaffGroup g) { group_ = g; }

    StaffTypes type() const;

    inline void set_type(StaffTypes type) { staff_type_ = type; }

    loia::String xml_name() const;

    inline const StaffLabel &staff_label() const { return staff_label_; }

    inline StaffLabel &staff_label() { return staff_label_; }

    inline const loia::String &long_name() const { return staff_label_.long_name(); }

    inline const loia::String &short_name() const { return staff_label_.short_name(); }

    inline void set_long_name(const loia::String &s) { staff_label_.set_long_name(s); }

    inline void set_short_name(const loia::String &s) { staff_label_.set_short_name(s); }

    inline void set_lines(int val) { lines_ = val; }

    inline int lines() const { return lines_; }

    int middle_line() const;
    int bottom_line() const;

    inline void set_step_offset(int v) { step_offset_ = v; }

    inline int step_offset() const { return step_offset_; }

    inline void set_line_distance(const Spatium &val) { line_distance_ = val; }

    inline Spatium line_distance() const { return line_distance_; }

    inline void set_gen_clef(bool val) { gen_clef_ = val; }

    inline bool gen_clef() const { return gen_clef_; }

    inline void set_show_barlines(bool val) { show_barlines_ = val; }

    inline bool show_barlines() const { return show_barlines_; }

    inline double user_mag() const { return user_mag_; }

    inline bool is_small() const { return small_; }

    inline bool invisible() const { return invisible_; }

    inline const Color &color() const { return color_; }

    inline void set_user_mag(double val) { user_mag_ = val; }

    inline void set_small(bool val) { small_ = val; }

    inline void set_invisible(bool val) { invisible_ = val; }

    inline void set_color(const Color &val) { color_ = val; }

    inline Spatium yoffset() const { return yoffset_; }

    inline void set_yoffset(Spatium val) { yoffset_ = val; }

    double spatium() const;

    inline void set_stemless(bool val) { stemless_ = val; }

    inline bool stemless() const { return stemless_; }

    inline bool gen_timesig() const { return gen_timesig_; }

    inline void set_gen_timesig(bool val) { gen_timesig_ = val; }

    // static function to deal with presets
    static const StaffType *get_default_preset(StaffGroup grp);
    static const StaffType *preset(StaffTypes idx);
    static const StaffType *preset_from_xml_name(const loia::String &xml_name);

    inline void set_gen_keysig(bool val) { gen_keysig_ = val; }

    inline bool gen_keysig() const { return gen_keysig_; }

    inline void set_show_ledger_lines(bool val) { show_ledger_lines_ = val; }

    inline bool show_ledger_lines() const { return show_ledger_lines_; }

    inline void set_note_head_scheme(NoteHeadScheme s) { note_head_scheme_ = s; }

    inline NoteHeadScheme note_head_scheme() const { return note_head_scheme_; }

    inline void set_instrument_label_visibility(InstrumentLabelVisibility v) { instrument_label_visibility_ = v; }

    inline InstrumentLabelVisibility instrument_label_visibility() const { return instrument_label_visibility_; }

    loia::String fret_string(int fret, int string, bool dead_note) const; // returns a string with the text for fret
    loia::String duration_string(DurationType type, int dots) const;

    // functions to cope with historic TAB's peculiarities, like upside-down, bass string notations
    int phys_string_to_visual(int strg) const;       // return the string in visual order from physical string
    int visual_string_to_phys(int line) const;       // return the string in physical order from visual string
    Spatium phys_string_to_y_offset(int strg) const; // return the string Y offset (in sp, chord-relative)
    loia::String tab_bass_string_prefix(int strg,
                                        bool *has_fret) const; // return a string with the prefix, if any, identifying a bass string
    int num_of_tab_ledger_lines(int string) const;

    // properties getters (some getters require updated metrics)
    double duration_box_h() const;
    double duration_box_y() const;

    inline const engrave::base::draw::Font &duration_font() const { return duration_font_; }

    inline const TablatureDurationFont &tab_duration_font() const { return duration_fonts_[duration_font_idx_]; }

    inline const loia::String &duration_font_name() const { return duration_fonts_[duration_font_idx_].display_name; }

    inline double duration_font_size() const { return duration_font_size_; }

    inline double duration_font_user_y() const { return duration_font_user_y_; }

    double duration_font_y_offset() const;

    inline double duration_grid_y_offset() const { return duration_grid_y_offset_; }

    inline double fret_box_h() const { return fret_box_h_; }

    inline double dead_fret_box_h() const { return dead_fret_box_h_; }

    double fret_box_y() const;
    double dead_fret_box_y() const;

    // 2 methods to return the size of a box masking lines under a fret mark
    double fret_mask_h() const;
    double fret_mask_y() const;

    inline const engrave::base::draw::Font &fret_font() const { return fret_font_; }

    inline const loia::String fret_font_name() const { return fret_font_info_.display_name; }

    inline double fret_font_size() const { return fret_font_size_; }

    inline double fret_font_user_y() const { return fret_font_user_y_; }

    double fret_font_y_offset() const;

    inline bool gen_durations() const { return gen_durations_; }

    inline bool lines_through() const { return lines_through_; }

    inline TablatureMinimStyle minim_style() const { return minim_style_; }

    inline TablatureSymbolRepeat sym_repeat() const { return sym_repeat_; }

    inline bool on_lines() const { return on_lines_; }

    inline bool show_rests() const { return show_rests_; }

    inline bool stems_down() const { return stems_down_; }

    inline bool stem_through() const { return stems_through_; }

    inline bool upside_down() const { return upside_down_; }

    inline bool show_tab_fingering() const { return show_tab_fingering_; }

    inline bool use_numbers() const { return use_numbers_; }

    inline bool show_back_tied() const { return show_back_tied_; }

    inline bool fret_use_text_style() const { return fret_use_text_style_; }

    inline TextStyleType fret_text_style() const { return fret_text_style_; }

    inline loia::usize fret_preset_idx() const { return fret_preset_idx_; }

    // properties setters (setting some props invalidates metrics)
    void set_duration_font_name(const loia::String &);
    void set_duration_font_size(double);

    inline void set_duration_font_user_y(double val) { duration_font_user_y_ = val; }

    void set_fret_font_size(double);

    inline void set_fret_font_user_y(double val) { fret_font_user_y_ = val; }

    inline void set_gen_durations(bool val) { gen_durations_ = val; }

    inline void set_lines_through(bool val) { lines_through_ = val; }

    inline void set_minim_style(TablatureMinimStyle val) { minim_style_ = val; }

    inline void set_symbol_repeat(TablatureSymbolRepeat val) { sym_repeat_ = val; }

    void set_on_lines(bool);

    inline void set_show_rests(bool val) { show_rests_ = val; }

    inline void set_stems_down(bool val) { stems_down_ = val; }

    inline void set_stems_through(bool val) { stems_through_ = val; }

    inline void set_upside_down(bool val) { upside_down_ = val; }

    inline void set_show_tab_fingering(bool val) { show_tab_fingering_ = val; }

    void set_use_numbers(bool val);

    inline void set_show_back_tied(bool val) { show_back_tied_ = val; }

    void set_score(Score *score);

    inline void set_fret_use_text_style(bool val) { fret_use_text_style_ = val; }

    void set_fret_text_style(const TextStyleType &val);
    void set_fret_preset_idx(loia::usize idx);
    void set_fret_preset(const loia::String &str);
    void set_jianpu_text_style(const TextStyleType &val);
    void set_jianpu_font_size(double val);

    inline TextStyleType jianpu_text_style() const { return jianpu_text_style_; }

    inline const engrave::base::draw::Font &jianpu_font() const { return jianpu_font_; }

    inline double jianpu_font_size() const { return jianpu_font_size_; }

    inline double jianpu_box_h() const { return jianpu_box_h_; }

    inline bool is_tab_staff() const { return group_ == StaffGroup::TAB; }

    inline bool is_jianpu_staff() const { return group_ == StaffGroup::JIANPU; }

    inline bool is_drum_staff() const { return group_ == StaffGroup::PERCUSSION; }

    bool is_simple_tab_staff() const;
    bool is_common_tab_staff() const;
    bool is_hidden_element_on_tab(Sid common_tab_style, Sid simple_tab_style) const;

    void style_changed();

    // static functions for font config files
    static loia::Vec<loia::String> tab_font_names(bool b_duration);
    static bool tab_font_data(bool b_duration, loia::usize n_idx, double &p_size, double &p_y_off);

    static void init_staff_types(const Color &default_color);

    static inline const loia::Vec<StaffType> &presets() { return presets_; }

private:

    Score *score_ = nullptr;

    double default_spatium() const;
    void set_duration_metrics();
    void set_fret_metrics();
    void set_jianpu_metrics();

    static void init_tab_fonts();

    StaffGroup group_ = StaffGroup::STANDARD;

    StaffTypes staff_type_ = StaffTypes::STANDARD;

    StaffLabel staff_label_;

    double user_mag_ = 1.0; // allowed 0.1 - 10.0
    Spatium yoffset_;
    bool small_ = false;
    bool invisible_ = false;
    Color color_;

    int lines_ = 5;
    int step_offset_ = 0;
    Spatium line_distance_ = 1_sp;

    bool show_barlines_ = true;
    bool show_ledger_lines_ = true;
    bool stemless_ = false; // do not show stems

    bool gen_clef_ = true;    // create clef at beginning of system
    bool gen_timesig_ = true; // whether time signature is shown or not
    bool gen_keysig_ = true;  // create key signature at beginning of system

    // Standard: configurable properties
    NoteHeadScheme note_head_scheme_ = NoteHeadScheme::HEAD_NORMAL;
    InstrumentLabelVisibility instrument_label_visibility_ = InstrumentLabelVisibility::AUTO;

    // TAB: configurable propertiesm
    double duration_font_size_ = 15.0;  // the size (in points) for the duration symbol font
    double duration_font_user_y_ = 0.0; // the vertical offset (spatium units) for the duration symb. font
    // user configurable
    double fret_font_size_ = 10.0;  // the size (in points) for the fret marks font
    double fret_font_user_y_ = 0.0; // additional vert. offset of fret marks with respect to
    // the string line (spatium unit); user configurable
    bool gen_durations_ = false;                                  // whether duration symbols are drawn or not
    bool lines_through_ = false;                                  // whether lines for strings and stems may pass through fret marks or not
    TablatureMinimStyle minim_style_ = TablatureMinimStyle::NONE; // how to draw minim stems (stem-and-beam durations only)
    TablatureSymbolRepeat sym_repeat_ = TablatureSymbolRepeat::NEVER; // if and when to repeat the same duration symbol
    bool on_lines_ = true;                                            // whether fret marks are drawn on the string lines or between them
    bool show_rests_ = false;                                         // whether to draw rests or not
    bool stems_down_ = true;                                          // stems are drawn downward (stem-and-beam durations only)
    bool stems_through_ = true;       // stems are drawn through the staff rather than beside it (stem-and-beam durations only)
    bool upside_down_ = false;        // whether lines are drawn with highest string at top (false) or at bottom (true)
    bool show_tab_fingering_ = false; // Allow fingering in tablature staff (true) or not (false)
    bool use_numbers_ = true;         // true: use numbers ('0' - ...) for frets | false: use letters ('a' - ...)
    bool show_back_tied_ = true;      // whether back-tied notes are shown or not

    // TAB: internally managed variables
    // Note: values in RASTER UNITS are independent from score scaling and
    //    must be multiplied by magS() to be used in contexts using sp units
    double duration_box_h_ = 0.0;
    double duration_box_y_ = 0.0;             // the height and the y rect.coord. (relative to staff top line)
                                              // of a box bounding all duration symbols (raster units) internally computed:
                                              // depends upon _onString and the metrics of the duration font
    engrave::base::draw::Font duration_font_; // font used to draw dur. symbols; cached for efficiency
    loia::usize duration_font_idx_ = 0;       // the index of current dur. font in dur. font array
    double duration_y_offset_ = 0.0;          // the vertical offset to draw duration symbols with respect to the
    // string lines (raster units); internally computed: depends upon _onString and duration font
    double duration_grid_y_offset_ = 0.0; // the vertical offset to draw the bottom of duration grid with respect to the
    // string lines (raster units); internally computed: depends upon _onstring and duration font
    double fret_box_h_ = 0.0;
    double fret_box_y_ = 0.0; // the height and the y rect.coord. (relative to staff line)
    double dead_fret_box_h_ = 0.0;
    double dead_fret_box_y_ = 0.0;
    // of a box bounding all fret characters (raster units) internally computed:
    // depends upon _onString, _useNumbers and the metrics of the fret font
    bool fret_use_text_style_ = false;
    TextStyleType fret_text_style_ = TextStyleType::TAB_FRET_NUMBER;

    // JIANPU: font and digit box height, derived from the text style once a score supplies the style.
    TextStyleType jianpu_text_style_ = TextStyleType::JIANPU_NUMBER;
    engrave::base::draw::Font jianpu_font_;
    double jianpu_font_size_ = 9.0;       // points
    double jianpu_box_h_ = 0.0;           // raster units
    engrave::base::draw::Font fret_font_; // font used to draw fret marks; cached for efficiency
    TablatureFretFont fret_font_info_;
    loia::usize fret_preset_idx_ = 0; // the index of current fret font in fret font array
    double fret_y_offset_ = 0.0;      // the vertical offset to draw fret marks with respect to the string lines;
    double dead_fret_y_offset_ = 0.0;
    // (raster units); internally computed: depends upon _onString, _useNumbers
    // and the metrics of the fret font

    // the array of configured fonts
    static loia::Vec<TablatureFretFont> fret_fonts_;
    static loia::Vec<TablatureDurationFont> duration_fonts_;
    static loia::Vec<StaffType> presets_;
};
} // namespace engrave::score

export namespace engrave::score {
//---------------------------------------------------------
//   StaffTypeList
//    this list is instantiated for every staff
//    to keep track of staff type changes
//---------------------------------------------------------

struct StaffTypeList {
    StaffType &staff_type(const Fraction &);
    const StaffType &staff_type(const Fraction &f) const;
    StaffType *set_staff_type(const Fraction &, const StaffType &);
    bool remove_staff_type(const Fraction &);
    bool is_staff_type_start_from(const Fraction &) const;
    void move_staff_type(const Fraction &from, const Fraction &to);

    inline bool unique_staff_type() const { return staff_type_changes_.empty(); }

    loia::Pair<int, int> staff_type_range(const Fraction &) const;

    inline const loia::FlatMap<int, loia::Box<StaffType>> &staff_type_changes() const { return staff_type_changes_; }

    inline void copy_from_for_checkpoint(const StaffTypeList &other) {
        first_staff_type_ = other.first_staff_type_;
        staff_type_changes_.clear();
        for (const auto &[tick, st] : other.staff_type_changes_) {
            staff_type_changes_.emplace(tick, loia::make_box<StaffType>(*st));
        }
    }

private:
    StaffType first_staff_type_; // staff type at tick 0
    loia::FlatMap<int, loia::Box<StaffType>> staff_type_changes_;
};
} // namespace engrave::score
