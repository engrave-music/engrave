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

/**
 \file
 Definition of classes Chord, HelpLine and NoteList.
*/

#include <loia/flat_set.h>
#include <loia/fn.h>
#include <loia/math.h>
#include <loia/optional.h>
#include <loia/small_vec.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "articulation.h"
#include "chordrest.h"
#include "draw/types/color.h"
#include "parenthesis.h"

namespace mu::engraving {
struct AccidentalState;
struct Arpeggio;
struct Chord;
struct ChordLine;
struct EngravingFont;
struct Note;
struct NoteEventList;
struct TremoloSingleChord;
struct TremoloTwoChord;

enum class NoteType : unsigned char {
    ///.\{
    NORMAL = 0,
    ACCIACCATURA = 0x1,
    APPOGGIATURA = 0x2, // grace notes
    GRACE4 = 0x4,
    GRACE16 = 0x8,
    GRACE32 = 0x10,
    GRACE8_AFTER = 0x20,
    GRACE16_AFTER = 0x40,
    GRACE32_AFTER = 0x80,
    INVALID = 0xFF
    ///\}
};

constexpr NoteType operator|(NoteType t1, NoteType t2) {
    return static_cast<NoteType>(static_cast<unsigned char>(t1) | static_cast<unsigned char>(t2));
}

constexpr bool operator&(NoteType t1, NoteType t2) { return static_cast<unsigned char>(t1) & static_cast<unsigned char>(t2); }

enum class PlayEventType : unsigned char {
    ///.\{
    AUTO, ///< Play events for all notes are calculated by MuseScore.
    USER, ///< Some play events are modified by user. Those events are written into the mscx file.
    ///.\}
};

// A filtered, non-owning query over a chord's grace notes. Iterators own their
// traversal state; neither the view nor its iterators write to the chord.
struct GraceNotesView {
    struct Iterator {
        using value_type = Chord *;
        using difference_type = loia::isize;
        using reference = Chord *;
        using pointer = Chord **;

        const Score *score = nullptr;
        const loia::Vec<ChordId> *source = nullptr;
        loia::usize index = 0;
        bool after = false;
        bool filter_unplayable = false;

        inline Chord *operator*() const { return resolve_dom_handle(score, (*source)[after ? source->size() - 1 - index : index]); }

        Iterator &operator++();

        inline Iterator operator++(int) {
            auto previous = *this;
            ++*this;
            return previous;
        }

        bool operator==(const Iterator &) const = default;
        void skip_unmatched();
    };

    const Score *score;
    const loia::Vec<ChordId> *source;
    bool after;
    bool filter_unplayable;

    inline Iterator begin() const {
        Iterator it{score, source, 0, after, filter_unplayable};
        it.skip_unmatched();
        return it;
    }

    inline Iterator end() const { return {score, source, source->size(), after, filter_unplayable}; }

    inline bool empty() const { return begin() == end(); }

    inline loia::usize size() const {
        loia::usize count = 0;
        for (auto it = begin(), e = end(); it != e; ++it) {
            ++count;
        }
        return count;
    }

    inline Chord *front() const { return *begin(); }

    Chord *back() const;
    Chord *at(loia::usize index) const;

    inline Chord *operator[](loia::usize index) const { return at(index); }

    inline operator loia::Vec<Chord *>() const {
        loia::Vec<Chord *> res;
        for (Chord *c : *this) {
            res.push_back(c);
        }
        return res;
    }
};

struct GraceNotesGroup : loia::Vec<Chord *> {
public:
    inline explicit GraceNotesGroup(Chord *c = nullptr) noexcept : parent_value(c) {}

    inline Chord *parent() const noexcept { return parent_value; }

    inline PointF pos() const noexcept { return pos_value; }

    void set_pos(double x, double y);

    inline const Shape &shape() const noexcept { return shape_value; }

    inline void set_shape(const Shape &s) { shape_value = s; }

    inline Segment *appended_segment() const noexcept { return appended_segment_value; }

    inline void set_appended_segment(Segment *s) noexcept { appended_segment_value = s; }

    void add_to_shape();

private:
    Chord *parent_value = nullptr;
    Segment *appended_segment_value = nullptr; // the GraceNotesGroup is appended to this segment
    PointF pos_value;
    Shape shape_value;
};

///    Graphic representation of a chord.
///    Single notes are handled as degenerated chords.

struct NoteParenthesisInfo {
    explicit NoteParenthesisInfo(loia::Vec<Note *> n_list = {}, bool generated = false);
    NoteParenthesisInfo(const NoteParenthesisInfo &) = default;
    NoteParenthesisInfo &operator=(const NoteParenthesisInfo &) = default;
    NoteParenthesisInfo(NoteParenthesisInfo &&) noexcept = default;
    NoteParenthesisInfo &operator=(NoteParenthesisInfo &&) noexcept = default;
    ~NoteParenthesisInfo() noexcept = default;

    inline bool generated() const noexcept { return generated_; }

    loia::SmallVec<Note *, 4> notes() const;
    loia::SmallVec<Note *, 4> notes(const Score *score) const;

    inline const loia::Vec<NoteId> &note_ids() const noexcept { return notes_; }

    bool contains(const Note *note) const noexcept;

    inline void set_score(Score *s) noexcept { score_ = s; }

    inline Score *score() const noexcept { return score_; }

    void insert_note(Note *note);
    void remove_note(Note *note);

private:
    bool generated_ = false;
    Score *score_ = nullptr;
    loia::Vec<NoteId> notes_;
};

using NoteParenthesisInfoList = loia::Vec<NoteParenthesisInfo>;

struct ChordLedgerLineData {
    PointF pos;
    RectF bbox;
    double len = 0.0;
    double line_width = 0.0;
    Color color;
    track_idx_t track = muse::nidx;
    bool vertical = false;
    bool visible = true;
};

struct ChordStemData {
    LineF line;
    double beam_correction = 0.0;
    Spatium base_length = 0.0_sp;
    Spatium line_width = 0.0_sp;
    PointF pos;
    PointF offset;
    RectF bbox;
    Color color;
    int z = 2700;
    track_idx_t track = muse::nidx;
    bool visible = true;
    bool autoplace = true;

    inline PointF effective_pos() const noexcept { return pos + offset; }

    inline double width() const noexcept { return bbox.width(); }

    inline double height() const noexcept { return bbox.height(); }

    inline bool add_to_skyline() const noexcept { return visible && autoplace; }

    inline void set_base_length(Spatium value) noexcept { base_length = Spatium(loia::abs(value.val())); }
};

struct ChordStemSlashData {
    LineF line;
    double stem_width = 0.0;
    PointF pos;
    PointF offset;
    RectF bbox;
    Color color;
    int z = 2200;
    track_idx_t track = muse::nidx;
    bool visible = true;
    bool autoplace = true;

    inline PointF effective_pos() const noexcept { return pos + offset; }

    inline bool add_to_skyline() const noexcept { return visible && autoplace; }
};

struct ChordHookData {
    int hook_type = 0;
    SymId sym = SymId::NO_SYM;
    EngravingFont *score_font = nullptr;
    double symbols_size = 1.0;
    double sym_angle = 0.0;
    PointF pos;
    PointF offset;
    RectF bbox;
    Color color;
    int z = 2800;
    track_idx_t track = muse::nidx;
    bool visible = true;
    bool autoplace = true;

    inline PointF effective_pos() const noexcept { return pos + offset; }

    inline double width() const noexcept { return bbox.width(); }

    inline double height() const noexcept { return bbox.height(); }

    inline bool add_to_skyline() const noexcept { return visible && autoplace; }

    inline void set_hook_type(int index, bool straight) {
        hook_type = index;
        sym = sym_id_for_index(index, straight);
    }

    //! @p index: the number of flags (positive: upwards, negative: downwards)
    //! @p straight: whether to use straight flags
    static SymId sym_id_for_index(int index, bool straight);
};

struct Chord final : ChordRest {
private:
    DECLARE_CLASSOF(ElementType::CHORD)

public:
    AuthoredOverrideTable authored_overrides;

    ~Chord();
    Chord &operator=(const Chord &) = delete;

    inline void clear_dom_links_for_rollback() noexcept {
        articulations_.clear();
        tremolo_single_chord_ = {};
        tremolo_two_chord_ = {};
        arpeggio_ = {};
        span_arpeggio_ = {};
        grace_notes_.clear();
        notes_.clear();
        starting_spanners_.clear();
        ending_spanners_.clear();
        ChordRest::clear_dom_links_for_rollback();
    }

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

    EngravingItem *linked_clone_impl();

    void unlink_tracked_impl();

    void set_score_impl(Score *s);
    double intrinsic_mag_impl() const;
    double mag_impl() const;
    double note_head_width() const;

    void set_color_impl(const Color &c);
    void set_stem_direction(DirectionV d);

    inline DirectionV stem_direction() const { return stem_direction_; }

    Chord *prev() const;
    Chord *next() const;

    using LedgerLineData = ChordLedgerLineData;
    using StemData = ChordStemData;
    using StemSlashData = ChordStemSlashData;
    using HookData = ChordHookData;

    inline const loia::Vec<LedgerLineData> &ledger_lines() const { return ldata()->ledger_lines; }

    void resize_ledger_lines_to(loia::usize new_size);

    inline double default_stem_length() const { return ldata()->default_stem_length; }

    void set_beam_extension(double extension);

    inline DomHandleRange<Note> notes() const noexcept { return DomHandleRange<Note>(score(), notes_.as_span()); }

    inline const loia::Vec<NoteId> &note_ids() const noexcept { return notes_; }

    inline loia::Vec<NoteId> &mut_note_ids() noexcept { return notes_; }

    inline void clear_notes() { notes_.clear(); }

    void delete_all_notes();
    bool detach_note(const Note *note);

    inline const NoteParenthesisInfoList &note_parentheses() const { return note_parens_; }

    inline void sync_note_parentheses_score(Score *s) noexcept {
        for (auto &info : note_parens_) info.set_score(s);
    }

    const NoteParenthesisInfo *find_note_parenthesis_info(const Note *note) const;
    loia::usize parenthesis_group_index(const NoteParenthesisInfo *info) const;
    const NoteParenthesisInfo *matching_parenthesis_group(const NoteParenthesisInfo &group) const;
    void add_note_parenthesis_info(NoteParenthesisInfo note_paren_info);
    void remove_note_parenthesis_info(const NoteParenthesisInfo *note_paren_info);
    void add_note_to_parenthesis_info(Note *note, NoteParenthesisInfo *group);
    void remove_note_from_parenthesis_info(Note *note, const NoteParenthesisInfo *group);

    bool is_chord_playable() const;
    void set_is_chord_playable(const bool is_playable);

    // Chord has at least one Note
    Note *up_note() const;
    Note *down_note() const;
    int up_string() const;
    int down_string() const;
    loia::Vec<int> note_distances() const;

    double max_head_width() const;

    Note *find_note(int pitch, int skip = 0) const;

    inline const StemData *stem() const { return has_layout_data() && ldata()->stem ? &*ldata()->stem : nullptr; }

    inline StemData *mut_stem() { return has_layout_data() && ldata()->stem ? &*mutldata()->stem : nullptr; }

    inline double stem_length() const {
        const StemData *s = stem();
        return s ? absolute_from_spatium(s->base_length + stem_user_length()) : 0.0;
    }

    inline double stem_line_width_mag() const {
        const StemData *s = stem();
        return s ? absolute_from_spatium(s->line_width) * intrinsic_mag() : 0.0;
    }

    inline PointF stem_flag_position() const {
        const StemData *s = stem();
        if (!s) return PointF();
        const double len = stem_length();
        return s->effective_pos() + PointF(s->bbox.left(), up() ? -len : len);
    }

    inline RectF stem_page_bounding_rect() const {
        const StemData *s = stem();
        return s ? s->bbox.translated(page_pos() + s->effective_pos()) : RectF();
    }

    inline Spatium stem_user_length() const { return stem_override_.user_length; }

    inline void set_stem_user_length(Spatium value) { stem_override_.user_length = value; }

    Arpeggio *arpeggio() const;

    inline ArpeggioId arpeggio_id() const noexcept { return arpeggio_; }

    void set_arpeggio(Arpeggio *a);

    Arpeggio *span_arpeggio() const;

    inline ArpeggioId span_arpeggio_id() const noexcept { return span_arpeggio_; }

    void set_span_arpeggio(Arpeggio *a);

    void change_span_arpeggio(Arpeggio *a);

    TremoloType tremolo_type() const;

    inline TremoloTwoChord *tremolo_two_chord() const noexcept { return resolve_dom_handle(score_, tremolo_two_chord_); }

    inline TremoloTwoChordId tremolo_two_chord_id() const noexcept { return tremolo_two_chord_; }

    inline TremoloSingleChord *tremolo_single_chord() const noexcept { return resolve_dom_handle(score_, tremolo_single_chord_); }

    inline TremoloSingleChordId tremolo_single_chord_id() const noexcept { return tremolo_single_chord_; }

    void set_tremolo_two_chord(TremoloTwoChord *tr, bool apply_logic = true);
    void set_tremolo_single_chord(TremoloSingleChord *tr);

    ChordLine *chord_line() const;

    // Whether a glissando, guitar bend, or minimum-length note line ends on one of
    // this chord's notes. Derived on demand so no spanner_back edit can leave it stale.
    bool ends_note_anchored_line() const;

    inline const StemSlashData *stem_slash() const { return has_layout_data() && ldata()->stem_slash ? &*ldata()->stem_slash : nullptr; }

    inline StemSlashData *mut_stem_slash() { return has_layout_data() && ldata()->stem_slash ? &*mutldata()->stem_slash : nullptr; }

    inline bool show_stem_slash() const { return show_stem_slash_; }

    void set_show_stem_slash_in_advance();
    void request_show_stem_slash(bool show);

    inline void set_show_stem_slash(bool show) { show_stem_slash_ = show; }

    bool slash();
    void set_slash(bool flag, bool stemless);
    void remove_markings_impl(bool keep_tremolo = false);

    inline DomHandleRange<Chord> grace_notes() const noexcept { return DomHandleRange<Chord>(score(), grace_notes_.as_span()); }

    inline const loia::Vec<ChordId> &grace_note_ids() const noexcept { return grace_notes_; }

    loia::Vec<Chord *> all_grace_chords_of_main_chord();

    void remove_all_grace_notes();

    GraceNotesView grace_notes_before(bool filter_unplayable = false) const;
    GraceNotesView grace_notes_after(bool filter_unplayable = false) const;

    inline loia::usize grace_index() const { return grace_index_; }

    inline void set_grace_index(loia::usize val) { grace_index_ = val; }

    Chord *grace_note_at(loia::usize idx) const;

    inline int line(bool up) const { return up ? up_line() : down_line(); }

    inline int line() const { return ldata()->up ? up_line() : down_line(); }

    int up_line() const;
    int down_line() const;
    double right_edge_impl() const;

    bool under_beam() const;

    inline const HookData *hook() const { return has_layout_data() && ldata()->hook ? &*ldata()->hook : nullptr; }

    inline HookData *mut_hook() { return has_layout_data() && ldata()->hook ? &*mutldata()->hook : nullptr; }

    PointF hook_smufl_anchor() const;

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);

    PointF page_pos_impl() const; ///< position in page coordinates
    void cmd_update_notes(AccidentalState *, staff_idx_t staff_idx);

    inline NoteType note_type() const { return note_type_; }

    void set_note_type(NoteType t);

    inline bool is_grace() const { return note_type_ != NoteType::NORMAL; }

    void to_grace_after();

    bool is_pre_bend_or_grace_bend_start() const;
    bool is_grace_bend_end() const;

    inline bool is_trill_cue_note() const { return is_trill_cue_note_; }

    void set_is_trill_cue_note(bool v);

    void set_track_impl(track_idx_t val);

    inline double dot_pos_x() const { return ldata()->dot_pos_x; }

    inline bool no_stem() const { return no_stem_; }

    inline void set_no_stem(bool val) { no_stem_ = val; }

    inline double space_lw() { return ldata()->space_lw; }

    inline double space_rw() { return ldata()->space_rw; }

    inline AutoOnOff combine_voice() const { return combine_voice_; }

    inline void set_combine_voice(AutoOnOff v) { combine_voice_ = v; }

    bool should_combine_voice() const;
    static bool combine_voice(const Chord *chord1, const Chord *chord2);

    inline PlayEventType play_event_type() const { return play_event_type_; }

    inline void set_play_event_type(PlayEventType v) { play_event_type_ = v; }

    loia::Vec<NoteEventList> get_note_event_lists();
    void set_note_event_lists(loia::Vec<NoteEventList> &nel);

    TremoloChordType tremolo_chord_type() const;

    inline DomHandleRange<Articulation> articulations() const noexcept {
        return DomHandleRange<Articulation>(score(), articulations_.as_span());
    }

    inline const loia::Vec<ArticulationId> &articulation_ids() const noexcept { return articulations_; }

    loia::FlatSet<SymId> articulation_symbol_ids() const;
    Articulation *has_articulation(const Articulation *);
    Tapping *tapping() const;

    inline bool has_single_articulation() const { return articulations_.size() == 1; }

    void update_articulations(const loia::FlatSet<SymId> &new_articulation_ids,
                              ArticulationsUpdateMode replace_mode = ArticulationsUpdateMode::INSERT);

    void local_spatium_changed_impl(double old_value, double new_value);
    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;
    bool is_user_modified_impl() const;

    void reset_impl();

    void sort_notes();

    Chord *next_tied_chord(bool backwards = false, bool same_size = true) const;

    Fraction end_tick_including_tied() const;

    Note *first_grace_or_note();

    void change_property_impl(Pid id, const PropertyValue &new_value, PropertyFlags ps);

    void style_changed_impl();

    inline bool allow_kerning_above() const { return ldata()->allow_kerning_above; }

    inline bool allow_kerning_below() const { return ldata()->allow_kerning_below; }

    void compute_kerning_exceptions();

    Ornament *find_ornament(bool for_playback = false) const;

    loia::SmallVec<Spanner *, 4> starting_spanners() const;
    loia::SmallVec<Spanner *, 4> ending_spanners() const;

    inline const loia::FlatSet<SpannerId> &starting_spanner_ids() const noexcept { return starting_spanners_; }

    inline const loia::FlatSet<SpannerId> &ending_spanner_ids() const noexcept { return ending_spanners_; }

    void add_starting_spanner(Spanner *spanner);
    void remove_starting_spanner(Spanner *spanner);
    void add_ending_spanner(Spanner *spanner);
    void remove_ending_spanner(Spanner *spanner);

    void remove_spanner_borrowers(auto is_retired) {
        starting_spanners_.erase_if(is_retired);
        ending_spanners_.erase_if(is_retired);
    }

    bool should_have_stem() const;
    bool should_have_hook() const;

    double up_pos_impl() const;
    double down_pos_impl() const;

    struct StartEndSlurs {
        bool start_up = false;
        bool start_down = false;
        bool end_up = false;
        bool end_down = false;

        inline void reset() {
            start_up = false;
            start_down = false;
            end_up = false;
            end_down = false;
        }
    };

    inline StartEndSlurs &start_end_slurs() { return mutldata()->start_end_slurs; }

    bool all_notes_tied_to_next() const;
    bool all_elements_invisible() const;

    using ParenthesisData = ::mu::engraving::ParenthesisData;

    struct ParenthesisGroup {
        NoteParenthesisInfo info;
        ParenthesisData left;
        ParenthesisData right;
    };

    const loia::Vec<ParenthesisGroup> &layout_parentheses() const;
    const ParenthesisGroup *layout_parenthesis_group(const Note *note) const;

    struct LayoutData : ChordRest::LayoutData {
        double space_lw = 0.0;
        double space_rw = 0.0;
        double default_stem_length = 0.0;
        bool allow_kerning_above = true;
        bool allow_kerning_below = true;
        StartEndSlurs start_end_slurs;
        double dot_pos_x = 0.0;
        // The up note's y where the Jianpu voice bands last put it: the system's slur
        // segments were laid out against it (ChordLayout::layout_voice_offsets).
        loia::Optional<double> jianpu_band_top;
        loia::Vec<ParenthesisGroup> parentheses;
        loia::Optional<StemData> stem;
        loia::Optional<HookData> hook;
        loia::Optional<StemSlashData> stem_slash;
        loia::Vec<LedgerLineData> ledger_lines;
    };
    DECLARE_LAYOUTDATA_METHODS(Chord)

private:

    friend struct CheckpointAccess;
    friend struct Factory;
    friend struct CloneDispatch;
    friend struct TremoloTwoChord;

    Chord(DummyParentOr<Segment> parent);
    Chord(const Chord &, bool link = false);

    void detach_tremolo_two_chord(TremoloTwoChord *cur);

    void process_siblings(loia::FnRef<void(EngravingItem *)> func) const;

    loia::Vec<NoteId> notes_; // sorted to decreasing line step
    NoteParenthesisInfoList note_parens_;

    struct StemOverride {
        Spatium user_length = 0.0_sp;
    };

    StemOverride stem_override_;
    bool show_stem_slash_ = false;

    ArpeggioId arpeggio_{};      // arpeggio which starts on the chord
    ArpeggioId span_arpeggio_{}; // arpeggio which spans over this chord

    TremoloTwoChordId tremolo_two_chord_{};
    TremoloSingleChordId tremolo_single_chord_{};

    loia::Vec<ChordId> grace_notes_; // storage for all grace notes
    loia::usize grace_index_ = 0;    // if this is a grace note, index in parent list

    bool is_trill_cue_note_ = false;

    DirectionV stem_direction_ = DirectionV::AUTO;
    NoteType note_type_ = NoteType::NORMAL; // mark grace notes: acciaccatura and appoggiatura
    bool no_stem_ = false;
    PlayEventType play_event_type_ = PlayEventType::AUTO; // play events were modified by user

    loia::FlatSet<SpannerId> starting_spanners_; // spanners starting on this item
    loia::FlatSet<SpannerId> ending_spanners_;   // spanners ending on this item

    AutoOnOff combine_voice_ = AutoOnOff::AUTO;

    loia::Vec<ArticulationId> articulations_;
};

inline Chord *to_chord(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_chord());
    return static_cast<Chord *>(e);
}

inline const Chord *to_chord(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_chord());
    return static_cast<const Chord *>(e);
}
} // namespace mu::engraving
