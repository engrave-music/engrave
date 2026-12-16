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

#include "engrave/score/macros.h"

export module engrave.score.dom:slurs;

import loia;
import engrave.base;
import engrave.draw;
import engrave.mpe;
import engrave.score.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :infra_style;
import :infra_rhythm;
import :infra_harmony;
import :infra_staff;
import :object;
import :item_bases;
import :measure;
import :chord_note;

export namespace engrave::score {

struct SlurTiePos {
    PointF p1;                 // start point of slur in system coordinates
    System *system1 = nullptr; // start system of slur
    PointF p2;                 // end point of slur in system coordinates
    System *system2 = nullptr; // end system of slur
};

struct SlurOffsets {
    PointF o[4];
};

struct UP {
    PointF p;   // layout position relative to pos()
    PointF off; // user offset in point units

    inline PointF pos() const noexcept { return p + off; }

    inline bool operator!=(const UP &up) const noexcept { return p != up.p || off != up.off; }
};

//    Helper class to optimize cubic Bezier curve points
//    calculation.

struct CubicBezier {
private:
    PointF p1;
    PointF p2;
    PointF p3;
    PointF p4;

public:
    inline CubicBezier(PointF input_p1, PointF input_p2, PointF input_p3, PointF input_p4)
        : p1(input_p1), p2(input_p2), p3(input_p3), p4(input_p4) {}

    inline PointF point_at_percent(double t) const {
        LOIA_DEBUG_ASSERT(t >= 0.0 && t <= 1.0);
        const double r = 1.0 - t;
        const PointF b123 = r * (r * p1 + t * p2) + t * (r * p2 + t * p3);
        const PointF b234 = r * (r * p2 + t * p3) + t * (r * p3 + t * p4);
        return r * b123 + t * b234;
    }
};

struct HopoTextData {
    Chord *start_chord = nullptr;
    Chord *end_chord = nullptr;
    ValueTextData text;
    bool is_hammer_on = true;
    bool is_valid = true;
};

struct SlurTieSegmentData {
    SpannerSegmentType spanner_segment_type = SpannerSegmentType::SINGLE;
    System *system = nullptr;
    loia::u32 authored_ordinal = 0;

    loia::Array<UP, static_cast<loia::usize>(Grip::GRIPS)> ups_arr{};
    loia::Array<PointF, static_cast<loia::usize>(Grip::GRIPS)> adjustment_offsets{};
    PointF end_point_off1;
    PointF end_point_off2;
    double extra_height = 0.0;

    engrave::base::draw::PainterPath path;
    double mid_thickness = 0.0;
    Shape shape;
    loia::Vec<RectF> mask;
    PointF pos;
    PointF offset;
    Color color;
    int z = -1;
    track_idx_t track = engrave::base::nidx;
    int staff_move = 0;
    double mag = 1.0;
    bool visible = true;
    bool autoplace = true;
    bool skip_draw = false;

    bool all_jump_points_inactive = false;
    SymId symbol = SymId::NO_SYM;
    PointF pos_relative_to_note;

    loia::Vec<HopoTextData> hopo_texts;

    inline const UP &ups(Grip i) const noexcept { return ups_arr[static_cast<loia::usize>(i)]; }

    inline UP &ups(Grip i) noexcept { return ups_arr[static_cast<loia::usize>(i)]; }

    inline void set_slur_offset(Grip i, const PointF &val) noexcept { ups_arr[static_cast<loia::usize>(i)].off = val; }

    inline PointF effective_pos() const noexcept { return pos + offset; }

    inline RectF bbox() const noexcept { return shape.bbox(); }

    inline double width() const noexcept { return bbox().width(); }

    inline staff_idx_t staff_idx() const noexcept { return track2staff(track); }

    inline staff_idx_t v_staff_idx() const noexcept {
        return track == engrave::base::nidx ? engrave::base::nidx : staff_idx() + staff_move;
    }

    inline bool is_single_type() const noexcept { return spanner_segment_type == SpannerSegmentType::SINGLE; }

    inline bool is_begin_type() const noexcept { return spanner_segment_type == SpannerSegmentType::BEGIN; }

    inline bool is_single_begin_type() const noexcept { return is_single_type() || is_begin_type(); }

    inline bool is_single_end_type() const noexcept { return is_single_type() || is_end_type(); }

    inline bool is_middle_type() const noexcept { return spanner_segment_type == SpannerSegmentType::MIDDLE; }

    inline bool is_end_type() const noexcept { return spanner_segment_type == SpannerSegmentType::END; }

    inline bool add_to_skyline() const noexcept { return visible && autoplace && !skip_draw; }

    bool autoplace_enabled(const EngravingItem &owner) const;

    inline bool is_edited() const noexcept {
        for (const UP &u : ups_arr) {
            if (!u.off.is_null()) {
                return true;
            }
        }
        return false;
    }

    inline bool is_end_points_edited() const noexcept { return !(ups(Grip::START).off.is_null() && ups(Grip::END).off.is_null()); }

    inline void add_adjustment_offset(const PointF &off, Grip grip) noexcept { adjustment_offsets[static_cast<loia::usize>(grip)] += off; }

    inline void reset_adjustment_offset() noexcept { adjustment_offsets.fill(PointF()); }

    inline PointF adjustment_offset(Grip grip) const noexcept { return adjustment_offsets[static_cast<loia::usize>(grip)]; }

    PointF page_pos() const;
};

//   @P lineType       int  (0 - solid, 1 - dotted, 2 - dashed, 3 - wide dashed)
//   @P slurDirection  enum (Direction.AUTO, Direction.DOWN, Direction.UP)
//   @P maskSlurTie    enum (AutoOnOff.AUTO, AutoOnOff.ON, AutoOnOff.OFF)

struct SlurStemFloated {
    bool left = false;
    bool right = false;

    inline void reset() {
        left = false;
        right = false;
    }
};

struct SlurTie : Spanner {
    friend struct TxTraits<SlurTie>;
protected:
    SlurTie(SlurTie &&) noexcept = default;
public:


public:
    SlurTie(const ElementType &type, EngravingObject *parent);
    SlurTie(const SlurTie &);

protected:
    SlurTie(ElementType type, const SlurTie &);

public:
    ~SlurTie();

    struct LayoutData : Spanner::LayoutData {
        loia::Optional<bool> up;
        bool is_inside = false;
        SlurStemFloated stem_floated;
        loia::Vec<SlurTieSegmentData> slur_segments;

        ~LayoutData() noexcept;
    };
    DECLARE_LAYOUTDATA_METHODS(SlurTie)

    inline bool up() const {
        if (!LayoutReadBarrier::active() && is_layout_data_current()) {
            return ldata()->up.value_or(slur_direction_ != DirectionV::DOWN);
        }
        return slur_direction_ != DirectionV::DOWN;
    }

    inline void set_up(bool val) { mutldata()->up = val; }

    inline void set_up(bool val, rendering::score::LayoutDataStore &store) const { store.mut_data(*this)->up = val; }

    const loia::Vec<SlurTieSegmentData> &slur_segments() const;

    SlurTieSegmentData *front_slur_segment();
    const SlurTieSegmentData *front_slur_segment() const;

    inline SlurTieSegmentData *front_slur_segment(rendering::score::LayoutDataStore &store) const {
        if (!store.find(*this) || (store.layout_state.dirty && !store.is_layout_locked())) return nullptr;
        auto &segs = store.mut_data(*this)->slur_segments;
        return segs.empty() ? nullptr : &segs.front();
    }

    SlurTieSegmentData *back_slur_segment();
    const SlurTieSegmentData *back_slur_segment() const;

    inline SlurTieSegmentData *back_slur_segment(rendering::score::LayoutDataStore &store) const {
        if (!store.find(*this) || (store.layout_state.dirty && !store.is_layout_locked())) return nullptr;
        auto &segs = store.mut_data(*this)->slur_segments;
        return segs.empty() ? nullptr : &segs.back();
    }

    SlurTieSegmentData *slur_segment_at(loia::usize n);
    const SlurTieSegmentData *slur_segment_at(loia::usize n) const;

    inline SlurTieSegmentData *slur_segment_at(loia::usize n, rendering::score::LayoutDataStore &store) const {
        if (!store.find(*this) || (store.layout_state.dirty && !store.is_layout_locked())) return nullptr;
        auto &segs = store.mut_data(*this)->slur_segments;
        return n < segs.size() ? &segs[n] : nullptr;
    }

    void move_segment_to_system(loia::u32 seg_idx, System *s);
    void move_segment_to_system(loia::u32 seg_idx, System *s, rendering::score::LayoutDataStore &store) const;
    loia::u32 get_next_layout_system_segment(System *system);
    loia::u32 get_next_layout_system_segment(System *system, rendering::score::LayoutDataStore &store) const;
    void erase_slur_segments();
    void erase_slur_segments(rendering::score::LayoutDataStore &store) const;
    void erase_detached_slur_segments();

    void reset_impl();

    inline DirectionV slur_direction() const { return slur_direction_; }

    inline void set_slur_direction(DirectionV d) {
        before_write();
        slur_direction_ = d;
    }

    inline SlurStyleType style_type() const { return style_type_; }

    inline void set_style_type(SlurStyleType type) {
        before_write();
        style_type_ = type;
    }

    inline AutoOnOff mask_slur_tie() const { return mask_slur_tie_; }

    inline void set_mask_slur_tie(AutoOnOff val) {
        before_write();
        mask_slur_tie_ = val;
    }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;

    void fixup_segments(unsigned nsegs);
    void fixup_segments(unsigned nsegs, rendering::score::LayoutDataStore &store) const;

    double scaling_factor() const;
    double end_width() const;
    double mid_width() const;
    double dotted_width() const;

protected:

    DirectionV slur_direction_ = DirectionV::AUTO;

private:

    SlurStyleType style_type_ = SlurStyleType::UNDEFINED;
    AutoOnOff mask_slur_tie_ = AutoOnOff::AUTO;
};

inline SlurTie *to_slur_tie(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_slur_tie());
    return static_cast<SlurTie *>(e);
}

inline const SlurTie *to_slur_tie(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_slur_tie());
    return static_cast<const SlurTie *>(e);
}
} // namespace engrave::score

export namespace engrave::score {
struct Slur : SlurTie {
    friend struct TxTraits<Slur>;
protected:
    Slur(Slur &&) noexcept = default;

private:
    DECLARE_CLASSOF(ElementType::SLUR)

public:
    Slur(DummyParentOr<EngravingItem> parent, ElementType type = ElementType::SLUR);
    Slur(const Slur &);

    using StemFloated = SlurStemFloated;

    /// temporary HACK for correct guitar pro import
    enum ConnectedElement : unsigned char { NONE, GLISSANDO };

    inline ~Slur() {}

    void set_track_impl(track_idx_t val);

    PropertyValue get_property_impl(Pid property_id) const;
    PropertyValue property_default_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);

    bool is_cross_staff() const;
    bool has_cross_beams() const;

    inline const StemFloated &stem_floated() const { return ldata()->stem_floated; }

    inline StemFloated &stem_floated() { return mutldata()->stem_floated; }

    inline StemFloated &stem_floated(rendering::score::LayoutDataStore &store) const { return store.mut_data(*this)->stem_floated; }

    double scaling_factor_impl() const;

    void change_incoming(bool incoming);
    void change_outgoing(bool outgoing);
    void set_incoming(bool incoming);
    void set_outgoing(bool outgoing);
    bool is_incoming() const;
    bool is_outgoing() const;

    void change_start_end_elements(ChordRest *scr, ChordRest *ecr);

protected:
    Slur(ElementType type, const Slur &);

private:
    M_PROPERTY2(ConnectedElement, connected_element, set_connected_element, ConnectedElement::NONE)
    M_PROPERTY2(PartialSpannerDirection, partial_spanner_direction, set_partial_spanner_direction, PartialSpannerDirection::NONE)

    PartialSpannerDirection calc_incoming_direction(bool incoming);
    PartialSpannerDirection calc_outgoing_direction(bool outgoing);

    friend struct Factory;
};

inline Slur *to_slur(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_slur());
    return static_cast<Slur *>(e);
}

inline const Slur *to_slur(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_slur());
    return static_cast<const Slur *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

struct Tie : SlurTie {
    friend struct TxTraits<Tie>;
protected:
    Tie(Tie &&) noexcept = default;

private:
    DECLARE_CLASSOF(ElementType::TIE)

public:
    Tie(EngravingObject *parent = 0);
    Tie(const Tie &t);

    ~Tie() = default;

    Note *start_note() const;
    Note *start_note_impl() const;
    void set_start_note(Note *note);
    void set_start_note_impl(Note *note);
    Note *end_note() const;

    void set_end_note(Note *note);

    inline void set_end_note_impl(Note *note) {
        before_write();
        set_end_element((EngravingItem *) note);
    }

    inline bool is_inside() const { return !LayoutReadBarrier::active() && is_layout_data_current() ? ldata()->is_inside : false; }

    inline void set_is_inside(bool val) { mutldata()->is_inside = val; }

    inline void set_is_inside(bool val, rendering::score::LayoutDataStore &store) const { store.mut_data(*this)->is_inside = val; }

    bool is_outer_tie_of_chord(Grip start_or_end) const;
    bool has_tied_second_inside() const;
    bool is_cross_staff() const;

    PropertyValue get_property_impl(Pid property_id) const;
    PropertyValue property_default_impl(Pid id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);

    double scaling_factor_impl() const;
    double min_shoulder_height() const;
    double max_shoulder_height() const;

    inline const TiePlacement &tie_placement() const { return tie_placement_; }

    inline void set_tie_placement(const TiePlacement &val) {
        before_write();
        tie_placement_ = val;
    }

    // Outgoing ties before repeats
    void update_possible_jump_points();
    void add_ties_to_jump_points();
    void remove_ties_from_jump_points();
    bool all_jump_points_inactive() const;
    bool all_jump_points_inactive_impl() const;
    TieJumpPointList *tie_jump_points();
    TieJumpPointList *tie_jump_points_impl();
    const TieJumpPointList *tie_jump_points() const;
    const TieJumpPointList *tie_jump_points_impl() const;

    // Incoming ties after repeats
    void set_jump_point(TieJumpPoint *jump_point);

    void update_start_tie_on_removal();

    TieJumpPoint *jump_point() const;

    Tie *start_tie() const;

    static void change_tie_type(Tie *old_tie, Note *end_note = nullptr);

protected:
    Tie(const ElementType &type, EngravingObject *parent = nullptr);
    Tie(ElementType type, const Tie &t);

    TiePlacement tie_placement_ = TiePlacement::AUTO;

    // Jump point information for incoming ties after repeats
    loia::Optional<JumpPointRef> jump_point_;
    TieJumpPointList *start_tie_jump_points() const;
};

inline Tie *to_tie(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_tie());
    return static_cast<Tie *>(e);
}

inline const Tie *to_tie(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_tie());
    return static_cast<const Tie *>(e);
}
} // namespace engrave::score

export namespace engrave::score {
struct LaissezVib : Tie {
    friend struct TxTraits<LaissezVib>;
protected:
    LaissezVib(LaissezVib &&) noexcept = default;

private:
    DECLARE_CLASSOF(ElementType::LAISSEZ_VIB);

public:
    LaissezVib(DummyParentOr<Note> parent);
    LaissezVib(const LaissezVib &);

    PropertyValue get_property_impl(Pid property_id) const;
    PropertyValue property_default_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);

    inline Spatium min_length() const { return min_length_; }

    inline void set_min_length(Spatium val) {
        before_write();
        min_length_ = val;
    }

    SymId sym_id() const;

    inline Fraction tick_impl() const {
        if (const Note *n = start_note(); n && n->chord() && n->chord()->segment()) {
            return n->chord()->tick();
        }
        return Spanner::tick_impl();
    }

    void set_end_note_impl(Note *note);
    void set_end_element_impl(EngravingItem *);

private:
    Spatium min_length_ = 2.0_sp;
};

inline LaissezVib *to_laissez_vib(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_laissez_vib());
    return static_cast<LaissezVib *>(e);
}

inline const LaissezVib *to_laissez_vib(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_laissez_vib());
    return static_cast<const LaissezVib *>(e);
}
} // namespace engrave::score

export namespace engrave::score {
struct PartialTie : Tie {
    friend struct TxTraits<PartialTie>;
protected:
    PartialTie(PartialTie &&) noexcept = default;

private:
    DECLARE_CLASSOF(ElementType::PARTIAL_TIE);

    M_PROPERTY2(PartialSpannerDirection, partial_spanner_direction, set_partial_spanner_direction, PartialSpannerDirection::OUTGOING)

public:
    PartialTie(DummyParentOr<Note> parent);
    PartialTie(const PartialTie &);

    inline Note *parent_note() const { return parent() ? to_note(parent()) : nullptr; }

    inline bool is_outgoing() const { return partial_spanner_direction_value == PartialSpannerDirection::OUTGOING; }

    PropertyValue get_property_impl(Pid property_id) const;
    PropertyValue property_default_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);

    inline Note *note() const { return is_outgoing() ? start_note() : end_note(); }

    inline Fraction tick_impl() const {
        const Note *n = is_outgoing() ? start_note() : end_note();
        if (n && n->chord() && n->chord()->segment()) {
            return n->chord()->tick();
        }
        return Spanner::tick_impl();
    }

    void set_start_note_impl(Note *note);
    void set_end_note_impl(Note *note);

    TieJumpPointList *tie_jump_points_impl();
    const TieJumpPointList *tie_jump_points_impl() const;
    bool all_jump_points_inactive_impl() const;

    Note *start_note_impl() const;
};

inline PartialTie *to_partial_tie(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_partial_tie());
    return static_cast<PartialTie *>(e);
}

inline const PartialTie *to_partial_tie(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_partial_tie());
    return static_cast<const PartialTie *>(e);
}
} // namespace engrave::score

export namespace engrave::score {
struct HammerOnPullOff final : Slur {
    friend struct TxTraits<HammerOnPullOff>;
private:
    HammerOnPullOff(HammerOnPullOff &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::HAMMER_ON_PULL_OFF)

public:
    friend struct Factory;

    HammerOnPullOff(DummyParentOr<EngravingItem> parent);
    HammerOnPullOff(const HammerOnPullOff &);

    void update_hopo_text(SlurTieSegmentData &seg) const;

private:
    struct HopoTextRegion {
        Chord *start_chord = nullptr;
        Chord *end_chord = nullptr;
        bool is_hammer_on = true;
        bool is_valid = true;
    };

    loia::Vec<HopoTextRegion> compute_hopo_text_regions(Chord *start_chord, Chord *end_chord) const;
    void resolve_start_end_notes(Note **start_note, Note **end_note, Chord *start_chord, Chord *end_chord, bool is_tab_staff) const;
};

inline HammerOnPullOff *to_hammer_on_pull_off(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_hammer_on_pull_off());
    return static_cast<HammerOnPullOff *>(e);
}

inline const HammerOnPullOff *to_hammer_on_pull_off(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_hammer_on_pull_off());
    return static_cast<const HammerOnPullOff *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

enum struct GuitarBendType : unsigned char {
    BEND,
    PRE_BEND,
    GRACE_NOTE_BEND,
    SLIGHT_BEND,

    DIVE,
    PRE_DIVE,
    DIP,
    SCOOP,
};

enum struct GuitarBendShowHoldLine : unsigned char {
    AUTO,
    SHOW,
    HIDE,
};

struct GuitarBendSegmentData : LineSegmentDataBase {
    PointF vertex_point;
    PointF vertex_point_off;
    engrave::base::draw::PainterPath path;
    PolygonF arrow;
    loia::Optional<ValueTextData> bend_text;
};

struct GuitarBendHoldSegmentData : LineSegmentDataBase {
    static constexpr loia::u32 no_bend_segment = ~loia::u32{0};
    SymIdList sym_ids;
    double dash_length = 3.0;
    loia::u32 start_bend_seg_idx = no_bend_segment;
    loia::u32 end_bend_seg_idx = no_bend_segment;
};

struct GuitarBend final : SLine {
    friend struct TxTraits<GuitarBend>;
private:
    GuitarBend(GuitarBend &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::GUITAR_BEND)

    M_PROPERTY2(DirectionV, direction, set_direction, DirectionV::AUTO)
    M_PROPERTY2(int, bend_amount_in_quarter_tones, set_bend_amount_in_quarter_tones, 4)
    M_PROPERTY2(GuitarBendShowHoldLine, show_hold_line, set_show_hold_line, GuitarBendShowHoldLine::AUTO)
    M_PROPERTY2(float, start_time_factor, set_start_time_factor, 0.f)
    M_PROPERTY2(float, end_time_factor, set_end_time_factor, 1.f)

public:
    GuitarBend(EngravingObject *parent);
    GuitarBend(const GuitarBend &);
    ~GuitarBend();

    Note *start_note() const;
    Note *start_note_of_chain() const;

    Note *end_note() const;
    void change_bend_amount(int bend_amount, int start_bend_amount);
    void set_end_note_pitch(int pitch, int quarter_tone_offset);

    bool is_release_bend() const;
    bool is_full_release() const;
    bool angled_pre_bend() const;
    bool is_dive() const;
    bool is_full_release_dive() const;

    static void fix_notes_fretting_for_grace_bend(Note *grace, Note *main);
    static void fix_notes_fretting_for_standard_bend(Note *start_note, Note *end_note);
    static Note *create_end_note(Note *start_note, GuitarBendType bend_type = GuitarBendType::BEND);

    PropertyValue get_property_impl(Pid id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);
    PropertyValue property_default_impl(Pid id) const;

    static constexpr int slack_bend_amount = -33;
    // Semantic normalization suppresses the display text/geometry refresh.
    void compute_bend_amount(bool display = true);
    int tot_bend_amount_including_preceding_bends() const;
    void compute_bend_text();
    void compute_bend_text(rendering::score::LayoutDataStore &store) const;
    void compute_is_invalid_or_needs_warning();

    inline bool is_invalid() const { return is_invalid_; }

    inline bool is_borderline_unplayable() const { return is_borderline_unplayable_; }

    GuitarBend *overlapping_bend_or_dive() const;

    GuitarBend *find_preceding_bend() const;
    GuitarBend *find_following_pre_bend_or_dive() const;
    WhammyBar *find_overlapping_whammy_bar(Fraction start_tick, Fraction end_tick) const;

    void update_hold_line();
    void update_hold_line(rendering::score::LayoutDataStore &store) const;

    inline bool has_hold_line() const { return is_layout_data_current() && ldata()->has_hold_line; }

    double line_width() const;
    double hold_line_width() const;

    const loia::Vec<GuitarBendSegmentData> &bend_segments() const;
    GuitarBendSegmentData *bend_segment_at(loia::usize idx);
    const GuitarBendSegmentData *bend_segment_at(loia::usize idx) const;
    GuitarBendSegmentData *bend_segment_at(loia::usize idx, rendering::score::LayoutDataStore &store) const;
    GuitarBendSegmentData *front_bend_segment();
    const GuitarBendSegmentData *front_bend_segment() const;
    GuitarBendSegmentData *front_bend_segment(rendering::score::LayoutDataStore &store) const;
    GuitarBendSegmentData *back_bend_segment();
    const GuitarBendSegmentData *back_bend_segment() const;
    GuitarBendSegmentData *back_bend_segment(rendering::score::LayoutDataStore &store) const;

    const loia::Vec<GuitarBendHoldSegmentData> &hold_segments() const;
    GuitarBendHoldSegmentData *hold_segment_at(loia::usize idx);
    const GuitarBendHoldSegmentData *hold_segment_at(loia::usize idx) const;
    GuitarBendHoldSegmentData *hold_segment_at(loia::usize idx, rendering::score::LayoutDataStore &store) const;
    GuitarBendHoldSegmentData *front_hold_segment();
    const GuitarBendHoldSegmentData *front_hold_segment() const;
    GuitarBendHoldSegmentData *front_hold_segment(rendering::score::LayoutDataStore &store) const;
    GuitarBendHoldSegmentData *back_hold_segment();
    const GuitarBendHoldSegmentData *back_hold_segment() const;
    GuitarBendHoldSegmentData *back_hold_segment(rendering::score::LayoutDataStore &store) const;

    void move_hold_segment_to_system(loia::u32 seg_idx, System *s);
    void move_hold_segment_to_system(loia::u32 seg_idx, System *s, rendering::score::LayoutDataStore &store) const;
    void fixup_hold_segments(loia::u32 target_number);
    void fixup_hold_segments(loia::u32 target_number, rendering::score::LayoutDataStore &store) const;
    void erase_hold_segments();
    void erase_hold_segments(rendering::score::LayoutDataStore &store) const;
    void detach_hold_segments();
    bool hold_either_end_visible() const;

    inline DirectionV dive_tab_pos() const { return dive_tab_pos_; }

    inline void set_dive_tab_pos(DirectionV v) {
        before_write();
        dive_tab_pos_ = v;
    }

    static void adapt_bends_from_tab_to_standard_staff(const Staff *staff);

    inline GuitarBendType bend_type() const { return bend_type_; }

    void set_bend_type(GuitarBendType t);

    inline VibratoType dip_vibrato_type() const { return dip_vibrato_type_; }

    inline void set_dip_vibrato_type(VibratoType v) {
        before_write();
        dip_vibrato_type_ = v;
    }

    inline bool is_slack() const { return is_slack_; }

    inline void set_is_slack(bool v) {
        before_write();
        is_slack_ = v;
    }

    inline loia::Optional<float> target_time_factor() const { return target_time_factor_; }

    void set_target_time_factor(float v);

    struct LayoutData : public SLine::LayoutData {
    public:
        loia::Vec<GuitarBendSegmentData> bend_segments;

        bool has_hold_line = false;
        Fraction hold_tick = Fraction(-1, 1);
        Fraction hold_ticks = Fraction(0, 1);
        Note *hold_start_note = nullptr;
        Note *hold_end_note = nullptr;
        Color hold_color;
        Spatium hold_line_width = 0.15_sp;
        LineType hold_line_style = LineType::DASHED;
        double hold_dash_line_len = 5.0;
        double hold_dash_gap_len = 5.0;
        bool hold_visible = true;
        bool hold_autoplace = true;
        int hold_z = -1;
        loia::Vec<GuitarBendHoldSegmentData> hold_segments;

        ~LayoutData() noexcept;

        inline bool up() const { return up_; }

        inline void set_up(bool v) { up_ = v; }

        inline bool is_inside() const { return is_inside_; }

        inline void set_is_inside(bool v) { is_inside_ = v; }

        inline const loia::String &bend_digit() const { return bend_digit_; }

        inline void set_bend_digit(const loia::String &s) { bend_digit_ = s; }

        inline const loia::FlatSet<int> &dive_levels() const { return dive_levels_; }

        inline void reset_dive_levels() { dive_levels_.clear(); }

        inline void set_dive_levels(const loia::FlatSet<int> &v) { dive_levels_ = v; }

        inline bool above_staff() const { return above_staff_; }

        inline void set_above_staff(bool v) { above_staff_ = v; }

    private:
        bool up_ = true;
        bool is_inside_ = false;
        loia::String bend_digit_;
        loia::FlatSet<int> dive_levels_;
        bool above_staff_ = false;
    };
    DECLARE_LAYOUTDATA_METHODS(GuitarBend)

private:
    GuitarBendType bend_type_ = GuitarBendType::BEND;
    bool is_invalid_ = false;
    bool is_borderline_unplayable_ = false;
    DirectionV dive_tab_pos_ = DirectionV::AUTO;
    VibratoType dip_vibrato_type_ = VibratoType::NONE;
    bool is_slack_ = false;
    loia::Optional<float> target_time_factor_;
};

inline GuitarBend *to_guitar_bend(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_guitar_bend());
    return static_cast<GuitarBend *>(e);
}

inline const GuitarBend *to_guitar_bend(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_guitar_bend());
    return static_cast<const GuitarBend *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

struct Glissando final : SLine {
    friend struct TxTraits<Glissando>;
private:
    Glissando(Glissando &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::GLISSANDO)

    M_PROPERTY(loia::String, text, set_text)
    M_PROPERTY(GlissandoType, glissando_type, set_glissando_type)
    M_PROPERTY(bool, glissando_shift, set_glissando_shift)
    M_PROPERTY(loia::String, font_face, set_font_face)
    M_PROPERTY(double, font_size, set_font_size)
    M_PROPERTY(bool, show_text, set_show_text)
    M_PROPERTY(FontStyle, font_style, set_font_style)
    M_PROPERTY(int, ease_in, set_ease_in)
    M_PROPERTY(int, ease_out, set_ease_out)

public:
    struct LayoutData : public SLine::LayoutData {
        loia::Vec<LineSegmentDataBase> segments;
        ~LayoutData() noexcept;
    };
    DECLARE_LAYOUTDATA_METHODS(Glissando)

    static constexpr double gliss_palette_width = 4.0;
    static constexpr double gliss_palette_height = 4.0;

    Glissando(DummyParentOr<EngravingItem> parent);
    Glissando(const Glissando &);

    static Note *guess_initial_note(Chord *chord);

    bool is_harp_gliss() const;
    GlissandoStyle glissando_style() const;

    inline void set_glissando_style(GlissandoStyle v) {
        before_write();
        glissando_style_value = v;
    }

    inline GlissandoStyle authored_glissando_style() const noexcept { return glissando_style_value; }

    const loia::Vec<LineSegmentDataBase> &glissando_segments() const;
    LineSegmentDataBase *glissando_segment_at(loia::usize idx);
    const LineSegmentDataBase *glissando_segment_at(loia::usize idx) const;

    // property/style methods
    Sid get_property_style_impl(Pid id) const;
    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    static bool pitch_steps(const Spanner *spanner, loia::Vec<int> &pitch_offsets);

private:
    GlissandoStyle glissando_style_value = GlissandoStyle::CHROMATIC;
};

inline Glissando *to_glissando(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_glissando());
    return static_cast<Glissando *>(e);
}

inline const Glissando *to_glissando(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_glissando());
    return static_cast<const Glissando *>(e);
}
} // namespace engrave::score
