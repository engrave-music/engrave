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

#include <loia/bit.h>
#include <loia/fn.h>
#include <loia/small_vec.h>
#include <loia/span.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "chordrest.h"
#include "engravingitem.h"
#include "mscore.h"

namespace mu::engraving {
struct Factory;
struct GraceNotesGroup;
struct Measure;
struct Segment;
struct ChordRest;
struct Spanner;
struct System;

//
//    Type values determine the order of segments for a given tick

enum class SegmentType {
    ///.\{
    INVALID = 0x0,
    BEGIN_BAR_LINE = 0x1,
    HEADER_CLEF = 0x2,
    KEY_SIG = 0x4,
    AMBITUS = 0x8,
    BREATH = 0x10,
    TIME_SIG = 0x20,
    START_REPEAT_BAR_LINE = 0x40,
    CLEF_START_REPEAT_ANNOUNCE = 0x80,
    KEY_SIG_START_REPEAT_ANNOUNCE = 0x100,
    TIME_SIG_START_REPEAT_ANNOUNCE = 0x200,
    CLEF = 0x400,
    BAR_LINE = 0x800,
    //--
    TIME_TICK = 0x1000,
    CHORD_REST = 0x2000,
    //--
    CLEF_REPEAT_ANNOUNCE = 0x4000,
    KEY_SIG_REPEAT_ANNOUNCE = 0x8000,
    TIME_SIG_REPEAT_ANNOUNCE = 0x10000,
    //--
    END_BAR_LINE = 0x20000,
    KEY_SIG_ANNOUNCE = 0x40000,
    TIME_SIG_ANNOUNCE = 0x80000,
    //--
    ALL = -1, ///< Includes all barline types
    /// Alias for `BeginBarLine | StartRepeatBarLine | BarLine | EndBarLine`
    BAR_LINE_TYPES = BEGIN_BAR_LINE | START_REPEAT_BAR_LINE | BAR_LINE | END_BAR_LINE,
    COURTESY_TIME_SIG_TYPES = TIME_SIG_ANNOUNCE | TIME_SIG_REPEAT_ANNOUNCE | TIME_SIG_START_REPEAT_ANNOUNCE,
    COURTESY_KEY_SIG_TYPES = KEY_SIG_ANNOUNCE | KEY_SIG_REPEAT_ANNOUNCE | KEY_SIG_START_REPEAT_ANNOUNCE,
    COURTESY_CLEF_TYPES = CLEF_REPEAT_ANNOUNCE | CLEF_START_REPEAT_ANNOUNCE,
    TIME_SIG_TYPES = TIME_SIG | COURTESY_TIME_SIG_TYPES,
    KEY_SIG_TYPES = KEY_SIG | COURTESY_KEY_SIG_TYPES,
    CLEF_TYPES = CLEF | HEADER_CLEF | COURTESY_CLEF_TYPES,
    // Only types with non-null duration
    DURATION = TIME_TICK | CHORD_REST,
    ///\}
};

constexpr SegmentType operator|(const SegmentType t1, const SegmentType t2) {
    return static_cast<SegmentType>(static_cast<int>(t1) | static_cast<int>(t2));
}

constexpr bool operator&(const SegmentType t1, const SegmentType t2) { return static_cast<int>(t1) & static_cast<int>(t2); }

constexpr SegmentType operator~(const SegmentType &t) { return static_cast<SegmentType>(~static_cast<int>(t)); }

//    A segment holds all vertical aligned staff elements.
//    Segments are typed and contain only Elements of the same type.
//
//    All Elements in a segment start at the same tick. The Segment can store one EngravingItem for
//    each voice in each staff in the score.
//    Some elements (Clef, KeySig, TimeSig etc.) are assumed to always have voice zero
//    and can be found via element(staff_idx * VOICES);

//    Segments are children of Measures and store Clefs, KeySigs, TimeSigs,
//    BarLines and ChordRests.
//
//   @P annotations     array[EngravingItem]    the list of annotations (read only)
//   @P next            Segment           the next segment in the whole score; null at last score segment (read-only)
//   @P nextInMeasure   Segment           the next segment in measure; null at last measure segment (read-only)
//   @P prev            Segment           the previous segment in the whole score; null at first score segment (read-only)
//   @P prevInMeasure   Segment           the previous segment in measure; null at first measure segment (read-only)
//   @P segmentType     enum (Segment.All, .Ambitus, .BarLine, .Breath, .ChordRest, .Clef, .EndBarLine, .Invalid, .KeySig, .KeySigAnnounce, .StartRepeatBarLine, .TimeSig, .TimeSigAnnounce)
//   @P tick            int               midi tick position (read only)

struct Segment final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::SEGMENT)

public:

    ~Segment();

    inline void clear_dom_links_for_rollback() noexcept {
        elist_mask_.clear();
        elist_.clear();
        annotations_.clear();
        pre_appended_items_.clear();
        pre_appended_count_ = 0;
        has_pre_appended_shapes_ = 0;
        EngravingItem::clear_dom_links_for_rollback();
    }

    void set_ownership_parent(DummyParentOr<Measure> parent);

    void set_score_impl(Score *);

    inline bool is_active() const { return !is_time_tick_type() && enabled() && visible(); }

    static constexpr loia::u32 invalid_seg_index = ~loia::u32{0};

    inline loia::u32 seg_index() const noexcept { return seg_index_; }

    Segment *next() const;

    Segment *next(SegmentType) const;
    Segment *next_active() const;
    Segment *next_enabled() const;
    Segment *next_in_staff(staff_idx_t staff_idx, SegmentType t = SegmentType::CHORD_REST) const;

    Segment *prev() const;

    Segment *prev(SegmentType) const;
    Segment *prev_with_elements_on_track(track_idx_t track_idx, SegmentType seg_type = SegmentType::CHORD_REST) const;
    Segment *prev_active() const;
    Segment *prev_enabled() const;

    // don’t stop at measure boundary:
    Segment *next1() const;
    Segment *next1enabled() const;
    Segment *next1_mm() const;
    Segment *next1(SegmentType) const;
    Segment *next1_with_elems_on_staff(staff_idx_t staff_idx, SegmentType seg_type = SegmentType::CHORD_REST) const;
    Segment *next1_with_elems_on_track(track_idx_t track_idx, SegmentType seg_type = SegmentType::CHORD_REST) const;
    Segment *next1_mm(SegmentType) const;

    Segment *prev1() const;
    Segment *prev1_with_elems_on_staff(staff_idx_t staff_idx, SegmentType seg_type = SegmentType::CHORD_REST) const;
    Segment *prev1_with_elems_on_track(track_idx_t track_idx, SegmentType seg_type = SegmentType::CHORD_REST) const;
    Segment *prev1enabled() const;
    Segment *prev1_mm() const;
    Segment *prev1(SegmentType) const;
    Segment *prev1_mm(SegmentType) const;

    Segment *next_cr(track_idx_t track = muse::nidx, bool same_staff = false) const;

    ChordRest *next_chord_rest(track_idx_t track, bool backwards = false, bool stop_at_measure_boundary = false) const;

    Segment *rendered_next() const;
    Segment *rendered_next(SegmentType types) const;
    Segment *rendered_prev() const;
    Segment *rendered_prev(SegmentType types) const;
    Segment *rendered_next1() const;
    Segment *rendered_prev1() const;
    Segment *rendered_prev1(SegmentType types) const;
    Segment *rendered_prev1_mm() const;
    bool rendered_is_before(const Segment *other) const;
    Segment *rendered_next_cr(track_idx_t track, bool same_staff) const;
    Segment *rendered_next1_enabled() const;
    Segment *rendered_prev1_enabled() const;
    Segment *rendered_prev1_mm_enabled() const;
    Segment *rendered_next_active() const;
    Segment *rendered_prev_active() const;
    Segment *rendered_next_enabled() const;
    Segment *rendered_prev_enabled() const;
    Segment *rendered_next_in_staff(staff_idx_t staff, SegmentType type) const;
    Segment *rendered_next1_with_elems_on_staff(staff_idx_t staff, SegmentType type) const;

    bool has_effective_elements() const;
    bool has_effective_elements(staff_idx_t staff) const;
    bool has_effective_elements(track_idx_t first, track_idx_t last) const;
    EngravingItem *effective_element(track_idx_t track) const;
    loia::Vec<EngravingItem *> effective_elements() const;
    void add_display_copy(const EngravingItem &source);
    void add_display_item(EngravingItem *item);
    void remove_display_item(EngravingItem *item);
    loia::Vec<EngravingItem *> rendered_annotations() const;
    void add_generated(EngravingItem *item);
    void remove_generated(EngravingItem *item);
    bool owns_generated(const EngravingItem *item) const;

    inline bool enabled() const { return ldata()->enabled; }

    inline void set_enabled(bool value) { mutldata()->enabled = value; }

    inline bool header() const { return ldata()->header; }

    inline void set_header(bool value) { mutldata()->header = value; }

    inline bool trailer() const { return ldata()->trailer; }

    inline void set_trailer(bool value) { mutldata()->trailer = value; }

    struct LayoutData : EngravingItem::LayoutData {
        ~LayoutData();
        loia::Vec<EngravingItem *> display_copies;
        loia::Vec<EngravingItem *> display_annotations;
        loia::Vec<bool> suppressed_source_tracks;
        loia::Vec<EngravingItem *> suppressed_annotations;
        bool suppressed = false;
        loia::Vec<EngravingItem *> generated;
        bool enabled = true;
        bool header = false;
        bool trailer = false;
        static constexpr loia::u32 invalid_rendered_index = ~loia::u32{0};
        loia::u32 rendered_index = invalid_rendered_index;
    };
    DECLARE_LAYOUTDATA_METHODS(Segment)

    template <typename Fn>
    bool any_effective_element(Fn &&fn) const {
        const auto *ld = ldata();
        if (ld->suppressed) return false;
        if (ld->suppressed_source_tracks.empty() && ld->display_copies.empty() && ld->generated.empty()) {
            for (auto *item : elist())
                if (fn(item)) return true;
        } else {
            for (track_idx_t track = 0; track < ntracks_; ++track)
                if (auto *item = resolve_effective_element(*ld, track); item && fn(item)) return true;
        }
        return false;
    }

    template <typename Fn>
    void for_each_effective_element(Fn &&fn) const {
        any_effective_element([&](EngravingItem *item) {
            fn(item);
            return false;
        });
    }

    template <typename Fn>
    void for_each_rendered_annotation(Fn &&fn) const {
        const auto *ld = ldata();
        if (ld->suppressed_annotations.empty()) {
            for (auto *item : annotations()) fn(item);
        } else {
            for (auto *item : annotations())
                if (!muse::contains(ld->suppressed_annotations, item)) fn(item);
        }
        for (auto *item : ld->display_annotations) fn(item);
    }

    inline EngravingItem *element(track_idx_t track) const noexcept {
        if (track >= ntracks_) {
            return nullptr;
        }
        const loia::usize word = track >> 6;
        const loia::u64 bit = loia::u64{1} << (track & 63);
        if ((elist_mask_[word] & bit) == 0) {
            return nullptr;
        }
        return resolve_dom_handle(score_, elist_[element_rank(track)]);
    }

    inline track_idx_t ntracks() const noexcept { return ntracks_; }

    inline DomHandleRange<EngravingItem> elist() const noexcept { return DomHandleRange<EngravingItem>(score(), elist_.as_span()); }

    inline const loia::SmallVec<ItemId, 4> &elist_ids() const noexcept { return elist_; }

    void remove_element(track_idx_t track);
    void set_element(track_idx_t track, EngravingItem *el);
    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

    inline Measure *measure() const noexcept {
        const ObjectId p = parent_id();
        return p.type() == ElementType::MEASURE ? resolve_dom_handle(score_, DomHandle<Measure>{p.id}) : nullptr;
    }

    System *system() const;

    void insert_staff(staff_idx_t staff);
    void remove_staff(staff_idx_t staff);

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);
    void swap_elements(track_idx_t i1, track_idx_t i2);

    void sort_staves(loia::Vec<staff_idx_t> &dst);
    const char *sub_type_name() const;

    static const char *sub_type_name(SegmentType);
    static SegmentType segment_type(ElementType type);

    inline SegmentType segment_type() const { return segment_type_; }

    void set_segment_type(SegmentType t);

    inline bool empty() const { return flag(ElementFlag::EMPTY); }

    inline bool end_of_measure_change() const {
        return flag(ElementFlag::END_OF_MEASURE_CHANGE);
    } // Key/time sigs which should be placed at the end of the measure

    inline void set_end_of_measure_change(bool val) const { set_flag(ElementFlag::END_OF_MEASURE_CHANGE, val); }

    void fix_staff_idx();

    inline double stretch() const { return stretch_; }

    inline void set_stretch(double v) { stretch_ = v; }

    inline Fraction rtick_impl() const { return tick_; }

    void set_rtick(const Fraction &v);

    Fraction tick_impl() const;

    inline Fraction ticks() const { return ticks_; }

    inline void set_ticks(const Fraction &v) { ticks_ = v; }

    double width_in_staff(staff_idx_t staff_idx, SegmentType next_seg_type = SegmentType::CHORD_REST) const;
    Fraction ticks_in_staff(staff_idx_t staff_idx) const;

    bool splits_tuplet() const;

    inline DomHandleRange<EngravingItem> annotations() const noexcept {
        return DomHandleRange<EngravingItem>(score(), annotations_.as_span());
    }

    inline const loia::Vec<ItemId> &annotation_ids() const noexcept { return annotations_; }

    // Display-only storage operations: no staff/instrument cache registration.
    void add_layout_annotation(EngravingItem *item);
    void remove_layout_copy(EngravingItem *item);
    void clear_annotations();
    void remove_annotation(EngravingItem *e);
    bool has_annotation_or_element(ElementType type, track_idx_t min_track, track_idx_t max_track) const;
    bool has_annotation_or_element(staff_idx_t staff_idx) const;
    EngravingItem *find_annotation(ElementType type, track_idx_t min_track, track_idx_t max_track) const;
    loia::Vec<EngravingItem *> find_annotations(ElementType type, track_idx_t min_track, track_idx_t max_track) const;

    inline bool has_elements() const noexcept { return !elist_.empty(); }

    bool has_elements(track_idx_t min_track, track_idx_t max_track) const;

    inline bool has_elements(staff_idx_t staff_idx) const {
        static_assert(::mu::engraving::voices == 4);
        if (staff_idx >= (static_cast<loia::usize>(ntracks_) + ::mu::engraving::voices - 1) / ::mu::engraving::voices) {
            return false;
        }
        const track_idx_t start_track = staff_idx * ::mu::engraving::voices;
        const loia::usize word = start_track >> 6;
        const unsigned shift = static_cast<unsigned>(start_track & 63);
        return (elist_mask_[word] & (loia::u64{0xF} << shift)) != 0;
    }

    bool all_elements_invisible() const;

    inline Spatium extra_leading_space() const { return extra_leading_space_; }

    inline void set_extra_leading_space(Spatium v) { extra_leading_space_ = v; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    bool operator<(const Segment &) const;
    bool operator>(const Segment &) const;

    EngravingItem *first_element_of_segment(staff_idx_t active_staff) const;
    EngravingItem *next_element_of_segment(EngravingItem *e, staff_idx_t active_staff) const;

    EngravingItem *first_element(staff_idx_t staff_idx) const;

    inline loia::Vec<Shape> shapes() { return shapes_; }

    inline const loia::Vec<Shape> &shapes() const { return shapes_; }

    inline const Shape &staff_shape(staff_idx_t staff_idx) const { return shapes_[staff_idx]; }

    inline Shape &staff_shape(staff_idx_t staff_idx) { return shapes_[staff_idx]; }

    inline void clear_shapes() {
        for (auto &shape : shapes_) shape.clear();
        has_pre_appended_shapes_ = 0;
    }

    void create_shapes();
    void create_shape(staff_idx_t staff_idx);
    double min_right() const;
    double min_left() const;

    inline double width_offset() const { return width_offset_; }

    inline void clear_width_offset() { width_offset_ = 0.0; }

    inline void add_width_offset(double w) { width_offset_ += w; }

    inline void set_width_offset(double w) { width_offset_ = w; }

    double elements_top_offset_from_skyline(staff_idx_t staff_index) const;
    double elements_bottom_offset_from_skyline(staff_idx_t staff_index) const;

    //! spacing is additional width of segment, for example accidental needs this spacing to avoid overlapping
    void set_spacing(double);
    double spacing() const;

    // some helper function
    inline ChordRest *cr(track_idx_t track) const { return to_chord_rest(element(track)); }

    inline bool is_type(const SegmentType t) const { return int(segment_type_) & int(t); }

    inline bool is_just_type(const SegmentType t) const { return segment_type_ == t; }

    inline bool is_begin_bar_line_type() const { return segment_type_ == SegmentType::BEGIN_BAR_LINE; }

    inline bool is_clef_type() const { return segment_type_ == SegmentType::CLEF; }

    inline bool is_header_clef_type() const { return segment_type_ == SegmentType::HEADER_CLEF; }

    inline bool is_key_sig_type() const { return segment_type_ == SegmentType::KEY_SIG; }

    inline bool is_ambitus_type() const { return segment_type_ == SegmentType::AMBITUS; }

    inline bool is_time_sig_type() const { return segment_type_ == SegmentType::TIME_SIG; }

    bool has_time_sig_above_staves() const;
    bool make_space_for_time_sig_above_staves() const;
    bool has_time_sig_across_staves() const;

    inline bool is_start_repeat_bar_line_type() const { return segment_type_ == SegmentType::START_REPEAT_BAR_LINE; }

    inline bool is_bar_line_type() const { return segment_type_ == SegmentType::BAR_LINE; }

    inline bool is_breath_type() const { return segment_type_ == SegmentType::BREATH; }

    inline bool is_chord_rest_type() const { return segment_type_ == SegmentType::CHORD_REST; }

    inline bool is_clef_repeat_announce_type() const { return segment_type_ == SegmentType::CLEF_REPEAT_ANNOUNCE; }

    inline bool is_key_sig_repeat_announce_type() const { return segment_type_ == SegmentType::KEY_SIG_REPEAT_ANNOUNCE; }

    inline bool is_time_sig_repeat_announce_type() const { return segment_type_ == SegmentType::TIME_SIG_REPEAT_ANNOUNCE; }

    inline bool is_end_bar_line_type() const { return segment_type_ == SegmentType::END_BAR_LINE; }

    inline bool is_key_sig_announce_type() const { return segment_type_ == SegmentType::KEY_SIG_ANNOUNCE; }

    inline bool is_time_sig_announce_type() const { return segment_type_ == SegmentType::TIME_SIG_ANNOUNCE; }

    inline bool is_courtesy_segment() const {
        return segment_type_ &
               (SegmentType::COURTESY_TIME_SIG_TYPES | SegmentType::COURTESY_KEY_SIG_TYPES | SegmentType::COURTESY_CLEF_TYPES);
    }

    inline bool is_time_tick_type() const { return segment_type_ == SegmentType::TIME_TICK; }

    inline bool is_right_aligned() const { return is_clef_type() || is_breath_type(); }

    inline bool is_mm_rest_segment() const {
        if (!is_chord_rest_type()) return false;
        EngravingItem *first = element(0);
        return first && first->is_mm_rest();
    }

    bool can_write_spanner_start_end(track_idx_t track, const Spanner *spanner) const;

    Fraction shortest_chord_rest() const;

    bool has_accidentals() const;

    inline const loia::Vec<GraceNotesGroup *> &pre_appended_items() const { return pre_appended_items_; }

    inline GraceNotesGroup *pre_appended_item(track_idx_t track) const {
        return track < pre_appended_items_.size() ? pre_appended_items_[track] : nullptr;
    }

    inline bool has_pre_appended_items() const { return pre_appended_count_ != 0; }

    inline bool has_pre_appended_shapes() const { return has_pre_appended_shapes_ != 0; }

    inline void mark_pre_appended_shapes() { has_pre_appended_shapes_ = 1; }

    inline void clear_pre_appended_shapes() { has_pre_appended_shapes_ = 0; }

    inline void pre_append(GraceNotesGroup *item, track_idx_t track) {
        if (!item) {
            clear_pre_appended(track);
            return;
        }
        LOIA_DEBUG_ASSERT(track < ntracks_);
        if (track >= ntracks_) {
            return;
        }
        if (pre_appended_items_.empty()) {
            pre_appended_items_ = loia::Vec<GraceNotesGroup *>::filled(ntracks_, nullptr);
        }
        auto *&slot = pre_appended_items_[track];
        pre_appended_count_ += static_cast<loia::u32>(slot == nullptr);
        slot = item;
    }

    inline void clear_pre_appended(track_idx_t track) {
        if (track >= pre_appended_items_.size()) {
            return;
        }
        auto *&slot = pre_appended_items_[track];
        if (!slot) {
            return;
        }
        slot = nullptr;
        --pre_appended_count_;
        if (pre_appended_count_ == 0) {
            pre_appended_items_ = {};
        }
    }

    bool goes_before(const Segment *next_segment, bool rendered = false) const;

    void check_empty() const;

    double x_pos_in_system_coords() const;
    void set_x_pos_in_system_coords(double x);

    bool is_tuplet_subdivision_on_staff(staff_idx_t staff_idx) const;
    bool is_inside_tuplet_on_staff(staff_idx_t staff_idx) const;

private:

    void add_articulations_to_shape(const Chord *chord, Shape &shape);

    friend struct CheckpointAccess;
    friend struct CloneDispatch;
    friend struct Factory;
    friend struct SegmentList;
    Segment(DummyParentOr<Measure> m);
    Segment(DummyParentOr<Measure>, SegmentType, const Fraction &);
    Segment(const Segment &);

    void init();
    void check_element(EngravingItem *, track_idx_t track);

    inline void set_empty(bool val) const { set_flag(ElementFlag::EMPTY, val); }

    SegmentType segment_type_ = SegmentType::INVALID;
    loia::u32 seg_index_ = invalid_seg_index;
    Fraction tick_;  // { Fraction(0, 1) };
    Fraction ticks_; // { Fraction(0, 1) };
    Spatium extra_leading_space_;
    double stretch_ = 1.0;
    double width_offset_ = 0.0; // part of the segment width that will not be stretched during system justification

    loia::Vec<ItemId> annotations_;

    inline EngravingItem *resolve_effective_element(const LayoutData &ld, track_idx_t track) const {
        const auto &suppressed = ld.suppressed_source_tracks;
        if (EngravingItem *el = element(track); el && !(track < suppressed.size() && suppressed[track])) return el;
        if (track < ld.display_copies.size() && ld.display_copies[track]) return ld.display_copies[track];
        return track < ld.generated.size() ? ld.generated[track] : nullptr;
    }

    static constexpr loia::usize mask_words_for(loia::usize tracks) noexcept { return (tracks + 63) / 64; }

    inline loia::usize element_rank(track_idx_t track) const noexcept {
        const loia::usize word = track >> 6;
        const unsigned bit = static_cast<unsigned>(track & 63);
        loia::usize rank = 0;
        for (loia::usize w = 0; w < word; ++w) {
            rank += static_cast<loia::usize>(loia::popcount(elist_mask_[w]));
        }
        const loia::u64 below_mask = (loia::u64{1} << bit) - 1;
        rank += static_cast<loia::usize>(loia::popcount(elist_mask_[word] & below_mask));
        return rank;
    }

    void store_element(track_idx_t track, EngravingItem *el);

    loia::u32 ntracks_ = 0;
    loia::u32 pre_appended_count_ : 31 = 0;
    loia::u32 has_pre_appended_shapes_ : 1 = 0;
    loia::SmallVec<loia::u64, 1> elist_mask_;         // 1 bit per track; inline word covers up to 16 staves (64 tracks).
    loia::SmallVec<ItemId, 4> elist_;                 // Packed non-null items in ascending track order.
    loia::Vec<GraceNotesGroup *> pre_appended_items_; // Lazily allocated to ntracks_ only while pre_appended_count_ > 0.
    loia::Vec<Shape> shapes_;                         // size = staves
    double spacing_ = 0;
};

inline Segment *to_segment(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_segment());
    return static_cast<Segment *>(e);
}

inline const Segment *to_segment(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_segment());
    return static_cast<const Segment *>(e);
}
} // namespace mu::engraving
