module;
#include <loia/macros/assert.h>

#include "engraving/macros.h"

export module engrave.engraving.dom:leaf_a;

import loia;
import muse.global;
import muse.draw;
import muse.mpe;
import engrave.engraving.types;
import :infra;
import :base;
import :mid;

// --- src/engraving/dom/ambitus.h ---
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

export namespace mu::engraving {
struct Factory;

struct Ambitus final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::AMBITUS)

public:
    ~Ambitus();

    inline void clear_dom_links_for_rollback() noexcept {
        top_accidental_ = {};
        bottom_accidental_ = {};
        EngravingItem::clear_dom_links_for_rollback();
    }

    static constexpr NoteHeadGroup noteheadgroup_default = NoteHeadGroup::HEAD_NORMAL;
    static constexpr NoteHeadType noteheadtype_default = NoteHeadType::HEAD_AUTO;
    static constexpr DirectionH direction_default = DirectionH::AUTO;
    static constexpr bool hasline_default = true;
    static constexpr Spatium linewidth_default = 0.12_sp;
    static constexpr Spatium lineoffset_default = 0.8_sp; // the distance between notehead and line

    double mag_impl() const;

    void init_from(Ambitus *a);

    // getters and setters
    inline NoteHeadGroup note_head_group() const { return note_head_group_; }

    inline NoteHeadType note_head_type() const { return note_head_type_; }

    inline DirectionH direction() const { return direction_; }

    inline bool has_line() const { return has_line_; }

    inline Spatium line_width() const { return line_width_; }

    inline int top_octave() const { return (top_pitch_ / ::mu::engraving::pitch_delta_octave) - 1; }

    inline int bottom_octave() const { return (bottom_pitch_ / ::mu::engraving::pitch_delta_octave) - 1; }

    inline int top_pitch() const { return top_pitch_; }

    inline int bottom_pitch() const { return bottom_pitch_; }

    inline int top_tpc() const { return top_tpc_; }

    inline int bottom_tpc() const { return bottom_tpc_; }

    Accidental *top_accidental() const;

    Accidental *bottom_accidental() const;

    inline AccidentalId top_accidental_id() const noexcept { return top_accidental_; }

    inline AccidentalId bottom_accidental_id() const noexcept { return bottom_accidental_; }

    inline void set_note_head_group(NoteHeadGroup val) { note_head_group_ = val; }

    inline void set_note_head_type(NoteHeadType val) { note_head_type_ = val; }

    inline void set_direction(DirectionH val) { direction_ = val; }

    inline void set_has_line(bool val) { has_line_ = val; }

    inline void set_line_width(Spatium val) { line_width_ = val; }

    void set_top_pitch(int val, bool apply_logic = true);
    void set_bottom_pitch(int val, bool apply_logic = true);
    void set_top_tpc(int val, bool apply_logic = true);
    void set_bottom_tpc(int val, bool apply_logic = true);

    // some utility functions
    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    SymId note_head() const;
    double head_width() const;

    // re-implemented virtual functions
    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);
    void set_track_impl(track_idx_t val);

    void remove_impl(EngravingItem *);

    // properties
    PropertyValue get_property_impl(Pid) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;

    static AccidentalType accidental_type(int tpc, Key key);
    static int staff_line(int tpc, int pitch, ClefType clf);

    struct LayoutData : public EngravingItem::LayoutData {
        PointF top_pos;    // position of top note symbol
        PointF bottom_pos; // position of bottom note symbol
        LineF line;        // the drawn line
    };
    DECLARE_LAYOUTDATA_METHODS(Ambitus)

private:

    friend struct CheckpointAccess;
    friend struct Factory;
    friend struct CloneDispatch;
    Ambitus(DummyParentOr<Segment> parent);
    Ambitus(const Ambitus &a);

    void normalize();

    struct Ranges {
        int top_tpc = Tpc::TPC_INVALID;
        int bottom_tpc = Tpc::TPC_INVALID;
        int top_pitch = ::mu::engraving::invalid_pitch;
        int bottom_pitch = ::mu::engraving::max_pitch + 1;
    };

    Ranges estimate_ranges() const; // scan staff up to next section break and update range pitches

    NoteHeadGroup note_head_group_ = ::mu::engraving::Ambitus::noteheadgroup_default;
    NoteHeadType note_head_type_ = ::mu::engraving::Ambitus::noteheadtype_default;
    DirectionH direction_ = ::mu::engraving::Ambitus::direction_default;
    bool has_line_ = ::mu::engraving::Ambitus::hasline_default;
    Spatium line_width_;
    AccidentalId top_accidental_{};
    AccidentalId bottom_accidental_{};
    int top_pitch_ = ::mu::engraving::invalid_pitch, bottom_pitch_ = ::mu::engraving::invalid_pitch;
    int top_tpc_ = Tpc::TPC_INVALID, bottom_tpc_ = Tpc::TPC_INVALID;
};

inline Ambitus *to_ambitus(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_ambitus());
    return static_cast<Ambitus *>(e);
}

inline const Ambitus *to_ambitus(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_ambitus());
    return static_cast<const Ambitus *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/deadslapped.h ---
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

export namespace mu::engraving {
//---------------------------------------------------------
//    @@ DeadSlapped
///     This class implements a dead slapped element.
//---------------------------------------------------------

struct DeadSlapped : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::DEAD_SLAPPED)

public:

    inline ~DeadSlapped() {}

    struct LayoutData : public EngravingItem::LayoutData {
        muse::draw::PainterPath path1;
        muse::draw::PainterPath path2;
    };
    DECLARE_LAYOUTDATA_METHODS(DeadSlapped)

private:

    friend struct Factory;

    DeadSlapped(Rest *parent);
};

inline DeadSlapped *to_dead_slapped(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_dead_slapped());
    return static_cast<DeadSlapped *>(e);
}

inline const DeadSlapped *to_dead_slapped(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_dead_slapped());
    return static_cast<const DeadSlapped *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/expression.h ---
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

export namespace mu::engraving {
struct Dynamic;
struct StaffText;

struct Expression final : TextBase {
private:
    M_PROPERTY(bool, snap_to_dynamics, set_snap_to_dynamics)
    DECLARE_CLASSOF(ElementType::EXPRESSION)

public:
    Expression(DummyParentOr<Segment> parent);
    Expression(const Expression &expression);

    struct LayoutData : TextBase::LayoutData {
        loia::Optional<PlacementV> voice_placement;
    };
    DECLARE_LAYOUTDATA_METHODS(Expression)

    inline PlacementV placement_impl() const {
        const auto *ld = ldata();
        return is_layout_data_current() && ld->voice_placement ? *ld->voice_placement : directed_placement();
    }

    inline Segment *segment() const { return to_segment(ownership_parent()); }

    PropertyValue property_default_impl(Pid id) const;

    double compute_dynamic_expression_distance(const Dynamic *snapped_dyn) const;

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);
    void map_properties_from_old_expressions(StaffText *staff_text);

    Dynamic *snapped_dynamic() const;

    void reset_impl();
};

inline Expression *to_expression(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_expression());
    return static_cast<Expression *>(e);
}

inline const Expression *to_expression(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_expression());
    return static_cast<const Expression *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/gradualtempochange.h ---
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

export namespace mu::engraving {
struct TempoText;

struct GradualTempoChange : TextLineBase {
private:
    DECLARE_CLASSOF(ElementType::GRADUAL_TEMPO_CHANGE)

public:
    GradualTempoChange(DummyParentOr<EngravingItem> parent);

    GradualTempoChangeType tempo_change_type() const;
    ChangeMethod easing_method() const;
    void set_tempo_change_type(const GradualTempoChangeType type);

    double tempo_change_factor() const;

    PropertyValue get_property_impl(Pid id) const;
    bool set_property_impl(Pid id, const PropertyValue &val);
    PropertyValue property_default_impl(Pid property_id) const;
    Sid get_property_style_impl(Pid id) const;

    inline bool snap_to_item_after() const { return snap_to_item_after_; }

    inline void set_snap_to_item_after(bool v) { snap_to_item_after_ = v; }

    bool adjust_for_rehearsal_mark(bool start) const;
    PointF line_pos_impl(Grip grip, System **system) const;

    SnapNode find_element_to_snap_before(const System *sys) const;
    TempoText *find_element_to_snap_after(const TextLineBaseSegmentData &seg) const;

private:
    GradualTempoChangeType tempo_change_type_ = GradualTempoChangeType::UNDEFINED;
    ChangeMethod tempo_easing_method_ = ChangeMethod::NORMAL;
    loia::Optional<float> tempo_change_factor_;

    bool snap_to_item_after_ = true;

    bool align_right_of_rehearsal_mark_ = true;
};

inline GradualTempoChange *to_gradual_tempo_change(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_gradual_tempo_change());
    return static_cast<GradualTempoChange *>(e);
}

inline const GradualTempoChange *to_gradual_tempo_change(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_gradual_tempo_change());
    return static_cast<const GradualTempoChange *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/hammeronpulloff.h ---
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

export namespace mu::engraving {
struct HammerOnPullOff final : Slur {
private:
    DECLARE_CLASSOF(ElementType::HAMMER_ON_PULL_OFF)

public:
    friend struct Factory;

    HammerOnPullOff(DummyParentOr<EngravingItem> parent);
    HammerOnPullOff(const HammerOnPullOff &);

    void update_hopo_text(SlurTieSegmentData &seg);

private:
    struct HopoTextRegion {
        Chord *start_chord = nullptr;
        Chord *end_chord = nullptr;
        bool is_hammer_on = true;
        bool is_valid = true;
    };

    loia::Vec<HopoTextRegion> compute_hopo_text_regions(Chord *start_chord, Chord *end_chord) const;
    void resolve_start_end_notes(Note **start_note, Note **end_note, Chord *start_chord, Chord *end_chord, bool is_tab_staff) const;
};

inline HammerOnPullOff *to_hammer_on_pull_off(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_hammer_on_pull_off());
    return static_cast<HammerOnPullOff *>(e);
}

inline const HammerOnPullOff *to_hammer_on_pull_off(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_hammer_on_pull_off());
    return static_cast<const HammerOnPullOff *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/harmonicmark.h ---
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

export namespace mu::engraving {
struct HarmonicMark final : ChordTextLineBase {
private:
    DECLARE_CLASSOF(ElementType::HARMONIC_MARK)

public:
    HarmonicMark(DummyParentOr<EngravingItem> parent);

    PropertyValue property_default_impl(Pid property_id) const;
    Sid get_property_style_impl(Pid) const;
    bool set_property_impl(Pid property_id, const PropertyValue &value);

private:

    loia::String text_;
};

inline HarmonicMark *to_harmonic_mark(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_harmonic_mark());
    return static_cast<HarmonicMark *>(e);
}

inline const HarmonicMark *to_harmonic_mark(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_harmonic_mark());
    return static_cast<const HarmonicMark *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/letring.h ---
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

export namespace mu::engraving {
struct LetRing final : ChordTextLineBase {
private:
    DECLARE_CLASSOF(ElementType::LET_RING)

public:
    LetRing(DummyParentOr<EngravingItem> parent);

    PropertyValue property_default_impl(Pid property_id) const;
    Sid get_property_style_impl(Pid) const;
};

inline LetRing *to_let_ring(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_let_ring());
    return static_cast<LetRing *>(e);
}

inline const LetRing *to_let_ring(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_let_ring());
    return static_cast<const LetRing *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/ornament.h ---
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

export namespace mu::engraving {
struct AccidentalState;

struct Ornament final : Articulation {
private:
    DECLARE_CLASSOF(ElementType::ORNAMENT)

public:
    Ornament(DummyParentOr<ChordRest> parent);

    Ornament(const Ornament &o);
    ~Ornament();

    inline void clear_dom_links_for_rollback() noexcept {
        cue_note_chord_ = {};
        notes_above_and_below_ = {};
        accidentals_above_and_below_ = {};
        trill_old_compat_accidental_ = {};
        EngravingItem::clear_dom_links_for_rollback();
    }

    static SymId from_trill_type(TrillType trill_type);

    PropertyValue get_property_impl(Pid property_id) const;
    Sid get_property_style_impl(Pid property_id) const;
    PropertyValue property_default_impl(Pid id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);

    bool has_interval_above() const;
    bool has_interval_below() const;
    bool has_full_interval_choice() const;
    bool show_cue_note();

    void compute_notes_above_and_below(AccidentalState *acc_state);

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

    void remove_impl(EngravingItem *e);

    inline Chord *cue_note_chord() const noexcept { return resolve_dom_handle(score_, cue_note_chord_); }

    inline ChordId cue_note_chord_id() const noexcept { return cue_note_chord_; }

    void set_cue_note_chord(Chord *c);

    void set_note_above(Note *n);

    inline DomHandleRange<Accidental> accidentals_above_and_below() const noexcept {
        return DomHandleRange<Accidental>(
            score(), loia::Span<const AccidentalId>(accidentals_above_and_below_.data(), accidentals_above_and_below_.size()));
    }

    inline Accidental *accidental_above() const noexcept { return resolve_dom_handle(score_, accidentals_above_and_below_[0]); }

    inline Accidental *accidental_below() const noexcept { return resolve_dom_handle(score_, accidentals_above_and_below_[1]); }

    void set_accidental_above(Accidental *a);

    void set_accidental_below(Accidental *a);

    void set_trill_old_compat_accidental(Accidental *a);

    inline Note *note_above() const noexcept { return resolve_dom_handle(score_, notes_above_and_below_[0]); }

    inline Note *note_below() const noexcept { return resolve_dom_handle(score_, notes_above_and_below_[1]); }

    void set_track_impl(track_idx_t val);

    inline void set_show_cue_note(AutoOnOff show) { show_cue_note_ = show; }

private:
    void update_accidentals_above_and_below();
    void update_cue_note();
    void map_old_trill_accidental(Note *note, const Note *main_note);
    void manage_accidental_visibility_rules(Note *note);

private:
    M_PROPERTY(OrnamentInterval, interval_above, set_interval_above)
    M_PROPERTY(OrnamentInterval, interval_below, set_interval_below)
    M_PROPERTY(OrnamentShowAccidental, show_accidental, set_show_accidental)
    M_PROPERTY(bool, start_on_upper_note, set_start_on_upper_note)

    loia::Array<NoteId, 2> notes_above_and_below_{}; // [0] = above, [1] = below

    loia::Array<AccidentalId, 2> accidentals_above_and_below_{}; // [0] = above, [1] = below

    ChordId cue_note_chord_{};
    AutoOnOff show_cue_note_ = AutoOnOff::AUTO;

    AccidentalId trill_old_compat_accidental_{}; // used temporarily to map old (i.e. pre-4.1) trill accidentals
};

inline Ornament *to_ornament(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_ornament());
    return static_cast<Ornament *>(e);
}

inline const Ornament *to_ornament(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_ornament());
    return static_cast<const Ornament *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/page.h ---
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

export namespace mu::engraving {
struct Factory;
struct System;
struct Text;
struct Measure;
struct RangeLock;

struct Score;
struct MeasureBase;

//---------------------------------------------------------
//   @@ Page
//   @P pagenumber int (read only)
//---------------------------------------------------------

struct Page final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::PAGE)

public:
    ~Page();

    inline void clear_dom_links_for_rollback() noexcept {
        header_texts_.fill(nullptr);
        footer_texts_.fill(nullptr);
        systems_.clear();
        EngravingItem::clear_dom_links_for_rollback();
    }

    //! A page is owned by its score. This overload hides EngravingItem::setOwnershipParent,
    //! so that no other parent can be set by accident.
    void set_ownership_parent(Score *score);

    EngravingItem *layout_parent_impl() const;

    inline const loia::Vec<System *> &systems() const { return systems_; }

    inline loia::Vec<System *> &systems() { return systems_; }

    inline System *system(loia::usize idx) { return systems_[idx]; }

    inline const System *system(loia::usize idx) const {
        if (idx >= systems_.size()) {
            loia::panic("Page::system");
        }
        return systems_[idx];
    }

    MeasureBase *first_measure_base() const;
    MeasureBase *last_measure_base() const;

    void append_system(System *s);

    inline page_idx_t page_number() const { return page_number_; }

    inline void set_page_number(page_idx_t n) { page_number_ = n; }

    int get_display_page_number() const;
    bool is_odd() const;
    double tm() const; // margins in pixel
    double bm() const;
    double lm() const;
    double rm() const;

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

    loia::Vec<EngravingItem *> items(const RectF &r);

    inline PointF page_pos_impl() const { return PointF(); } ///< position in page coordinates

    loia::Vec<EngravingItem *> elements() const; ///< list of visible elements
    RectF tbbox() const;                         // tight bounding box, excluding white space
    Fraction end_tick() const;
    Measure *first_measure() const;

    inline Text *header_text(int index) const {
        if (index < 0 || static_cast<loia::usize>(index) >= header_texts_.size()) {
            loia::panic("Page::header_text");
        }
        return header_texts_[static_cast<loia::usize>(index)];
    }

    inline Text *footer_text(int index) const {
        if (index < 0 || static_cast<loia::usize>(index) >= footer_texts_.size()) {
            loia::panic("Page::footer_text");
        }
        return footer_texts_[static_cast<loia::usize>(index)];
    }

    inline void set_header_text(int index, Text *t) {
        if (index < 0 || static_cast<loia::usize>(index) >= header_texts_.size()) {
            loia::panic("Page::set_header_text");
        }
        header_texts_[static_cast<loia::usize>(index)] = t;
    }

    inline void set_footer_text(int index, Text *t) {
        if (index < 0 || static_cast<loia::usize>(index) >= footer_texts_.size()) {
            loia::panic("Page::set_footer_text");
        }
        footer_texts_[static_cast<loia::usize>(index)] = t;
    }

    const RangeLock *page_lock() const;

private:
    friend struct Factory;
    Page(Score *parent);

    loia::Vec<System *> systems_;
    page_idx_t page_number_ = 0;

    loia::Array<Text *, ::mu::engraving::max_headers> header_texts_{};
    loia::Array<Text *, ::mu::engraving::max_footers> footer_texts_{};
};

inline Page *to_page(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_page());
    return static_cast<Page *>(e);
}

inline const Page *to_page(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_page());
    return static_cast<const Page *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/rangelock.h ---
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

export namespace mu::engraving {
struct Score;

struct RangeLock {
    RangeLock() noexcept = default;
    RangeLock(MeasureBase *start, MeasureBase *end);
    RangeLock(const RangeLock &) noexcept = default;
    RangeLock &operator=(const RangeLock &) noexcept = default;
    RangeLock(RangeLock &&) noexcept = default;
    RangeLock &operator=(RangeLock &&) noexcept = default;
    ~RangeLock() noexcept = default;

    bool operator==(const RangeLock &) const noexcept = default;

    MeasureBase *start_mb() const noexcept;

    MeasureBase *end_mb() const noexcept;

    inline MeasureBaseId start_mb_id() const noexcept { return start_mb_; }

    inline MeasureBaseId end_mb_id() const noexcept { return end_mb_; }

    inline const Score *score() const noexcept { return score_; }

    bool contains(const MeasureBase *mb) const;

private:
    const Score *score_ = nullptr;
    MeasureBaseId start_mb_{};
    MeasureBaseId end_mb_{};
};

struct RangeLocks {
    struct Ordering {
        const Score *score = nullptr;

        bool operator()(MeasureBaseId a, MeasureBaseId b) const noexcept;
    };

    inline explicit RangeLocks(const Score *score = nullptr) noexcept : range_locks_(Ordering{score}) {}

    void add(const RangeLock &lock);
    void remove(const RangeLock &lock);

    void remove_lock_starting_at(const MeasureBase *mb);

    inline void clear() { range_locks_.clear(); }

    const RangeLock *lock_starting_at(const MeasureBase *mb) const;
    const RangeLock *lock_containing(const MeasureBase *mb) const;
    loia::Vec<RangeLock> locks_contained_in_range(const MeasureBase *start, const MeasureBase *end) const;

    loia::Vec<RangeLock> all_locks() const;

    inline const loia::BTreeMap<MeasureBaseId, RangeLock, Ordering> &entries() const { return range_locks_; }

private:
    friend struct CheckpointAccess;
#ifndef NDEBUG
    void sanity_check();
    void dump() const;
#endif

    loia::BTreeMap<MeasureBaseId, RangeLock, Ordering> range_locks_;
};
} // namespace mu::engraving

// --- src/engraving/dom/rehearsalmark.h ---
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

export namespace mu::engraving {
//---------------------------------------------------------
//   @@ RehearsalMark
//---------------------------------------------------------

struct RehearsalMark final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::REHEARSAL_MARK)

public:
    enum class Type : unsigned char { MAIN = 0, ADDITIONAL };

    RehearsalMark(DummyParentOr<Segment> parent);

    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    PropertyValue property_default_impl(Pid id) const;

    void set_type(Type type);

    inline Type type() const { return type_; }

    void style_changed_impl();

private:
    void apply_type_style();

    Type type_ = Type::MAIN;
};

inline RehearsalMark *to_rehearsal_mark(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_rehearsal_mark());
    return static_cast<RehearsalMark *>(e);
}

inline const RehearsalMark *to_rehearsal_mark(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_rehearsal_mark());
    return static_cast<const RehearsalMark *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/spacer.h ---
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

export namespace mu::engraving {
struct Factory;

//---------------------------------------------------------
//   SpacerType
//---------------------------------------------------------

enum class SpacerType : char { UP, DOWN, FIXED };

//-------------------------------------------------------------------
//   @@ Spacer
///    Vertical spacer element to adjust the distance of staves.
//-------------------------------------------------------------------

struct Spacer final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::SPACER)

public:

    inline Measure *measure() const { return to_measure(ownership_parent()); }

    inline SpacerType spacer_type() const { return spacer_type_; }

    inline void set_spacer_type(SpacerType t) { spacer_type_ = t; }

    void set_gap(Spatium sp);

    inline Spatium gap() const { return gap_; }

    inline double absolute_gap() const { return absolute_from_spatium(gap_); }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;
    void trigger_layout_impl() const;

    struct LayoutData : public EngravingItem::LayoutData {
        PainterPath path;
    };
    DECLARE_LAYOUTDATA_METHODS(Spacer)

private:

    friend struct CheckpointAccess;
    friend struct CloneDispatch;
    friend struct Factory;
    Spacer(DummyParentOr<Measure> parent);
    Spacer(const Spacer &);

    SpacerType spacer_type_ = SpacerType::UP;
    Spatium gap_;
};

inline Spacer *to_spacer(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_spacer());
    return static_cast<Spacer *>(e);
}

inline const Spacer *to_spacer(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_spacer());
    return static_cast<const Spacer *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/system.h ---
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

/**
 \file
 Definition of classes SysStaff and System
*/

export namespace mu::engraving {
struct Box;
struct EngravingFont;
struct InstrumentName;
struct Measure;
struct MeasureBase;
struct Page;
struct Spanner;

///  One staff in a System.

struct SysStaff {
    inline SysStaff() {}

    ~SysStaff();

    inline const loia::FlatMap<InstrumentNameRole, InstrumentName *> &instrument_names() const { return instrument_names_; }

    InstrumentName *name(InstrumentNameRole role) const;
    void add_instrument_name(InstrumentName *n);
    void remove_instrument_name(InstrumentNameRole role);

    inline const RectF &bbox() const { return bbox_; }

    inline RectF &bbox() { return bbox_; }

    inline void setbbox(const RectF &r) { bbox_ = r; }

    inline void setbbox(double x, double y, double w, double h) { bbox_.set_rect(x, y, w, h); }

    inline double y() const { return bbox_.y() + y_off_; }

    inline void set_y_off(double offset) { y_off_ = offset; }

    inline double y_offset() const { return y_off_; }

    double y_bottom() const;

    void save_layout();
    void restore_layout();

    inline double continuous_dist() const { return continuous_dist_; }

    inline void set_continuous_dist(double val) { continuous_dist_ = val; }

    inline bool show() const { return show_; }

    inline void set_show(bool v) { show_ = v; }

    inline const Skyline &skyline() const { return skyline_; }

    inline Skyline &skyline() { return skyline_; }

private:
    loia::FlatMap<InstrumentNameRole, InstrumentName *> instrument_names_;

    RectF bbox_; // Bbox of StaffLines.
    Skyline skyline_;
    double y_off_ = 0.0;            // offset of top staff line within bbox
    double y_pos_ = 0.0;            // y position of bbox after System::layout2
    double height_ = 0.0;           // height of bbox after System::layout2
    double continuous_dist_ = -1.0; // distance for continuous mode
    bool show_ = true;              // derived from Staff or false if empty
                                    // staff is hidden
};

///    One row of measures for all instruments;
///    a complete piece of the timeline.

struct System final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::SYSTEM)

public:
    ~System();

    inline void clear_dom_links_for_rollback() noexcept {
        page_ = nullptr;
        segment_refs_.clear();
        ml_.clear();
        EngravingItem::clear_dom_links_for_rollback();
    }

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);
    void change_impl(EngravingItem *o, EngravingItem *n);

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

    void append_measure(MeasureBase *);
    void remove_measure(MeasureBase *);
    void remove_last_measure();

    //! The page this system is currently laid out on; null if not placed.
    inline Page *page() const { return page_; }

    inline void set_page(Page *p) { page_ = p; }

    EngravingItem *layout_parent_impl() const;

    //! A system is owned by its score; a page merely places it, see setPage().
    //! This overload hides EngravingItem::setOwnershipParent, so that no other
    //! parent can be set by accident.
    void set_ownership_parent(Score *score);

    void clear(); ///< Clear measure list.

    inline loia::Vec<SysStaff *> &staves() { return staves_; }

    inline const loia::Vec<SysStaff *> &staves() const { return staves_; }

    double staff_ypage(staff_idx_t staff_idx) const;
    double staff_canvas_ypage(staff_idx_t staff_idx) const;
    SysStaff *staff(loia::usize staff_idx) const;

    bool page_break() const;

    SysStaff *insert_staff(int);
    void remove_staff(int);
    void adjust_staves_number(loia::usize nstaves);

    staff_idx_t search_staff(double y, staff_idx_t preferred_staff = muse::nidx, double spacing_factor = 0.5) const;
    Fraction snap(const Fraction &tick, const PointF p) const;
    Fraction snap_note(const Fraction &tick, const PointF p, int staff) const;

    inline const loia::Vec<MeasureBase *> &measures() const { return ml_; }

    inline loia::Vec<MeasureBase *> &measures() { return ml_; }

    inline MeasureBase *measure(int idx) { return ml_[idx]; }

    inline MeasureBase *first() const { return ml_.front(); }

    inline MeasureBase *last() const { return ml_.back(); }

    Measure *first_measure() const;
    Measure *last_measure() const;
    Fraction end_tick() const;

    MeasureBase *next_measure(const MeasureBase *) const;

    inline double left_margin() const { return left_margin_; }

    inline void set_left_margin(double val) { left_margin_ = val; }

    inline double system_height() const { return system_height_; }

    inline void set_system_height(double h) { system_height_ = h; }

    Box *vbox() const;

    struct BracketData {
        BracketData() noexcept = default;
        BracketData(BracketData &&) noexcept = default;
        BracketData &operator=(BracketData &&) noexcept = default;
        ~BracketData() noexcept = default;

        BracketItem *bi = nullptr;
        Measure *measure = nullptr;
        loia::usize first_staff = 0;
        loia::usize last_staff = 0;
        InstrumentNameType label_type = InstrumentNameType::LONG;
        SymId brace_symbol = SymId::NO_SYM;
        SymId layout_brace_symbol = SymId::NO_SYM;
        double magx = 1.0;
        double bracket_height = 0.0;
        double bracket_width = 0.0;
        muse::draw::PainterPath path;
        Shape shape;
        Shape mask;
        RectF bbox;
        PointF pos;
        PointF text_rel_pos;
        Color color;
        int z = default_z(ElementType::BRACKET);
        track_idx_t track = muse::nidx;
        bool visible = true;
        bool has_bracket_height = false;
        OwnedPtr<Text> text;

        inline BracketType bracket_type() const { return bi->bracket_type(); }

        inline loia::usize column() const { return bi->column(); }

        inline loia::usize span() const { return bi->bracket_span(); }

        Fraction tick() const;
        double spatium(const Score *score) const;
        void set_staff_span(const System *system, const MStyle &style, loia::usize a, loia::usize b);
        void sync_text_pos() const;

        inline bool intersects(const BracketData &other) const noexcept {
            return first_staff <= other.last_staff && last_staff >= other.first_staff;
        }

        inline bool contains(staff_idx_t staff_idx) const noexcept { return staff_idx >= first_staff && staff_idx <= last_staff; }
    };

    struct SystemDividerLayout {
        SystemDividerType divider_type = SystemDividerType::LEFT;
        SymId sym = SymId::SYSTEM_DIVIDER;
        EngravingFont *score_font = nullptr;
        double symbols_size = 1.0;
        double sym_angle = 0.0;
        PointF pos;
        PointF offset;
        RectF bbox;
        Color color;
        int z = default_z(ElementType::SYSTEM_DIVIDER);
        track_idx_t track = muse::nidx;
        bool visible = true;

        inline PointF effective_pos() const noexcept { return pos + offset; }
    };

    inline const loia::Vec<BracketData> &brackets() const { return brackets_; }

    inline loia::Vec<BracketData> &brackets() { return brackets_; }

    struct SpannerSegmentRef {
        Spanner *spanner = nullptr;
        loia::u32 seg_idx = 0;
        ElementType seg_type = ElementType::INVALID;

        bool operator==(const SpannerSegmentRef &) const noexcept = default;
    };

    inline const loia::Vec<SpannerSegmentRef> &segment_refs() const {
        static const loia::Vec<SpannerSegmentRef> empty;
        return is_layout_data_current() ? segment_refs_ : empty;
    }

    void add_segment_ref(Spanner *spanner, loia::u32 seg_idx, ElementType seg_type = ElementType::INVALID);
    void remove_segment_ref(Spanner *spanner, loia::u32 seg_idx, ElementType seg_type = ElementType::INVALID) noexcept;
    void remove_spanner_refs(Spanner *spanner) noexcept;
    void remove_spanner_refs(Spanner *spanner, ElementType seg_type) noexcept;
    void remap_segment_ref(Spanner *spanner, loia::u32 old_idx, loia::u32 new_idx, ElementType seg_type = ElementType::INVALID) noexcept;

    inline const SystemDividerLayout *system_divider_left() const { return system_divider_left_ ? &*system_divider_left_ : nullptr; }

    inline const SystemDividerLayout *system_divider_right() const { return system_divider_right_ ? &*system_divider_right_ : nullptr; }

    inline loia::Optional<SystemDividerLayout> &mut_system_divider_left() { return system_divider_left_; }

    inline loia::Optional<SystemDividerLayout> &mut_system_divider_right() { return system_divider_right_; }

    double min_top() const;
    double min_bottom() const;
    double spacer_distance(bool up) const;
    Spacer *up_spacer(staff_idx_t staff_idx, Spacer *prev_down_spacer) const;
    Spacer *down_spacer(staff_idx_t staff_idx) const;

    double first_note_rest_segment_x(bool leading = false) const;
    double ending_x_for_open_ended_lines() const;
    ChordRest *last_chord_rest(track_idx_t track) const;
    ChordRest *first_chord_rest(track_idx_t track) const;

    inline bool has_fixed_down_distance() const { return fixed_down_distance_; }

    inline void set_fixed_down_distance(bool val) const { fixed_down_distance_ = val; }

    staff_idx_t first_visible_staff() const;
    staff_idx_t next_visible_staff(staff_idx_t) const;
    staff_idx_t prev_visible_staff(staff_idx_t) const;
    staff_idx_t last_visible_staff() const;

    inline double distance() const { return distance_; }

    inline void set_distance(double d) { distance_ = d; }

    staff_idx_t first_sys_staff_of_part(const Part *part) const;
    staff_idx_t first_visible_sys_staff_of_part(const Part *part) const;
    staff_idx_t first_visible_sys_staff_with_instrument(const loia::String &instrument_id, staff_idx_t start_from);
    staff_idx_t last_sys_staff_of_part(const Part *part) const;
    staff_idx_t last_visible_sys_staff_of_part(const Part *part) const;
    loia::Vec<staff_idx_t> visible_staves_of_part(const Part *part) const;
    loia::Vec<Part *> visible_parts_of_group(staff_idx_t start, staff_idx_t end) const;

    loia::usize get_brackets_columns_count() const;

    void reset_shortest_longest_chord_rest();

    struct LayoutData : public EngravingItem::LayoutData {
    public:
        inline bool use_long_names() const { return use_long_names_; }

        inline void set_use_long_names(bool v) { use_long_names_ = v; }

        inline double instrument_name_offset() const { return instrument_name_offset_; }

        inline void set_instrument_name_offset(double v) { instrument_name_offset_ = v; }

        inline double first_column_width() const { return first_column_width_; }

        inline void set_first_column_width(double v) { first_column_width_ = v; }

        inline double second_column_width() const { return second_column_width_; }

        inline void set_second_column_width(double v) { second_column_width_ = v; }

        inline double total_names_width() const { return total_names_width_; }

        inline void set_total_names_width(double v) { total_names_width_ = v; }

        inline const loia::FlatMap<staff_idx_t, double> &group_brackets_width() const { return group_brackets_width_; }

        inline void set_group_brackets_width_at_staff_idx(staff_idx_t i, double w) { group_brackets_width_[i] = w; }

        inline double group_brackets_width_at_staff_idx(staff_idx_t i) const {
            return group_brackets_width_.count(i) ? group_brackets_width_.at(i) : 0.0;
        }

        inline void clear_group_brackets_width() { group_brackets_width_.clear(); }

        inline const loia::FlatMap<Part *, InstrumentName *> &parts_with_group_name() const { return parts_with_group_name_; }

        inline void add_part_with_group_names(Part *p, InstrumentName *n) { parts_with_group_name_.emplace(p, n); }

        inline void clear_parts_with_group_names() { parts_with_group_name_.clear(); }

    private:
        bool use_long_names_ = false;
        double instrument_name_offset_ = 0.0;

        double first_column_width_ = 0.0;
        double second_column_width_ = 0.0;
        double total_names_width_ = 0.0;

        loia::FlatMap<staff_idx_t, double> group_brackets_width_;

        loia::FlatMap<Part *, InstrumentName *> parts_with_group_name_;
    };
    DECLARE_LAYOUTDATA_METHODS(System)

private:
    friend struct Factory;

    System(Score *parent);

    staff_idx_t first_visible_sys_staff() const;
    staff_idx_t last_visible_sys_staff() const;

    staff_idx_t first_visible_staff_from(staff_idx_t start_staff_idx) const;

    Page *page_ = nullptr; // current layout placement; not owned, not copied

    loia::Optional<SystemDividerLayout> system_divider_left_; // to the next system
    loia::Optional<SystemDividerLayout> system_divider_right_;

    loia::Vec<MeasureBase *> ml_;
    loia::Vec<SysStaff *> staves_;
    loia::Vec<BracketData> brackets_;
    loia::Vec<SpannerSegmentRef> segment_refs_;

    double left_margin_ = 0.0; // left margin for instrument name, brackets etc.
    mutable bool fixed_down_distance_ = false;
    double distance_ = 0.0; // temp. variable used during layout
    double system_height_ = 0.0;
};

inline System *to_system(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_system());
    return static_cast<System *>(e);
}

inline const System *to_system(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_system());
    return static_cast<const System *>(e);
}

typedef loia::Vec<System *>::iterator iSystem;
typedef loia::Vec<System *>::const_iterator ciSystem;
} // namespace mu::engraving

// --- src/engraving/dom/tapping.h ---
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

export namespace mu::engraving {
struct TappingText;

struct TappingHalfSlurData {
    bool is_above = true;
    bool up = true;
    DirectionV slur_direction = DirectionV::AUTO;
    SlurStyleType style_type = SlurStyleType::SOLID;
    AutoOnOff mask_slur_tie = AutoOnOff::AUTO;
    PartialSpannerDirection partial_spanner_direction = PartialSpannerDirection::NONE;
    Slur::StemFloated stem_floated;
    Color color;
    int z = default_z(ElementType::TAPPING_HALF_SLUR);
    bool visible = true;
    bool autoplace = true;
    SlurTieSegmentData seg;
};

struct Tapping : Articulation {
private:
    DECLARE_CLASSOF(ElementType::TAPPING)

public:
    Tapping(const Tapping &);
    ~Tapping();

    AuthoredOverrideTable authored_overrides;

    inline bool is_user_modified_impl() const { return !authored_overrides.entries.empty(); }

    struct LayoutData : public Articulation::LayoutData {
        ~LayoutData();
        loia::Optional<TappingHalfSlurData> half_slur_above;
        loia::Optional<TappingHalfSlurData> half_slur_below;
        TappingText *tapping_text = nullptr;
    };
    DECLARE_LAYOUTDATA_METHODS(Tapping)

    inline TappingHand hand() const { return hand_; }

    inline void set_hand(TappingHand h) { hand_ = h; }

    inline TappingText *text() const { return is_layout_data_current() ? ldata()->tapping_text : nullptr; }

    inline void set_text(TappingText *text) { mutldata()->tapping_text = text; }

    inline const TappingHalfSlurData *half_slur_above() const {
        if (!is_layout_data_current()) return nullptr;
        const auto &opt = ldata()->half_slur_above;
        return opt ? &*opt : nullptr;
    }

    inline TappingHalfSlurData *mut_half_slur_above() {
        auto &opt = mutldata()->half_slur_above;
        return opt ? &*opt : nullptr;
    }

    inline const TappingHalfSlurData *half_slur_below() const {
        if (!is_layout_data_current()) return nullptr;
        const auto &opt = ldata()->half_slur_below;
        return opt ? &*opt : nullptr;
    }

    inline TappingHalfSlurData *mut_half_slur_below() {
        auto &opt = mutldata()->half_slur_below;
        return opt ? &*opt : nullptr;
    }

    LHTappingShowItems lh_show_items() const;

    void style_changed_impl();

    double mag_impl() const;

protected:
    friend struct mu::engraving::Factory;
    Tapping(DummyParentOr<ChordRest> parent);

private:
    TappingHand hand_ = TappingHand::INVALID;
};

inline Tapping *to_tapping(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_tapping());
    return static_cast<Tapping *>(e);
}

inline const Tapping *to_tapping(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_tapping());
    return static_cast<const Tapping *>(e);
}

struct TappingText final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::TAPPING_TEXT)

public:
    TappingText(Tapping *parent = nullptr);
    TappingText(const TappingText &t);

    inline Tapping *tapping() const { return to_tapping(ownership_parent()); }

    Color cur_color_impl() const;
};
} // namespace mu::engraving

// --- src/engraving/dom/tremolosinglechord.h ---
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

export namespace mu::engraving {
struct Chord;

struct TremoloSingleChord final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::TREMOLO_SINGLECHORD)

public:

    TremoloSingleChord &operator=(const TremoloSingleChord &) = delete;

    ~TremoloSingleChord();

    inline Chord *chord() const { return to_chord(ownership_parent()); }

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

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

    inline void set_play_tremolo(bool v) { play_tremolo_ = v; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid property_id) const;

    muse::draw::PainterPath base_path(double stretch = 0) const;

    inline const muse::draw::PainterPath &path() const { return path_; }

    inline void set_path(const muse::draw::PainterPath &p) { path_ = p; }

    void compute_shape();

private:
    friend struct CheckpointAccess;
    friend struct Factory;
    friend struct CloneDispatch;

    TremoloSingleChord(DummyParentOr<Chord> parent);
    TremoloSingleChord(const TremoloSingleChord &);

    TremoloType tremolo_type_ = TremoloType::INVALID_TREMOLO;
    TDuration duration_type_;
    muse::draw::PainterPath path_;
    bool play_tremolo_ = true;

    int lines_ = 0; // derived from _subtype
};
} // namespace mu::engraving

// --- src/engraving/dom/trill.h ---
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

export namespace mu::engraving {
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

// --- src/engraving/dom/tuplet.h ---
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

export namespace mu::engraving {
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

// --- src/engraving/dom/vibrato.h ---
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

export namespace mu::engraving {
struct Vibrato final : SLine {
private:
    DECLARE_CLASSOF(ElementType::VIBRATO)

public:
    struct LayoutData : public SLine::LayoutData {
        loia::Vec<SymbolLineSegmentData> segments;
        ~LayoutData() noexcept;
    };
    DECLARE_LAYOUTDATA_METHODS(Vibrato)

    Vibrato(DummyParentOr<EngravingItem> parent);
    ~Vibrato();

    PointF line_pos_impl(Grip grip, System **system) const;

    const loia::Vec<SymbolLineSegmentData> &vibrato_segments() const;
    SymbolLineSegmentData *vibrato_segment_at(loia::usize idx);
    const SymbolLineSegmentData *vibrato_segment_at(loia::usize idx) const;

    inline void set_vibrato_type(VibratoType tt) { vibrato_type_ = tt; }

    inline VibratoType vibrato_type() const { return vibrato_type_; }

    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

private:
    VibratoType vibrato_type_ = VibratoType::GUITAR_VIBRATO;
};

inline Vibrato *to_vibrato(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_vibrato());
    return static_cast<Vibrato *>(e);
}

inline const Vibrato *to_vibrato(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_vibrato());
    return static_cast<const Vibrato *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/whammybar.h ---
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

export namespace mu::engraving {
struct WhammyBar final : ChordTextLineBase {
private:
    DECLARE_CLASSOF(ElementType::WHAMMY_BAR)

public:
    WhammyBar(DummyParentOr<EngravingItem> parent);

    PropertyValue property_default_impl(Pid property_id) const;
    Sid get_property_style_impl(Pid) const;
};

inline WhammyBar *to_whammy_bar(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_whammy_bar());
    return static_cast<WhammyBar *>(e);
}

inline const WhammyBar *to_whammy_bar(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_whammy_bar());
    return static_cast<const WhammyBar *>(e);
}
} // namespace mu::engraving
