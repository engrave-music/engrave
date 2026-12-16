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

export module engrave.score.dom:beam;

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

struct TremAnchor {
    ChordId chord1{};
    double y1 = 0.;
    double y2 = 0.;
};

// Zero-allocation lazy view over a Beam's rendered ChordRest members.
// Wraps LayoutData::members as a contiguous span when populated; otherwise
// lazily resolves non-null ChordRestIds from the beam's source elements.
struct BeamElementsView {
    struct Iterator {
        using value_type = const ChordRest *;
        using difference_type = loia::isize;
        using reference = const ChordRest *;
        using pointer = const ChordRest *const *;

        const Score *score = nullptr;
        const ChordRest *const *members = nullptr;
        const ChordRestId *ids = nullptr;
        loia::usize count = 0;
        loia::usize index = 0;

        inline const ChordRest *operator*() const noexcept {
            if (!score) {
                return members[index];
            }
            return resolve_dom_handle(score, ids[index]);
        }

        inline Iterator &operator++() noexcept {
            ++index;
            if (score) {
                skip_nulls();
            }
            return *this;
        }

        inline Iterator operator++(int) noexcept {
            auto prev = *this;
            ++*this;
            return prev;
        }

        inline bool operator==(const Iterator &other) const noexcept { return index == other.index; }

        inline void skip_nulls() noexcept {
            while (index < count && !resolve_dom_handle(score, ids[index])) {
                ++index;
            }
        }
    };

    const Score *score_ = nullptr;
    const ChordRest *const *members_ = nullptr;
    const ChordRestId *ids_ = nullptr;
    loia::usize count_ = 0;

    constexpr BeamElementsView() noexcept = default;

    inline explicit BeamElementsView(loia::Span<const ChordRest *const> members) noexcept
        : score_(nullptr), members_(members.data()), ids_(nullptr), count_(members.size()) {}

    inline BeamElementsView(const Score *score, loia::Span<const ChordRestId> ids) noexcept
        : score_(score), members_(nullptr), ids_(score ? ids.data() : nullptr), count_(score ? ids.size() : 0) {}

    inline Iterator begin() const noexcept {
        Iterator it{score_, members_, ids_, count_, 0};
        if (score_) {
            it.skip_nulls();
        }
        return it;
    }

    inline Iterator end() const noexcept { return {score_, members_, ids_, count_, count_}; }

    inline Iterator cbegin() const noexcept { return begin(); }

    inline Iterator cend() const noexcept { return end(); }

    inline bool empty() const noexcept {
        if (!score_) {
            return count_ == 0;
        }
        return begin() == end();
    }

    inline loia::usize size() const noexcept {
        if (!score_) {
            return count_;
        }
        loia::usize n = 0;
        for (loia::usize i = 0; i < count_; ++i) {
            if (resolve_dom_handle(score_, ids_[i])) {
                ++n;
            }
        }
        return n;
    }

    inline const ChordRest *front() const noexcept {
        if (!score_) {
            LOIA_DEBUG_ASSERT(count_ > 0);
            return members_[0];
        }
        Iterator it = begin();
        LOIA_DEBUG_ASSERT(it != end());
        return *it;
    }

    inline const ChordRest *back() const noexcept {
        if (!score_) {
            LOIA_DEBUG_ASSERT(count_ > 0);
            return members_[count_ - 1];
        }
        for (loia::usize i = count_; i > 0; --i) {
            if (const ChordRest *cr = resolve_dom_handle(score_, ids_[i - 1])) {
                return cr;
            }
        }
        LOIA_DEBUG_ASSERT(false);
        return nullptr;
    }

    inline const ChordRest *at(loia::usize index) const {
        if (!score_) {
            if (index < count_) {
                return members_[index];
            }
            loia::panic("beam rendered element index");
        }
        for (loia::usize i = 0; i < count_; ++i) {
            if (const ChordRest *cr = resolve_dom_handle(score_, ids_[i])) {
                if (index-- == 0) {
                    return cr;
                }
            }
        }
        loia::panic("beam rendered element index");
    }

    inline const ChordRest *operator[](loia::usize index) const { return at(index); }

    inline loia::Vec<const ChordRest *> to_vec() const {
        loia::Vec<const ChordRest *> res;
        res.reserve(count_);
        for (const ChordRest *cr : *this) {
            res.push_back(cr);
        }
        return res;
    }
};

static_assert(sizeof(void *) != 8 || sizeof(BeamElementsView) == 32);

//---------------------------------------------------------
//   @@ Beam
//---------------------------------------------------------

struct Beam final : BeamBase {
    friend struct TxTraits<Beam>;
private:
    Beam(Beam &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::BEAM)

public:
    AuthoredOverrideTable authored_overrides;

    ~Beam();

    inline void clear_dom_links_for_tx() noexcept {
        elements_.clear();
        EngravingItem::clear_dom_links_for_tx();
    }

    Fraction tick_impl() const;
    Fraction rtick_impl() const;
    Fraction ticks() const;

    void spatium_changed_impl(double /*oldValue*/, double /*newValue*/);

    void reset_impl();

    // Authored beams follow source membership; automatic beams belong to the output store.
    System *system() const;
    EngravingItem *layout_parent_impl() const;
    staff_idx_t v_staff_idx_impl() const;
    const Staff *visual_staff() const;
    double visual_spatium() const;

    loia::SmallVec<ChordRest *, 8> elements() const;

    inline const loia::Vec<ChordRestId> &element_ids() const noexcept { return elements_; }

    void remove_element_id(ChordRestId id);

    inline void clear() {
        before_write();
        elements_.clear();
    }

    bool empty() const;

    BeamElementsView rendered_elements() const;
    void add_rendered(const ChordRest *cr);
    void add_rendered(const ChordRest *cr, rendering::score::LayoutDataStore &store) const;
    void remove_rendered(const ChordRest *cr);
    void remove_rendered(const ChordRest *cr, rendering::score::LayoutDataStore &store) const;

    bool contains(const ChordRest *cr) const;

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);

    void move_impl(const PointF &);

    void set_direction_impl(DirectionV d);
    loia::Vec<ChordRest *> source_elements() const;
    loia::Pair<int, int> source_staff_move_bounds() const;
    static bool can_continue_across_measure(const ChordRest *prev, const ChordRest *next);

    void calc_beam_breaks(const ChordRest *chord, const ChordRest *prev_chord, int level, bool &is_broken32, bool &is_broken64) const;

    //!Note Unfortunately we have no FEATHERED_BEAM_MODE for now int BeamMode enum, so we'll handle this locally
    void set_as_feathered(const bool slower);

    inline double grow_left() const { return grow_left_; }

    inline double grow_right() const { return grow_right_; }

    inline void set_grow_left(double val) {
        before_write();
        grow_left_ = val;
    }

    inline void set_grow_right(double val) {
        before_write();
        grow_right_ = val;
    }

    PairF beam_pos() const;
    void set_beam_pos(const PairF &bp);

    inline double beam_dist() const { return ldata()->rendered_dist; }

    inline double beam_width() const { return ldata()->rendered_width; }

    inline int beam_spacing() const { return ldata()->beam_spacing; }

    inline bool no_slope() const { return no_slope_; }

    void set_no_slope(bool b);

    inline double slope() const { return ldata()->slope; }

    void compute_and_set_slope();
    void compute_and_set_slope(rendering::score::LayoutDataStore &store) const;

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;

    inline bool is_grace() const { return ldata()->is_grace; }

    inline bool cross() const { return ldata()->cross; }

    inline bool full_cross() const { return ldata()->full_cross; }

    inline int min_cr_move_impl() const { return ldata()->min_cr_move; }

    inline int max_cr_move_impl() const { return ldata()->max_cr_move; }

    void add_skyline(Skyline &) const;
    void add_skyline(Skyline &sk, rendering::score::LayoutDataStore &store) const;

    void trigger_layout_impl();

    bool has_all_rests() const;

    inline const loia::Vec<TremAnchor> &trem_anchors() const { return ldata()->trem_anchors; }

    inline loia::Vec<TremAnchor> &trem_anchors() { return mutldata()->trem_anchors; }

    inline loia::Vec<TremAnchor> &trem_anchors(rendering::score::LayoutDataStore &store) const {
        return store.mut_data(*this)->trem_anchors;
    }

    inline const loia::Vec<BeamFragment> &beam_fragments() const { return ldata()->fragments; }

    inline loia::Vec<BeamFragment> &beam_fragments() { return mutldata()->fragments; }

    inline loia::Vec<BeamFragment> &beam_fragments(rendering::score::LayoutDataStore &store) const {
        return store.mut_data(*this)->fragments;
    }

    struct LayoutData : BeamBase::LayoutData {
        loia::Vec<BeamFragment> fragments;
        loia::Optional<loia::Vec<const ChordRest *>> members;
        loia::Optional<staff_idx_t> visual_staff_idx;
        bool cross = false;
        bool full_cross = false;
        int min_cr_move = 0;
        int max_cr_move = 0;
        // The anchor solver uses unscaled metrics. Grace and Jianpu beams draw with their own spacing and width.
        double rendered_dist = 0.0;
        double rendered_width = 0.0;
        loia::Vec<TremAnchor> trem_anchors;
    };
    DECLARE_LAYOUTDATA_METHODS(Beam)

    using BeamBase::clear_beam_segments;
    void clear_beam_segments(rendering::score::LayoutDataStore &store) const;
    void clear_beam_segments_impl();

    inline const StaffType *tab() const { return ldata()->tab; }

    inline bool is_beside_tab_staff() const { return ldata()->is_beside_tab_staff; }

    inline const loia::Vec<NotePosition> &note_positions() const { return ldata()->note_positions; }

    const Chord *find_chord_with_custom_stem_direction() const;

    const BeamSegment *top_level_segment_for_element(const ChordRest *element) const;

private:

    friend struct TxAccess;
    friend struct Factory;
    friend struct CloneDispatch;
    Beam(Score *parent);
    Beam(const Beam &);

    static constexpr loia::Array max_slopes = {0, 1, 2, 3, 4, 5, 6, 7};

    void add_chord_rest(ChordRest *a);
    void remove_chord_rest(ChordRest *a);

    loia::Vec<ChordRestId> elements_; // must be sorted by tick

    double grow_left_ = 1.0; // feathered beam
    double grow_right_ = 1.0;
    bool no_slope_ = false;
};

inline Beam *to_beam(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_beam());
    return static_cast<Beam *>(e);
}

inline const Beam *to_beam(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_beam());
    return static_cast<const Beam *>(e);
}
} // namespace engrave::score

export namespace engrave::score {
struct BeamGroupStep {
    const ChordRest *pending = nullptr;
    const ChordRest *discard = nullptr;
    const ChordRest *first = nullptr;
    bool finish_before = false;
    bool finish_after = false;
    bool detach = false;
    bool append = false;
};

// Source-only transitions shared by rendering and authored-beam edits. END closes
// an established beam, but does not close the initial pair or a pending rest.
loia::Vec<ChordRest *> compute_beam_group(ChordRest &anchor);
loia::Vec<const ChordRest *> compute_beam_group(const ChordRest &anchor);
loia::usize beam_fragment_bound(loia::Span<ChordRest *const> members);

inline BeamGroupStep beam_group_step(const ChordRest *pending, bool active, const ChordRest *cr, BeamMode mode, bool grace) {
    if (cr->is_rest() && mode == BeamMode::NONE && cr->on_jianpu_staff()) mode = BeamMode::AUTO;
    BeamGroupStep step;
    step.pending = pending;
    const bool beamable = grace || cr->is_rest() || cr->duration_type().type() > DurationType::V_QUARTER;
    if (!beamable || mode == BeamMode::NONE) {
        step.finish_before = active;
        step.discard = pending;
        step.pending = nullptr;
        step.detach = true;
        return step;
    }
    if (active) {
        if (mode == BeamMode::BEGIN) {
            step.finish_before = true;
        } else {
            step.append = true;
            step.finish_after = mode == BeamMode::END;
            return step;
        }
    }
    if (!pending) {
        step.pending = cr;
    } else {
        const bool mid = mode == BeamMode::MID || mode == BeamMode::BEGIN16 || mode == BeamMode::BEGIN32;
        if (!mid && (mode == BeamMode::BEGIN || (!grace && (pending->segment()->segment_type() != cr->segment()->segment_type() ||
                                                            pending->end_tick() < cr->tick())))) {
            step.discard = pending;
            step.pending = cr;
        } else {
            step.first = pending;
            step.pending = nullptr;
            step.append = true;
        }
    }
    // A Jianpu diminution beam also underlines an isolated note or rest.
    if (step.pending == cr && cr->on_jianpu_staff()) {
        step.first = cr;
        step.pending = nullptr;
    }
    return step;
}
} // namespace engrave::score

export namespace engrave::score {

struct TremoloSingleChord final : EngravingItem {
    friend struct TxTraits<TremoloSingleChord>;
private:
    TremoloSingleChord(TremoloSingleChord &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::TREMOLO_SINGLECHORD)

public:

    TremoloSingleChord &operator=(const TremoloSingleChord &) = delete;

    ~TremoloSingleChord();

    inline Chord *chord() const { return to_chord(ownership_parent()); }

    void scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const;

    void set_tremolo_type(TremoloType t);

    inline TremoloType tremolo_type() const { return tremolo_type_; }

    double min_height() const;

    double chord_mag() const;

    TDuration duration_type() const;
    void set_duration_type(TDuration d);

    Fraction tremolo_len() const;

    inline bool is_buzz_roll() const { return tremolo_type_ == TremoloType::BUZZ_ROLL; }

    inline int lines() const { return lines_; }

    void spatium_changed_impl(double old_value, double new_value);
    void local_spatium_changed_impl(double old_value, double new_value);
    void style_changed_impl();
    staff_idx_t v_staff_idx_impl() const;

    inline bool play_tremolo() const { return play_tremolo_; }

    inline void set_play_tremolo(bool v) {
        before_write();
        play_tremolo_ = v;
    }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid property_id) const;

    engrave::base::draw::PainterPath base_path(double stretch = 0) const;

    void compute_shape();
    void compute_shape(rendering::score::LayoutDataStore &store) const;

private:
    friend struct TxAccess;
    friend struct Factory;
    friend struct CloneDispatch;

    TremoloSingleChord(DummyParentOr<Chord> parent);
    TremoloSingleChord(const TremoloSingleChord &);

    TremoloType tremolo_type_ = TremoloType::INVALID_TREMOLO;
    TDuration duration_type_;
    bool play_tremolo_ = true;

    int lines_ = 0; // derived from _subtype
};
} // namespace engrave::score

export namespace engrave::score {

struct TremoloTwoChord final : BeamBase {
    friend struct TxTraits<TremoloTwoChord>;
private:
    TremoloTwoChord(TremoloTwoChord &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::TREMOLO_TWOCHORD)

public:
    AuthoredOverrideTable authored_overrides;

    TremoloTwoChord &operator=(const TremoloTwoChord &) = delete;

    ~TremoloTwoChord();

    inline void clear_dom_links_for_tx() noexcept {
        chord1_ = {};
        chord2_ = {};
        EngravingItem::clear_dom_links_for_tx();
    }

    inline Chord *chord() const { return to_chord(ownership_parent()); }

    void scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const;

    void set_tremolo_type(TremoloType t);

    inline TremoloType tremolo_type() const { return tremolo_type_; }

    double min_height() const;
    void reset_impl();

    PointF chord_beam_anchor(const ChordRest *chord, ChordBeamAnchorType anchor_type) const;

    double chord_mag() const;

    Chord *chord1() const;

    inline ChordId chord1_id() const noexcept { return chord1_; }

    void set_chord1(Chord *ch);

    Chord *chord2() const;

    inline ChordId chord2_id() const noexcept { return chord2_; }

    void set_chord2(Chord *ch);

    void set_chords(Chord *c1, Chord *c2);

    PairF beam_pos() const;

    TDuration duration_type() const;
    void set_duration_type(TDuration d);

    Fraction tremolo_len() const;

    inline int lines() const { return lines_; }

    bool cross_staff_beam_between() const;

    void trigger_layout_impl();

    inline TremoloStyle tremolo_style() const { return style_; }

    inline void set_tremolo_style(TremoloStyle v) {
        before_write();
        style_ = v;
    }

    void set_direction_impl(DirectionV v);

    void set_beam_fragment(const BeamFragment &bf);

    inline const BeamFragment &beam_fragment() const { return ldata()->beam_fragment; }

    inline BeamFragment &beam_fragment() { return mutldata()->beam_fragment; }

    inline BeamFragment &beam_fragment(rendering::score::LayoutDataStore &store) const { return store.mut_data(*this)->beam_fragment; }

    inline bool play_tremolo() const { return play_tremolo_; }

    inline void set_play_tremolo(bool v) {
        before_write();
        play_tremolo_ = v;
    }

    bool custom_style_applicable() const;

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid property_id) const;

    struct LayoutData : BeamBase::LayoutData {
        BeamFragment beam_fragment{};
        Chord *chord1 = nullptr;
    };
    DECLARE_LAYOUTDATA_METHODS(TremoloTwoChord)

    using BeamBase::clear_beam_segments;
    void clear_beam_segments(rendering::score::LayoutDataStore &store) const;
    void clear_beam_segments_impl();

    int max_cr_move_impl() const;
    int min_cr_move_impl() const;

    //! NOTE for palettes
    engrave::base::draw::PainterPath base_path(double stretch = 0) const;

    inline const engrave::base::draw::PainterPath &path() const { return path_; }

    inline void set_path(const engrave::base::draw::PainterPath &p) {
        before_write();
        path_ = p;
    }

    void compute_shape();
    //! -----------------

private:
    friend struct TxAccess;
    friend struct Factory;
    friend struct CloneDispatch;

    TremoloTwoChord(DummyParentOr<Chord> parent);
    TremoloTwoChord(const TremoloTwoChord &);

    void set_beam_pos(const PairF &bp);

    TremoloType tremolo_type_ = TremoloType::INVALID_TREMOLO;
    ChordId chord1_{};
    ChordId chord2_{};
    TDuration duration_type_;
    bool play_tremolo_ = true;

    int lines_ = 0; // derived from _subtype
    TremoloStyle style_ = TremoloStyle::DEFAULT;

    //! NOTE for palette
    PainterPath path_;
};
} // namespace engrave::score

export namespace engrave::score {

//!     Example of 1/8 triplet:
//!       _baseLen     = 1/8  (tuplet is measured in eighth notes)
//!       _ratio       = 3/2  (3 eighth tuplet notes played in the space of 2 regular eighth notes)
//!
//!    Entire tuplet has a duration of _baseLen * _ratio.denominator().
//!    A single tuplet note has duration of _baseLen * _ratio.denominator() / _ratio.numerator().

struct Tuplet final : DurationElement {
    friend struct TxTraits<Tuplet>;
private:
    Tuplet(Tuplet &&) noexcept = default;
public:

    struct LayoutData : public DurationElement::LayoutData {
        loia::Optional<bool> up;
        bool has_bracket = false;
        bool is_small = true;
        PointF p1, p2;
        PointF bracket_l[4];
        PointF bracket_r[3];
        loia::Optional<ValueTextData> number;
    };
    DECLARE_LAYOUTDATA_METHODS(Tuplet)

private:
    DECLARE_CLASSOF(ElementType::TUPLET)

public:
    AuthoredOverrideTable authored_overrides;

    Tuplet(DummyParentOr<Measure> parent);
    Tuplet(const Tuplet &);
    ~Tuplet();

    inline void clear_dom_links_for_tx() noexcept {
        all_elements_.clear();
        current_elements_.clear();
        DurationElement::clear_dom_links_for_tx();
    }

    void set_ownership_parent(DummyParentOr<Measure> parent);

    void set_track_impl(track_idx_t val);

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);

    inline const ValueTextData *number() const { return has_layout_data() && ldata()->number ? &*ldata()->number : nullptr; }

    inline TupletNumberType number_type() const { return number_type_; }

    inline TupletBracketType bracket_type() const { return bracket_type_; }

    inline void set_number_type(TupletNumberType val) {
        before_write();
        number_type_ = val;
    }

    inline void set_bracket_type(TupletBracketType val) {
        before_write();
        bracket_type_ = val;
    }

    inline bool has_bracket() const { return ldata()->has_bracket; }

    inline Spatium bracket_width() const { return bracket_width_; }

    inline void set_bracket_width(Spatium s) {
        before_write();
        bracket_width_ = s;
    }

    inline const Fraction &ratio() const { return ratio_; }

    inline void set_ratio(const Fraction &r) {
        before_write();
        record_rhythm_write(*this);
        ratio_ = r;
    }

    inline void set_user_point1(PointF p) {
        before_write();
        user_p1_ = p;
    }

    inline void set_user_point2(PointF p) {
        before_write();
        user_p2_ = p;
    }

    loia::SmallVec<DurationElement *, 8> elements() const;

    inline const loia::Vec<DurationElementId> &element_ids() const noexcept { return current_elements_; }

    inline void clear() {
        before_write();
        record_rhythm_write(*this);
        current_elements_.clear();
    }

    bool contains(const DurationElement *el) const;

    void scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const;

    void reset_impl();

    inline TDuration base_len() const { return base_len_; }

    inline void set_base_len(const TDuration &d) {
        before_write();
        base_len_ = d;
    }

    void dump_impl() const;

    inline void set_direction(DirectionV d) {
        before_write();
        direction_ = d;
    }

    inline DirectionV direction() const { return direction_; }

    inline bool is_up() const {
        const auto *ld = ldata();
        return is_layout_data_current() ? ld->up.value_or(direction_ != DirectionV::DOWN) : direction_ != DirectionV::DOWN;
    }

    inline bool is_small() const { return ldata()->is_small; }

    inline Fraction tick_impl() const { return tick_; }

    Fraction rtick_impl() const;

    inline void set_tick(const Fraction &v) {
        before_write();
        record_rhythm_write(*this);
        tick_ = v;
    }

    Fraction elements_duration();
    void sort_elements();
    bool cross() const;
    staff_idx_t v_staff_idx_impl() const;

    inline const PointF &p1() const { return ldata()->p1; }

    inline const PointF &p2() const { return ldata()->p2; }

    inline const PointF &user_p1() const { return user_p1_; }

    inline const PointF &user_p2() const { return user_p2_; }

    void set_visible_impl(bool f);
    void set_color_impl(const Color &col);

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);
    PropertyValue property_default_impl(Pid id) const;

    void sanitize_tuplet();
    void add_missing_elements();

    bool calc_has_bracket(const DurationElement *cr1, const DurationElement *cr2) const;

    static int compute_tuplet_denominator(int numerator, Fraction total_duration);

private:

    friend struct DurationElement;

    void add_duration_element(DurationElement *de);
    void remove_duration_element(DurationElement *de);

    Fraction add_missing_element(const Fraction &start_tick, const Fraction &end_tick);

    // All DurationElements where `tuplet()` returns this tuplet
    loia::BTreeSet<DurationElementId> all_elements_;

    // Those DurationElements that are currently really part of this tuplet
    loia::Vec<DurationElementId> current_elements_;

    bool being_destructed_ = false;

    DirectionV direction_ = DirectionV::AUTO;
    TupletNumberType number_type_ = TupletNumberType::SHOW_NUMBER;
    TupletBracketType bracket_type_ = TupletBracketType::AUTO_BRACKET;
    Spatium bracket_width_;

    Fraction ratio_;
    TDuration base_len_; // 1/8 for a triplet of 1/8

    Fraction tick_;

    PointF user_p1_, user_p2_; // user offset

    struct NumberStyle {
        loia::String font_face;
        double font_size = 0.0;
        int font_style = 0;
        Align align;
        AlignH position = AlignH::LEFT;
        bool spatium_dependent = true;
    };

    NumberStyle number_style_;
};

inline Tuplet *to_tuplet(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_tuplet());
    return static_cast<Tuplet *>(e);
}

inline const Tuplet *to_tuplet(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_tuplet());
    return static_cast<const Tuplet *>(e);
}
} // namespace engrave::score
