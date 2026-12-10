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
#include <loia/types.h>

#include "line.h"

namespace mu::engraving {
struct Accidental;

struct Trill final : SLine {
private:
    DECLARE_CLASSOF(ElementType::TRILL)

public:
    struct LayoutData : public SLine::LayoutData {
        loia::Vec<SymbolLineSegmentData> segments;
        ~LayoutData() noexcept;
    };
    DECLARE_LAYOUTDATA_METHODS(Trill)

    Trill(DummyParentOr<EngravingItem> parent);
    Trill(const Trill &t);
    ~Trill();

    inline void clear_dom_links_for_rollback() noexcept {
        ornament_ = {};
        accidental_ = {};
        cue_note_chord_ = {};
        Spanner::clear_dom_links_for_rollback();
    }

    EngravingItem *linked_clone_impl();

    void remove_impl(EngravingItem *);

    void set_track_impl(track_idx_t n);
    void set_score_impl(Score *s);
    void compute_start_element_impl();
    static PointF trill_line_pos(const SLine *line, Grip grip, System **system);
    PointF line_pos_impl(Grip grip, System **system) const;

    const loia::Vec<SymbolLineSegmentData> &trill_segments() const;
    SymbolLineSegmentData *trill_segment_at(loia::usize idx);
    const SymbolLineSegmentData *trill_segment_at(loia::usize idx) const;

    void set_trill_type(TrillType tt);

    inline TrillType trill_type() const { return trill_type_; }

    inline void set_ornament_style(OrnamentStyle val) { ornament_style_ = val; }

    inline OrnamentStyle ornament_style() const { return ornament_style_; }

    Accidental *accidental() const;

    void set_accidental(Accidental *a);

    Chord *cue_note_chord() const;

    void set_cue_note_chord(Chord *c);

    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    Ornament *ornament() const;

    inline OrnamentId ornament_id() const noexcept { return ornament_; }

    void set_ornament(Ornament *o);

    PlacementV placement_impl() const;

    void do_compute_end_element_impl();

private:
    TrillType trill_type_ = TrillType::TRILL_LINE;
    AccidentalId accidental_{};
    ChordId cue_note_chord_{};
    OrnamentStyle ornament_style_ = OrnamentStyle::DEFAULT; // for use in ornaments such as trill
    OrnamentId ornament_{};
};

inline Trill *to_trill(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_trill());
    return static_cast<Trill *>(e);
}

inline const Trill *to_trill(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_trill());
    return static_cast<const Trill *>(e);
}
} // namespace mu::engraving
