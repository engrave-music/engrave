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

#include <loia/string.h>

#include "engravingitem.h"
#include "groups.h"

namespace mu::engraving {
struct Segment;

enum class TimeSigType : unsigned char {
    NORMAL,     // use sz/sn text
    FOUR_FOUR,  // common time (4/4)
    ALLA_BREVE, // cut time (2/2)
    CUT_BACH,   // cut time (Bach)
    CUT_TRIPLE, // cut triple time (9/8)
};

///    This class represents a time signature.

struct TimeSig final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::TIMESIG)

    M_PROPERTY2(bool, is_courtesy, set_is_courtesy, false)

public:

    void set_ownership_parent(DummyParentOr<Segment> parent);

    bool system_flag_impl() const;

    loia::String ssig() const;
    void set_s_sig(const loia::String &);

    inline TimeSigType time_sig_type() const { return time_sig_type_; }

    bool operator==(const TimeSig &) const;

    double mag_impl() const;

    inline Fraction sig() const { return sig_; }

    void set_sig(const Fraction &f, TimeSigType st = TimeSigType::NORMAL);

    inline int numerator() const { return sig_.numerator(); }

    inline int denominator() const { return sig_.denominator(); }

    inline Fraction stretch() const { return stretch_; }

    inline void set_stretch(const Fraction &s) { stretch_ = s; }

    inline int numerator_stretch() const { return stretch_.numerator(); }

    inline int denominator_stretch() const { return stretch_.denominator(); }

    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    inline Measure *measure() const { return (Measure *) ownership_parent()->ownership_parent(); }

    inline bool show_courtesy_sig() const { return show_courtesy_sig_; }

    inline void set_show_courtesy_sig(bool v) { show_courtesy_sig_ = v; }

    inline const loia::String &numerator_string() const { return numerator_string_; }

    void set_numerator_string(const loia::String &);

    inline const loia::String &denominator_string() const { return denominator_string_; }

    void set_denominator_string(const loia::String &);

    inline bool large_parentheses() const { return large_parentheses_; }

    inline void set_large_parentheses(bool v) { large_parentheses_ = v; }

    void set_from(const TimeSig *);

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;

    inline const Groups &groups() const { return groups_; }

    inline void set_groups(const Groups &e) { groups_ = e; }

    inline bool is_local() const { return stretch_ != Fraction(1, 1); }

    PointF staff_offset_impl() const;

    void init_element_style_impl(const ElementStyle *);
    void style_changed_impl();
    Sid get_property_style_impl(Pid id) const;

    bool show_on_this_staff() const;
    bool is_above_staves() const;
    bool is_across_staves() const;
    TimeSigPlacement time_sig_placement() const;
    TimeSigStyle time_sig_style() const;
    double num_dist() const;
    double y_pos() const;

    inline const ScaleF &scale() const { return scale_; }

    inline void set_scale(const ScaleF &s) { scale_ = s; } // TODO: think about what to do with this

    struct LayoutData : public EngravingItem::LayoutData {
        SymIdList ns;
        SymIdList ds;
        PointF pz;
        PointF pn;
        PointF point_large_left_paren;
        PointF point_large_right_paren;
    };
    DECLARE_LAYOUTDATA_METHODS(TimeSig)

    void added_impl();
    void removed_impl();

private:

    friend struct Factory;
    TimeSig(DummyParentOr<Segment> parent);

    loia::String numerator_string_; // calculated from actualSig() if !customText
    loia::String denominator_string_;

    Fraction sig_;
    Fraction stretch_; // localSig / globalSig
    Groups groups_;

    ScaleF scale_ = ScaleF(1.0, 1.0);
    TimeSigType time_sig_type_ = TimeSigType::NORMAL;
    bool show_courtesy_sig_ = false;
    bool large_parentheses_ = false;
};

inline TimeSig *to_time_sig(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_time_sig());
    return static_cast<TimeSig *>(e);
}

inline const TimeSig *to_time_sig(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_time_sig());
    return static_cast<const TimeSig *>(e);
}
} // namespace mu::engraving
