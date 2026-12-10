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

#include <loia/btree.h>
#include <loia/fn.h>
#include <loia/optional.h>
#include <loia/small_vec.h>
#include <loia/string.h>
#include <loia/vec.h>

#include "../types/types.h"
#include "durationelement.h"
#include "property.h"
#include "valuetext.h"

namespace mu::engraving {
struct Spanner;

//!     Example of 1/8 triplet:
//!       _baseLen     = 1/8  (tuplet is measured in eighth notes)
//!       _ratio       = 3/2  (3 eighth tuplet notes played in the space of 2 regular eighth notes)
//!
//!    Entire tuplet has a duration of _baseLen * _ratio.denominator().
//!    A single tuplet note has duration of _baseLen * _ratio.denominator() / _ratio.numerator().

struct Tuplet final : DurationElement {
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

    inline void clear_dom_links_for_rollback() noexcept {
        all_elements_.clear();
        current_elements_.clear();
        DurationElement::clear_dom_links_for_rollback();
    }

    void set_ownership_parent(DummyParentOr<Measure> parent);

    void set_track_impl(track_idx_t val);

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);

    inline const ValueTextData *number() const { return has_layout_data() && ldata()->number ? &*ldata()->number : nullptr; }

    inline TupletNumberType number_type() const { return number_type_; }

    inline TupletBracketType bracket_type() const { return bracket_type_; }

    inline void set_number_type(TupletNumberType val) { number_type_ = val; }

    inline void set_bracket_type(TupletBracketType val) { bracket_type_ = val; }

    inline bool has_bracket() const { return ldata()->has_bracket; }

    inline Spatium bracket_width() const { return bracket_width_; }

    inline void set_bracket_width(Spatium s) { bracket_width_ = s; }

    inline const Fraction &ratio() const { return ratio_; }

    inline void set_ratio(const Fraction &r) { ratio_ = r; }

    inline void set_user_point1(PointF p) { user_p1_ = p; }

    inline void set_user_point2(PointF p) { user_p2_ = p; }

    loia::SmallVec<DurationElement *, 8> elements() const;

    inline const loia::Vec<DurationElementId> &element_ids() const noexcept { return current_elements_; }

    inline void clear() { current_elements_.clear(); }

    bool contains(const DurationElement *el) const;

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

    void reset_impl();

    inline TDuration base_len() const { return base_len_; }

    inline void set_base_len(const TDuration &d) { base_len_ = d; }

    void dump_impl() const;

    inline void set_direction(DirectionV d) { direction_ = d; }

    inline DirectionV direction() const { return direction_; }

    inline bool is_up() const {
        const auto *ld = ldata();
        return is_layout_data_current() ? ld->up.value_or(direction_ != DirectionV::DOWN) : direction_ != DirectionV::DOWN;
    }

    inline bool is_small() const { return ldata()->is_small; }

    inline Fraction tick_impl() const { return tick_; }

    Fraction rtick_impl() const;

    inline void set_tick(const Fraction &v) { tick_ = v; }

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
} // namespace mu::engraving
