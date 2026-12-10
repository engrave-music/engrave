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
#include <loia/optional.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "../types/types.h"
#include "durationelement.h"
#include "fermata.h"

namespace mu::engraving {
struct Breath;
enum class CrossMeasure : signed char { UNKNOWN = -1, NONE = 0, FIRST, SECOND };

struct Articulation;
struct BeamBase;
struct BeamSegment;

struct BeamletRef {
    BeamBase *beam = nullptr;
    loia::u32 index = 0;
};
struct Lyrics;
struct Measure;
struct Score;
struct Segment;
struct Slur;
struct StaffType;
enum class SegmentType;

enum class TabBeamGrid : char { NONE = 0, INITIAL, MEDIALFINAL, NUM_OF };

//    Base class for chords and rests, which can belong to a beam.

struct ChordRest : DurationElement {
private:
    DECLARE_CLASSOF(ElementType::INVALID) // dummy

public:
    ChordRest(const ElementType &type, DummyParentOr<Segment> parent);
    ChordRest(const ChordRest &, bool link = false);
    ChordRest(ElementType type, const ChordRest &, bool link = false);
    ChordRest &operator=(const ChordRest &) = delete;
    ~ChordRest();

    inline void clear_dom_links_for_rollback() noexcept {
        beam_ = {};
        lyrics_.clear();
        el_.clear();
        DurationElement::clear_dom_links_for_rollback();
    }

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

    void unlink_tracked_impl();

    Segment *segment() const noexcept;

    inline void set_beam_mode(BeamMode m) { beam_mode_ = m; }

    inline BeamMode beam_mode() const { return beam_mode_; }

    void set_beam(Beam *b);
    void set_beamlet(loia::Optional<BeamletRef> ref);

    inline void clear_beamlet() { set_beamlet(loia::nullopt); }

    const BeamSegment *beamlet() const;

    Beam *beam() const;

    inline Beam *authored_beam() const noexcept { return resolve_dom_handle(score_, beam_); }

    inline BeamId authored_beam_id() const noexcept { return beam_; }

    inline int beams() const { return duration_type_.hooks(); }

    double up_pos() const;
    double down_pos() const;

    double right_edge() const;

    inline bool is_small() const { return is_small_; }

    inline void set_small(bool val) { is_small_ = val; }

    inline int staff_move() const { return staff_move_; }

    inline void set_staff_move(int val) { staff_move_ = val; }

    inline int stored_staff_move() const { return stored_staff_move_; }

    inline staff_idx_t v_staff_idx_impl() const { return staff_idx() + staff_move_; }

    void check_staff_move_validity();

    inline const TDuration duration_type() const { return cross_measure_ == CrossMeasure::FIRST ? cross_measure_t_dur_ : duration_type_; }

    inline const TDuration actual_duration_type() const { return duration_type_; }

    void set_duration_type(DurationType t);
    void set_duration_type(const Fraction &ticks);
    void set_duration_type(TDuration v);

    inline void set_dots(int n) { duration_type_.set_dots(n); }

    inline int dots() const {
        return cross_measure_ == CrossMeasure::FIRST ? cross_measure_t_dur_.dots() :
                                                       (cross_measure_ == CrossMeasure::SECOND ? 0 : duration_type_.dots());
    }

    inline int actual_dots() const { return duration_type_.dots(); }

    inline Fraction duration_type_ticks() const {
        return cross_measure_ == CrossMeasure::FIRST ? cross_measure_t_dur_.ticks() : duration_type_.ticks();
    }

    void set_track_impl(track_idx_t val);

    inline DomHandleRange<Lyrics> lyrics() const noexcept { return DomHandleRange<Lyrics>(score(), lyrics_.as_span()); }

    inline const loia::Vec<LyricsId> &lyrics_ids() const noexcept { return lyrics_; }

    void delete_all_lyrics();
    loia::Vec<Lyrics *> take_lyrics();

    Lyrics *lyrics(int verse) const;
    Lyrics *lyrics(int verse, PlacementV) const;
    int last_verse(PlacementV) const;
    bool is_melisma_end() const;
    void set_melisma_end(bool v);

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);
    void remove_delete_beam(bool beamed);
    void replace_beam(Beam *new_beam);

    inline DomHandleRange<EngravingItem> el() const noexcept { return DomHandleRange<EngravingItem>(score(), el_.as_span()); }

    inline const loia::Vec<ItemId> &el_ids() const noexcept { return el_; }

    //! TODO Look like a hack, see using
    inline void add_fermata(Fermata *f) { add_el(f); }

    inline void remove_fermata(Fermata *f) { remove_el(f); }

    //! --------------------------------

    Slur *slur(const ChordRest *second_chord_rest = nullptr) const;

    inline CrossMeasure cross_measure() const { return cross_measure_; }

    inline void set_cross_measure(CrossMeasure val) { cross_measure_ = val; }

    // the following two functions should not be used, unless absolutely necessary;
    // the cross-measure duration is best managed through setDuration() and crossMeasureSetup()
    inline TDuration cross_measure_duration_type() const { return cross_measure_t_dur_; }

    inline void set_cross_measure_duration_type(TDuration v) { cross_measure_t_dur_ = v; }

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
        track_idx_t track = muse::nidx;
        bool visible = true;
    };

    const loia::Vec<JianpuDurationLineData> &jianpu_duration_lines() const;

    bool is_below_cross_beam(const BeamBase *beam_base) const;

    bool has_following_jump_item() const;
    bool has_preceding_jump_item() const;

    struct LayoutData : public DurationElement::LayoutData {
        loia::Optional<TabDurationData> tab_dur;
        loia::Vec<JianpuDurationLineData> jianpu_duration_lines;
        bool melisma_end = false;
        loia::Optional<Beam *> rendered_beam;
        loia::Optional<BeamletRef> beamlet;
        ld_field<bool> up = {"[ChordRest] up", true}; // actual stem direction
    };
    DECLARE_LAYOUTDATA_METHODS(ChordRest)

    //! DEPRECATED ------
    inline void set_up(bool val) { mutldata()->up = val; }

    inline bool up() const { return ldata()->up; }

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
} // namespace mu::engraving
