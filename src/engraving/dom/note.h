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

#include <loia/fn.h>
#include <loia/math.h>
#include <loia/optional.h>
#include <loia/small_vec.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "containers.h"
#include "engravingitem.h"
#include "interval.h"
#include "notedotdata.h"
#include "noteevent.h"
#include "noteval.h"
#include "pitchspelling.h"
#include "symbol.h"
#include "tie.h"
#include "tiejumppointlist.h"

namespace mu::engraving {
struct Accidental;
struct AccidentalState;
struct Chord;
struct Factory;
struct LaissezVib;
struct PartialTie;
struct Score;
struct Spanner;
struct StaffType;
struct Text;
struct Tie;
enum class AccidentalType : unsigned char;
enum class NoteType : unsigned char;
struct NoteParenthesisInfo;

inline constexpr int max_dots = 4;

// LINE ATTACHMENT POINT
// Represents the attachment point of any line (tie, slur, glissando...)
// with respect to the note. Each note can hold a vector of line attach points, which
// it may use to make spacing decision with the surrounding items.
struct LineAttachPoint {
    inline LineAttachPoint(EngravingItem *l, double x, double y, bool start) : line_(l), pos_(PointF(x, y)), start_(start) {}

    inline const EngravingItem *line() const { return line_; }

    inline const PointF pos() const { return pos_; }

    inline bool start() const { return start_; }

private:
    EngravingItem *line_ = nullptr;
    PointF pos_ = PointF(0.0, 0.0);
    bool start_ = true;
};

struct NoteHead final : Symbol {
private:
    DECLARE_CLASSOF(ElementType::NOTEHEAD)

public:
    NoteHead(DummyParentOr<Note> parent);

    inline NoteHead(const NoteHead &nh) : Symbol(ElementType::NOTEHEAD, nh) {}

    NoteHead &operator=(const NoteHead &) = delete;

    NoteHeadGroup head_group() const;
};

inline NoteHead *to_note_head(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_note_head());
    return static_cast<NoteHead *>(e);
}

inline const NoteHead *to_note_head(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_note_head());
    return static_cast<const NoteHead *>(e);
}

inline const int invalid_line = -10000;

///    Graphic representation of a note.
//
//   @P accidental       Accidental       note accidental (null if none)
//   @P accidentalType   int              note accidental type
//   @P dotsCount        int              number of note dots (read only)
//   @P elements         array[EngravingItem]   list of elements attached to notehead
//   @P fret             int              fret number in tablature
//   @P ghost            bool             ghost note (guitar: death note)
//   @P headScheme       enum (NoteHeadScheme.HEAD_AUTO, .HEAD_NORMAL, .HEAD_PITCHNAME, .HEAD_PITCHNAME_NO_ACCIDENTALS, .HEAD_PITCHNAME_GERMAN, .HEAD_PITCHNAME_GERMAN_NO_ACCIDENTALS, .HEAD_SHAPE_NOTE_4, .HEAD_SHAPE_NOTE_7_AIKIN, .HEAD_SHAPE_NOTE_7_FUNK, .HEAD_SHAPE_NOTE_7_WALKER, .HEAD_SOLFEGE, .HEAD_SOLFEGE_FIXED)
//   @P headGroup        enum (NoteHeadGroup.HEAD_NORMAL, .HEAD_BREVIS_ALT, .HEAD_CROSS, .HEAD_DIAMOND, .HEAD_DO, .HEAD_FA, .HEAD_LA, .HEAD_MI, .HEAD_RE, .HEAD_SLASH, .HEAD_LARGE_DIAMOND, .HEAD_SOL, .HEAD_TI, .HEAD_XCIRCLE, .HEAD_TRIANGLE)
//   @P headType         enum (NoteHeadType.HEAD_AUTO, .HEAD_BREVIS, .HEAD_HALF, .HEAD_QUARTER, .HEAD_WHOLE)
//   @P hidden           bool             hidden, not played note (read only)
//   @P line             int              notehead position (read only)
//   @P mirror           bool             mirror notehead on x axis (read only)
//   @P pitch            int              midi pitch
//   @P play             bool             play note
//   @P ppitch           int              actual played midi pitch (honoring ottavas) (read only)
//   @P isSmall          bool             small notehead
//   @P string           int              string number in tablature
//   @P subchannel       int              midi subchannel (for midi articulation) (read only)
//   @P tieBack          Tie              note backward tie (null if none, read only)
//   @P tieFor           Tie              note forward tie (null if none, read only)
//   @P tpc              int              tonal pitch class, as per concert pitch setting
//   @P tpc1             int              tonal pitch class, non transposed
//   @P tpc2             int              tonal pitch class, transposed
//   @P tuning           float            tuning offset in cent
//   @P userDotPosition  enum (Direction.AUTO, Direction.DOWN, Direction.UP)
//   @P userMirror       enum (DirectionH.AUTO, DirectionH.LEFT, DirectionH.RIGHT)
//   @P veloOffset       int
//   @P veloType         enum (Note.OFFSET_VAL, Note.USER_VAL)

struct Note final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::NOTE)

public:
    AuthoredOverrideTable authored_overrides;

    enum class SlideType : unsigned char { UNDEFINED = 0, UP_TO_NOTE, DOWN_TO_NOTE, UP_FROM_NOTE, DOWN_FROM_NOTE };

    enum DisplayFretOption : signed char { HIDE = -1, NO_HARMONIC, NATURAL_HARMONIC, ARTIFICIAL_HARMONIC };

    ~Note();

    inline void clear_dom_links_for_rollback() noexcept {
        accidental_ = {};
        el_.clear();
        tie_for_ = {};
        tie_back_ = {};
        spanner_for_.clear();
        spanner_back_.clear();
        EngravingItem::clear_dom_links_for_rollback();
    }

    inline void rebind_jump_points_after_restore() noexcept { jump_points_.rebind_owner(this); }

    loia::Vec<Note *> compound_notes() const;

    Note &operator=(const Note &) = delete;

    inline Chord *chord() const noexcept {
        const ObjectId p = parent_id();
        return p.type() == ElementType::CHORD ? resolve_dom_handle(score_, DomHandle<Chord>{p.id}) : nullptr;
    }

    void set_ownership_parent(DummyParentOr<Chord> ch);

    void unlink_tracked_impl();

    double mag_impl() const;
    EngravingItem *element_base_impl() const;

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);
    void set_track_impl(track_idx_t val);

    staff_idx_t v_staff_idx_impl() const;

    int play_ticks() const;
    Fraction play_ticks_fraction() const;

    double head_width() const;
    double head_height() const;
    double tab_head_width(const StaffType *tab = 0) const;
    double tab_head_height(const StaffType *tab = 0) const;
    PointF stem_down_nw() const;
    PointF stem_up_se() const;
    double bbox_x_shift() const;
    double notehead_center_x() const;
    double bbox_right_pos() const;
    double head_body_width() const;
    double outside_tie_attach_x(bool up) const;

    inline NoteHeadScheme head_scheme() const { return head_scheme_; }

    void update_head_group(const NoteHeadGroup head_group);

    inline NoteHeadGroup head_group() const { return head_group_; }

    inline NoteHeadType head_type() const { return head_type_; }

    void set_head_scheme(NoteHeadScheme val);
    void set_head_group(NoteHeadGroup val);
    void set_head_type(NoteHeadType t);

    void set_pitch(int val, bool notify_about_changed = true);
    void set_pitch(int pitch, int tpc1, int tpc2);

    inline int pitch() const { return pitch_; }

    inline double cent_offset() const { return cent_offset_; }

    inline void set_cent_offset(double v) { cent_offset_ = v; }

    inline int quarter_tone_offset() const { return static_cast<int>(loia::round(cent_offset_ / 50)); }

    int ottave_capo_fret() const;
    int linked_ottava_pitch_offset() const;
    int ppitch() const; // playback pitch
    int epitch() const; // effective pitch
    int octave() const;
    int playing_octave() const;

    inline double tuning() const { return tuning_; }

    inline void set_tuning(double v) { tuning_ = v; }

    double playing_tuning() const;

    int transposition() const;

    inline bool fixed() const { return fixed_; }

    inline void set_fixed(bool v) { fixed_ = v; }

    inline int fixed_line() const { return fixed_line_; }

    inline void set_fixed_line(int v) { fixed_line_ = v; }

    int tpc() const;

    inline int tpc1() const { return tpc_[0]; } // non transposed tpc

    inline int tpc2() const { return tpc_[1]; } // transposed tpc

    void set_tpc(int v);

    inline void set_tpc1(int v) { tpc_[0] = v; }

    inline void set_tpc2(int v) { tpc_[1] = v; }

    void set_tpc_from_pitch(Prefer prefer = Prefer::NEAREST);
    int tpc1default(int pitch) const;
    int tpc2default(int pitch) const;
    int transpose_tpc(int tpc) const;

    int playing_tpc() const;

    inline Accidental *accidental() const noexcept { return resolve_dom_handle(score_, accidental_); }

    inline AccidentalId accidental_id() const noexcept { return accidental_; }

    void set_accidental(Accidental *a);

    AccidentalType accidental_type() const;
    void set_accidental_type(AccidentalType type);

    int line() const;

    inline void set_line(int n) { line_ = n; }

    inline int fret() const { return fret_; }

    inline void set_fret(int val) { fret_ = val; }

    inline float harmonic_fret() const { return harmonic_fret_; }

    inline void set_harmonic_fret(float val) { harmonic_fret_ = val; }

    inline int harmonic_pitch_offset() const { return harmonic_pitch_offset_; }

    inline void set_harmonic_pitch_offset(int val) { harmonic_pitch_offset_ = val; }

    inline DisplayFretOption display_fret() const { return display_fret_; }

    inline void set_display_fret(DisplayFretOption val) { display_fret_ = val; }

    inline loia::String fret_string() const { return ldata()->fret_string; }

    bool negative_fret_used() const;

    inline int string() const { return string_; }

    inline void set_string(int val) { string_ = val; }

    int string_or_line() const;

    inline bool ghost() const { return ghost_; }

    inline bool display_ghost() const {
        const auto *ld = ldata();
        return is_layout_data_current() ? ld->ghost.value_or(ghost_) : ghost_;
    }

    inline bool display_visible() const {
        const auto *ld = ldata();
        return is_layout_data_current() ? ld->visible.value_or(visible()) : visible();
    }

    bool collect_for_drawing_impl() const;

    inline void set_ghost(bool val) { ghost_ = val; }

    inline bool dead_note() const { return dead_note_; }

    inline void set_dead_note(bool dead_note) { dead_note_ = dead_note; }

    inline bool fret_conflict() const { return fret_conflict_; }

    inline void set_fret_conflict(bool val) { fret_conflict_ = val; }

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);

    inline bool is_small() const { return is_small_; }

    void set_small(bool val);

    inline bool play() const { return play_; }

    inline void set_play(bool val) { play_ = val; }

    GuitarBend *bend_for() const;
    GuitarBend *bend_back() const;
    GuitarBend *dive_for() const;
    GuitarBend *dive_back() const;

    Tie *tie_for() const;
    Tie *tie_back() const;

    inline TieId tie_for_id() const noexcept { return tie_for_; }

    inline TieId tie_back_id() const noexcept { return tie_back_; }

    Tie *tie_for_non_partial() const;
    Tie *tie_back_non_partial() const;
    LaissezVib *laissez_vib() const;
    PartialTie *incoming_partial_tie() const;
    PartialTie *outgoing_partial_tie() const;
    void set_tie_for(Tie *t);
    void set_tie_back(Tie *t);
    Note *first_tied_note(bool ignore_playback = true) const;
    Note *last_tied_note(bool ignore_playback = true) const;

    int unison_index() const;
    void disconnect_tied_notes();
    void connect_tied_notes();

    void setup_after_read(const Fraction &tick, bool paste_mode);

    inline bool hidden() const { return hidden_; }

    inline void set_hidden(bool val) { hidden_ = val; }

    inline bool dots_hidden() const { return ldata()->dots_hidden; }

    NoteType note_type() const;

    inline DomHandleRange<EngravingItem> el() const noexcept { return DomHandleRange<EngravingItem>(score(), el_.as_span()); }

    inline const loia::Vec<ItemId> &el_ids() const noexcept { return el_; }

    inline int subchannel() const { return subchannel_; }

    inline void set_subchannel(int val) { subchannel_ = val; }

    inline DirectionH user_mirror() const { return user_mirror_; }

    inline void set_user_mirror(DirectionH d) { user_mirror_ = d; }

    inline DirectionV user_dot_position() const { return user_dot_position_; }

    inline void set_user_dot_position(DirectionV d) { user_dot_position_ = d; }

    inline DirectionV dot_position() const { return ldata()->dot_position; }

    bool dot_is_up() const; // actual dot position

    void reset_impl();

    float user_velocity_fraction() const;

    inline int user_velocity() const { return user_velocity_; }

    inline void set_user_velocity(int v) { user_velocity_ = v; }

    void set_on_time_offset(int v);
    void set_off_time_offset(int v);

    int customize_velocity(int velo) const;

    inline const NoteDotData *dot(int n) const { return n >= 0 && loia::usize(n) < dots().size() ? &dots()[n] : nullptr; }

    const loia::Vec<NoteDotData> &dots() const;

    struct JianpuOctaveDotData {
        PointF pos;
        RectF bbox;
        double radius = 0.0;
        double len = 0.0;
        track_idx_t track = muse::nidx;
        bool above = false;
        bool visible = true;
    };

    const loia::Vec<JianpuOctaveDotData> &jianpu_octave_dots() const;

    inline loia::String jianpu_digit() const { return has_layout_data() ? ldata()->jianpu_digit : loia::String(); }

    inline loia::String jianpu_accidental() const { return has_layout_data() ? ldata()->jianpu_accidental : loia::String(); }

    void update_accidental(AccidentalState *);
    void update_line();
    void set_nval(const NoteVal &, Fraction = {-1, 1});

    inline NoteEventList &play_events() { return play_events_; }

    inline const NoteEventList &play_events() const { return play_events_; }

    inline NoteEvent *note_event(int idx) { return &play_events_[idx]; }

    inline void set_play_events(const NoteEventList &l) { play_events_ = l; }

    loia::SmallVec<Spanner *, 4> spanner_for() const;
    loia::SmallVec<Spanner *, 4> spanner_back() const;

    inline const loia::Vec<SpannerId> &spanner_for_ids() const noexcept { return spanner_for_; }

    inline const loia::Vec<SpannerId> &spanner_back_ids() const noexcept { return spanner_back_; }

    void add_spanner_back(Spanner *e);
    bool remove_spanner_back(Spanner *e);
    void add_spanner_for(Spanner *e);
    bool remove_spanner_for(Spanner *e);

    bool transpose_diatonic(int interval, bool keep_alterations, bool use_double_accidentals);
    bool transpose(Interval interval, bool use_double_sharps_flats);

    void local_spatium_changed_impl(double old_value, double new_value);
    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;
    void style_changed_impl();

    void set_score_impl(Score *s);

    static SymId note_head(int direction, NoteHeadGroup, NoteHeadType, int tpc, Key key, NoteHeadScheme scheme);
    static SymId note_head(int direction, NoteHeadGroup, NoteHeadType);
    NoteVal note_val() const;

    loia::Vec<Note *> tied_notes() const;

    inline void set_off_time_type(int v) { off_time_type_ = v; }

    inline void set_on_time_type(int v) { on_time_type_ = v; }

    inline int off_time_type() const { return off_time_type_; }

    inline int on_time_type() const { return on_time_type_; }

    void attach_slide(SlideType slide_type);

    bool has_slide_to_note() const;
    bool has_slide_from_note() const;

    inline SlideType slide_to_type() const { return slide_to_type_; }

    inline SlideType slide_from_type() const { return slide_from_type_; }

    void set_parentheses_mode_impl(const ParenthesesMode &v, bool add_to_linked = true, bool generated = false);

    const NoteParenthesisInfo *parenthesis_info() const;

    inline void set_harmonic(bool val) { harmonic_ = val; }

    inline bool harmonic() const { return harmonic_; }

    bool is_grace() const;

    bool is_pre_bend_or_dive_start() const;
    bool is_grace_bend_start() const;
    bool is_continuation_of_bend() const;

    bool has_another_straight_above_or_below(bool above) const;

    inline loia::Vec<LineAttachPoint> &line_attach_points() { return mutldata()->line_attach_points; }

    inline const loia::Vec<LineAttachPoint> &line_attach_points() const { return ldata()->line_attach_points; }

    inline void add_start_line_attach_point(PointF point, EngravingItem *line) { add_line_attach_point(point, line, true); }

    inline void add_end_line_attach_point(PointF point, EngravingItem *line) { add_line_attach_point(point, line, false); }

    PointF pos_in_staff_coordinates();

    inline bool is_trill_cue_note() const { return is_trill_cue_note_; }

    void set_is_trill_cue_note(bool v);

    SymId note_head() const;
    // Source symbol for an explicit direction, without reading display caches.
    SymId note_head(int direction) const;
    bool is_note_name() const;

    void update_fretting_for_ties_and_bends();
    bool should_hide_fret() const;
    bool should_force_show_fret() const;

    void set_visible_impl(bool v);

    inline bool override_bend_visibility_rules() const { return override_bend_visibility_rules_; }

    inline void set_override_bend_visibility_rules(bool v) { override_bend_visibility_rules_ = v; }

    inline bool hide_generated_parens() const { return hide_generated_parens_; }

    inline void set_hide_generated_parens(bool v) { hide_generated_parens_ = v; }

    inline TieJumpPointList *tie_jump_points() { return &jump_points_; }

    inline const TieJumpPointList *tie_jump_points() const { return &jump_points_; }

    bool is_exact_unison(Note *other);

    struct LayoutData : public EngravingItem::LayoutData {
        bool dots_hidden = false;
        loia::String fret_string;
        loia::Vec<LineAttachPoint> line_attach_points;
        DirectionV dot_position = DirectionV::AUTO;
        loia::Vec<NoteDotData> dots;
        // Jianpu display derived from pitch and key during layout; the note itself stays unchanged.
        loia::String jianpu_digit;
        loia::String jianpu_accidental;
        // Measured with the fonts that draw them, in note coordinates. Drawing, beams,
        // dots and chord stacking anchor on the digit box; the ink box, which is the bbox,
        // adds the drawn digit and accidental, which a large font or an accidental can
        // take outside the digit box.
        static constexpr double jianpu_accidental_mag = 0.7;
        RectF jianpu_digit_box;
        PointF jianpu_digit_baseline;
        PointF jianpu_accidental_baseline;
        RectF jianpu_accidental_box;
        RectF jianpu_ink_box;
        loia::Vec<JianpuOctaveDotData> jianpu_octave_dots;
        loia::Optional<bool> visible;
        loia::Optional<bool> ghost;
        ld_field<bool> use_tablature = {"[Note] useTablature", false};
        ld_field<SymId> cached_notehead_sym = {"[Note] cachedNoteheadSym",
                                               SymId::NO_SYM};                      // use in draw to avoid recomputing at every update
        ld_field<SymId> cached_sym_null = {"[Note] cachedSymNull", SymId::NO_SYM};  // additional symbol for some transparent notehead
        ld_field<bool> mirror = {"[Note] mirror", false};                           // True if note is mirrored at stem.
        ld_field<bool> has_generated_parens = {"[Note] hasGeneratedParens", false}; // Should generated parens be created
    };
    DECLARE_LAYOUTDATA_METHODS(Note)

private:

    friend struct CheckpointAccess;
    friend struct CloneDispatch;
    friend struct Factory;
    Note(DummyParentOr<Chord> ch);
    Note(const Note &, bool link = false);

    void add_spanner(Spanner *);
    void remove_spanner(Spanner *);
    int concert_pitch_idx() const;
    void update_rel_line(int abs_line, bool undoable);

    static loia::Vec<Note *> find_tied_notes(Note *start_note, bool follow_partial_ties = true);

    void get_note_list_for_dots(loia::Vec<Note *> &top_down_notes, loia::Vec<Note *> &bottom_up_notes, loia::Vec<int> &anchored_dots);

    void add_line_attach_point(PointF point, EngravingItem *line, bool start);

    bool ghost_ = false;     // ghost note
    bool dead_note_ = false; // dead note

    bool is_trill_cue_note_ = false;

    bool hidden_ = false;        // marks this note as the hidden one if there are
                                 // overlapping notes; hidden notes are not played
                                 // and heads + accidentals are not shown
    bool fret_conflict_ = false; // used by TAB staves to mark a fretting conflict:
                                 // two or more notes on the same string
    bool is_small_ = false;
    bool play_ = true;   // note is not played if false
    bool fixed_ = false; // for slash notation

    bool override_bend_visibility_rules_ = false;

    bool hide_generated_parens_ = false;

    SlideType slide_to_type_ = SlideType::UNDEFINED;
    SlideType slide_from_type_ = SlideType::UNDEFINED;

    DirectionH user_mirror_ = DirectionH::AUTO;       ///< user override of mirror
    DirectionV user_dot_position_ = DirectionV::AUTO; ///< user override of dot position

    NoteHeadScheme head_scheme_ = NoteHeadScheme::HEAD_AUTO;
    NoteHeadGroup head_group_ = NoteHeadGroup::HEAD_NORMAL;
    NoteHeadType head_type_ = NoteHeadType::HEAD_AUTO;

    VeloType velo_type_ = VeloType::USER_VAL;

    int off_time_type_ = 0; // compatibility only 1 - user(absolute), 2 - offset (%)
    int on_time_type_ = 0;  // compatibility only 1 - user, 2 - offset

    int subchannel_ = 0;                       // articulation
    int line_ = ::mu::engraving::invalid_line; // y-Position; 0 - top line.
    int fret_ = -1;                            // for tablature view
    float harmonic_fret_ = -1.0;
    int harmonic_pitch_offset_ = 0;
    DisplayFretOption display_fret_ = DisplayFretOption::NO_HARMONIC;
    int string_ = -1;
    mutable int tpc_[2] = {Tpc::TPC_INVALID, Tpc::TPC_INVALID}; // tonal pitch class  (concert/transposing)
    mutable int pitch_ = 0;                                     // Note pitch as midi value (0 - 127).
    mutable double cent_offset_ = 0.0;                          // Pitch offset in cents (100 cents = 1 semitone)

    int user_velocity_ = 0; // velocity user offset in percent, or absolute velocity for this note
    int fixed_line_ = 0;    // fixed line number if _fixed == true
    double tuning_ = 0.0;   // pitch offset in cent, playable only by internal synthesizer

    AccidentalId accidental_{};

    TieId tie_for_{};
    TieId tie_back_{};

    bool harmonic_ = false;

    bool has_parens_ = false;

    loia::Vec<ItemId> el_; // fingering, other text, symbols or images
    NoteEventList play_events_;
    loia::Vec<SpannerId> spanner_for_;
    loia::Vec<SpannerId> spanner_back_;

    TieJumpPointList jump_points_{this};
};

inline Note *to_note(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_note());
    return static_cast<Note *>(e);
}

inline const Note *to_note(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_note());
    return static_cast<const Note *>(e);
}
} // namespace mu::engraving
