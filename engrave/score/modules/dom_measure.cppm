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

export module engrave.score.dom:measure;

import loia;
import engrave.base;
import engrave.draw;
import engrave.mpe;
import engrave.score.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :infra_rhythm;
import :infra_harmony;
import :object;
import :item_bases;

export namespace engrave::score {
enum struct CrossMeasure : signed char { UNKNOWN = -1, NONE = 0, FIRST, SECOND };

struct BeamletRef {
    const BeamBase *beam = nullptr;
    loia::u32 index = 0;
};
enum struct SegmentType;

enum struct TabBeamGrid : char { NONE = 0, INITIAL, MEDIALFINAL, NUM_OF };

//    Base class for chords and rests, which can belong to a beam.

struct ChordRest : DurationElement {
    friend struct TxTraits<ChordRest>;
protected:
    ChordRest(ChordRest &&) noexcept = default;

private:
    DECLARE_CLASSOF(ElementType::INVALID) // dummy

public:
    ChordRest(const ElementType &type, DummyParentOr<Segment> parent);
    ChordRest(const ChordRest &, bool link = false);
    ChordRest(ElementType type, const ChordRest &, bool link = false);
    ChordRest &operator=(const ChordRest &) = delete;
    ~ChordRest();

    inline void clear_dom_links_for_tx() noexcept {
        beam_ = {};
        lyrics_.clear();
        el_.clear();
        DurationElement::clear_dom_links_for_tx();
    }

    void scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const;

    void unlink_tracked_impl();

    Segment *segment() const noexcept;

    inline void set_beam_mode(BeamMode m) {
        before_write();
        beam_mode_ = m;
    }

    inline BeamMode beam_mode() const { return beam_mode_; }

    void set_beam(Beam *b);
    void set_beamlet(loia::Optional<BeamletRef> ref);
    void set_beamlet(loia::Optional<BeamletRef> ref, rendering::score::LayoutDataStore &store) const;

    inline void clear_beamlet() { set_beamlet(loia::nullopt); }

    inline void clear_beamlet(rendering::score::LayoutDataStore &store) const { set_beamlet(loia::nullopt, store); }

    void detach_rendered_beam();
    void detach_rendered_beam(rendering::score::LayoutDataStore &store) const;

    const BeamSegment *beamlet() const;

    const Beam *beam() const;

    inline Beam *authored_beam() const noexcept { return resolve_dom_handle(score_, beam_); }

    inline BeamId authored_beam_id() const noexcept { return beam_; }

    inline int beams() const { return duration_type_.hooks(); }

    double up_pos() const;
    double down_pos() const;

    double right_edge() const;

    inline bool is_small() const { return is_small_; }

    inline void set_small(bool val) {
        before_write();
        is_small_ = val;
    }

    inline int authored_staff_move() const { return staff_move_; }

    inline int staff_move() const {
        if (LayoutReadBarrier::active() || !is_layout_data_current()) return staff_move_;
        const auto *ld = ldata();
        return ld->has_effective_staff_move ? static_cast<int>(ld->effective_staff_move) : staff_move_;
    }

    inline void set_staff_move(int val) {
        before_write();
        staff_move_ = val;
    }

    inline int stored_staff_move() const { return stored_staff_move_; }

    inline staff_idx_t v_staff_idx_impl() const { return staff_idx() + staff_move(); }

    void check_staff_move_validity();
    void check_staff_move_validity(rendering::score::LayoutDataStore &store) const;

    inline const TDuration duration_type() const { return cross_measure_ == CrossMeasure::FIRST ? cross_measure_t_dur_ : duration_type_; }

    inline const TDuration actual_duration_type() const { return duration_type_; }

    void set_duration_type(DurationType t);
    void set_duration_type(const Fraction &ticks);
    void set_duration_type(TDuration v);

    inline void set_dots(int n) {
        before_write();
        duration_type_.set_dots(n);
    }

    inline int dots() const {
        return cross_measure_ == CrossMeasure::FIRST ? cross_measure_t_dur_.dots() :
                                                       (cross_measure_ == CrossMeasure::SECOND ? 0 : duration_type_.dots());
    }

    inline int actual_dots() const { return duration_type_.dots(); }

    inline Fraction duration_type_ticks() const {
        return cross_measure_ == CrossMeasure::FIRST ? cross_measure_t_dur_.ticks() : duration_type_.ticks();
    }

    void set_track_impl(track_idx_t val);

    inline DomHandleRange<Lyrics> lyrics() const noexcept { return DomHandleRange<Lyrics>(score_, lyrics_.as_span()); }

    inline const loia::Vec<LyricsId> &lyrics_ids() const noexcept { return lyrics_; }

    void delete_all_lyrics();
    loia::Vec<Lyrics *> take_lyrics();

    Lyrics *lyrics(int verse) const;
    Lyrics *lyrics(int verse, PlacementV) const;
    int last_verse(PlacementV) const;
    bool is_melisma_end() const;
    void set_melisma_end(bool v);
    void set_melisma_end(bool v, rendering::score::LayoutDataStore &store) const;

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);
    void remove_delete_beam(bool beamed);
    void replace_beam(Beam *new_beam);

    inline DomHandleRange<EngravingItem> el() const noexcept { return DomHandleRange<EngravingItem>(score_, el_.as_span()); }

    inline const loia::Vec<ItemId> &el_ids() const noexcept { return el_; }

    //! TODO Look like a hack, see using
    inline void add_fermata(Fermata *f) {
        before_write();
        add_el(f);
    }

    inline void remove_fermata(Fermata *f) {
        before_write();
        remove_el(f);
    }

    //! --------------------------------

    Slur *slur(const ChordRest *second_chord_rest = nullptr) const;

    inline CrossMeasure cross_measure() const { return cross_measure_; }

    inline void set_cross_measure(CrossMeasure val) {
        before_write();
        cross_measure_ = val;
    }

    // the following two functions should not be used, unless absolutely necessary;
    // the cross-measure duration is best managed through setDuration() and crossMeasureSetup()
    inline TDuration cross_measure_duration_type() const { return cross_measure_t_dur_; }

    inline void set_cross_measure_duration_type(TDuration v) {
        before_write();
        cross_measure_t_dur_ = v;
    }

    void change_property_impl(Pid id, const PropertyValue &new_value, PropertyFlags ps = PropertyFlags::NOSTYLE);
    void local_spatium_changed_impl(double old_value, double new_value);
    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;
    bool is_grace() const;
    bool is_grace_before() const;
    bool is_grace_after() const;
    Breath *has_breath_mark() const;

    Segment *next_segment_after_cr(SegmentType types) const;

    void set_score_impl(Score *s);

    inline bool is_full_measure_rest() const { return duration_type_ == DurationType::V_MEASURE; }

    void remove_markings(bool keep_tremolo = false);

    bool is_before_impl(const EngravingItem *) const;

    double intrinsic_mag() const;

    struct TabDurationData {
        PointF pos;
        RectF bbox;
        const StaffType *tab = nullptr;
        loia::String text;
        double mag = 1.0;
        double beam_length = 0.0;
        int beam_level = 0;
        TabBeamGrid beam_grid = TabBeamGrid::NONE;
        bool repeat = false;
        bool visible = true;
    };

    inline const TabDurationData *tab_dur() const { return has_layout_data() && ldata()->tab_dur ? &*ldata()->tab_dur : nullptr; }

    struct JianpuDurationLineData {
        PointF pos;
        RectF bbox;
        double line_width = 0.0;
        double len = 0.0;
        Color color;
        track_idx_t track = engrave::base::nidx;
        bool visible = true;
    };

    const loia::Vec<JianpuDurationLineData> &jianpu_duration_lines() const;

    bool is_below_cross_beam(const BeamBase *beam_base) const;

    bool has_following_jump_item() const;
    bool has_preceding_jump_item() const;

    struct LayoutData : public DurationElement::LayoutData {
        ColdField<TabDurationData> tab_dur;
        ColdField<loia::Vec<JianpuDurationLineData>> jianpu_duration_lines;
        loia::Optional<const Beam *> rendered_beam;
        loia::Optional<BeamletRef> beamlet;
        bool melisma_end = false;
        bool has_effective_staff_move = false;
        loia::i16 effective_staff_move = 0;
        ld_field<bool> up = {"[ChordRest] up", true}; // actual stem direction
    };
    DECLARE_LAYOUTDATA_METHODS(ChordRest)

    //! DEPRECATED ------
    inline void set_up(bool val) { mutldata()->up = val; }

    inline void set_up(bool val, rendering::score::LayoutDataStore &store) const { store.mut_data(*this)->up = val; }

    inline bool up() const { return ldata()->up; }

    // A provisional layout can reach a later chord before its stem is computed.
    inline bool up_or_default() const { return ldata()->up.value(LdAccess::MAYBE_NOTINITED); }

    //! -----------------

protected:

    void add_el(EngravingItem *e);
    bool remove_el(EngravingItem *e);
    void delete_all_els();

    loia::Vec<LyricsId> lyrics_;

    BeamId beam_{};
    BeamMode beam_mode_ = BeamMode::INVALID;
    bool is_small_ = false;

    // CrossMeasure: combine 2 tied notes if across a bar line and can be combined in a single duration
    CrossMeasure cross_measure_ = CrossMeasure::UNKNOWN; ///< 0: no cross-measure modification; 1: 1st note of a mod.; -1: 2nd note
    TDuration cross_measure_t_dur_;                      ///< the total Duration type of the combined notes

private:

    void process_siblings(loia::FnRef<void(EngravingItem *)> func);

    loia::Vec<ItemId> el_;
    TDuration duration_type_;
    int staff_move_ = 0;        // -1, 0, +1, used for crossbeaming
    int stored_staff_move_ = 0; // used to remember and re-apply staff move if needed
};

inline ChordRest *to_chord_rest(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_chord_rest());
    return static_cast<ChordRest *>(e);
}

inline const ChordRest *to_chord_rest(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_chord_rest());
    return static_cast<const ChordRest *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

//
//    Type values determine the order of segments for a given tick

enum struct SegmentType {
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
    friend struct TxTraits<Segment>;
private:
    Segment(Segment &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::SEGMENT)

public:

    ~Segment();

    inline void clear_dom_links_for_tx() noexcept {
        elist_mask_.clear();
        elist_.clear();
        annotations_.clear();
        EngravingItem::clear_dom_links_for_tx();
    }

    void set_ownership_parent(DummyParentOr<Measure> parent);

    void set_score_impl(Score *);

    inline bool is_active() const { return !is_time_tick_type() && enabled() && ldata()->visible; }

    static constexpr loia::u32 invalid_seg_index = ~loia::u32{0};

    inline loia::u32 seg_index() const noexcept { return seg_index_; }

    Segment *next() const;

    Segment *next(SegmentType) const;
    Segment *next_active() const;
    Segment *next_in_staff(staff_idx_t staff_idx, SegmentType t = SegmentType::CHORD_REST) const;

    Segment *prev() const;

    Segment *prev(SegmentType) const;
    Segment *prev_with_elements_on_track(track_idx_t track_idx, SegmentType seg_type = SegmentType::CHORD_REST) const;

    // don’t stop at measure boundary:
    Segment *next1() const;
    Segment *next1_mm() const;
    Segment *next1(SegmentType) const;
    Segment *next1_with_elems_on_track(track_idx_t track_idx, SegmentType seg_type = SegmentType::CHORD_REST) const;
    Segment *next1_mm(SegmentType) const;

    Segment *prev1() const;
    Segment *prev1_with_elems_on_staff(staff_idx_t staff_idx, SegmentType seg_type = SegmentType::CHORD_REST) const;
    Segment *prev1_with_elems_on_track(track_idx_t track_idx, SegmentType seg_type = SegmentType::CHORD_REST) const;
    Segment *prev1_mm() const;
    Segment *prev1(SegmentType) const;
    Segment *prev1_mm(SegmentType) const;

    Segment *next_cr(track_idx_t track = engrave::base::nidx, bool same_staff = false) const;

    ChordRest *next_chord_rest(track_idx_t track, bool backwards = false, bool stop_at_measure_boundary = false) const;

    bool has_effective_elements() const;
    bool has_effective_elements(staff_idx_t staff) const;
    bool has_effective_elements(track_idx_t first, track_idx_t last) const;
    EngravingItem *effective_element(track_idx_t track) const;
    loia::Vec<EngravingItem *> effective_elements() const;
    void add_display_copy(const EngravingItem &source);
    void add_display_copy(const EngravingItem &source, rendering::score::LayoutDataStore &store) const;
    void add_display_copy(track_idx_t track, EngravingItem *item, rendering::score::LayoutDataStore &store) const;
    void add_display_item(EngravingItem *item);
    void add_display_item(EngravingItem *item, rendering::score::LayoutDataStore &store) const;
    void remove_display_item(EngravingItem *item);
    void remove_display_item(EngravingItem *item, rendering::score::LayoutDataStore &store) const;
    void add_generated(EngravingItem *item);
    void add_generated(EngravingItem *item, rendering::score::LayoutDataStore &store) const;
    void add_generated(track_idx_t track, EngravingItem *item, rendering::score::LayoutDataStore &store) const;
    void remove_generated(EngravingItem *item);
    void remove_generated(EngravingItem *item, rendering::score::LayoutDataStore &store) const;
    EngravingItem *find_generated_mut(track_idx_t track, rendering::score::LayoutDataStore &store) const;
    bool owns_generated(const EngravingItem *item) const;

    inline bool enabled() const { return ldata()->enabled; }

    inline void set_enabled(bool value) { mutldata()->enabled = value; }

    inline void set_enabled(bool value, rendering::score::LayoutDataStore &store) const { store.mut_data(*this)->enabled = value; }

    inline bool header() const { return ldata()->header; }

    inline void set_header(bool value) { mutldata()->header = value; }

    inline void set_header(bool value, rendering::score::LayoutDataStore &store) const { store.mut_data(*this)->header = value; }

    inline bool trailer() const { return ldata()->trailer; }

    inline void set_trailer(bool value) { mutldata()->trailer = value; }

    inline void set_trailer(bool value, rendering::score::LayoutDataStore &store) const { store.mut_data(*this)->trailer = value; }

    struct LayoutData : EngravingItem::LayoutData {
        ~LayoutData();
        double stretch = 1.0;
        double width_offset = 0.0;
        double spacing = 0.0;
        loia::Vec<Shape> shapes;
        loia::Vec<GraceNotesGroup *> pre_appended_items_;

        inline void clear_shapes() {
            for (auto &shape : shapes) shape.clear();
            has_pre_appended_shapes_ = false;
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

        loia::Vec<EngravingItem *> display_copies;
        loia::Vec<EngravingItem *> display_annotations;
        loia::Vec<bool> suppressed_source_tracks;
        loia::Vec<EngravingItem *> suppressed_annotations;
        loia::Vec<EngravingItem *> generated;
        loia::Optional<Fraction> rendered_ticks;
        bool visible = true;
        bool enabled = true;
        bool header = false;
        bool has_pre_appended_shapes_ = false;
        bool suppressed = false;
        bool trailer = false;
        static constexpr loia::u32 invalid_rendered_index = ~loia::u32{0};
        loia::u32 pre_appended_count_ = 0;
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

    inline auto effective_annotations() const {
        const auto *ld = ldata();
        const auto source = annotations();
        return IndexedView{[source, ld](loia::usize i) -> EngravingItem * {
                               if (i >= source.size()) return ld->display_annotations[i - source.size()];
                               auto *item = source[i];
                               return !ld->suppressed_annotations.empty() && engrave::base::contains(ld->suppressed_annotations, item) ?
                                          nullptr :
                                          item;
                           },
                           0u, source.size() + ld->display_annotations.size()};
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

    inline DomHandleRange<EngravingItem> elist() const noexcept { return DomHandleRange<EngravingItem>(score_, elist_.as_span()); }

    inline const loia::SmallVec<ItemId, 4> &elist_ids() const noexcept { return elist_; }

    void remove_element(track_idx_t track);
    void set_element(track_idx_t track, EngravingItem *el);
    void scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const;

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

    inline void set_end_of_measure_change(bool val) {
        before_write();
        set_flag(ElementFlag::END_OF_MEASURE_CHANGE, val);
    }

    void fix_staff_idx();

    inline double stretch() const { return ldata()->stretch; }

    inline void set_stretch(double v) { mutldata()->stretch = v; }

    inline void set_stretch(double v, rendering::score::LayoutDataStore &store) const { store.mut_data(*this)->stretch = v; }

    inline Fraction rtick_impl() const { return tick_; }

    void set_rtick(const Fraction &v);

    Fraction tick_impl() const;

    inline Fraction ticks() const { return ticks_; }

    inline Fraction effective_ticks() const { return ldata()->rendered_ticks.value_or(ticks_); }

    inline void set_ticks(const Fraction &v) {
        before_write();
        ticks_ = v;
    }

    double width_in_staff(staff_idx_t staff_idx, SegmentType next_seg_type = SegmentType::CHORD_REST) const;
    Fraction ticks_in_staff(staff_idx_t staff_idx) const;

    bool splits_tuplet() const;

    inline DomHandleRange<EngravingItem> annotations() const noexcept {
        return DomHandleRange<EngravingItem>(score_, annotations_.as_span());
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
        static_assert(::engrave::score::voices == 4);
        if (staff_idx >= (static_cast<loia::usize>(ntracks_) + ::engrave::score::voices - 1) / ::engrave::score::voices) {
            return false;
        }
        const track_idx_t start_track = staff_idx * ::engrave::score::voices;
        const loia::usize word = start_track >> 6;
        const unsigned shift = static_cast<unsigned>(start_track & 63);
        return (elist_mask_[word] & (loia::u64{0xF} << shift)) != 0;
    }

    bool all_elements_invisible() const;

    inline Spatium extra_leading_space() const { return extra_leading_space_; }

    inline void set_extra_leading_space(Spatium v) {
        before_write();
        extra_leading_space_ = v;
    }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    bool operator<(const Segment &) const;
    bool operator>(const Segment &) const;

    EngravingItem *first_element_of_segment(staff_idx_t active_staff) const;
    EngravingItem *next_element_of_segment(const EngravingItem *e, staff_idx_t active_staff) const;

    EngravingItem *first_element(staff_idx_t staff_idx) const;

    inline const loia::Vec<Shape> &shapes() const { return ldata()->shapes; }

    inline const Shape &staff_shape(staff_idx_t staff_idx) const {
        static const Shape empty;
        const auto &values = shapes();
        return staff_idx < values.size() ? values[staff_idx] : empty;
    }

    inline Shape &staff_shape(staff_idx_t staff_idx) { return mutldata()->shapes[staff_idx]; }

    inline Shape &staff_shape(staff_idx_t staff_idx, rendering::score::LayoutDataStore &store) const {
        return store.mut_data(*this)->shapes[staff_idx];
    }

    inline void clear_shapes() {
        if (has_layout_data()) mutldata()->clear_shapes();
    }

    inline void clear_shapes(rendering::score::LayoutDataStore &store) const {
        if (store.find(*this)) store.mut_data(*this)->clear_shapes();
    }

    void create_shapes();
    void create_shapes(rendering::score::LayoutDataStore &store) const;
    void create_shape(staff_idx_t staff_idx);
    void create_shape(staff_idx_t staff_idx, rendering::score::LayoutDataStore &store) const;
    double min_right() const;
    double min_left() const;

    inline double width_offset() const { return ldata()->width_offset; }

    inline void clear_width_offset() { mutldata()->width_offset = 0.0; }

    inline void clear_width_offset(rendering::score::LayoutDataStore &store) const { store.mut_data(*this)->width_offset = 0.0; }

    inline void add_width_offset(double w) { mutldata()->width_offset += w; }

    inline void add_width_offset(double w, rendering::score::LayoutDataStore &store) const { store.mut_data(*this)->width_offset += w; }

    inline void set_width_offset(double w) { mutldata()->width_offset = w; }

    inline void set_width_offset(double w, rendering::score::LayoutDataStore &store) const { store.mut_data(*this)->width_offset = w; }

    //! spacing is additional width of segment, for example accidental needs this spacing to avoid overlapping
    void set_spacing(double);
    void set_spacing(double v, rendering::score::LayoutDataStore &store) const;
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

    inline const loia::Vec<GraceNotesGroup *> &pre_appended_items() const { return ldata()->pre_appended_items_; }

    inline GraceNotesGroup *pre_appended_item(track_idx_t track) const {
        const auto &items = pre_appended_items();
        return track < items.size() ? items[track] : nullptr;
    }

    inline bool has_pre_appended_items() const { return ldata()->pre_appended_count_ != 0; }

    inline bool has_pre_appended_shapes() const { return ldata()->has_pre_appended_shapes_ != 0; }

    inline void mark_pre_appended_shapes() { mutldata()->has_pre_appended_shapes_ = 1; }

    inline void mark_pre_appended_shapes(rendering::score::LayoutDataStore &store) const {
        store.mut_data(*this)->has_pre_appended_shapes_ = true;
    }

    inline void clear_pre_appended_shapes() { mutldata()->has_pre_appended_shapes_ = 0; }

    inline void clear_pre_appended_shapes(rendering::score::LayoutDataStore &store) const {
        store.mut_data(*this)->has_pre_appended_shapes_ = false;
    }

    inline void pre_append(GraceNotesGroup *item, track_idx_t track) {
        if (!item) {
            clear_pre_appended(track);
            return;
        }
        LOIA_DEBUG_ASSERT(track < ntracks_);
        if (track >= ntracks_) {
            return;
        }
        auto &items = mutldata()->pre_appended_items_;
        if (items.empty()) {
            items = loia::Vec<GraceNotesGroup *>::filled(ntracks_, nullptr);
        }
        auto *&slot = items[track];
        mutldata()->pre_appended_count_ += static_cast<loia::u32>(slot == nullptr);
        slot = item;
    }

    inline void pre_append(GraceNotesGroup *item, track_idx_t track, rendering::score::LayoutDataStore &store) const {
        if (!item) {
            clear_pre_appended(track, store);
            return;
        }
        LOIA_DEBUG_ASSERT(track < ntracks_);
        if (track >= ntracks_) {
            return;
        }
        auto *ld = store.mut_data(*this);
        auto &items = ld->pre_appended_items_;
        if (items.empty()) {
            items = loia::Vec<GraceNotesGroup *>::filled(ntracks_, nullptr);
        }
        auto *&slot = items[track];
        ld->pre_appended_count_ += static_cast<loia::u32>(slot == nullptr);
        slot = item;
    }

    inline void clear_pre_appended(track_idx_t track) {
        if (has_layout_data()) mutldata()->clear_pre_appended(track);
    }

    inline void clear_pre_appended(track_idx_t track, rendering::score::LayoutDataStore &store) const {
        if (store.find(*this)) store.mut_data(*this)->clear_pre_appended(track);
    }

    bool goes_before(const Segment *next_segment, bool rendered = false) const;

    void check_empty();

    double x_pos_in_system_coords() const;
    void set_x_pos_in_system_coords(double x);
    void set_x_pos_in_system_coords(double x, rendering::score::LayoutDataStore &store) const;

    bool is_tuplet_subdivision_on_staff(staff_idx_t staff_idx) const;
    bool is_inside_tuplet_on_staff(staff_idx_t staff_idx) const;

private:

    void add_articulations_to_shape(const Chord *chord, Shape &shape) const;

    friend struct TxAccess;
    friend struct CloneDispatch;
    friend struct Factory;
    friend struct SegmentList;
    Segment(DummyParentOr<Measure> m);
    Segment(DummyParentOr<Measure>, SegmentType, const Fraction &);
    Segment(const Segment &);

    void init();
    void check_element(EngravingItem *, track_idx_t track);

    inline void set_empty(bool val) {
        before_write();
        set_flag(ElementFlag::EMPTY, val);
    }

    SegmentType segment_type_ = SegmentType::INVALID;
    loia::u32 seg_index_ = invalid_seg_index;
    Fraction tick_;  // { Fraction(0, 1) };
    Fraction ticks_; // { Fraction(0, 1) };
    Spatium extra_leading_space_;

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
    loia::SmallVec<loia::u64, 1> elist_mask_; // 1 bit per track; inline word covers up to 16 staves (64 tracks).
    loia::SmallVec<ItemId, 4> elist_;         // Packed non-null items in ascending track order.
};

inline Segment *to_segment(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_segment());
    return static_cast<Segment *>(e);
}

inline const Segment *to_segment(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_segment());
    return static_cast<const Segment *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

struct SegmentKey {
    Fraction rtick;
    SegmentType type = SegmentType::INVALID;
};

struct SegmentList {
    explicit SegmentList(Measure *owner = nullptr);

    void set_source_owner(Measure *owner);

    inline void set_score(Score *score) noexcept { score_ = score; }

    inline void clear_for_rollback() noexcept {
        owner_ = nullptr;
        score_ = nullptr;
        items_.clear();
        keys_.clear();
    }

    inline void set_owner_for_rollback(Measure *owner, Score *score) noexcept {
        owner_ = owner;
        score_ = score;
    }

    void clear();
    loia::Vec<Segment *> take_all();
#ifndef NDEBUG
    void check();
#else
    inline void check() {}
#endif
    SegmentList clone() const;

    inline int size() const { return static_cast<int>(items_.size()); }

    inline bool empty() const noexcept { return items_.empty(); }

    inline DomHandleRange<Segment> items() const noexcept { return DomHandleRange<Segment>(score_, items_.as_span()); }

private:
    friend struct Measure;
    friend struct RenderedView;
    friend struct MutRenderedView;

    template <typename T>
    inline auto view(SegmentType types, loia::Span<Segment *const> output = {}) const noexcept {
        return IndexedView{[this, types, output](loia::usize i) -> T * {
                               if (!output.empty()) {
                                   auto *s = output[i];
                                   return types == SegmentType::ALL || (s->segment_type() & types) ? s : nullptr;
                               }
                               if (types != SegmentType::ALL && !(keys_[i].type & types)) return nullptr;
                               if constexpr (loia::is_const_v<T>) {
                                   return resolve_dom_handle(static_cast<const Score *>(score_), items_[i]);
                               } else {
                                   return resolve_dom_handle(score_, items_[i]);
                               }
                           },
                           0u, output.empty() ? items_.size() : output.size()};
    }

public:
    inline auto segments_view(SegmentType types = SegmentType::ALL) noexcept { return view<Segment>(types); }

    inline auto segments_view(SegmentType types = SegmentType::ALL) const noexcept { return view<const Segment>(types); }

    inline auto segments_enabled_view(this auto &self, SegmentType types = SegmentType::ALL) noexcept {
        // Source traversal must not read Segment::enabled(), which is layout state.
        return self.segments_view(types).where([](const Segment &s) { return s.flag(ElementFlag::ENABLED); });
    }

    inline const loia::Vec<SegmentId> &item_ids() const noexcept { return items_; }

    inline const loia::Vec<SegmentKey> &keys() const noexcept { return keys_; }

    inline Segment *at(int index) const noexcept {
        if (index < 0 || static_cast<loia::usize>(index) >= items_.size()) {
            return nullptr;
        }
        return resolve_dom_handle(score_, items_[static_cast<loia::usize>(index)]);
    }

    inline Segment *first() const noexcept { return items_.empty() ? nullptr : resolve_dom_handle(score_, items_.front()); }

    Segment *first_active() const;
    Segment *first(SegmentType) const;
    Segment *first(ElementFlag) const;

    inline Segment *last() const noexcept { return items_.empty() ? nullptr : resolve_dom_handle(score_, items_.back()); }

    Segment *last(ElementFlag) const;
    Segment *last(SegmentType) const;
    Segment *first_cr_segment() const;
    void remove(Segment *);
    void push_back(Segment *);
    void push_front(Segment *);
    void insert(Segment *e, Segment *el); // insert e before el

    void sync_rtick(loia::u32 idx, const Segment *s, const Fraction &rtick) noexcept;
    void sync_type(loia::u32 idx, const Segment *s, SegmentType type) noexcept;

    struct Iterator {
    private:
        Score *score_ = nullptr;
        const SegmentId *p_ = nullptr;
    public:
        constexpr Iterator() noexcept = default;

        constexpr Iterator(Score *score, const SegmentId *p) noexcept : score_(score), p_(p) {}

        constexpr Iterator &operator++() noexcept {
            ++p_;
            return *this;
        }

        constexpr Iterator operator++(int) noexcept {
            Iterator i = *this;
            ++p_;
            return i;
        }

        constexpr bool operator==(const Iterator &i) const noexcept { return p_ == i.p_; }

        Segment &operator*() const noexcept;
        Segment *operator->() const noexcept;
    };

    struct ConstIterator {
    private:
        const Score *score_ = nullptr;
        const SegmentId *p_ = nullptr;
    public:
        constexpr ConstIterator() noexcept = default;

        constexpr ConstIterator(const Score *score, const SegmentId *p) noexcept : score_(score), p_(p) {}

        constexpr ConstIterator &operator++() noexcept {
            ++p_;
            return *this;
        }

        constexpr ConstIterator operator++(int) noexcept {
            ConstIterator i = *this;
            ++p_;
            return i;
        }

        constexpr bool operator==(const ConstIterator &i) const noexcept { return p_ == i.p_; }

        const Segment &operator*() const noexcept;
        const Segment *operator->() const noexcept;
    };

    inline Iterator begin() noexcept { return Iterator(score_, items_.data()); }

    inline Iterator end() noexcept { return Iterator(score_, items_.data() + items_.size()); }

    inline ConstIterator begin() const noexcept { return ConstIterator(score_, items_.data()); }

    inline ConstIterator end() const noexcept { return ConstIterator(score_, items_.data() + items_.size()); }

private:
    void invalidate_owner();
    void reindex_from(loia::usize start_idx) noexcept;

    Measure *owner_ = nullptr;
    Score *score_ = nullptr;
    loia::Vec<SegmentId> items_;
    loia::Vec<SegmentKey> keys_;
};
} // namespace engrave::score

/**
 \file
 Definition of class Measure.
*/

export namespace engrave::score {

enum struct MeasureNumberMode : char {
    AUTO, // show measure number depending on style
    SHOW, // always show measure number
    HIDE  // don’t show measure number
};

///   Per staff values of measure.

// Stored on the first real measure. Ordinal zero with role NONE is the
// rest itself. Dot carriers use the same keys and units as ordinary rests.
struct MMRestDecoration {
    MeasureId last{};
    AuthoredOverrideTable authored;
    loia::Vec<ItemId> children;
    loia::Optional<Spatium> up;
    loia::Optional<Spatium> down;
    bool fixed = false;

    inline bool empty() const { return authored.entries().empty() && authored.carriers().empty() && children.empty() && !up && !down; }

    void capture(Measure &first, MMRest &rest);
    void apply(MMRest &rest) const;
};

struct MStaff {
    inline explicit MStaff(Score *score = nullptr) noexcept : score_(score) {}

    ~MStaff() noexcept;
    MStaff(const MStaff &);
    MStaff &operator=(const MStaff &) = delete;
    MStaff(MStaff &&other) noexcept;
    MStaff &operator=(MStaff &&other) noexcept;

    loia::Vec<MMRestDecoration> decorations;
    MMRestDecoration *decoration(MeasureId last);
    const MMRestDecoration *decoration(MeasureId last) const;

    inline Score *score() noexcept { return score_; }

    inline const Score *score() const noexcept { return score_; }

    inline void sync_score(Score *score) noexcept { score_ = score; }

    inline void clear_handles_for_rollback() noexcept {
        score_ = nullptr;
        measure_number_ = {};
        decorations.clear();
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
    track_idx_t track = engrave::base::nidx;
    bool visible = true;
};

struct RenderedView;
struct MutRenderedView;

struct Measure final : MeasureBase {
    friend struct TxTraits<Measure>;
private:
    Measure(Measure &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::MEASURE)

public:

    ~Measure();

    inline void clear_dom_links_for_tx() noexcept {
        segments_.clear_for_rollback();
        tuplets_.clear();
        for (MStaff &ms : mstaves_) {
            ms.clear_handles_for_rollback();
        }
        MeasureBase::clear_dom_links_for_tx();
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

    bool has_voices(staff_idx_t staff_idx) const;
    void set_has_voices(staff_idx_t staff_idx, bool v);

    using StaffLinesData = ::engrave::score::StaffLinesData;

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

    inline void set_corrupted(staff_idx_t staff_idx, bool val) {
        before_write();
        mstaves_[staff_idx].set_corrupted(val);
    }

    inline MeasureNumber *measure_number(staff_idx_t staff_idx) const { return mstaves_[staff_idx].measure_number(); }

    inline void set_measure_number(staff_idx_t staff_idx, MeasureNumber *t) {
        before_write();
        mstaves_[staff_idx].set_measure_number(t);
    }

    inline const loia::Vec<MStaff> &mstaves() const { return mstaves_; }

    inline DomHandleRange<Tuplet> tuplets() const noexcept { return DomHandleRange<Tuplet>(score_, tuplets_.as_span()); }

    inline const loia::Vec<TupletId> &tuplet_ids() const noexcept { return tuplets_; }

    inline loia::Vec<MStaff> &mstaves() { return mstaves_; }

    void set_mm_range_text(staff_idx_t staff_idx, MMRestRange *);
    MMRestRange *mm_range_text(staff_idx_t staff_idx) const;

    void create_staves(staff_idx_t);

    inline Fraction timesig() const { return timesig_; }

    inline void set_timesig(const Fraction &f) {
        before_write();
        if (!timesig_.identical(f)) record_timeline_write(*this);
        timesig_ = f;
    }

    Fraction stretched_len(const Staff *) const;

    inline bool is_irregular() const { return timesig_ != len_; }

    inline int measure_number() const { return measure_number_; }

    inline void set_measure_number(int n) {
        before_write();
        measure_number_ = n;
    }

    inline int measure_number_offset() const { return measure_number_offset_; }

    inline void set_measure_number_offset(int n) {
        before_write();
        measure_number_offset_ = n;
    }

    inline bool exclude_from_numbering() const { return flag(ElementFlag::EXCLUDE_FROM_NUMBERING); }

    inline void set_exclude_from_numbering(bool v) {
        before_write();
        set_flag(ElementFlag::EXCLUDE_FROM_NUMBERING, v);
    }

    inline MeasureNumberMode measure_number_mode() const { return measure_number_mode_; }

    inline void set_measure_number_mode(MeasureNumberMode v) {
        before_write();
        measure_number_mode_ = v;
    }

    inline bool repeat_end() const { return flag(ElementFlag::REPEAT_END); }

    inline void set_repeat_end(bool v) {
        before_write();
        if (repeat_end() != v) record_repeat_write(*this);
        set_flag(ElementFlag::REPEAT_END, v);
    }

    inline bool repeat_start() const { return flag(ElementFlag::REPEAT_START); }

    inline void set_repeat_start(bool v) {
        before_write();
        if (repeat_start() != v) record_repeat_write(*this);
        set_flag(ElementFlag::REPEAT_START, v);
    }

    inline bool repeat_jump() const { return flag(ElementFlag::REPEAT_JUMP); }

    inline void set_repeat_jump(bool v) {
        before_write();
        if (repeat_jump() != v) record_repeat_write(*this);
        set_flag(ElementFlag::REPEAT_JUMP, v);
    }

    inline bool header() const { return LayoutReadBarrier::active() ? false : ldata()->header; }

    inline void set_header(bool v) { mutldata()->header = v; }

    inline void set_header(bool v, rendering::score::LayoutDataStore &store) const { store.mut_data(*this)->header = v; }

    inline bool trailer() const { return LayoutReadBarrier::active() ? false : ldata()->trailer; }

    inline void set_trailer(bool v) { mutldata()->trailer = v; }

    inline void set_trailer(bool v, rendering::score::LayoutDataStore &store) const { store.mut_data(*this)->trailer = v; }

    inline bool has_courtesy_key_sig() const { return ldata()->has_courtesy_key_sig; }

    inline void set_has_courtesy_key_sig(bool v) { mutldata()->has_courtesy_key_sig = v; }

    inline void set_has_courtesy_key_sig(bool v, rendering::score::LayoutDataStore &store) const {
        store.mut_data(*this)->has_courtesy_key_sig = v;
    }

    inline bool has_courtesy_time_sig() const { return ldata()->has_courtesy_time_sig; }

    inline void set_has_courtesy_time_sig(bool v) { mutldata()->has_courtesy_time_sig = v; }

    inline void set_has_courtesy_time_sig(bool v, rendering::score::LayoutDataStore &store) const {
        store.mut_data(*this)->has_courtesy_time_sig = v;
    }

    inline bool has_courtesy_clef() const { return ldata()->has_courtesy_clef; }

    inline void set_has_courtesy_clef(bool v) { mutldata()->has_courtesy_clef = v; }

    inline void set_has_courtesy_clef(bool v, rendering::score::LayoutDataStore &store) const {
        store.mut_data(*this)->has_courtesy_clef = v;
    }

    inline bool end_of_measure_change() const { return flag(ElementFlag::END_OF_MEASURE_CHANGE); }

    inline void set_end_of_measure_change(bool val) {
        before_write();
        set_flag(ElementFlag::END_OF_MEASURE_CHANGE, val);
    }

    inline Segment *first() const { return segments_.first(); }

    inline Segment *first(SegmentType t) const { return segments_.first(t); }

    inline Segment *first_enabled() const { return segments_.first(ElementFlag::ENABLED); }

    inline Segment *first_active() const { return segments_.first_active(); }

    inline Segment *last() const { return segments_.last(); }

    inline Segment *last(SegmentType t) const { return segments_.last(t); }

    inline Segment *last_enabled() const { return segments_.last(ElementFlag::ENABLED); }

    inline auto segments_view(this auto &self, SegmentType types = SegmentType::ALL) noexcept {
        return self.segments_.segments_view(types);
    }

    inline auto segments_enabled_view(this auto &self, SegmentType types = SegmentType::ALL) noexcept {
        return self.segments_.segments_enabled_view(types);
    }

    inline auto segments_view(SegmentType types, bool include_output) const {
        return segments_.view<const Segment>(types, include_output ? ldata()->rendered.as_span() : loia::Span<Segment *const>{});
    }

    RenderedView rendered() const;
    MutRenderedView mut_rendered();
    Segment *find_rendered_segment_r_mut(SegmentType st, const Fraction &rtick);
    Segment *find_rendered_segment_mut(SegmentType st, const Fraction &tick);

    Segment *get_rendered_segment_r(SegmentType type, const Fraction &rtick);
    Segment *get_rendered_segment_r(SegmentType type, const Fraction &rtick, rendering::score::LayoutDataStore &store) const;
    void add_output_segment(Segment *segment);
    void add_output_segment(Segment *segment, rendering::score::LayoutDataStore &store) const;
    void rebuild_rendered_segments();
    void rebuild_rendered_segments(rendering::score::LayoutDataStore &store) const;
    void add_generated_number(MeasureNumber *mn, staff_idx_t staff_idx, rendering::score::LayoutDataStore &store) const;

    inline bool needs_output_reconciliation(bool scan_all) const {
        if (scan_all || !has_layout_data()) return true;
        const auto *data = ldata();
        return data->needs_completion() || data->segment_output_invalid || data->has_display_output || data->output_ticks != ticks();
    }

    void reconcile_output_segments();
    void reconcile_output_segments(rendering::score::LayoutDataStore &store) const;
    bool owns_output_segment(const Segment *segment) const;

    inline SegmentList &segments() { return segments_; }

    inline const SegmentList &segments() const { return segments_; }

    double user_stretch() const;

    inline void set_user_stretch(double v) {
        before_write();
        user_stretch_ = v;
    }

    void compute_ticks();

    void compute_rendered_ticks(rendering::score::LayoutDataStore &store) const;

    Fraction anacrusis_offset() const;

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
    Segment *tick2segment(const Fraction &tick, SegmentType st = SegmentType::CHORD_REST) const;

    void sort_staves(loia::Vec<staff_idx_t> &dst);

    inline int repeat_count() const { return repeat_count_; }

    inline void set_repeat_count(int val) {
        before_write();
        if (repeat_count_ != val) record_repeat_write(*this);
        repeat_count_ = val;
    }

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

    void scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const;
    void create_voice(int track);

    AccidentalVal find_accidental(const Note *) const;
    AccidentalVal find_accidental(const Segment *s, staff_idx_t staff_idx, int line, bool &error) const;
    void check_multi_voices(staff_idx_t staff_idx);
    bool has_voice(track_idx_t track) const;
    bool is_empty(staff_idx_t staff_idx, bool rendered = false) const;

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

    inline void set_break_multi_measure_rest(bool val) {
        before_write();
        break_multi_measure_rest_ = val;
    }

    bool empty() const;
    bool is_only_rests(track_idx_t track) const;
    bool is_only_gap_rests(track_idx_t track) const;

    inline int playback_count() const { return playback_count_; }

    inline void set_playback_count(int val) {
        before_write();
        playback_count_ = val;
    }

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
    void set_mm_rest(Measure *m, rendering::score::LayoutDataStore &store) const;

    inline int mm_rest_count() const { return mm_rest_count_; } // number of measures mmRest_ spans

    inline void set_mm_rest_count(int n) {
        before_write();
        mm_rest_count_ = n;
    }

    Measure *mm_rest_first();
    const Measure *mm_rest_first() const;
    Measure *mm_rest_last();
    const Measure *mm_rest_last() const;

    int measure_repeat_count(staff_idx_t staff_idx) const;
    bool contains_measure_repeat(const staff_idx_t staff_idx_from, const staff_idx_t staff_idx_to) const;
    void set_measure_repeat_count(int n, staff_idx_t staff_idx);
    bool is_measure_repeat_group(staff_idx_t staff_idx) const;
    bool is_measure_repeat_group_with_next_m(staff_idx_t staff_idx) const;
    bool is_measure_repeat_group_with_prev_m(staff_idx_t staff_idx) const;
    Measure *first_of_measure_repeat_group(staff_idx_t staff_idx);
    const Measure *first_of_measure_repeat_group(staff_idx_t staff_idx) const; // used to find beginning of group
    MeasureRepeat *measure_repeat_element(staff_idx_t staff_idx) const;        // get measure repeat element from anywhere within group
    int measure_repeat_num_measures(staff_idx_t staff_idx) const;
    bool is_one_measure_repeat(staff_idx_t staff_idx) const;
    bool next_is_one_measure_repeat(staff_idx_t staffidx) const;
    bool prev_is_one_measure_repeat(staff_idx_t staff_idx) const;

    ChordRest *last_chord_rest(track_idx_t track) const;
    ChordRest *first_chord_rest(track_idx_t track) const;

    double first_note_rest_segment_x(bool leading = false) const;
    double ending_x_for_open_ended_lines() const;

    void style_changed_impl();

    BarLine *end_bar_line();
    const BarLine *end_bar_line() const;
    const BarLine *end_bar_line(staff_idx_t staff_idx, bool first = false) const;
    BarLineType end_bar_line_type() const;
    bool end_bar_line_visible() const;
    const BarLine *start_bar_line() const;
    const BarLine *start_bar_line(staff_idx_t staff_idx, bool first = false) const;
    using EngravingItem::trigger_layout;
    void trigger_layout_impl();
    void trigger_layout(staff_idx_t staff_idx);

    void check_header();
    void check_header(rendering::score::LayoutDataStore &store) const;
    void check_trailer();
    void check_trailer(rendering::score::LayoutDataStore &store) const;
    void check_end_of_measure_change();

    void respace_segments();
    void respace_segments(rendering::score::LayoutDataStore &store) const;

    struct LayoutData : public MeasureBase::LayoutData {
        ~LayoutData();
        loia::Vec<MeasureNumber *> generated_numbers;
        Measure *mm_rest = nullptr;
        const Measure *mm_rest_first = nullptr;
        const Measure *mm_rest_last = nullptr;
        loia::Vec<Segment *> segments;
        loia::Vec<Segment *> rendered;
        loia::Vec<StaffLinesData> staff_lines;
        Fraction output_ticks = Fraction(-1, 1);
        bool segment_output_invalid = false;
        // A rendered segment is suppressed or carries display copies; a range
        // pass re-checks such measures even when nothing wrote them since.
        bool has_display_output = false;
        bool has_courtesy_key_sig = false;
        bool has_courtesy_time_sig = false;
        bool has_courtesy_clef = false;
        bool header = false;
        bool trailer = false;
    private:
        bool need_layout_ = true;
    public:
        inline bool need_layout() const { return need_layout_; }

        inline void set_need_layout(bool v) { need_layout_ = v; }
    };
    DECLARE_LAYOUTDATA_METHODS(Measure)

private:

    friend struct TxAccess;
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

// Layout owns the merged order. Before the first layout, borrow the authored
// list instead. Reacquire the view after adding or reconciling output segments.
struct RenderedView {
    const Measure &measure;
    loia::Span<Segment *const> output;

    inline auto segments(SegmentType types = SegmentType::ALL) const { return measure.segments().view<const Segment>(types, output); }

    inline auto begin() const { return segments().begin(); }

    inline auto end() const { return segments().end(); }

    inline auto reversed() const { return segments().reversed(); }

    inline auto enabled() const {
        return segments().where([](const Segment &s) { return s.enabled(); });
    }

    inline auto active() const {
        return segments().where([](const Segment &s) { return s.is_active(); });
    }

    inline const Segment *first(SegmentType types = SegmentType::ALL) const { return segments(types).first(); }

    inline const Segment *last(SegmentType types = SegmentType::ALL) const { return segments(types).last(); }

    inline auto after(const Segment &s, SegmentType types = SegmentType::ALL) const {
        const auto i = index_of(s);
        return segments(types).from(i == Segment::invalid_seg_index ? i : i + 1);
    }

    inline auto before(const Segment &s, SegmentType types = SegmentType::ALL) const {
        const auto i = index_of(s);
        return segments(types).until(i == Segment::invalid_seg_index ? 0 : i).reversed();
    }

    const Segment *find_segment_r(SegmentType type, const Fraction &rtick) const;
    const Segment *find_first_r(SegmentType type, const Fraction &rtick) const;

    inline const Segment *find_segment(SegmentType type, const Fraction &tick) const { return find_segment_r(type, tick - measure.tick()); }

    const BarLine *end_bar_line(staff_idx_t staff, bool first = false) const;

    inline const BarLine *end_bar_line() const { return end_bar_line(0, true); }

    BarLineType end_bar_line_type() const;
    bool end_bar_line_visible() const;
    const BarLine *start_bar_line(staff_idx_t staff, bool first = false) const;

    inline const BarLine *start_bar_line() const { return start_bar_line(0, true); }

    inline bool is_empty(staff_idx_t idx) const { return measure.is_empty(idx, true); }

    inline bool has_voices(staff_idx_t idx, Fraction start, Fraction len, bool consider_invisible = false) const {
        return measure.has_voices(idx, start, len, consider_invisible, true);
    }

    bool has_voices(staff_idx_t idx) const;

    inline const MeasureNumber *measure_number(staff_idx_t idx) const {
        if (const auto *authored = measure.measure_number(idx)) return authored;
        const auto &numbers = measure.ldata()->generated_numbers;
        return idx < numbers.size() ? numbers[idx] : nullptr;
    }

private:
    inline loia::u32 index_of(const Segment &s) const {
        if (output.empty()) {
            const auto i = s.seg_index();
            const auto &ids = measure.segments().item_ids();
            if (i < ids.size() && ids[i] == s.dom_handle<Segment>()) return i;
        } else {
            const auto i = s.ldata()->rendered_index;
            if (i < output.size() && output[i] == &s) return i;
        }
        return Segment::invalid_seg_index;
    }
};

struct MutRenderedView {
    Measure &measure;
    loia::Span<Segment *const> output;

    inline auto segments(SegmentType types = SegmentType::ALL) const { return measure.segments().view<Segment>(types, output); }

    inline auto begin() const { return segments().begin(); }

    inline auto end() const { return segments().end(); }

    inline auto reversed() const { return segments().reversed(); }

    inline auto enabled() const {
        return segments().where([](const Segment &s) { return s.enabled(); });
    }

    inline auto active() const {
        return segments().where([](const Segment &s) { return s.is_active(); });
    }

    inline Segment *first(SegmentType types = SegmentType::ALL) const { return segments(types).first(); }

    inline Segment *last(SegmentType types = SegmentType::ALL) const { return segments(types).last(); }

    inline auto after(const Segment &s, SegmentType types = SegmentType::ALL) const {
        const auto i = index_of(s);
        return segments(types).from(i == Segment::invalid_seg_index ? i : i + 1);
    }

    inline auto before(const Segment &s, SegmentType types = SegmentType::ALL) const {
        const auto i = index_of(s);
        return segments(types).until(i == Segment::invalid_seg_index ? 0 : i).reversed();
    }

    Segment *find_segment_r(SegmentType type, const Fraction &rtick) const;
    Segment *find_first_r(SegmentType type, const Fraction &rtick) const;

    inline Segment *find_segment(SegmentType type, const Fraction &tick) const { return find_segment_r(type, tick - measure.tick()); }

    inline MeasureNumber *measure_number(staff_idx_t idx) const {
        if (auto *authored = measure.measure_number(idx)) return authored;
        const auto &numbers = measure.ldata()->generated_numbers;
        return idx < numbers.size() ? numbers[idx] : nullptr;
    }

private:
    inline loia::u32 index_of(const Segment &s) const {
        if (output.empty()) {
            const auto i = s.seg_index();
            const auto &ids = measure.segments().item_ids();
            if (i < ids.size() && ids[i] == s.dom_handle<Segment>()) return i;
        } else {
            const auto i = s.ldata()->rendered_index;
            if (i < output.size() && output[i] == &s) return i;
        }
        return Segment::invalid_seg_index;
    }
};

inline RenderedView Measure::rendered() const { return {*this, ldata()->rendered.as_span()}; }

inline MutRenderedView Measure::mut_rendered() { return {*this, ldata()->rendered.as_span()}; }

inline Segment *Measure::find_rendered_segment_r_mut(SegmentType st, const Fraction &rtick) {
    return mut_rendered().find_segment_r(st, rtick);
}

inline Segment *Measure::find_rendered_segment_mut(SegmentType st, const Fraction &tick) { return mut_rendered().find_segment(st, tick); }

inline auto rendered_after(const Segment &s, SegmentType types = SegmentType::ALL) { return s.measure()->rendered().after(s, types); }

inline auto rendered_before(const Segment &s, SegmentType types = SegmentType::ALL) { return s.measure()->rendered().before(s, types); }

const Segment *rendered_next1(const Segment &s);
const Segment *rendered_prev1(const Segment &s, bool mm = false);
const Segment *rendered_prev1(const Segment &s, SegmentType types);
const Segment *rendered_next1_enabled(const Segment &s);
const Segment *rendered_prev1_enabled(const Segment &s, bool mm = false);
const Segment *rendered_next_cr(const Segment &s, track_idx_t track, bool same_staff);
const Segment *rendered_next1_with_elems_on_staff(const Segment &s, staff_idx_t staff, SegmentType type);
bool rendered_is_before(const Segment &s, const Segment *other);

inline Measure *to_measure(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_measure());
    return static_cast<Measure *>(e);
}

inline const Measure *to_measure(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_measure());
    return static_cast<const Measure *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

struct EditTimeTickAnchors {

    static TimeTickAnchor *create_time_tick_anchor(Measure *measure, Fraction rel_tick, staff_idx_t staff_idx, bool use_mm_rests = true,
                                                   bool layout_output = false);
    static void update_layout(Measure *measure);
};

struct MoveElementAnchors {
    static void move_segment(EngravingItem *element, Segment *new_seg, Fraction tick_diff);
    static void check_measure_boundaries_and_move_if_need(EngravingItem *element);

private:

    static void do_move_segment(EngravingItem *element, Segment *new_seg, Fraction tick_diff);
    static void do_move_segment(FiguredBass *element, Segment *new_seg, Fraction tick_diff);
    static void do_move_harmony_or_fret_diagram_segment(EngravingItem *element, Segment *new_seg, Fraction tick_diff);

    static void move_snapped_items(EngravingItem *element, Segment *new_seg, Fraction tick_diff);
};

struct TimeTickAnchor : EngravingItem {
    DECLARE_CLASSOF(ElementType::TIME_TICK_ANCHOR)

private:
    TimeTickAnchor(DummyParentOr<Segment> parent);
    friend struct Factory;

public:
    inline Segment *segment() { return to_segment(ownership_parent_item()); }

    inline const Segment *segment() const { return to_segment(ownership_parent_item()); }

    struct LayoutData : public EngravingItem::LayoutData {
        inline bool darker() const { return darker_; }

        inline void set_darker(bool v) { darker_ = v; }

    private:
        bool darker_ = false;
    };
    DECLARE_LAYOUTDATA_METHODS(TimeTickAnchor)
};

inline TimeTickAnchor *to_time_tick_anchor(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_time_tick_anchor());
    return static_cast<TimeTickAnchor *>(e);
}

inline const TimeTickAnchor *to_time_tick_anchor(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_time_tick_anchor());
    return static_cast<const TimeTickAnchor *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

struct RestVerticalClearance {
public:

    inline void reset() {
        above_ = 1000; // arbitrary high value
        below_ = 1000; // arbitrary high value
        locked_ = false;
    }

    inline int above() const { return above_; }

    inline int below() const { return below_; }

    inline void set_above(int v) { above_ = loia::max(loia::min(above_, v), 0); }

    inline void set_below(int v) { below_ = loia::max(loia::min(below_, v), 0); }

    inline bool locked() const { return locked_; }

    inline void set_locked(bool v) { locked_ = v; }

private:
    int above_ = 0.0; // In space units
    int below_ = 0.0; // In space units
    bool locked_ = false;
};

///     This class implements a rest.

struct Rest : ChordRest {
    friend struct TxTraits<Rest>;
protected:
    Rest(Rest &&) noexcept = default;

private:
    DECLARE_CLASSOF(ElementType::REST)

public:
    AuthoredOverrideTable authored_overrides;

    ~Rest();

    inline void clear_dom_links_for_tx() noexcept {
        dead_slapped_ = {};
        ChordRest::clear_dom_links_for_tx();
    }

    Rest &operator=(const Rest &) = delete;

    EngravingItem *linked_clone_impl();

    double mag_impl() const;
    double intrinsic_mag_impl() const;

    void scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const;
    void set_track_impl(track_idx_t val);

    inline bool is_gap() const { return gap_; }

    inline void set_gap(bool v) {
        before_write();
        gap_ = v;
    }

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);

    const NoteDotData *dot(int n) const;
    const loia::Vec<NoteDotData> &dot_list() const;

    inline int dot_line() const { return ldata()->dotline; }

    static int get_dotline(DurationType duration_type);
    bool accent() const;
    void set_accent(bool flag);

    bool is_whole_rest() const;
    bool is_breve_rest() const;

    DeadSlapped *dead_slapped() const;

    inline DeadSlappedId dead_slapped_id() const noexcept { return dead_slapped_; }

    double up_pos_impl() const;
    double down_pos_impl() const;
    double right_edge_impl() const;
    double center_x() const;
    RectF number_rect() const;

    inline bool align_with_other_rests() const { return align_with_other_rests_; }

    inline void set_align_with_other_rests(bool v) {
        before_write();
        align_with_other_rests_ = v;
    }

    void local_spatium_changed_impl(double old_value, double new_value);
    PropertyValue property_default_impl(Pid) const;
    void reset_property_impl(Pid id);
    bool set_property_impl(Pid property_id, const PropertyValue &v);
    PropertyValue get_property_impl(Pid property_id) const;

    bool should_not_be_drawn() const;

    inline RestVerticalClearance &vertical_clearance() { return mutldata()->vertical_clearance; }

    inline const RestVerticalClearance &vertical_clearance() const { return ldata()->vertical_clearance; }

    inline RestVerticalClearance &vertical_clearance(rendering::score::LayoutDataStore &store) const {
        return store.mut_data(*this)->vertical_clearance;
    }

    struct LayoutData : public ChordRest::LayoutData {
        int dotline = -1;
        RestVerticalClearance vertical_clearance;
        loia::Vec<NoteDotData> dots;
        loia::Vec<const Rest *> merged_rests; // Rests from other voices that may be merged with this
        ld_field<SymId> sym = {"[Rest] sym", SymId::REST_QUARTER};
        // The "0" of a Jianpu rest; its bbox also covers the dots and lines.
        RectF jianpu_digit_box;
    };
    DECLARE_LAYOUTDATA_METHODS(Rest)

    SymId get_symbol(DurationType type, int line, int lines) const;
    double sym_width_no_ledger_lines(const LayoutData *ldata) const;

    void set_offset_impl(const PointF &o);

protected:
    friend struct TxAccess;
    friend struct CloneDispatch;
    friend struct PropertyDispatch;

    Rest(const ElementType &type, DummyParentOr<Segment> parent);
    Rest(const ElementType &type, DummyParentOr<Segment> parent, const TDuration &);
    Rest(const Rest &, Rest *link_source = nullptr);
    Rest(ElementType type, const Rest &, Rest *link_source = nullptr);

    Sid get_property_style_impl(Pid pid) const;

private:

    friend struct Factory;
    Rest(DummyParentOr<Segment> parent);
    Rest(DummyParentOr<Segment> parent, const TDuration &);

    // values calculated by layout:

    bool align_with_other_rests_ = true;
    bool gap_ = false; // invisible and not selectable for user
    DeadSlappedId dead_slapped_{};
};

inline Rest *to_rest(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_rest_family());
    return static_cast<Rest *>(e);
}

inline const Rest *to_rest(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_rest_family());
    return static_cast<const Rest *>(e);
}
} // namespace engrave::score

export namespace engrave::score {
struct MMRest final : Rest {
    friend struct TxTraits<MMRest>;
private:
    MMRest(MMRest &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::MMREST)

public:
    MMRest(DummyParentOr<Segment> s);
    MMRest(const MMRest &, MMRest *link_source = nullptr);

    EngravingItem *linked_clone_impl();

    bool should_show_number_by_default() const;
    bool show_number() const;

    PropertyValue property_default_impl(Pid) const;
    bool set_property_impl(Pid, const PropertyValue &);
    PropertyValue get_property_impl(Pid) const;

    RectF number_rect_impl() const;
    PointF number_pos() const;

    inline void set_number_offset(const Spatium y) {
        before_write();
        number_offset_ = y;
    }

    inline Spatium number_offset() const { return number_offset_; }

    double y_number_pos() const;

    bool is_old_style() const;

    struct LayoutData : public Rest::LayoutData {
        int number = 0; // number of measures represented
        double y_number_pos = 0.0;
        SymIdList number_sym;
        SymIdList rest_syms;     // stores symbols when using old-style rests
        double syms_width = 0.0; // width of symbols with spacing when using old-style

        ld_field<double> rest_width = {"[MMRest] restWidth", 0.0}; // width of multimeasure rest

        inline void set_number_sym(int n) { number_sym = time_sig_sym_ids_from_string(engrave::base::text_ops::number(n)); }
    };
    DECLARE_LAYOUTDATA_METHODS(MMRest)

private:
    Spatium number_offset_ = 0.0_sp; // vertical offset of number relative to its style position
    bool number_visible_ = false;    // show or hide number
};

inline MMRest *to_mm_rest(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_mm_rest());
    return static_cast<MMRest *>(e);
}

inline const MMRest *to_mm_rest(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_mm_rest());
    return static_cast<const MMRest *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

struct MeasureRepeat final : Rest {
    friend struct TxTraits<MeasureRepeat>;
private:
    MeasureRepeat(MeasureRepeat &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::MEASURE_REPEAT)

public:
    MeasureRepeat(DummyParentOr<Segment> parent);
    MeasureRepeat(const MeasureRepeat &);
    MeasureRepeat &operator=(const MeasureRepeat &) = delete;

    inline EngravingItem *linked_clone_impl() { return EngravingItem::linked_clone_impl(); }

    static constexpr int max_num_measures = 4;

    void set_num_measures(int n);

    inline int num_measures() const { return num_measures_; }

    inline void set_number_offset(const Spatium y) {
        before_write();
        number_offset_ = y;
    }

    inline Spatium number_offset() const { return number_offset_; }

    Measure *first_measure_of_group() const;
    const Measure *referring_measure(const Measure *measure) const;

    Fraction ticks_impl() const;

    inline Fraction actual_ticks() const { return raw_ticks(); }

    PropertyValue property_default_impl(Pid) const;
    bool set_property_impl(Pid, const PropertyValue &);
    PropertyValue get_property_impl(Pid) const;

    inline bool place_multiple_impl() const { return num_measures() == 1; } // prevent overlapping additions with range selection

    RectF number_rect_impl() const;

    PointF number_position(const RectF &number_bbox) const;

    struct LayoutData : public Rest::LayoutData {
        SymId sym_id = SymId::NO_SYM;
        SymIdList number_sym;

        inline void set_sym_id(SymId id) { sym_id = id; }

        inline void set_number_sym(int n) { number_sym = time_sig_sym_ids_from_string(engrave::base::text_ops::number(n)); }

        inline void set_number_sym(const loia::String &s) { number_sym = time_sig_sym_ids_from_string(s); }

        inline void clear_number_sym() { number_sym.clear(); }

        LineF extender_line_left = LineF();
        LineF extender_line_right = LineF();
    };
    DECLARE_LAYOUTDATA_METHODS(MeasureRepeat)

private:
    int num_measures_ = 0;
    Spatium number_offset_ = 0.0_sp; // vertical offset of number relative to its style position
};

inline MeasureRepeat *to_measure_repeat(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_measure_repeat());
    return static_cast<MeasureRepeat *>(e);
}

inline const MeasureRepeat *to_measure_repeat(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_measure_repeat());
    return static_cast<const MeasureRepeat *>(e);
}
} // namespace engrave::score
