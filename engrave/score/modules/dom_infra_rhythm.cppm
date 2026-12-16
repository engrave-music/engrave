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

module;
#include <loia/macros/assert.h>

export module engrave.score.dom:infra_rhythm;

import loia;
import engrave;
import engrave.base;
import engrave.draw;
import engrave.mpe;
import engrave.score.types;
import :fwd;
import :infra_id;

export namespace engrave::score {

struct Interval {
    loia::i8 diatonic = 0;
    loia::i8 chromatic = 0;

    Interval() = default;
    Interval(int diatonic, int chromatic);
    Interval(int chromatic);

    void flip();
    void reduce();
    Interval reduced();
    bool is_zero() const;

    inline bool operator==(const Interval &a) const { return diatonic == a.diatonic && chromatic == a.chromatic; }

    static Interval from_ornament_interval(OrnamentInterval orn_int);

    /// An array of all supported interval sorted by size.
    ///
    /// Because intervals can be spelled differently, this array
    /// tracks all the different valid intervals. They are arranged
    /// in diatonic then chromatic order.
    static const loia::Array<Interval, 26> all_intervals;

    /// Finds the most likely diatonic interval for a semitone distance. Uses
    /// the most common diatonic intervals.
    /// @param semitones The number of semitones in the chromatic interval.
    /// Negative semitones will simply be made positive.
    /// @return The number of diatonic steps in the interval.
    static int chromatic2diatonic(int semitones);
};
} // namespace engrave::score

export namespace engrave::score {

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

    loia::u8 state_[::engrave::score::max_acc_state] = {}; // (0 -- 4) | TIE_CONTEXT
    loia::Array<bool, ::engrave::score::max_acc_state> force_restate_accidental_;
};

extern Interval calculate_interval(Key key1, Key key2);
} // namespace engrave::score

export namespace engrave::score {
struct MidiNote;

inline constexpr int invalid_pitch = -1;
inline constexpr int min_pitch = 0;
inline constexpr int max_pitch = 127;

// a list of tpc's, with legal ranges, not really an enum, so no way to convert into a class
enum Tpc : signed char {
    TPC_INVALID = -9,
    TPC_F_BBB,
    TPC_C_BBB,
    TPC_G_BBB,
    TPC_D_BBB,
    TPC_A_BBB,
    TPC_E_BBB,
    TPC_B_BBB,
    TPC_F_BB,
    TPC_C_BB,
    TPC_G_BB,
    TPC_D_BB,
    TPC_A_BB,
    TPC_E_BB,
    TPC_B_BB,
    TPC_F_B,
    TPC_C_B,
    TPC_G_B,
    TPC_D_B,
    TPC_A_B,
    TPC_E_B,
    TPC_B_B,
    TPC_F,
    TPC_C,
    TPC_G,
    TPC_D,
    TPC_A,
    TPC_E,
    TPC_B,
    TPC_F_S,
    TPC_C_S,
    TPC_G_S,
    TPC_D_S,
    TPC_A_S,
    TPC_E_S,
    TPC_B_S,
    TPC_F_SS,
    TPC_C_SS,
    TPC_G_SS,
    TPC_D_SS,
    TPC_A_SS,
    TPC_E_SS,
    TPC_B_SS,
    TPC_F_SSS,
    TPC_C_SSS,
    TPC_G_SSS,
    TPC_D_SSS,
    TPC_A_SSS,
    TPC_E_SSS,
    TPC_B_SSS,
    TPC_MIN = TPC_F_BBB,
    TPC_MAX = TPC_B_SSS
};

inline constexpr int tpc_delta_semitone = 7;    // the delta in tpc value to go 1 semitone up or down
inline constexpr int tpc_delta_enharmonic = 12; // the delta in tpc value to reach the next (or prev) enharmonic spelling
//static constexpr int TPC_FIRST_STEP       = 3;  // the step of the first valid tpc (= F = step 3)
inline constexpr int pitch_delta_octave = 12; // the delta in pitch value to go 1 octave up or down
inline constexpr int step_delta_octave = 7;   // the number of steps in an octave
//static constexpr int STEP_DELTA_TPC       = 4;  // the number of steps in a tpc step (= a fifth = 4 steps)
inline constexpr int tpcs_per_step = (Tpc::TPC_MAX - Tpc::TPC_MIN + 1) / ::engrave::score::step_delta_octave;
inline constexpr int min_step = ::engrave::score::min_pitch * ::engrave::score::step_delta_octave / ::engrave::score::pitch_delta_octave;
inline constexpr int max_step = ::engrave::score::max_pitch * ::engrave::score::step_delta_octave / ::engrave::score::pitch_delta_octave;
inline constexpr int key_to_tpc_offset = (int) Tpc::TPC_C - (int) Key::C;

//---------------------------------------------------------
//   pitch2tpc
//    muse::Returns a default tpc for a given midi pitch.
//    Midi pitch 60 is middle C.
//---------------------------------------------------------

// pitch2tpc(pitch) replaced by pitch2tpc(pitch, Key::C, Prefer::NEAREST)

enum struct Prefer : char { FLATS = 8, NEAREST = 11, SHARPS = 13 };
enum struct NoteCaseType : signed char { AUTO = -1, CAPITAL = 0, LOWER, UPPER };

extern int pitch2tpc(int pitch, Key, Prefer prefer);

extern loia::String tpc2name(int tpc, NoteSpellingType spelling, NoteCaseType note_case, bool explicit_accidental = false,
                             bool full = false);
extern void tpc2name(int tpc, NoteSpellingType note_spelling, NoteCaseType note_case, loia::String &s, loia::String &acc,
                     bool explicit_accidental = false, bool full = false);
extern void tpc2name(int tpc, NoteSpellingType note_spelling, NoteCaseType note_case, loia::String &s, AccidentalVal &acc);
extern loia::String tpc_user_name(int tpc, int pitch, bool explicit_accidental = false, bool full = false);
extern int step2tpc(const loia::String &step_name, AccidentalVal alter);
extern int step2tpc(int step);
extern int step2tpc(int step, AccidentalVal alter);
extern int step2tpc_by_key(int step, Key);
extern int tpc2pitch(int tpc);
extern int tpc2step(int tpc);
extern int tpc2step_by_key(int tpc, Key, int &alter);
extern int tpc2alter_by_key(int tpc, Key);
extern int pitch2abs_step_by_key(int pitch, int tpc, Key, int &alter);
extern int abs_step2pitch_by_key(int step, Key);
extern int tpc2degree(int tpc, Key key);

// The digit ("1".."7") and ASCII accidental ("#", "bb", ...) of a tpc relative to a
// Jianpu tonic in a mode.
struct JianpuSpelling {
    loia::String step_name;
    loia::String accidental;
};

struct JianpuKeyMapping {
    KeyMode mode = KeyMode::MAJOR;
    int tonic_tpc = Tpc::TPC_C;

    bool operator==(const JianpuKeyMapping &) const = default;
};

extern int jianpu_tonic_tpc(Key relative_major_key, KeyMode mode);
extern JianpuSpelling tpc2_jianpu(int tpc, int tonic_tpc, KeyMode mode);
// Octave dots of a pitch: positive above, negative below the digit.
extern int pitch2_jianpu_octave(int pitch, int tpc, int tonic_tpc, KeyMode mode);
extern int pitch2_jianpu_octave(int pitch, int tpc, Key key, KeyMode mode);
extern JianpuKeyMapping jianpu_key_mapping(const KeySigEvent &ks);
extern loia::String jianpu_key_label(const KeySigEvent &ks);
extern loia::String jianpu_accidental_mark(const loia::String &acc_name);
extern int tpc_interval(int start_tpc, int interval, int alter);
extern int step2pitch_interval(int step, int alter);
extern loia::String tpc2_function(int tpc, Key key);
extern void tpc2_function(int tpc, Key key, loia::String &acc_name, loia::String &step_name);
extern int function2_tpc(const loia::String &s, Key key);
extern int function2_tpc(const loia::String &s, Key key, loia::usize &idx);
extern int convert_note(const loia::String &s, NoteSpellingType note_spelling, NoteCaseType &note_case, loia::usize &idx);
extern int clamp_enharmonic(int tpc, bool use_double_sharps_flats = true);
extern int clamp_pitch(int pitch);
extern int clamp_pitch_octaved(int pitch);
extern Key clamp_key(Key key, PreferSharpFlat prefer = PreferSharpFlat::NONE);
extern int key2_tpc(Key key);
extern Key tpc2_key(int tpc);

//---------------------------------------------------------
//   tpc2alter
//---------------------------------------------------------

inline AccidentalVal tpc2alter(int tpc) {
    return AccidentalVal(((tpc - Tpc::TPC_MIN) / ::engrave::score::tpc_delta_semitone) + int(AccidentalVal::MIN));
}

inline int playing_octave(int pitch, int tpc) {
    return ((pitch - static_cast<int>(tpc2alter(tpc))) / ::engrave::score::pitch_delta_octave) - 1;
}

extern char tpc2step_name(int tpc);
extern bool tpc_is_valid(int val);

inline bool pitch_is_valid(int pitch) { return pitch >= ::engrave::score::min_pitch && pitch <= ::engrave::score::max_pitch; }
} // namespace engrave::score

export namespace engrave::score {
struct RepeatListElement;
using RepeatListElementList = loia::Vec<loia::Box<RepeatListElement>>;

//---------------------------------------------------------
//   RepeatSegment
//---------------------------------------------------------

struct RepeatSegment {
public:
    int tick; // start tick
    int utick;
    double pause;
    int playback_count;

    RepeatSegment(int playback_count);

    void add_measure(Measure const *const);
    void add_measures(Measure const *const);
    bool contains_measure(Measure const *const) const;
    bool ends_with_measure(Measure const *const) const;
    bool starts_with_measure(Measure const *const) const;
    bool is_empty() const;
    int len() const;
    int end_tick() const;
    void pop_measure();

    inline Measure const *first_measure() const { return measure_list_.empty() ? nullptr : measure_list_.front(); }

    inline Measure const *last_measure() const { return measure_list_.empty() ? nullptr : measure_list_.back(); }

    const loia::Vec<const Measure *> &measure_list() const;

    friend bool operator==(const RepeatSegment &lhs, const RepeatSegment &rhs) noexcept;

    friend struct RepeatList;
private:
    loia::Vec<const Measure *> measure_list_;
};

struct RepeatSegmentInfo {
    int tick = 0;
    int end_tick = 0;
    int utick = 0;
};

//---------------------------------------------------------
//   RepeatList
//---------------------------------------------------------

struct RepeatList : loia::Vec<RepeatSegment *> {

public:
    RepeatList(Score *s);
    RepeatList(const RepeatList &) = delete;
    RepeatList &operator=(const RepeatList &) = delete;
    ~RepeatList();

    // Returns whether the published repeat structure changed.
    bool update(bool expand);

    inline void set_score_changed() { score_changed_ = true; }

    inline bool score_changed() const { return score_changed_; }

    void reset_for_rollback();

    inline const Score *score() const { return score_; }

    int utick2tick(int tick) const;
    int tick2utick(int tick) const;
    void update_uticks();
    int ticks() const;

    loia::Vec<RepeatSegment *>::const_iterator find_repeat_segment_from_u_tick(int utick) const;
    loia::Vec<RepeatSegmentInfo> segment_info_list() const;

private:
    friend struct CheckpointAccess;
    void before_rebuild();
    void clear_segments();
    void collect_repeat_list_elements();
    loia::Pair<loia::Vec<RepeatListElementList>::iterator, RepeatListElementList::iterator>
    find_marker(loia::String label, loia::Vec<RepeatListElementList>::iterator reference_section_it,
                RepeatListElementList::iterator reference_repeat_list_element_it);

    void perform_jump(loia::Vec<RepeatListElementList>::iterator section_it, RepeatListElementList::iterator repeat_list_element_target_it,
                      bool with_repeats, int *const playback_count, Volta const **const active_volta,
                      RepeatListElement const **const start_repeat_reference) const;
    void unwind();
    void flatten();

    Score *score_ = nullptr;

    bool expanded_ = false;
    bool score_changed_ = true;

    loia::BTreeSet<loia::Pair<Jump const *, int>> jumps_taken_; // take the jumps only once, so track them during unwind
    loia::Vec<RepeatListElementList> rl_elements_;              // all elements of the score that influence the RepeatList
};
} // namespace engrave::score

export namespace engrave::score {
int ticks_beat(int n);

//-------------------------------------------------------------------
//   BeatType
//-------------------------------------------------------------------

enum struct BeatType : unsigned char {
    DOWNBEAT,            // 1st beat of measure (rtick == 0)
    COMPOUND_STRESSED,   // e.g. eighth-note number 7 in 12/8
    SIMPLE_STRESSED,     // e.g. beat 3 in 4/4
    COMPOUND_UNSTRESSED, // e.g. eighth-note numbers 4 or 10 in 12/8
    SIMPLE_UNSTRESSED,   // "offbeat" e.g. beat 2 and 4 in 4/4 (i.e. the denominator unit)
    COMPOUND_SUBBEAT,    // e.g. any other eighth-note in 12/8 (i.e. the denominator unit)
    SUBBEAT              // does not fall on a beat
};

//-------------------------------------------------------------------
//   Time Signature Fraction   (n/d - numerator/denominator)
//-------------------------------------------------------------------

struct TimeSigFrac : Fraction {
public:
    using Fraction::Fraction;

    constexpr TimeSigFrac(int n = 0, int d = 1) : Fraction(n, d) {}

    inline TimeSigFrac(const Fraction &f) : TimeSigFrac(f.numerator(), f.denominator()) {}

    // isCompound? Note: 3/8, 3/16, ... are NOT considered compound.
    inline bool is_compound() const { return numerator() > 3 /*&& denominator() >= 8*/ && numerator() % 3 == 0; }

    // isBeatedCompound? Note: Conductors will beat the simple unit at slow tempos (<60 compound units per minute)
    // However, the meter is still considered to be compound (at least for our purposes).
    inline bool is_beated_compound(double tempo) const { return tempo2beats_per_minute(tempo) >= 60.0; }

    int d_unit_ticks() const;

    inline int ticks_per_measure() const { return numerator() * d_unit_ticks(); }

    inline int d_units_per_beat() const { return is_compound() ? 3 : 1; }

    inline int beat_ticks() const { return d_unit_ticks() * d_units_per_beat(); }

    inline int beats_per_measure() const { return numerator() / d_units_per_beat(); }

    int subbeat_ticks(int level) const;
    int max_subbeat_level() const;

    inline bool is_triple() const { return beats_per_measure() % 3 == 0; }

    inline bool is_duple() const {
        LOIA_DEBUG_ASSERT(!is_triple());
        return beats_per_measure() % 2 == 0;
    } // note: always test isTriple() first

    // MuseScore stores tempos in quarter-notes-per-second, so conversions to conventional beats-per-minute format are provided here:
    inline double tempo2beats_per_minute(double tempo) const { return tempo * denominator() * 15.0 / d_units_per_beat(); }

    inline double beats_per_minute2tempo(double bpm) const { return bpm * d_units_per_beat() / (15.0 * denominator()); }

    BeatType rtick2beat_type(int rtick) const;
    int rtick2subbeat_level(int rtick) const; // returns negative value if not on a well-defined subbeat

    BeatType strongest_beat_in_range(int rtick1, int rtick2, int *d_units_crossed = 0, int *subbeat_tick = 0,
                                     bool save_last = false) const;                            // range is exclusive
    int strongest_subbeat_level_in_range(int rtick1, int rtick2, int *subbeat_tick = 0) const; // range is exclusive

    inline int ticks_past_d_unit(int rtick) const { return rtick % d_unit_ticks(); } // returns 0 if rtick is exactly on a dUnit

    inline int ticks_to_next_d_unit(int rtick) const {
        return d_unit_ticks() - ticks_past_d_unit(rtick);
    } // returns dUnitTicks() if rtick is on a dUnit

    inline int ticks_past_beat(int rtick) const { return rtick % beat_ticks(); } // returns 0 if rtick is exactly on a beat

    inline int ticks_to_next_beat(int rtick) const {
        return beat_ticks() - ticks_past_beat(rtick);
    } // returns beatTicks() if rtick is on a beat

    inline int ticks_past_subbeat(int rtick, int level) const { return rtick % subbeat_ticks(level); }

    inline int ticks_to_next_subbeat(int rtick, int level) const { return subbeat_ticks(level) - ticks_past_subbeat(rtick, level); }
};

//-------------------------------------------------------------------
//   Time Signature Event
//    Incomplete measures as for example pickup measures have
//    a nominal duration different from actual duration.
//-------------------------------------------------------------------

struct SigEvent {
    constexpr SigEvent() : bar_(0) {} ///< default SigEvent is invalid

    inline SigEvent(const Fraction &s, int bar = 0) : timesig_(s), nominal_(s), bar_(bar) {}

    inline SigEvent(const Fraction &s, const Fraction &ss, int bar = 0) : timesig_(s), nominal_(ss), bar_(bar) {}

    bool operator==(const SigEvent &e) const noexcept;

    inline bool valid() const { return timesig_.is_valid(); }

    inline loia::String print() const { return timesig_.to_string(); }

    inline TimeSigFrac timesig() const { return timesig_; }

    inline void set_timesig(const TimeSigFrac &f) { timesig_ = f; }

    inline TimeSigFrac nominal() const { return nominal_; }

    inline void set_nominal(const TimeSigFrac &f) { nominal_ = f; }

    inline int bar() const { return bar_; }

    inline void set_bar(int val) { bar_ = val; }

private:

    TimeSigFrac timesig_;
    TimeSigFrac nominal_;
    int bar_ = 0; ///< precomputed value
};

//---------------------------------------------------------
//   SigList
//---------------------------------------------------------

struct TimeSigMap : loia::FlatMap<int, SigEvent> {

public:
    inline TimeSigMap() {}

    static const TimeSigFrac default_time_signature;

    void add(int tick, const Fraction &);
    void add(int tick, const SigEvent &ev);

    void del(int tick);

    void clear_range(int tick1, int tick2);

    void dump() const;

    const SigEvent &timesig(int tick) const;

    inline const SigEvent &timesig(const Fraction &f) const { return timesig(f.ticks()); }

    void tick_values(int t, int *bar, int *beat, int *tick) const;
    int bar2tick(int bar, int beat) const;
    loia::String pos(int t) const;

    unsigned raster(unsigned tick, int raster) const;
    unsigned raster1(unsigned tick, int raster) const; // round down
    unsigned raster2(unsigned tick, int raster) const; // round up
    int raster_step(unsigned tick, int raster) const;

    void normalize();
};
} // namespace engrave::score

export namespace engrave::score {

struct Swing {
    struct ChordDurationAdjustment {
        double remaining_duration_multiplier = 0.;
        double duration_multiplier = 0.;

        bool is_null() const;
    };

    static ChordDurationAdjustment apply_swing(const Chord *chord, const SwingParameters &params);
    static void swing_adjust_params(const Chord *chord, const SwingParameters &params, int &on_time, int &gate_time);
};
} // namespace engrave::score

export namespace engrave::score {
using PausesMap = loia::BTreeMap<int, double>;          // utick -> held seconds
using TempoValues = loia::Vec<loia::Pair<int, double>>; // utick -> bps, sorted by utick, no duplicate uticks

struct TempoTimePoint {
    int utick = 0;
    double time = 0.0;  // cumulative nominal elapsed time at utick, pauses already included
    double bps = 0.0;   // tempo held flat from utick until the next point (or indefinitely, for the last one)
    double pause = 0.0; // seconds held at utick before "time" was reached, if this point is a pause
};

struct TempoTimeline {
    void rebuild(const AutomationCurve &tempo_curve, const PausesMap &pauses);
    void rebuild(const TempoValues &tempo_values, const PausesMap &pauses);

    double utick2utime(int utick) const;
    int utime2utick(double time) const;
    BeatsPerSecond tempo(int utick) const;

    inline const PausesMap &pauses() const { return pauses_; }

    inline const loia::Vec<TempoTimePoint> &points() const { return points_; }

    inline const BeatsPerSecond &tempo_multiplier() const { return tempo_multiplier_; }

    void set_tempo_multiplier(const BeatsPerSecond &bps);

private:
    loia::Vec<TempoTimePoint> points_; // sorted by utick for O(logN) lookup
    PausesMap pauses_;
    BeatsPerSecond tempo_multiplier_ = 1.0;
};

// Runtime playback options are independent of serialized authored tempo curves.
struct RuntimeTempoState {
    BeatsPerSecond multiplier = 1.0;
    loia::Optional<TempoTimeline> override_timeline;
};
} // namespace engrave::score

export namespace engrave::score {
//---------------------------------------------------------
//   KeyList
//    this list is instantiated for every staff
//    to keep track of key signature changes
//---------------------------------------------------------

struct KeyList : loia::BTreeMap<int, KeySigEvent> {
public:
    inline KeyList() {}

    KeySigEvent key(int tick) const;
    KeySigEvent prev_key(int tick) const;
    void set_key(int tick, KeySigEvent);
    int next_key_tick(int tick) const;
    int current_key_tick(int tick) const;
};
} // namespace engrave::score

export namespace engrave::score {

//---------------------------------------------------------
//   TDuration
//---------------------------------------------------------

struct TDuration {
    inline TDuration() : val_(DurationType::V_INVALID), dots_(0) {}

    TDuration(const Fraction &l, bool truncate = false, int max_dots = 4, DurationType max_type = DurationType::V_LONG);

    inline TDuration(DurationType t) : val_(t), dots_(0) {}

    inline TDuration(DurationTypeWithDots t) : val_(t.type), dots_(t.dots) {}

    inline DurationType type() const { return val_; }

    inline DurationTypeWithDots type_with_dots() const { return DurationTypeWithDots(val_, dots_); }

    inline bool is_valid() const { return val_ != DurationType::V_INVALID; }

    inline bool is_zero() const { return val_ == DurationType::V_ZERO; }

    inline bool is_measure() const { return val_ == DurationType::V_MEASURE; }

    void set_val(int tick);
    void set_type(DurationType t);

    Fraction ticks() const;

    bool operator==(const TDuration &t) const noexcept = default;

    inline bool operator==(const DurationType &t) const noexcept { return t == val_; }

    inline loia::StrongOrdering operator<=>(const TDuration &t) const noexcept {
        if (auto c = t.val_ <=> val_; c != 0) return c;
        return dots_ <=> t.dots_;
    }

    TDuration &operator-=(const TDuration &t);

    inline TDuration operator-(const TDuration &t) const { return TDuration(*this) -= t; }

    TDuration &operator+=(const TDuration &t);

    inline TDuration operator+(const TDuration &t) const { return TDuration(*this) += t; }

    NoteHeadType head_type() const;
    int hooks() const;
    bool has_stem() const;

    inline TDuration shift(int n_steps) const {
        TDuration d(type());
        d.shift_type(n_steps);
        return d;
    } // dots are not retained

    inline TDuration shift_retain_dots(int n_steps, bool step_dotted = false) const {
        TDuration d(type());
        d.set_dots(dots_);
        d.shift_type(n_steps, step_dotted);
        return d;
    }

    inline int dots() const { return dots_; }

    void set_dots(int v);
    Fraction fraction() const;
    static bool is_valid(Fraction f);

private:
    void shift_type(int n_steps, bool step_dotted = false);
    void truncate_to_fraction(const Fraction &l, int max_dots);
    bool set_dots_to_fit_fraction(const Fraction &l, int max_dots);

    DurationType val_ = DurationType::V_INVALID;
    int dots_ = 0;
};

loia::Vec<TDuration> to_duration_list(Fraction l, bool use_dots, int max_dots = 4, bool print_rest_remains = true);
loia::Vec<TDuration> to_rhythmic_duration_list(const Fraction &l, bool is_rest, Fraction rtick_start, const TimeSigFrac &nominal,
                                               Measure *msr, int max_dots, const Fraction &time_stretch = Fraction(1, 1));

bool force_rhythmic_split(bool is_rest, BeatType start_beat, BeatType end_beat, int beats_crossed, BeatType strongest_beat_crossed,
                          const TimeSigFrac &nominal);
bool force_rhythmic_split_simple(bool is_rest, BeatType start_beat, BeatType end_beat, int beats_crossed, BeatType strongest_beat_crossed);
bool force_rhythmic_split_compound(bool is_rest, BeatType start_beat, BeatType end_beat, int beats_crossed,
                                   BeatType strongest_beat_crossed);

void populate_rhythmic_list(loia::Vec<TDuration> *d_list, const Fraction &l, bool is_rest, const Fraction &rtick_start,
                            const TimeSigFrac &nominal, int max_dots);
void split_compound_beats_for_list(loia::Vec<TDuration> *d_list, const Fraction &l, bool is_rest, const Fraction &rtick_start,
                                   const TimeSigFrac &nominal, int max_dots);
} // namespace engrave::score

export namespace engrave::score {
enum struct SegmentType;

//---------------------------------------------------------
//   TrackList
//---------------------------------------------------------

struct TrackList : loia::Vec<EngravingItem *> {

public:
    struct WrittenChordSpan {
        Chord *first = nullptr;
        Chord *last = nullptr;
    };

    using WrittenChordMap = loia::HashMap<const Chord *, WrittenChordSpan>;

    inline TrackList(ScoreRange *r) { range_ = r; }

    ~TrackList();

    inline Fraction ticks() const { return duration_; }

    inline ScoreRange *range() const { return range_; }

    inline track_idx_t track() const { return track_; }

    inline void set_track(track_idx_t val) { track_ = val; }

    void read(Segment *fs, const Segment *ls);
    engrave::Result<void> write(Score *, const Fraction &, WrittenChordMap *written_chords = nullptr) const;

    void append_gap(const Fraction &, Score *score);
    bool truncate(const Fraction &);
    void dump() const;

private:

    Tuplet *write_tuplet(Tuplet *parent, Tuplet *tuplet, Measure *&measure, Fraction &rest,
                         WrittenChordMap *written_chords = nullptr) const;
    void append(EngravingItem *);
    void append_tuplet(Tuplet *src_tuplet, Tuplet *dst_tuplet);
    void combine_tuplet(Tuplet *dst, Tuplet *src);

    Fraction duration_;
    ScoreRange *range_ = nullptr;
    track_idx_t track_ = 0;
};

//---------------------------------------------------------
//   Annotation
//---------------------------------------------------------

struct Annotation {
    Fraction tick;
    SegmentType seg_type{};
    EngravingItem *e = nullptr;
};

//---------------------------------------------------------
//   ScoreRange
//---------------------------------------------------------

struct ScoreRange {
    inline ScoreRange() {}

    ~ScoreRange();
    void read(Segment *first, Segment *last, bool read_spanner = true);
    engrave::Result<void> write(Score *, const Fraction &);
    Fraction ticks() const;

    inline Segment *first() const { return first_; }

    inline Segment *last() const { return last_; }

    void fill(const Fraction &);
    bool truncate(const Fraction &);

protected:
    loia::Vec<Spanner *> spanner_;
    loia::Vec<Annotation> annotations_;

private:
    struct BarLinesBackup {
        Fraction s_position;
        bool former_measure_start_or_end;
        BarLine *bl = nullptr;
    };

    loia::Vec<BarLinesBackup> bar_lines_;

    void backup_bar_lines(Segment *first, Segment *last);
    bool insert_bar_line(Measure *m, const BarLinesBackup &bar_line) const;
    void restore_bar_lines(Score *score, const Fraction &tick) const;
    void delete_bar_lines();

    struct BreaksBackup {
        Fraction s_position;
        LayoutBreakType l_break_type;
    };

    loia::Vec<BreaksBackup> breaks_;

    void backup_breaks(Segment *first, Segment *last);
    void restore_breaks(Score *score, const Fraction &tick) const;

    struct StartEndRepeatBackup {
        Fraction s_position;
        bool is_start_repeat;
    };

    loia::Vec<StartEndRepeatBackup> start_end_repeats_;

    void backup_repeats(Segment *first, Segment *last);
    void restore_repeats(Score *score, const Fraction &tick) const;

    struct SpacerBackup {
        Fraction s_position;
        staff_idx_t staff_idx;
        Spacer *s = nullptr;
    };

    void backup_spacers(Segment *first, Segment *last);
    void restore_spacers(Score *score, const Fraction &tick) const;
    void delete_spacers();

    struct JumpsMarkersBackup {
        Fraction s_position;
        EngravingItem *e = nullptr;
    };

    bool end_of_measure_element(EngravingItem *e) const;
    void backup_jumps_and_markers(Segment *first, Segment *last);
    void restore_jumps_and_markers(Score *score, const Fraction &tick) const;
    void delete_jumps_and_markers();

    void restore_volta(Score *score, const Fraction &tick, Volta *v) const;

    struct NoteEndpointRef {
        const Chord *range_chord = nullptr;
        SourceHandle staff;
        bool is_grace = false;
        bool is_after_grace = false;
        loia::usize grace_index = 0;
        int pitch = 0;
        int string = 0;
        int tpc1 = 0;
        int tpc2 = 0;
        loia::usize note_ordinal = 0;
        loia::Optional<loia::usize> local_grace;

        bool matches(const Note &note) const;
        SourceHandle external_note;
    };

    struct NoteSpannerCopy {
        Spanner *spanner = nullptr;
        NoteEndpointRef start;
        NoteEndpointRef end;
        bool single_note = false;
    };

    struct NoteSpannerBackup {
        loia::Vec<NoteSpannerCopy> copies;
    };

    struct LocalGraceBackup {
        const Chord *source = nullptr;
        const Chord *range_chord = nullptr;
        SourceHandle staff;
        Chord *grace = nullptr;
        loia::usize split_grace_index = 0;
    };

    struct LocalGraceTieBackup {
        Tie *tie = nullptr;
        NoteEndpointRef start;
        NoteEndpointRef end;
    };

    void record_read_chord(const Chord *src, const Chord *dst);
    bool can_absorb_continuation(const Chord *range_chord, const Chord *continuation) const;
    loia::usize backup_local_grace(const Chord &chord, const Chord *range_chord, SourceHandle staff);
    bool make_note_endpoint_ref(Note *note, NoteEndpointRef &out);
    void backup_note_spanners(const Fraction &stick, const Fraction &etick);
    void restore_note_spanners(Score *score, const TrackList::WrittenChordMap &written_chords) const;
    void delete_note_spanners();

    friend struct TrackList;

    void clear();
    loia::Vec<loia::Box<TrackList>> tracks_;
    loia::Vec<Tie *> start_ties_;
    loia::Vec<SpacerBackup> spacers_;
    loia::Vec<JumpsMarkersBackup> jumps_markers_;
    loia::HashMap<const Chord *, const Chord *> read_chords_;
    loia::HashSet<const Chord *> continuation_boundaries_;
    loia::Vec<NoteSpannerBackup> note_spanners_;
    loia::Vec<LocalGraceBackup> local_graces_;
    loia::Vec<LocalGraceTieBackup> local_grace_ties_;
    Segment *first_ = nullptr;
    Segment *last_ = nullptr;
};
} // namespace engrave::score

export namespace engrave::score {

//---------------------------------------------------------
//   @@ Groups
///    GroupNodes must be sorted by tick
//---------------------------------------------------------

struct Groups {
    inline Groups() {}

    inline Groups(const GroupNodes &nodes) : nodes_(nodes) {}

    inline const GroupNodes &nodes() const { return nodes_; }

    inline bool empty() const { return nodes_.empty(); }

    inline void add_node(const GroupNode &n) { nodes_.push_back(n); }

    BeamMode beam_mode(int tick, DurationType d) const;
    void add_stop(int pos, DurationType d, BeamMode bm);

    inline bool operator==(const Groups &g) const noexcept {
        if (g.nodes_.size() != nodes_.size()) {
            return false;
        }
        for (loia::usize i = 0; i < nodes_.size(); ++i) {
            if (!(g.nodes_[i] == nodes_[i])) {
                return false;
            }
        }
        return true;
    }

    void dump(const char *) const;

    static const Groups &endings(const Fraction &f);
    static BeamMode base_beam_mode(const ChordRest *cr, const ChordRest *prev = 0);
    static BeamMode base_beam_mode(const ChordRest *cr, const ChordRest *prev, TDuration duration);
    static BeamMode grace_beam_mode(const ChordRest *cr);
    static BeamMode actual_beam_mode(const ChordRest *cr, const ChordRest *prev);
    static BeamMode actual_beam_mode(const ChordRest *cr, const ChordRest *prev, const loia::HashMap<int, TDuration> *beat_subdivision);

private:
    GroupNodes nodes_;
};
} // namespace engrave::score
