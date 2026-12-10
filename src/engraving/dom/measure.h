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
 Definition of class Measure.
*/

#include <loia/fn.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "measurebase.h"
#include "segmentlist.h"

namespace mu::engraving::write {
struct MeasureWrite;
} // namespace mu::engraving::write

namespace mu::engraving {
struct AccidentalState;
struct BarLine;
struct Chord;
struct ChordRest;
struct MMRestRange;
struct MeasureNumber;
struct MeasureRepeat;
struct Note;
struct Part;
struct Score;
struct Spacer;
struct Staff;
struct System;
struct TieMap;
struct Tuplet;

enum class MeasureNumberMode : char {
    AUTO, // show measure number depending on style
    SHOW, // always show measure number
    HIDE  // don’t show measure number
};

///   Per staff values of measure.

struct MStaff {
    inline explicit MStaff(Score *score = nullptr) noexcept : score_(score) {}

    ~MStaff() noexcept;
    MStaff(const MStaff &);
    MStaff &operator=(const MStaff &) = delete;
    MStaff(MStaff &&other) noexcept;
    MStaff &operator=(MStaff &&other) noexcept;

    inline Score *score() const noexcept { return score_; }

    inline void sync_score(Score *score) noexcept { score_ = score; }

    inline void clear_handles_for_rollback() noexcept {
        score_ = nullptr;
        measure_number_ = {};
        mm_range_text_ = {};
        vspacer_up_ = {};
        vspacer_down_ = {};
    }

    void set_score(Score *);
    void set_track(track_idx_t);

    inline MeasureNumber *measure_number() const noexcept { return resolve_dom_handle(score_, measure_number_); }

    void set_measure_number(MeasureNumber *t) noexcept;

    inline MMRestRange *mm_range_text() const noexcept { return resolve_dom_handle(score_, mm_range_text_); }

    void set_mm_range_text(MMRestRange *r) noexcept;

    inline Spacer *vspacer_up() const noexcept { return resolve_dom_handle(score_, vspacer_up_); }

    void set_vspacer_up(Spacer *s) noexcept;

    inline Spacer *vspacer_down() const noexcept { return resolve_dom_handle(score_, vspacer_down_); }

    void set_vspacer_down(Spacer *s) noexcept;

    inline bool has_voices() const { return has_voices_; }

    inline void set_has_voices(bool val) { has_voices_ = val; }

    inline bool visible() const { return visible_; }

    inline void set_visible(bool val) { visible_ = val; }

    inline bool stemless() const { return stemless_; }

    inline void set_stemless(bool val) { stemless_ = val; }

    inline AutoOnOff hide_if_empty() const { return hide_if_empty_; }

    inline void set_hide_if_empty(AutoOnOff val) { hide_if_empty_ = val; }

    inline bool corrupted() const { return corrupted_; }

    inline void set_corrupted(bool val) { corrupted_ = val; }

    inline int measure_repeat_count() const { return measure_repeat_count_; }

    inline void set_measure_repeat_count(int n) { measure_repeat_count_ = n; }

private:
    Score *score_ = nullptr;
    MeasureNumberId measure_number_{}; // Measure number text object
    MMRestRangeId mm_range_text_{};    // Multi measure rest range text object
    SpacerId vspacer_up_{};
    SpacerId vspacer_down_{};
    bool has_voices_ = false; // indicates that MStaff contains more than one voice,
                              // this changes some layout rules

    bool visible_ = true;
    bool stemless_ = false;
    AutoOnOff hide_if_empty_ = AutoOnOff::AUTO; // whether this MStaff wants its staff to be hidden on its system
                                                // when the staff is empty on that system

    bool corrupted_ = false;
    int measure_repeat_count_ = 0;
};

///    one measure in a system
//
//   @P firstSegment    Segment       the first segment of the measure (read-only)
//   @P lastSegment     Segment       the last segment of the measure (read-only)

struct StaffLinesData {
    loia::Vec<LineF> lines;
    Shape mask;
    RectF bbox;
    PointF pos;
    Color color;
    double lw = 0.0;
    double spatium = 0.0;
    double mag = 1.0;
    track_idx_t track = muse::nidx;
    bool visible = true;
};

struct Measure final : MeasureBase {
private:
    DECLARE_CLASSOF(ElementType::MEASURE)

public:

    ~Measure();

    inline void clear_dom_links_for_rollback() noexcept {
        segments_.clear_for_rollback();
        tuplets_.clear();
        for (MStaff &ms : mstaves_) {
            ms.clear_handles_for_rollback();
        }
        MeasureBase::clear_dom_links_for_rollback();
    }

    inline void rebind_after_restore() noexcept {
        segments_.set_owner_for_rollback(this, score());
        for (MStaff &ms : mstaves_) {
            ms.sync_score(score());
        }
    }

    void set_score_impl(Score *s);
    Measure *clone_measure(Score *, const Fraction &tick, TieMap *);

    void check_measure(staff_idx_t idx, bool use_gap_rests = true);

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);
    void change_impl(EngravingItem *o, EngravingItem *n);
    void spatium_changed_impl(double old_value, double new_value);

    bool has_voices(staff_idx_t staff_idx, Fraction stick, Fraction len, bool consider_invisible = false, bool rendered = false) const;

    inline bool has_rendered_voices(staff_idx_t staff_idx, Fraction stick, Fraction len, bool consider_invisible = false) const {
        return has_voices(staff_idx, stick, len, consider_invisible, true);
    }

    bool has_rendered_voices(staff_idx_t staff_idx) const;
    bool has_voices(staff_idx_t staff_idx) const;
    void set_has_voices(staff_idx_t staff_idx, bool v);

    using StaffLinesData = ::mu::engraving::StaffLinesData;

    const StaffLinesData *staff_lines(staff_idx_t staff_idx) const;
    double staff_lines_y(staff_idx_t staff_idx) const;
    double staff_lines_y1(staff_idx_t staff_idx) const;
    PointF staff_lines_page_pos(staff_idx_t staff_idx) const;
    Spacer *vspacer_down(staff_idx_t staff_idx) const;
    Spacer *vspacer_up(staff_idx_t staff_idx) const;
    void set_staff_visible(staff_idx_t staff_idx, bool visible);
    void set_staff_stemless(staff_idx_t staff_idx, bool stemless);
    AutoOnOff hide_staff_if_empty(staff_idx_t staff_idx) const;
    void set_hide_staff_if_empty(staff_idx_t staff_idx, AutoOnOff hide_if_empty);

    inline bool corrupted(staff_idx_t staff_idx) const { return mstaves_[staff_idx].corrupted(); }

    inline void set_corrupted(staff_idx_t staff_idx, bool val) { mstaves_[staff_idx].set_corrupted(val); }

    inline MeasureNumber *measure_number(staff_idx_t staff_idx) const { return mstaves_[staff_idx].measure_number(); }

    inline void set_measure_number(staff_idx_t staff_idx, MeasureNumber *t) { mstaves_[staff_idx].set_measure_number(t); }

    inline const loia::Vec<MStaff> &mstaves() const { return mstaves_; }

    inline DomHandleRange<Tuplet> tuplets() const noexcept { return DomHandleRange<Tuplet>(score(), tuplets_.as_span()); }

    inline const loia::Vec<TupletId> &tuplet_ids() const noexcept { return tuplets_; }

    inline loia::Vec<MStaff> &mstaves() { return mstaves_; }

    void set_mm_range_text(staff_idx_t staff_idx, MMRestRange *);
    MMRestRange *mm_range_text(staff_idx_t staff_idx) const;

    void create_staves(staff_idx_t);

    inline Fraction timesig() const { return timesig_; }

    inline void set_timesig(const Fraction &f) { timesig_ = f; }

    Fraction stretched_len(const Staff *) const;

    inline bool is_irregular() const { return timesig_ != len_; }

    inline int measure_number() const { return measure_number_; }

    inline void set_measure_number(int n) { measure_number_ = n; }

    inline int measure_number_offset() const { return measure_number_offset_; }

    inline void set_measure_number_offset(int n) { measure_number_offset_ = n; }

    inline bool exclude_from_numbering() const { return flag(ElementFlag::EXCLUDE_FROM_NUMBERING); }

    inline void set_exclude_from_numbering(bool v) { set_flag(ElementFlag::EXCLUDE_FROM_NUMBERING, v); }

    inline MeasureNumberMode measure_number_mode() const { return measure_number_mode_; }

    inline void set_measure_number_mode(MeasureNumberMode v) { measure_number_mode_ = v; }

    inline bool repeat_end() const { return flag(ElementFlag::REPEAT_END); }

    inline void set_repeat_end(bool v) { set_flag(ElementFlag::REPEAT_END, v); }

    inline bool repeat_start() const { return flag(ElementFlag::REPEAT_START); }

    inline void set_repeat_start(bool v) { set_flag(ElementFlag::REPEAT_START, v); }

    inline bool repeat_jump() const { return flag(ElementFlag::REPEAT_JUMP); }

    inline void set_repeat_jump(bool v) { set_flag(ElementFlag::REPEAT_JUMP, v); }

    inline bool has_courtesy_key_sig() const { return ldata()->has_courtesy_key_sig; }

    inline void set_has_courtesy_key_sig(bool v) const { const_cast<Measure *>(this)->mutldata()->has_courtesy_key_sig = v; }

    inline bool has_courtesy_time_sig() const { return ldata()->has_courtesy_time_sig; }

    inline void set_has_courtesy_time_sig(bool v) const { const_cast<Measure *>(this)->mutldata()->has_courtesy_time_sig = v; }

    inline bool has_courtesy_clef() const { return ldata()->has_courtesy_clef; }

    inline void set_has_courtesy_clef(bool v) const { const_cast<Measure *>(this)->mutldata()->has_courtesy_clef = v; }

    inline bool end_of_measure_change() const { return flag(ElementFlag::END_OF_MEASURE_CHANGE); }

    inline void set_end_of_measure_change(bool val) const { set_flag(ElementFlag::END_OF_MEASURE_CHANGE, val); }

    inline Segment *first() const { return segments_.first(); }

    inline Segment *first(SegmentType t) const { return segments_.first(t); }

    inline Segment *first_enabled() const { return segments_.first(ElementFlag::ENABLED); }

    inline Segment *first_active() const { return segments_.first_active(); }

    inline Segment *last() const { return segments_.last(); }

    inline Segment *last(SegmentType t) const { return segments_.last(t); }

    inline Segment *last_enabled() const { return segments_.last(ElementFlag::ENABLED); }

    Segment *rendered_first() const;
    Segment *rendered_last() const;
    Segment *rendered_first_enabled() const;
    Segment *rendered_last_enabled() const;
    Segment *rendered_first(SegmentType type) const;
    Segment *rendered_last(SegmentType type) const;
    Segment *find_rendered_segment_r(SegmentType type, const Fraction &rtick) const;
    Segment *find_rendered_first_r(SegmentType type, const Fraction &rtick) const;
    Segment *find_rendered_segment(SegmentType type, const Fraction &tick) const;
    Segment *get_rendered_segment_r(SegmentType type, const Fraction &rtick);
    void add_output_segment(Segment *segment);
    void rebuild_rendered_segments();
    void reconcile_output_segments();
    bool owns_output_segment(const Segment *segment) const;

    inline SegmentList &segments() { return segments_; }

    inline const SegmentList &segments() const { return segments_; }

    double user_stretch() const;

    inline void set_user_stretch(double v) { user_stretch_ = v; }

    void compute_ticks();

    void compute_rendered_ticks();

    Fraction anacrusis_offset() const;
    Fraction max_ticks() const;

    bool show_measure_number() const;
    bool show_measure_number_in_auto_mode() const;
    bool show_measure_number_on_staff(staff_idx_t staff_idx) const;

    Chord *find_chord(Fraction tick, track_idx_t track) const;
    ChordRest *find_chord_rest(Fraction tick, track_idx_t track) const;
    Fraction snap(const Fraction &tick, const PointF p) const;
    Fraction snap_note(const Fraction &tick, const PointF p, int staff) const;

    Segment *search_segment(double x, SegmentType st, track_idx_t strack, track_idx_t etrack, const Segment *preferred_segment = nullptr,
                            double spacing_factor = 0.5) const;

    void insert_staff(Staff *, staff_idx_t staff);
    void insert_m_staff(MStaff &&staff, staff_idx_t idx);
    MStaff remove_m_staff(staff_idx_t idx);

    void move_ticks_impl(const Fraction &diff);

    void cmd_remove_staves(staff_idx_t s, staff_idx_t e);
    void cmd_add_staves(staff_idx_t s, staff_idx_t e, bool create_rest);
    void remove_staves(staff_idx_t s, staff_idx_t e);
    void insert_staves(staff_idx_t s, staff_idx_t e);

    double tick2pos(Fraction) const;
    Segment *tick2segment(const Fraction &tick, SegmentType st = SegmentType::CHORD_REST);

    void sort_staves(loia::Vec<staff_idx_t> &dst);

    inline int repeat_count() const { return repeat_count_; }

    inline void set_repeat_count(int val) { repeat_count_ = val; }

    Segment *find_segment_r(SegmentType st, const Fraction &) const;
    Segment *ensure_segment_r(SegmentType st, const Fraction &f);
    Segment *get_segment_r(SegmentType st, const Fraction &f);
    Segment *find_first_r(SegmentType st, const Fraction &rtick) const;

    // segment routines with absolute tick values
    inline Segment *find_segment(SegmentType st, const Fraction &f) const { return find_segment_r(st, f - tick()); }

    inline Segment *ensure_segment(SegmentType st, const Fraction &f) { return ensure_segment_r(st, f - tick()); }

    inline Segment *get_segment(SegmentType st, const Fraction &f) { return get_segment_r(st, f - tick()); }

    Segment *get_chord_rest_or_time_tick_segment(const Fraction &f);

    void connect_tremolo();

    void set_end_bar_line_type(BarLineType val, track_idx_t track, bool visible = true, Color color = Color());

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);
    void create_voice(int track);

    AccidentalVal find_accidental(const Note *) const;
    AccidentalVal find_accidental(const Segment *s, staff_idx_t staff_idx, int line, bool &error) const;
    void check_multi_voices(staff_idx_t staff_idx);
    bool has_voice(track_idx_t track) const;
    bool is_empty(staff_idx_t staff_idx, bool rendered = false) const;

    inline bool is_rendered_empty(staff_idx_t staff_idx) const { return is_empty(staff_idx, true); }

    bool is_cutaway_clef(staff_idx_t staff_idx) const;
    bool is_full_measure_rest() const;
    bool visible(staff_idx_t staff_idx) const;
    bool stemless(staff_idx_t staff_idx) const;
    bool is_final_measure_of_section() const;
    LayoutBreak *section_break_element(bool include_next_frames = true) const;
    bool is_anacrusis() const;
    bool is_first_in_system() const;
    bool is_last_in_system() const;
    bool is_first_in_section() const;

    inline bool break_multi_measure_rest() const { return break_multi_measure_rest_; }

    inline void set_break_multi_measure_rest(bool val) { break_multi_measure_rest_ = val; }

    bool empty() const;
    bool is_only_rests(track_idx_t track) const;
    bool is_only_gap_rests(track_idx_t track) const;

    inline int playback_count() const { return playback_count_; }

    inline void set_playback_count(int val) { playback_count_ = val; }

    RectF staff_page_bounding_rect(staff_idx_t staff_idx) const;

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    void change_property_impl(Pid id, const PropertyValue &new_value, PropertyFlags ps);

    inline bool has_mm_rest() const { return mm_rest() != nullptr; }

    inline bool is_mm_rest() const { return mm_rest_count_ > 0; }

    inline Measure *mm_rest() const { return ldata()->mm_rest; }

    Measure *covering_mm_rest_or_this();
    const Measure *covering_mm_rest_or_this() const;

    void set_mm_rest(Measure *m);

    inline int mm_rest_count() const { return mm_rest_count_; } // number of measures mmRest_ spans

    inline void set_mm_rest_count(int n) { mm_rest_count_ = n; }

    Measure *mm_rest_first() const;
    Measure *mm_rest_last() const;

    int measure_repeat_count(staff_idx_t staff_idx) const;
    bool contains_measure_repeat(const staff_idx_t staff_idx_from, const staff_idx_t staff_idx_to) const;
    void set_measure_repeat_count(int n, staff_idx_t staff_idx);
    bool is_measure_repeat_group(staff_idx_t staff_idx) const;
    bool is_measure_repeat_group_with_next_m(staff_idx_t staff_idx) const;
    bool is_measure_repeat_group_with_prev_m(staff_idx_t staff_idx) const;
    Measure *first_of_measure_repeat_group(staff_idx_t staff_idx) const; // used to find beginning of group
    MeasureRepeat *measure_repeat_element(staff_idx_t staff_idx) const;  // get measure repeat element from anywhere within group
    int measure_repeat_num_measures(staff_idx_t staff_idx) const;
    bool is_one_measure_repeat(staff_idx_t staff_idx) const;
    bool next_is_one_measure_repeat(staff_idx_t staffidx) const;
    bool prev_is_one_measure_repeat(staff_idx_t staff_idx) const;

    ChordRest *last_chord_rest(track_idx_t track) const;
    ChordRest *first_chord_rest(track_idx_t track) const;

    double first_note_rest_segment_x(bool leading = false) const;
    double ending_x_for_open_ended_lines() const;

    void style_changed_impl();

    BarLineType rendered_end_bar_line_type() const;

    bool rendered_end_bar_line_visible() const;

    const BarLine *rendered_end_bar_line() const;

    const BarLine *rendered_end_bar_line(staff_idx_t staff, bool first = false) const;

    const BarLine *rendered_start_bar_line() const;

    const BarLine *rendered_start_bar_line(staff_idx_t staff, bool first = false) const;

    const BarLine *end_bar_line() const;
    const BarLine *end_bar_line(staff_idx_t staff_idx, bool first = false) const;
    BarLineType end_bar_line_type() const;
    bool end_bar_line_visible() const;
    const BarLine *start_bar_line() const;
    const BarLine *start_bar_line(staff_idx_t staff_idx, bool first = false) const;
    using EngravingItem::trigger_layout;
    void trigger_layout_impl() const;
    void trigger_layout(staff_idx_t staff_idx) const;

    void check_header();
    void check_trailer();
    void check_end_of_measure_change();

    void respace_segments();

    bool can_add_string_tunings(staff_idx_t staff_idx) const;
    bool can_add_staff_type_change(staff_idx_t staff_idx) const;

    struct LayoutData : public MeasureBase::LayoutData {
        ~LayoutData();
        Measure *mm_rest = nullptr;
        Measure *mm_rest_first = nullptr;
        Measure *mm_rest_last = nullptr;
        loia::Vec<Segment *> segments;
        loia::Vec<Segment *> rendered;
        loia::Vec<StaffLinesData> staff_lines;
        Fraction output_ticks = Fraction(-1, 1);
        bool segment_output_invalid = false;
        bool has_courtesy_key_sig = false;
        bool has_courtesy_time_sig = false;
        bool has_courtesy_clef = false;
    private:
        bool need_layout_ = true;
    public:
        inline bool need_layout() const { return need_layout_; }

        inline void set_need_layout(bool v) { need_layout_ = v; }
    };
    DECLARE_LAYOUTDATA_METHODS(Measure)

private:

    friend struct CheckpointAccess;
    friend struct EngravingObject;
    friend struct Factory;
    friend struct CloneDispatch;

    void add_owned_tuplet(Tuplet *t);
    void remove_owned_tuplet(TupletId id);

    Measure(Score *parent);
    Measure(const Measure &);

    void push_back(Segment *e);
    void push_front(Segment *e);

    void fill_gap(const Fraction &pos, const Fraction &len, track_idx_t track, const Fraction &stretch, bool use_gap_rests = true);

    MStaff *mstaff(staff_idx_t staff_index);
    const MStaff *mstaff(staff_idx_t staff_index) const;

    loia::Vec<MStaff> mstaves_;
    loia::Vec<TupletId> tuplets_;
    SegmentList segments_{this};

    double user_stretch_ = 0.0;

    Fraction timesig_;

    int mm_rest_count_ = 0; // number of measures an mmrest spans

    int playback_count_ = 0; // temp. value used in RepeatList
                             // counts how many times this measure was already played

    int repeat_count_ = 0; // end repeat marker and repeat count

    int measure_number_ = 0; // counting from zero
    int measure_number_offset_ = 0;
    MeasureNumberMode measure_number_mode_ = MeasureNumberMode::AUTO;
    bool break_multi_measure_rest_ = false;
};

inline Measure *to_measure(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_measure());
    return static_cast<Measure *>(e);
}

inline const Measure *to_measure(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_measure());
    return static_cast<const Measure *>(e);
}
} // namespace mu::engraving
