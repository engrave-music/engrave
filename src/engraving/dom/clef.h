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
 Definition of classes Clef
*/

#include "engravingitem.h"

namespace mu::engraving {
struct Factory;
struct Segment;

inline const int no_clef = -1000;

struct ClefTypeList {
    ClefType concert_clef = ClefType::G;
    ClefType transposing_clef = ClefType::G;

    inline ClefTypeList() {}

    inline ClefTypeList(ClefType a, ClefType b) : concert_clef(a), transposing_clef(b) {}

    inline ClefTypeList(ClefType a) : concert_clef(a), transposing_clef(a) {}

    bool operator==(const ClefTypeList &t) const noexcept;
};

///   Info about a clef.

struct ClefInfo {
    static const ClefInfo clef_table[];

    ClefType type_ = ClefType::INVALID;
    int line_ = 0;         ///< Line positioning on the staff
    int pitch_offset_ = 0; ///< Pitch offset for line 0.
    signed char lines_[14];
    SymId sym_id_ = SymId::NO_SYM;
    StaffGroup staff_group_ = StaffGroup::STANDARD;

    static inline int line(ClefType t) { return ::mu::engraving::ClefInfo::clef_table[int(t)].line_; }

    static inline int pitch_offset(ClefType t) { return ::mu::engraving::ClefInfo::clef_table[int(t)].pitch_offset_; }

    static inline SymId sym_id(ClefType t) { return ::mu::engraving::ClefInfo::clef_table[int(t)].sym_id_; }

    static inline const signed char *lines(ClefType t) { return ::mu::engraving::ClefInfo::clef_table[int(t)].lines_; }

    static inline StaffGroup staff_group(ClefType t) { return ::mu::engraving::ClefInfo::clef_table[int(t)].staff_group_; }
};

///    Graphic representation of a clef.
//
//   @P showCourtesy  bool    show/hide courtesy clef when applicable
//   @P isSmall       bool    small, mid-staff clef

struct Clef final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::CLEF)

public:

    double mag_impl() const;

    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    inline Measure *measure() const { return (Measure *) ownership_parent()->ownership_parent(); }

    bool is_small() const;

    void set_small(bool val);

    inline bool show_courtesy() const { return show_courtesy_; }

    inline void set_show_courtesy(bool v) { show_courtesy_ = v; }

    Clef *other_clef();

    ClefType clef_type() const;
    ClefType display_clef_type(bool *compatible = nullptr) const;
    void set_clef_type(ClefType i);

    inline bool is_courtesy() const { return is_courtesy_; }

    inline void set_is_courtesy(const bool v) { is_courtesy_ = v; }

    inline void set_for_instrument_change(bool for_instrument_change) { for_instrument_change_ = for_instrument_change; }

    inline bool for_instrument_change() const { return for_instrument_change_; }

    inline ClefTypeList clef_type_list() const { return clef_types_; }

    inline ClefType concert_clef() const { return clef_types_.concert_clef; }

    inline ClefType transposing_clef() const { return clef_types_.transposing_clef; }

    void set_concert_clef(ClefType val);
    void set_transposing_clef(ClefType val);

    inline void set_clef_type(const ClefTypeList &ctl) { clef_types_ = ctl; }

    void spatium_changed_impl(double old_value, double new_value);

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;

    void clear();

    void change_clef_to_barline_pos(ClefToBarlinePosition new_pos);

    void change_property_impl(Pid id, const PropertyValue &v, PropertyFlags ps);

    inline ClefToBarlinePosition clef_to_barline_position() const { return clef_to_barline_position_; }

    inline void set_clef_to_barline_position(ClefToBarlinePosition val) { clef_to_barline_position_ = val; }

    bool is_header() const;

    inline bool is_trailer() const { return is_trailer_; }

    inline void set_is_trailer(bool val) { is_trailer_ = val; }

    bool is_mid_measure_clef() const;

    void manage_exclusion_from_parts_impl(bool exclude);

    struct LayoutData : public EngravingItem::LayoutData {
        SymId sym_id = SymId::NO_SYM;
    };
    DECLARE_LAYOUTDATA_METHODS(Clef)

private:

    friend struct Factory;
    Clef(DummyParentOr<Segment> parent);

    bool show_courtesy_ = true;
    bool is_small_ = false;
    bool for_instrument_change_ = false;
    bool is_courtesy_ = false;
    bool is_trailer_ = false;
    ClefToBarlinePosition clef_to_barline_position_ = ClefToBarlinePosition::AUTO;
    ClefTypeList clef_types_ = ClefType::INVALID;
};

inline Clef *to_clef(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_clef());
    return static_cast<Clef *>(e);
}

inline const Clef *to_clef(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_clef());
    return static_cast<const Clef *>(e);
}
} // namespace mu::engraving
