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
#include <loia/vec.h>

#include "../types/types.h"
#include "draw/types/color.h"
#include "elementtypetraits.h"
#include "engravingitem.h"

namespace mu::engraving {
struct Spanner;

constexpr ElementType spanner_segment_type(ElementType spanner_type) noexcept {
    switch (spanner_type) {
        case ElementType::SLUR: return ElementType::SLUR_SEGMENT;
        case ElementType::TIE: return ElementType::TIE_SEGMENT;
        case ElementType::LAISSEZ_VIB: return ElementType::LAISSEZ_VIB_SEGMENT;
        case ElementType::PARTIAL_TIE: return ElementType::PARTIAL_TIE_SEGMENT;
        case ElementType::HAMMER_ON_PULL_OFF: return ElementType::HAMMER_ON_PULL_OFF_SEGMENT;
        case ElementType::TAPPING_HALF_SLUR: return ElementType::TAPPING_HALF_SLUR_SEGMENT;
        case ElementType::LYRICSLINE: return ElementType::LYRICSLINE_SEGMENT;
        case ElementType::PARTIAL_LYRICSLINE: return ElementType::PARTIAL_LYRICSLINE_SEGMENT;
        case ElementType::TRILL: return ElementType::TRILL_SEGMENT;
        case ElementType::GLISSANDO: return ElementType::GLISSANDO_SEGMENT;
        case ElementType::VIBRATO: return ElementType::VIBRATO_SEGMENT;
        case ElementType::GUITAR_BEND: return ElementType::GUITAR_BEND_SEGMENT;
        case ElementType::GUITAR_BEND_HOLD: return ElementType::GUITAR_BEND_HOLD_SEGMENT;
        case ElementType::HAIRPIN: return ElementType::HAIRPIN_SEGMENT;
        case ElementType::LET_RING: return ElementType::LET_RING_SEGMENT;
        case ElementType::GRADUAL_TEMPO_CHANGE: return ElementType::GRADUAL_TEMPO_CHANGE_SEGMENT;
        case ElementType::TEXTLINE: return ElementType::TEXTLINE_SEGMENT;
        case ElementType::OTTAVA: return ElementType::OTTAVA_SEGMENT;
        case ElementType::PALM_MUTE: return ElementType::PALM_MUTE_SEGMENT;
        case ElementType::PICK_SCRAPE: return ElementType::PICK_SCRAPE_SEGMENT;
        case ElementType::WHAMMY_BAR: return ElementType::WHAMMY_BAR_SEGMENT;
        case ElementType::RASGUEADO: return ElementType::RASGUEADO_SEGMENT;
        case ElementType::HARMONIC_MARK: return ElementType::HARMONIC_MARK_SEGMENT;
        case ElementType::PEDAL: return ElementType::PEDAL_SEGMENT;
        case ElementType::VOLTA: return ElementType::VOLTA_SEGMENT;
        case ElementType::NOTELINE: return ElementType::NOTELINE_SEGMENT;
        default: return ElementType::INVALID;
    }
}

Sid spanner_segment_min_distance_sid(ElementType segment_type, bool system_flag) noexcept;

//!    parent: the Spanner it belongs to; placed on a System during layout

struct SpannerSegment : EngravingItem {

public:

    ~SpannerSegment();

    double mag_impl() const;
    Fraction tick_impl() const;

    //! The spanner that owns this segment - derived from the ownership parent,
    //! so that it can never go stale.
    Spanner *spanner() const { return to_spanner(ownership_parent()); }

    void set_spanner(Spanner *val);

    void set_spanner_segment_type(SpannerSegmentType s) { spanner_segment_type_ = s; }

    SpannerSegmentType spanner_segment_type() const { return spanner_segment_type_; }

    bool is_single_type() const { return spanner_segment_type() == SpannerSegmentType::SINGLE; }

    bool is_begin_type() const { return spanner_segment_type() == SpannerSegmentType::BEGIN; }

    bool is_single_begin_type() const { return is_single_type() || is_begin_type(); }

    bool is_single_end_type() const { return is_single_type() || is_end_type(); }

    bool is_middle_type() const { return spanner_segment_type() == SpannerSegmentType::MIDDLE; }

    bool is_end_type() const { return spanner_segment_type() == SpannerSegmentType::END; }

    //! The system this segment is currently laid out on; null if not placed.
    System *system() const { return system_; }

    //! Records the placement only. Reserved for System itself, which maintains its own
    //! segment list; everyone else must use moveToSystem(), so that a non-null system()
    //! always implies that the segment is in that system's segment list - otherwise the
    //! pointer is left dangling when the system is destroyed.
    void set_system(System *s) { system_ = s; }

    //! Detach from the current system's segment list and attach to the given one.
    void move_to_system(System *s);
    EngravingItem *layout_parent_impl() const;

    //! A segment is owned by its spanner; a system merely places it, see
    //! setSystem()/moveToSystem(). This overload hides EngravingItem::setOwnershipParent,
    //! so that no other parent can be set by accident.
    void set_ownership_parent(Spanner *spanner);

    const PointF &user_off2() const { return offset2_; }

    void set_user_off2(const PointF &o) { offset2_ = o; }

    void set_user_xoffset2(double x) { offset2_.set_x(x); }

    void set_user_yoffset2(double y) { offset2_.set_y(y); }

    real_t &r_user_xoffset2() { return offset2_.rx(); }

    real_t &r_user_yoffset2() { return offset2_.ry(); }

    void set_pos2(const PointF &p) { p2_ = p; }

    //TODO: rename to spanSegPosWithUserOffset()
    PointF pos2() const { return p2_ + offset2_; }

    //TODO: rename to spanSegPos()
    const PointF &ipos2() const { return p2_; }

    PointF &rpos2() { return p2_; }

    real_t &rxpos2() { return p2_.rx(); }

    real_t &rypos2() { return p2_.ry(); }

    void spatium_changed_impl(double ov, double nv);

    PropertyValue get_property_impl(Pid id) const;
    bool set_property_impl(Pid id, const PropertyValue &v);
    PropertyValue property_default_impl(Pid id) const;
    EngravingObject *property_delegate_impl(Pid) const;
    void change_property_impl(Pid id, const PropertyValue &, PropertyFlags ps);
    using EngravingObject::change_property;

    PointF default_pos_impl() const;

    Sid get_property_style_impl(Pid id) const;
    void reset_property_impl(Pid id);
    void style_changed_impl();
    void reset_impl();

    void set_visible_impl(bool f);
    void set_color_impl(const Color &col);
    void set_z_impl(int val);

    bool collect_for_drawing_impl() const;

    void trigger_layout_impl() const;

    SmallLinkList link_list_for_property_propagation_impl() const;
    bool is_property_linked_to_master_impl(Pid id) const;

    bool is_user_modified_impl() const;

protected:

    SpannerSegment(const ElementType &type, Spanner *, ElementFlags f = ElementFlag::ON_STAFF);
    SpannerSegment(const SpannerSegment &);
    SpannerSegment(ElementType type, const SpannerSegment &);

    PointF p2_;
    PointF offset2_;

private:
    System *system_ = nullptr; // current layout placement; not owned, not copied
    SpannerSegmentType spanner_segment_type_ = SpannerSegmentType::SINGLE;
};

///   Virtual base class for slurs, ties, lines etc.
//
//    @P anchor         enum (Spanner.CHORD, Spanner.MEASURE, Spanner.NOTE, Spanner.SEGMENT)
//    @P endElement     EngravingItem           the element the spanner end is anchored to (read-only)
//    @P startElement   EngravingItem           the element the spanner start is anchored to (read-only)
//    @P tick           int               tick start position
//    @P tick2          int               tick end position

struct Spanner : EngravingItem {
public:
    AuthoredOverrideTable authored_overrides;

    struct LayoutData : EngravingItem::LayoutData {
        loia::Vec<SpannerSegment *> segments;
        ~LayoutData();
    };
    DECLARE_LAYOUTDATA_METHODS(Spanner)

    enum class Anchor : unsigned char { SEGMENT, MEASURE, CHORDREST, NOTE };

    ~Spanner();

    double mag_impl() const;

    void set_score_impl(Score *s);

    Fraction tick_impl() const { return tick_; }

    Fraction tick2() const { return tick_ + ticks_; }

    Fraction ticks() const { return ticks_; }

    void set_tick(const Fraction &);
    void set_tick2(const Fraction &);
    void set_ticks(const Fraction &);

    bool is_voice_specific() const;
    track_idx_t track2() const;
    void set_track2(track_idx_t v);
    track_idx_t effective_track2() const;
    bool can_be_cross_staff() const;

    bool play_spanner() const { return play_spanner_; }

    void set_play_spanner(bool p) { play_spanner_ = p; }

    Anchor anchor() const { return static_cast<Anchor>(element_type_traits(type()).spanner_anchor); }

    const loia::Vec<SpannerSegment *> &spanner_segments() const;

    SpannerSegment *front_segment() { return segments_empty() ? nullptr : spanner_segments().front(); }

    const SpannerSegment *front_segment() const { return segments_empty() ? nullptr : spanner_segments().front(); }

    SpannerSegment *back_segment() { return segments_empty() ? nullptr : spanner_segments().back(); }

    const SpannerSegment *back_segment() const { return segments_empty() ? nullptr : spanner_segments().back(); }

    SpannerSegment *segment_at(int n) { return n >= 0 && static_cast<size_t>(n) < nsegments() ? spanner_segments()[n] : nullptr; }

    const SpannerSegment *segment_at(int n) const {
        return n >= 0 && static_cast<size_t>(n) < nsegments() ? spanner_segments()[n] : nullptr;
    }

    size_t nsegments() const;

    bool has_value_line_segments() const noexcept {
        switch (type()) {
            case ElementType::LYRICSLINE:
            case ElementType::PARTIAL_LYRICSLINE:
            case ElementType::TRILL:
            case ElementType::VIBRATO:
            case ElementType::GLISSANDO:
            case ElementType::GUITAR_BEND: return true;
            default: return false;
        }
    }

    bool segments_empty() const { return nsegments() == 0; }

    void erase_spanner_segments();
    void erase_detached_segments();
    void detach_all_segments();
    bool either_end_visible() const;

    void trigger_layout_impl() const;
    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);
    void removed_impl();

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)>) {}

    bool remove_spanner_back();
    void remove_unmanaged();
    void remove_unmanaged_impl();
    void insert_time_unmanaged(const Fraction &tick, const Fraction &len);

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);
    PropertyValue property_default_impl(Pid property_id) const;

    void compute_start_element();
    void compute_start_element_impl();
    void compute_end_element();
    void do_compute_end_element_impl();

    static Note *end_element_from_spanner(Spanner *sp, EngravingItem *new_start);
    static Note *start_element_from_spanner(Spanner *sp, EngravingItem *new_end);
    void set_note_span(Note *start_note, Note *end_note);

    EngravingItem *start_element() const { return start_element_; }

    EngravingItem *end_element() const { return end_element_; }

    Measure *start_measure() const;
    Measure *end_measure() const;

    Measure *find_start_measure() const;
    Measure *find_end_measure() const;

    void set_start_element(EngravingItem *e);
    void set_end_element(EngravingItem *e);
    void set_end_element_impl(EngravingItem *e);

    ChordRest *start_cr();
    ChordRest *end_cr();

    Chord *start_chord();
    Chord *end_chord();

    ChordRest *find_start_cr() const;
    ChordRest *find_end_cr() const;

    Chord *find_start_chord() const;
    Chord *find_end_chord() const;

    Segment *start_segment() const;
    Segment *end_segment() const;

    bool element_applies_to_track_impl(const track_idx_t ref_track) const;

    void set_visible_impl(bool f);
    void set_autoplace_impl(bool f);
    void set_color_impl(const Color &col);
    void set_z_impl(int val);

    using EngravingObject::change_property;

    void fixup_segments(unsigned int target_number, loia::FnRef<SpannerSegment *()> create_segment);

    bool is_user_modified_impl() const;

protected:

    Spanner(const ElementType &type, EngravingObject *parent, ElementFlags = ElementFlag::NOTHING);
    Spanner(const Spanner &);
    Spanner(ElementType type, const Spanner &);

    void do_compute_start_element();
    void do_compute_end_element();

    bool is_in_spanner_map() const { return element_type_traits(type()).is_in_spanner_map; }

private:
    void reset_segment_overrides(PropertyGroup group);

    friend struct SpannerSegment;

    EngravingItem *start_element_ = nullptr;
    EngravingItem *end_element_ = nullptr;

    bool play_spanner_ = true;

    Fraction tick_ = Fraction(-1, 1);
    Fraction ticks_ = Fraction(0, 1);
    track_idx_t track2_ = muse::nidx;
};
} // namespace mu::engraving
