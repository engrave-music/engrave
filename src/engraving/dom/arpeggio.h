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

#include "engravingitem.h"

namespace mu::engraving {
struct Chord;
struct Factory;

//---------------------------------------------------------
//   @@ Arpeggio
//---------------------------------------------------------

enum class AnchorRebaseDirection : unsigned char { UP, DOWN };

struct Arpeggio : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::ARPEGGIO)

public:
    Arpeggio(const Arpeggio &a);
    ~Arpeggio();

    inline ArpeggioType arpeggio_type() const { return arpeggio_type_; }

    inline void set_arpeggio_type(ArpeggioType v) { arpeggio_type_ = v; }

    inline Chord *chord() const { return (Chord *) ownership_parent(); }

    void reset_impl();
    void spatium_changed_impl(double /*oldValue*/, double /*newValue*/);

    inline int span() const { return span_; }

    inline void set_span(int val) { span_ = val; }

    inline track_idx_t end_track() const { return track() + span_ - 1; }

    bool cross_staff() const;
    staff_idx_t v_staff_idx_impl() const;
    void find_and_attach_to_chords();

    inline void find_and_attach_to_rendered_chords() { find_and_attach_to_chords(); }

    void detach_from_chords(track_idx_t strack, track_idx_t etrack);
    void rebase_start_anchor(AnchorRebaseDirection direction);
    void rebase_end_anchor(AnchorRebaseDirection direction);

    inline double user_len1() const { return user_len1_; }

    inline double user_len2() const { return user_len2_; }

    inline void set_user_len1(double v) { user_len1_ = v; }

    inline void set_user_len2(double v) { user_len2_ = v; }

    inline bool play_arpeggio() const { return play_arpeggio_; }

    inline void set_play_arpeggio(bool p) { play_arpeggio_ = p; }

    inline double stretch() const { return stretch_; }

    inline void set_stretch(double val) { stretch_ = val; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid property_id) const;

    struct LayoutData : public EngravingItem::LayoutData {
        // cache
        double top = 0.0;
        double bottom = 0.0;
        double mag_s = 0.0;
        double max_chord_pad = 0.0;
        double min_chord_x = 0.0;

        // out
        SymIdList symbols;
        RectF syms_b_box;
        double arpeggio_height = -1.0;
    };
    DECLARE_LAYOUTDATA_METHODS(Arpeggio)

protected:
    friend struct Factory;

    Arpeggio(DummyParentOr<Chord> parent, ElementType type = ElementType::ARPEGGIO);
    Arpeggio(ElementType type, const Arpeggio &a);

private:
    ArpeggioType arpeggio_type_ = ArpeggioType::NORMAL;
    double user_len1_ = 0.0;
    double user_len2_ = 0.0;

    int span_ = 1; // how many voices the arpeggio spans
    bool play_arpeggio_ = true;

    double stretch_ = 1.0;
};

inline Arpeggio *to_arpeggio(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_arpeggio() || e->is_chord_bracket());
    return static_cast<Arpeggio *>(e);
}

inline const Arpeggio *to_arpeggio(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_arpeggio() || e->is_chord_bracket());
    return static_cast<const Arpeggio *>(e);
}
} // namespace mu::engraving
