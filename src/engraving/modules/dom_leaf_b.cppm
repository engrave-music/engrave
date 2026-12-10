module;
#include <loia/macros/assert.h>

#include "engraving/macros.h"

export module engrave.engraving.dom:leaf_b;

import loia;
import muse.global;
import muse.draw;
import muse.mpe;
import engrave.engraving.types;
import :infra;
import :base;
import :mid;

// --- src/engraving/dom/bagpembell.h ---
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
using BagpipeNoteList = loia::Vec<int>;

//---------------------------------------------------------
//   BagpipeEmbellishmentInfo
//    name and notes for a BagpipeEmbellishment
//---------------------------------------------------------

struct BagpipeEmbellishmentInfo {
    const char *name = 0;
    loia::StrView notes;
};

//---------------------------------------------------------
//   BagpipeEmbellishmentInfo
//    name, staff line and pitch for a bagpipe note
//---------------------------------------------------------

struct BagpipeNoteInfo {
    loia::StrView name;
    int line = 0;
    int pitch = 0;
};

//---------------------------------------------------------
//   BagpipeEmbellishment
//    dummy element, used for drag&drop
//---------------------------------------------------------

struct BagpipeEmbellishment final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::BAGPIPE_EMBELLISHMENT)

public:
    inline BagpipeEmbellishment(DummyParentOr<EngravingItem> parent)
        : EngravingItem(ElementType::BAGPIPE_EMBELLISHMENT, parent), embel_type_(EmbellishmentType(0)) {}

    inline EmbellishmentType embel_type() const { return embel_type_; }

    inline void set_embel_type(EmbellishmentType val) { embel_type_ = val; }

    double mag_impl() const;

    static const BagpipeNoteInfo bagpipe_noteinfo_list[];
    BagpipeNoteList resolve_note_list() const;

    struct LayoutData : public EngravingItem::LayoutData {
        struct NoteData {
            PointF head_xy;
            LineF stem_line;
            PointF flag_xy;
            LineF ledger_line;
        };

        struct BeamData {
            double width = 0.0; // line width for beam
            double y = 0.0;
            double x1 = 0.0;
            double x2 = 0.0;
        };

        bool is_draw_beam = false;
        bool is_draw_flag = false;
        double spatium = 1.0;          // spatium
        SymId headsym = SymId::NO_SYM; // grace note head symbol
        SymId flagsym = SymId::NO_SYM; // grace note flag symbol
        double stem_line_w = 0.0;      // line width for stem
        loia::FlatMap<loia::usize /*note index*/, NoteData> notes_data;
        BeamData beam_data;
    };
    DECLARE_LAYOUTDATA_METHODS(BagpipeEmbellishment)

private:

    EmbellishmentType embel_type_;
};

inline BagpipeEmbellishment *to_bagpipe_embellishment(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_bagpipe_embellishment());
    return static_cast<BagpipeEmbellishment *>(e);
}

inline const BagpipeEmbellishment *to_bagpipe_embellishment(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_bagpipe_embellishment());
    return static_cast<const BagpipeEmbellishment *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/breath.h ---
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

struct BreathType {
    SymId id = SymId::NO_SYM;
    bool is_caesura = false;
    double pause = false;
};

//!    breathType() is index in symList

struct Breath final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::BREATH)

public:

    double mag_impl() const;

    inline void set_sym_id(SymId id) { sym_id_ = id; }

    inline SymId sym_id() const { return sym_id_; }

    inline double pause() const { return pause_; }

    inline void set_pause(double v) { pause_ = v; }

    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    bool is_caesura() const;

    static const loia::Vec<BreathType> breath_list;

private:

    friend struct Factory;
    Breath(DummyParentOr<Segment> parent);

    double pause_ = 0.0;
    SymId sym_id_ = SymId::BREATH_MARK_COMMA;
};

inline Breath *to_breath(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_breath());
    return static_cast<Breath *>(e);
}

inline const Breath *to_breath(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_breath());
    return static_cast<const Breath *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/dynamic.h ---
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
struct Expression;
struct Measure;
struct Segment;

struct Dyn {
    DynamicType type = DynamicType::OTHER;
    int velocity = -1; // associated midi velocity (0-127, -1 = none)
    int change_in_velocity = 0;
    bool accent = 0;            // if true add velocity to current chord velocity
    const char *text = nullptr; // utf8 text of dynamic
};

//-----------------------------------------------------------------------------
//   @@ Dynamic
///    dynamics marker; determines midi velocity
//
//   @P range  enum (Dynamic.STAFF, .PART, .SYSTEM)
//-----------------------------------------------------------------------------

struct Dynamic final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::DYNAMIC)

public:
    struct ChangeSpeedItem {
        DynamicSpeed speed = DynamicSpeed::NORMAL;
        const char *name = nullptr;
    };

    Dynamic(DummyParentOr<Segment> parent);
    Dynamic(const Dynamic &);

    struct LayoutData : TextBase::LayoutData {
        loia::Optional<PlacementV> voice_placement;
        HairpinId left_hairpin{};
        HairpinId right_hairpin{};
    };
    DECLARE_LAYOUTDATA_METHODS(Dynamic)

    inline PlacementV placement_impl() const {
        const auto *ld = ldata();
        return is_layout_data_current() && ld->voice_placement ? *ld->voice_placement : directed_placement();
    }

    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    inline Measure *measure() const { return (Measure *) ownership_parent()->ownership_parent(); }

    inline void set_dynamic_type(DynamicType val) { dynamic_type_ = val; }

    void set_dynamic_type(const loia::String &);

    inline DynamicType dynamic_type() const { return dynamic_type_; }

    void reset_impl();

    inline void set_velocity(int v) { velocity_ = v; }

    int velocity() const;

    int change_in_velocity() const;
    void set_change_in_velocity(int val);
    Fraction velocity_change_length(BeatsPerSecond tempo) const;
    bool is_velocity_change_available() const;

    inline DynamicSpeed vel_change_speed() const { return vel_change_speed_; }

    inline void set_vel_change_speed(DynamicSpeed val) { vel_change_speed_ = val; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;
    Sid get_property_style_impl(Pid) const;

    static loia::String dynamic_text(DynamicType t);

    inline bool has_custom_text() const { return dynamic_text(dynamic_type_) != xml_text(); }

    Expression *snapped_expression() const;
    SnapNode find_snap_before_hairpin_across_system_break() const;

    inline bool play_dynamic() const { return play_dynamic_; }

    inline void set_play_dynamic(bool v) { play_dynamic_ = v; }

    static int dynamic_velocity(DynamicType t);

    static inline const loia::Vec<Dyn> &dynamic_list() { return ::mu::engraving::Dynamic::dyn_list; }

    inline bool size_is_spatium_dependent_impl() const { return true; }

    Hairpin *left_hairpin() const;

    Hairpin *right_hairpin() const;

    HairpinId left_hairpin_id() const;

    HairpinId right_hairpin_id() const;

    bool has_left_grip() const;
    bool has_right_grip() const;

    inline void reset_left_drag_offset() { left_drag_offset_ = 0.0; }

    inline void reset_right_drag_offset() { right_drag_offset_ = 0.0; }

    inline double left_drag_offset() const { return left_drag_offset_; }

    inline double right_drag_offset() const { return right_drag_offset_; }

    void find_adjacent_hairpins();

    Shape sym_shape_with_cutouts_impl(SymId id) const;

    static Dyn dyn_info(DynamicType type);

private:

    M_PROPERTY(bool, avoid_bar_lines, set_avoid_bar_lines)
    M_PROPERTY(bool, center_on_notehead, set_center_on_notehead)

    loia::Pair<DynamicType, loia::String> parse_dynamic_text(const loia::String &) const;
    DynamicType dynamic_type_ = DynamicType::OTHER;
    bool play_dynamic_ = true;

    mutable PointF drag_offset_;
    int velocity_ = -1; // associated midi velocity 0-127

    int change_in_velocity_ = 128;
    DynamicSpeed vel_change_speed_ = DynamicSpeed::NORMAL;

    static const loia::Vec<Dyn> dyn_list;

    double left_drag_offset_ = 0.0;
    double right_drag_offset_ = 0.0;
};

inline Dynamic *to_dynamic(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_dynamic());
    return static_cast<Dynamic *>(e);
}

inline const Dynamic *to_dynamic(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_dynamic());
    return static_cast<const Dynamic *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/guitarbend.h ---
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
struct Note;
struct WhammyBar;

enum class GuitarBendType : unsigned char {
    BEND,
    PRE_BEND,
    GRACE_NOTE_BEND,
    SLIGHT_BEND,

    DIVE,
    PRE_DIVE,
    DIP,
    SCOOP,
};

enum class GuitarBendShowHoldLine : unsigned char {
    AUTO,
    SHOW,
    HIDE,
};

struct GuitarBendSegmentData : LineSegmentDataBase {
    PointF vertex_point;
    PointF vertex_point_off;
    muse::draw::PainterPath path;
    PolygonF arrow;
    loia::Optional<ValueTextData> bend_text;
};

struct GuitarBendHoldSegmentData : LineSegmentDataBase {
    static constexpr loia::u32 no_bend_segment = ~loia::u32{0};
    SymIdList sym_ids;
    double dash_length = 3.0;
    loia::u32 start_bend_seg_idx = no_bend_segment;
    loia::u32 end_bend_seg_idx = no_bend_segment;
};

struct GuitarBend final : SLine {
private:
    DECLARE_CLASSOF(ElementType::GUITAR_BEND)

    M_PROPERTY2(DirectionV, direction, set_direction, DirectionV::AUTO)
    M_PROPERTY2(int, bend_amount_in_quarter_tones, set_bend_amount_in_quarter_tones, 4)
    M_PROPERTY2(GuitarBendShowHoldLine, show_hold_line, set_show_hold_line, GuitarBendShowHoldLine::AUTO)
    M_PROPERTY2(float, start_time_factor, set_start_time_factor, 0.f)
    M_PROPERTY2(float, end_time_factor, set_end_time_factor, 1.f)

public:
    GuitarBend(EngravingObject *parent);
    GuitarBend(const GuitarBend &);
    ~GuitarBend();

    Note *start_note() const;
    Note *start_note_of_chain() const;

    Note *end_note() const;
    void change_bend_amount(int bend_amount, int start_bend_amount);
    void set_end_note_pitch(int pitch, int quarter_tone_offset);

    bool is_release_bend() const;
    bool is_full_release() const;
    bool angled_pre_bend() const;
    bool is_dive() const;
    bool is_full_release_dive() const;

    static void fix_notes_fretting_for_grace_bend(Note *grace, Note *main);
    static void fix_notes_fretting_for_standard_bend(Note *start_note, Note *end_note);
    static Note *create_end_note(Note *start_note, GuitarBendType bend_type = GuitarBendType::BEND);

    PropertyValue get_property_impl(Pid id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);
    PropertyValue property_default_impl(Pid id) const;

    static constexpr int slack_bend_amount = -33;
    // Semantic normalization suppresses the display text/geometry refresh.
    void compute_bend_amount(bool display = true);
    int tot_bend_amount_including_preceding_bends() const;
    void compute_bend_text();
    void compute_is_invalid_or_needs_warning();

    inline bool is_invalid() const { return is_invalid_; }

    inline bool is_borderline_unplayable() const { return is_borderline_unplayable_; }

    GuitarBend *overlapping_bend_or_dive() const;

    GuitarBend *find_preceding_bend() const;
    GuitarBend *find_following_pre_bend_or_dive() const;
    WhammyBar *find_overlapping_whammy_bar(Fraction start_tick, Fraction end_tick) const;

    void update_hold_line();

    inline bool has_hold_line() const { return is_layout_data_current() && ldata()->has_hold_line; }

    double line_width() const;
    double hold_line_width() const;

    const loia::Vec<GuitarBendSegmentData> &bend_segments() const;
    GuitarBendSegmentData *bend_segment_at(loia::usize idx);
    const GuitarBendSegmentData *bend_segment_at(loia::usize idx) const;
    GuitarBendSegmentData *front_bend_segment();
    const GuitarBendSegmentData *front_bend_segment() const;
    GuitarBendSegmentData *back_bend_segment();
    const GuitarBendSegmentData *back_bend_segment() const;

    const loia::Vec<GuitarBendHoldSegmentData> &hold_segments() const;
    GuitarBendHoldSegmentData *hold_segment_at(loia::usize idx);
    const GuitarBendHoldSegmentData *hold_segment_at(loia::usize idx) const;
    GuitarBendHoldSegmentData *front_hold_segment();
    const GuitarBendHoldSegmentData *front_hold_segment() const;
    GuitarBendHoldSegmentData *back_hold_segment();
    const GuitarBendHoldSegmentData *back_hold_segment() const;

    void move_hold_segment_to_system(loia::u32 seg_idx, System *s);
    void fixup_hold_segments(loia::u32 target_number);
    void erase_hold_segments();
    void detach_hold_segments();
    bool hold_either_end_visible() const;

    inline DirectionV dive_tab_pos() const { return dive_tab_pos_; }

    inline void set_dive_tab_pos(DirectionV v) { dive_tab_pos_ = v; }

    static void adapt_bends_from_tab_to_standard_staff(const Staff *staff);

    inline GuitarBendType bend_type() const { return bend_type_; }

    void set_bend_type(GuitarBendType t);

    inline VibratoType dip_vibrato_type() const { return dip_vibrato_type_; }

    inline void set_dip_vibrato_type(VibratoType v) { dip_vibrato_type_ = v; }

    inline bool is_slack() const { return is_slack_; }

    inline void set_is_slack(bool v) { is_slack_ = v; }

    inline loia::Optional<float> target_time_factor() const { return target_time_factor_; }

    void set_target_time_factor(float v);

    struct LayoutData : public SLine::LayoutData {
    public:
        loia::Vec<GuitarBendSegmentData> bend_segments;

        bool has_hold_line = false;
        Fraction hold_tick = Fraction(-1, 1);
        Fraction hold_ticks = Fraction(0, 1);
        Note *hold_start_note = nullptr;
        Note *hold_end_note = nullptr;
        Color hold_color;
        Spatium hold_line_width = 0.15_sp;
        LineType hold_line_style = LineType::DASHED;
        double hold_dash_line_len = 5.0;
        double hold_dash_gap_len = 5.0;
        bool hold_visible = true;
        bool hold_autoplace = true;
        int hold_z = -1;
        loia::Vec<GuitarBendHoldSegmentData> hold_segments;

        ~LayoutData() noexcept;

        inline bool up() const { return up_; }

        inline void set_up(bool v) { up_ = v; }

        inline bool is_inside() const { return is_inside_; }

        inline void set_is_inside(bool v) { is_inside_ = v; }

        inline const loia::String &bend_digit() const { return bend_digit_; }

        inline void set_bend_digit(const loia::String &s) { bend_digit_ = s; }

        inline const loia::FlatSet<int> &dive_levels() const { return dive_levels_; }

        inline void reset_dive_levels() { dive_levels_.clear(); }

        inline void set_dive_levels(const loia::FlatSet<int> &v) { dive_levels_ = v; }

        inline bool above_staff() const { return above_staff_; }

        inline void set_above_staff(bool v) { above_staff_ = v; }

    private:
        bool up_ = true;
        bool is_inside_ = false;
        loia::String bend_digit_;
        loia::FlatSet<int> dive_levels_;
        bool above_staff_ = false;
    };
    DECLARE_LAYOUTDATA_METHODS(GuitarBend)

private:
    GuitarBendType bend_type_ = GuitarBendType::BEND;
    bool is_invalid_ = false;
    bool is_borderline_unplayable_ = false;
    DirectionV dive_tab_pos_ = DirectionV::AUTO;
    VibratoType dip_vibrato_type_ = VibratoType::NONE;
    bool is_slack_ = false;
    loia::Optional<float> target_time_factor_;
};

inline GuitarBend *to_guitar_bend(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_guitar_bend());
    return static_cast<GuitarBend *>(e);
}

inline const GuitarBend *to_guitar_bend(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_guitar_bend());
    return static_cast<const GuitarBend *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/laissezvib.h ---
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
struct LaissezVib : Tie {
private:
    DECLARE_CLASSOF(ElementType::LAISSEZ_VIB);

public:
    LaissezVib(DummyParentOr<Note> parent);
    LaissezVib(const LaissezVib &);

    PropertyValue get_property_impl(Pid property_id) const;
    PropertyValue property_default_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);

    inline Spatium min_length() const { return min_length_; }

    inline void set_min_length(Spatium val) { min_length_ = val; }

    SymId sym_id() const;

    void set_end_note_impl(Note *note);
    void set_end_element_impl(EngravingItem *);

private:
    Spatium min_length_ = 2.0_sp;
};

inline LaissezVib *to_laissez_vib(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_laissez_vib());
    return static_cast<LaissezVib *>(e);
}

inline const LaissezVib *to_laissez_vib(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_laissez_vib());
    return static_cast<const LaissezVib *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/layoutbreak.h ---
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

constexpr bool breaks_coexist(LayoutBreakType a, LayoutBreakType b) {
    return (a == LayoutBreakType::PAGE && b == LayoutBreakType::SECTION) || (a == LayoutBreakType::SECTION && b == LayoutBreakType::PAGE);
}

//---------------------------------------------------------
//   @@ LayoutBreak
///    symbols for line break, page break etc.
//---------------------------------------------------------
struct LayoutBreak final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::LAYOUT_BREAK)

public:

    void set_ownership_parent(DummyParentOr<MeasureBase> parent);

    void set_layout_break_type(LayoutBreakType);

    inline LayoutBreakType layout_break_type() const { return layout_break_type_; }

    inline MeasureBase *measure() const { return (MeasureBase *) ownership_parent(); }

    inline double pause() const { return pause_; }

    inline void set_pause(double v) { pause_ = v; }

    inline bool start_with_long_names() const { return start_with_long_names_; }

    inline void set_start_with_long_names(bool v) { start_with_long_names_ = v; }

    inline bool start_with_measure_one() const { return start_with_measure_one_; }

    inline void set_start_with_measure_one(bool v) { start_with_measure_one_ = v; }

    inline bool first_system_indentation() const { return first_system_indentation_; }

    inline void set_first_system_indentation(bool v) { first_system_indentation_ = v; }

    inline bool show_courtesy() const { return show_courtesy_; }

    inline void set_show_courtesy(bool v) { show_courtesy_ = v; }

    inline bool is_page_break() const { return layout_break_type_ == LayoutBreakType::PAGE; }

    inline bool is_line_break() const { return layout_break_type_ == LayoutBreakType::LINE; }

    inline bool is_section_break() const { return layout_break_type_ == LayoutBreakType::SECTION; }

    inline bool is_no_break() const { return layout_break_type_ == LayoutBreakType::NOBREAK; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

private:

    friend struct CheckpointAccess;
    friend struct Factory;
    friend struct CloneDispatch;
    LayoutBreak(DummyParentOr<MeasureBase> parent);
    LayoutBreak(const LayoutBreak &);

    double pause_ = 0.0;
    bool start_with_long_names_ = false;
    bool start_with_measure_one_ = false;
    bool first_system_indentation_ = false;
    bool show_courtesy_ = false;
    LayoutBreakType layout_break_type_ = LayoutBreakType::NOBREAK;
};

inline LayoutBreak *to_layout_break(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_layout_break());
    return static_cast<LayoutBreak *>(e);
}

inline const LayoutBreak *to_layout_break(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_layout_break());
    return static_cast<const LayoutBreak *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/measurenumber.h ---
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
//   MeasureNumber
//---------------------------------------------------------

struct MeasureNumber : MeasureNumberBase {
private:
    DECLARE_CLASSOF(ElementType::MEASURE_NUMBER)

public:
    MeasureNumber(DummyParentOr<Measure> parent, TextStyleType tid = TextStyleType::MEASURE_NUMBER);
    MeasureNumber(const MeasureNumber &other);

    bool is_system_object_below_bottom_staff_impl() const;
};

inline MeasureNumber *to_measure_number(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_measure_number());
    return static_cast<MeasureNumber *>(e);
}

inline const MeasureNumber *to_measure_number(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_measure_number());
    return static_cast<const MeasureNumber *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/measurerepeat.h ---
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
struct Segment;

struct MeasureRepeat final : Rest {
private:
    DECLARE_CLASSOF(ElementType::MEASURE_REPEAT)

public:
    MeasureRepeat(DummyParentOr<Segment> parent);
    MeasureRepeat(const MeasureRepeat &);
    MeasureRepeat &operator=(const MeasureRepeat &) = delete;

    inline EngravingItem *linked_clone_impl() { return EngravingItem::linked_clone_impl(); }

    static constexpr int max_num_measures = 4;

    void set_num_measures(int n);

    inline int num_measures() const { return num_measures_; }

    inline void set_number_offset(const Spatium y) { number_offset_ = y; }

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

        inline void set_number_sym(int n) { number_sym = time_sig_sym_ids_from_string(muse::text_ops::number(n)); }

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
} // namespace mu::engraving

// --- src/engraving/dom/mmrest.h ---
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
struct MMRest final : Rest {
private:
    DECLARE_CLASSOF(ElementType::MMREST)

public:
    MMRest(DummyParentOr<Segment> s);
    MMRest(const MMRest &, bool link = false);

    EngravingItem *linked_clone_impl();

    bool should_show_number_by_default() const;
    bool show_number() const;

    PropertyValue property_default_impl(Pid) const;
    bool set_property_impl(Pid, const PropertyValue &);
    PropertyValue get_property_impl(Pid) const;

    RectF number_rect_impl() const;
    PointF number_pos() const;

    inline void set_number_offset(const Spatium y) { number_offset_ = y; }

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

        inline void set_number_sym(int n) { number_sym = time_sig_sym_ids_from_string(muse::text_ops::number(n)); }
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
} // namespace mu::engraving

// --- src/engraving/dom/noteline.h ---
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
struct NoteLine final : TextLineBase {
private:
    DECLARE_CLASSOF(ElementType::NOTELINE)

public:
    NoteLine(EngravingObject *parent);
    NoteLine(const NoteLine &);

    inline ~NoteLine() {}

    PropertyValue property_default_impl(Pid) const;
    PropertyValue get_property_impl(Pid) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);

    inline NoteLineEndPlacement line_end_placement() { return line_end_placement_; }

    inline void set_line_end_placement(NoteLineEndPlacement v) { line_end_placement_ = v; }

    void reset_impl();

    inline bool enforce_min_length() const { return line_end_placement_ != NoteLineEndPlacement::LEFT_EDGE; }

private:
    NoteLineEndPlacement line_end_placement_ = NoteLineEndPlacement::OFFSET_ENDS;
};

inline NoteLine *to_note_line(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_note_line());
    return static_cast<NoteLine *>(e);
}

inline const NoteLine *to_note_line(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_note_line());
    return static_cast<const NoteLine *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/ottava.h ---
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
struct OttavaE {
    int offset = 0;
    unsigned start = 0;
    unsigned end = 0;
};

enum class OttavaType : unsigned char { OTTAVA_8VA, OTTAVA_8VB, OTTAVA_15MA, OTTAVA_15MB, OTTAVA_22MA, OTTAVA_22MB };

struct OttavaDefault {
    OttavaType type = OttavaType::OTTAVA_8VA;
    int shift = 0;
    const char *name = nullptr;
};

// order is important, should be the same as OttavaType
inline constexpr OttavaDefault ottava_default[] = {
    {OttavaType::OTTAVA_8VA, 12, "8va"},    {OttavaType::OTTAVA_8VB, -12, "8vb"},  {OttavaType::OTTAVA_15MA, 24, "15ma"},
    {OttavaType::OTTAVA_15MB, -24, "15mb"}, {OttavaType::OTTAVA_22MA, 36, "22ma"}, {OttavaType::OTTAVA_22MB, -36, "22mb"},
};

struct Ottava final : TextLineBase {
private:
    DECLARE_CLASSOF(ElementType::OTTAVA)

public:
    Ottava(DummyParentOr<EngravingItem> parent);
    Ottava(const Ottava &);

    void set_ottava_type(OttavaType val);

    inline OttavaType ottava_type() const { return ottava_type_; }

    inline bool numbers_only() const { return numbers_only_; }

    void set_numbers_only(bool val);

    void set_placement(PlacementV);

    int pitch_shift() const;

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    static const char *ottava_type_name(OttavaType type);

    PointF line_pos_impl(Grip grip, System **system) const;

    void do_compute_end_element_impl();
    void change_property_impl(Pid id, const PropertyValue &, PropertyFlags ps);

private:
    friend struct PropertyDispatch;

    void update_styled_properties();
    Sid get_property_style_impl(Pid) const;

    OttavaType ottava_type_ = OttavaType::OTTAVA_8VA;
    bool numbers_only_ = false;
};

inline Ottava *to_ottava(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_ottava());
    return static_cast<Ottava *>(e);
}

inline const Ottava *to_ottava(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_ottava());
    return static_cast<const Ottava *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/palmmute.h ---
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
struct PalmMute final : ChordTextLineBase {
private:
    DECLARE_CLASSOF(ElementType::PALM_MUTE)

public:
    PalmMute(DummyParentOr<EngravingItem> parent);

    PropertyValue property_default_impl(Pid property_id) const;

    void set_channel();

protected:
    friend struct PalmMuteLine;
};

inline PalmMute *to_palm_mute(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_palm_mute());
    return static_cast<PalmMute *>(e);
}

inline const PalmMute *to_palm_mute(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_palm_mute());
    return static_cast<const PalmMute *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/partialtie.h ---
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
struct PartialTie : Tie {
private:
    DECLARE_CLASSOF(ElementType::PARTIAL_TIE);

    M_PROPERTY2(PartialSpannerDirection, partial_spanner_direction, set_partial_spanner_direction, PartialSpannerDirection::OUTGOING)

public:
    PartialTie(DummyParentOr<Note> parent);
    PartialTie(const PartialTie &);

    inline Note *parent_note() const { return parent() ? to_note(parent()) : nullptr; }

    inline bool is_outgoing() const { return partial_spanner_direction_value == PartialSpannerDirection::OUTGOING; }

    PropertyValue get_property_impl(Pid property_id) const;
    PropertyValue property_default_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);

    inline Note *note() const { return is_outgoing() ? start_note() : end_note(); }

    void set_start_note_impl(Note *note);
    void set_end_note_impl(Note *note);

    TieJumpPointList *tie_jump_points_impl();
    const TieJumpPointList *tie_jump_points_impl() const;
    bool all_jump_points_inactive_impl() const;

    Note *start_note_impl() const;
};

inline PartialTie *to_partial_tie(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_partial_tie());
    return static_cast<PartialTie *>(e);
}

inline const PartialTie *to_partial_tie(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_partial_tie());
    return static_cast<const PartialTie *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/playcounttext.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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
struct BarLine;

struct PlayCountText final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::PLAY_COUNT_TEXT)

public:
    inline Segment *segment() const { return to_segment(ownership_parent()); }

    BarLine *barline() const;

    inline loia::String play_count_custom_text() const { return play_count_custom_text_; }

    inline void set_play_count_custom_text(const loia::String &v) { play_count_custom_text_ = v; }

    inline void set_play_count_text_setting(const AutoCustomHide &v) { play_count_text_setting_ = v; }

    inline AutoCustomHide play_count_text_setting() const { return play_count_text_setting_; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid property_id) const;

private:
    friend struct Factory;
    PlayCountText(DummyParentOr<Segment> parent, TextStyleType tid = TextStyleType::REPEAT_PLAY_COUNT);

    AutoCustomHide play_count_text_setting_ = AutoCustomHide::AUTO;
    loia::String play_count_custom_text_ = "";
};

inline PlayCountText *to_play_count_text(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_play_count_text());
    return static_cast<PlayCountText *>(e);
}

inline const PlayCountText *to_play_count_text(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_play_count_text());
    return static_cast<const PlayCountText *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/staff.h ---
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
struct BracketItem;
struct Clef;
struct Factory;
struct InstrumentTemplate;
struct KeyList;
struct Note;
struct Part;
struct Score;
struct StaffType;
struct TimeSig;

///    Global staff data not directly related to drawing.

struct Staff final : EngravingItem {

public:
    ~Staff();

    inline void clear_dom_links_for_rollback() noexcept {
        part_ = {};
        timesigs_.clear();
        EngravingItem::clear_dom_links_for_rollback();
    }

    void init(const InstrumentTemplate *, const StaffType *staff_type, staff_idx_t template_staff_idx);
    void init_from_staff_type(const StaffType *staff_type);
    void init(const Staff *);

    const ID &id() const;
    void set_id(const ID &id);

    bool is_top() const;
    loia::String part_name() const;
    staff_idx_t rstaff() const;
    staff_idx_t idx() const;

    Part *part() const;

    inline PartId part_id() const noexcept { return part_; }

    void set_part(Part *p);

    Part *origin_part(const Fraction &tick) const;

    inline ClefList &clef_list() { return clefs_; }

    ClefTypeList clef_type(const Fraction &) const;
    ClefTypeList rendered_clef_type(const Fraction &) const;
    ClefType rendered_clef(const Fraction &) const;
    TimeSig *rendered_time_sig(const Fraction &) const;
    KeySigEvent rendered_key_sig_event(const Fraction &) const;

    inline Key rendered_key(const Fraction &tick) const { return rendered_key_sig_event(tick).key(); }

    Fraction rendered_time_stretch(const Fraction &) const;

    inline ClefTypeList default_clef_type() const { return default_clef_type_; }

    inline void set_default_clef_type(const ClefTypeList &l) { default_clef_type_ = l; }

    ClefType clef(const Fraction &) const;
    Fraction next_clef_tick(const Fraction &) const;
    Fraction current_clef_tick(const Fraction &) const;

    void set_clef(Clef *);
    void remove_clef(const Clef *);

    void add_time_sig(TimeSig *);
    void remove_time_sig(TimeSig *);
    void clear_time_sig();
    Fraction time_stretch(const Fraction &) const;
    TimeSig *time_sig(const Fraction &) const;
    TimeSig *next_time_sig(const Fraction &) const;
    Fraction current_time_sig_tick(const Fraction &) const;

    inline const loia::BTreeMap<int, TimeSigId> &time_sig_ids() const noexcept { return timesigs_; }

    const Groups &group(const Fraction &) const;

    Interval transpose(const Fraction &tick) const;

    inline KeyList *key_list() { return &keys_; }

    inline const KeyList *key_list() const { return &keys_; }

    inline Key key(const Fraction &tick) const { return key_sig_event(tick).key(); }

    inline Key concert_key(const Fraction &tick) const { return key_sig_event(tick).concert_key(); }

    KeySigEvent key_sig_event(const Fraction &) const;
    Fraction next_key_tick(const Fraction &) const;
    Fraction current_key_tick(const Fraction &) const;
    KeySigEvent prev_key(const Fraction &) const;
    void set_key(const Fraction &, KeySigEvent);
    void remove_key(const Fraction &);

    bool show() const;
    bool layout_show() const;
    bool stemless(const Fraction &) const;

    inline bool cutaway() const { return cutaway_; }

    inline void set_cutaway(bool val) { cutaway_ = val; }

    inline bool show_if_entire_system_empty() const { return show_if_entire_system_empty_; }

    inline void set_show_if_entire_system_empty(bool val) { show_if_entire_system_empty_ = val; }

    inline bool hide_system_bar_line() const { return hide_system_bar_line_; }

    inline void set_hide_system_bar_line(bool val) { hide_system_bar_line_ = val; }

    inline AutoOnOff hide_when_empty() const { return hide_when_empty_; }

    inline void set_hide_when_empty(AutoOnOff v) { hide_when_empty_ = v; }

    inline AutoOnOff merge_matching_rests() const { return merge_matching_rests_; }

    inline void set_merge_matching_rests(AutoOnOff val) { merge_matching_rests_ = val; }

    bool should_merge_matching_rests() const;

    inline bool bar_line_span() const { return bar_line_span_; }

    inline int bar_line_from() const { return bar_line_from_; }

    inline int bar_line_to() const { return bar_line_to_; }

    inline void set_bar_line_span(const bool val) { bar_line_span_ = val; }

    inline void set_bar_line_from(int val) { bar_line_from_ = val; }

    inline void set_bar_line_to(int val) { bar_line_to_ = val; }

    double staff_height() const;
    double staff_height(const Fraction &tick) const;

    int channel(const Fraction &, voice_idx_t voice) const;

    inline void clear_channel_list(voice_idx_t voice) { channel_list_[voice].clear(); }

    inline void insert_into_channel_list(voice_idx_t voice, const Fraction &tick, int channel_id) {
        channel_list_[voice].insert({tick.ticks(), channel_id});
    }

    SwingParameters swing(const Fraction &) const;

    inline void clear_swing_map() { swing_map_.clear(); }

    inline void insert_into_swing_map(const Fraction &tick, SwingParameters sp) { swing_map_.insert({tick.ticks(), sp}); }

    const CapoParams &capo(const Fraction &) const;
    void insert_capo_params(const Fraction &tick, const CapoParams &params, bool ignore_notation_update);
    void remove_capo_params(const Fraction &tick);

    //==== staff type helper function
    const StaffType *staff_type(const Fraction & = Fraction(0, 1)) const;
    const StaffType *const_staff_type(const Fraction &) const;
    const StaffType *staff_type_for_element(const EngravingItem *) const;
    bool is_staff_type_start_from(const Fraction & = Fraction(0, 1)) const;
    void move_staff_type(const Fraction &from, const Fraction &to);
    StaffType *staff_type(const Fraction &);
    StaffType *set_staff_type(const Fraction &, const StaffType &);
    void remove_staff_type(const Fraction &);
    void staff_type_list_changed(const Fraction &);

    loia::Pair<int, int> staff_type_range(const Fraction &) const;

    bool is_pitched_staff(const Fraction &) const;
    bool is_tab_staff(const Fraction &) const;
    bool is_drum_staff(const Fraction &) const;
    bool is_jianpu_staff(const Fraction &) const;

    int lines(const Fraction &) const;
    void set_lines(const Fraction &, int lines);
    double line_distance(const Fraction &) const;

    bool is_lines_invisible(const Fraction &) const;
    void set_is_lines_invisible(const Fraction &, bool val);

    void set_slash_style(const Fraction &, bool val);
    int middle_line(const Fraction &) const;
    int bottom_line(const Fraction &) const;

    double staff_mag(const Fraction &) const;
    double staff_mag(const EngravingItem *element) const;
    double spatium(const Fraction &) const;
    double spatium(const EngravingItem *) const;
    //===========

    int pitch_offset(const Fraction &tick) const;
    void update_ottava();

    loia::Vec<Staff *> staff_list() const;
    Staff *primary_staff() const;
    bool is_primary_staff() const;

    inline Spatium user_dist() const { return user_dist_; }

    inline void set_user_dist(Spatium val) { user_dist_ = val; }

    void set_local_spatium(double old_val, double new_val, Fraction tick);
    bool gen_key_sig();
    bool show_ledger_lines(const Fraction &) const;

    using EngravingItem::color;
    using EngravingItem::set_color;
    Color color(const Fraction &) const;
    void set_color(const Fraction &, const Color &val);
    void insert_time(const Fraction &, const Fraction &len);

    PropertyValue get_property_impl(Pid) const;
    bool set_property_impl(Pid, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    bool playback_voice(int voice) const;
    void set_playback_voice(int voice, bool val);

    const loia::Array<bool, voices> &visibility_voices() const;
    bool is_voice_visible(voice_idx_t voice) const;
    bool can_disable_voice() const;

    bool reflect_transposition_in_linked_tab() const;
    void set_reflect_transposition_in_linked_tab(bool reflect);

#ifndef NDEBUG
    void dump_clefs(const char *title) const;
    void dump_keys(const char *title) const;
    void dump_time_sigs(const char *) const;
#else
    inline void dump_clefs(const char *) const {}

    inline void dump_keys(const char *) const {}

    inline void dump_time_sigs(const char *) const {}
#endif

    using EngravingItem::trigger_layout;
    void trigger_layout_impl() const;
    void trigger_layout(const Fraction &tick);

    Staff *find_linked_in_score_impl(const Score *score) const;

    inline Staff *find_linked_in_score(const Score *score) const { return find_linked_in_score_impl(score); }

    track_idx_t get_linked_track_in_staff(const Staff *linked_staff, const track_idx_t strack) const;
    bool track_has_links_in_voice_zero(track_idx_t track);

    bool should_show_measure_numbers() const;

    bool is_last_of_score() const;
    bool is_system_object_staff() const;
    bool has_system_objects_below_bottom_staff() const;

    loia::String individual_staff_name_long(const Fraction &tick) const;
    loia::String individual_staff_name_short(const Fraction &tick) const;

private:

    friend struct CheckpointAccess;
    friend struct CloneDispatch;
    friend struct Factory;
    Staff(Part *parent);
    Staff(const Staff &staff);

    double staff_mag(const StaffType *) const;

    friend struct Excerpt;
    void set_voice_visible(voice_idx_t voice, bool visible);
    void update_visibility_voices(const Staff *master_staff, const TracksMap &tracks);

    ID id_ = ::mu::engraving::invalid_id;
    PartId part_{};

    ClefList clefs_;
    ClefTypeList default_clef_type_;

    KeyList keys_;
    loia::BTreeMap<int, TimeSigId> timesigs_;

    bool bar_line_span_ = false; // true - span barline to next staff
    int bar_line_from_ = 0;      // line of start staff to draw the barline from (0 = staff top line, ...)
    int bar_line_to_ = 0;        // line of end staff to draw the bar line to (0= staff bottom line, ...)

    bool cutaway_ = false;
    bool show_if_entire_system_empty_ = false;         // show this staff if system is empty and hideEmptyStaves is true
    bool hide_system_bar_line_ = false;                // no system barline if not preceded by staff with barline
    AutoOnOff merge_matching_rests_ = AutoOnOff::AUTO; // merge matching rests in multiple voices
    AutoOnOff hide_when_empty_ = AutoOnOff::AUTO;      // hide empty staves

    Color color_;
    Spatium user_dist_{0.0_sp}; ///< user edited extra distance

    StaffTypeList staff_type_list_;

    loia::BTreeMap<int, int> channel_list_[::mu::engraving::voices];
    loia::BTreeMap<int, SwingParameters> swing_map_;
    loia::BTreeMap<int, CapoParams> capo_map_;
    loia::BTreeMap<int, int> pitch_offset_map_;
    bool playback_voice_[::mu::engraving::voices]{true, true, true, true};
    loia::Array<bool, ::mu::engraving::voices> visibility_voices_{true, true, true, true};

    bool reflect_transposition_in_linked_tab_ = true;

    AutoOnOff show_measure_numbers_ = AutoOnOff::AUTO;
};

inline Staff *to_staff(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_staff());
    return static_cast<Staff *>(e);
}

inline const Staff *to_staff(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_staff());
    return static_cast<const Staff *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/stafftext.h ---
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
struct StaffText final : StaffTextBase {
private:
    DECLARE_CLASSOF(ElementType::STAFF_TEXT)

public:
    StaffText(DummyParentOr<Segment> parent, TextStyleType = TextStyleType::STAFF);
    StaffText(const StaffText &);
    ~StaffText();

    inline void clear_dom_links_for_rollback() noexcept {
        sound_flag_ = {};
        EngravingItem::clear_dom_links_for_rollback();
    }

    EngravingItem *linked_clone_impl();

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);

    void set_track_impl(track_idx_t idx);

    bool has_sound_flag() const;
    SoundFlag *sound_flag() const;

    inline SoundFlagId sound_flag_id() const noexcept { return sound_flag_; }

    void set_sound_flag(SoundFlag *flag);

private:
    friend struct PropertyDispatch;
    PropertyValue property_default_impl(Pid id) const;

    SoundFlagId sound_flag_{};
};

inline StaffText *to_staff_text(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_staff_text());
    return static_cast<StaffText *>(e);
}

inline const StaffText *to_staff_text(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_staff_text());
    return static_cast<const StaffText *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/timesig.h ---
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

// --- src/engraving/dom/tremolotwochord.h ---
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

struct TremoloTwoChord final : BeamBase {
private:
    DECLARE_CLASSOF(ElementType::TREMOLO_TWOCHORD)

public:
    AuthoredOverrideTable authored_overrides;

    TremoloTwoChord &operator=(const TremoloTwoChord &) = delete;

    ~TremoloTwoChord();

    inline void clear_dom_links_for_rollback() noexcept {
        chord1_ = {};
        chord2_ = {};
        EngravingItem::clear_dom_links_for_rollback();
    }

    inline Chord *chord() const { return to_chord(ownership_parent()); }

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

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

    void trigger_layout_impl() const;

    inline TremoloStyle tremolo_style() const { return style_; }

    inline void set_tremolo_style(TremoloStyle v) { style_ = v; }

    void set_direction_impl(DirectionV v);

    void set_beam_fragment(const BeamFragment &bf);

    inline const BeamFragment &beam_fragment() const { return ldata()->beam_fragment; }

    inline BeamFragment &beam_fragment() { return mutldata()->beam_fragment; }

    inline bool play_tremolo() const { return play_tremolo_; }

    inline void set_play_tremolo(bool v) { play_tremolo_ = v; }

    bool custom_style_applicable() const;

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid property_id) const;

    struct LayoutData : BeamBase::LayoutData {
        BeamFragment beam_fragment{};
    };
    DECLARE_LAYOUTDATA_METHODS(TremoloTwoChord)

    void clear_beam_segments_impl();

    int max_cr_move_impl() const;
    int min_cr_move_impl() const;

    //! NOTE for palettes
    muse::draw::PainterPath base_path(double stretch = 0) const;

    inline const muse::draw::PainterPath &path() const { return path_; }

    inline void set_path(const muse::draw::PainterPath &p) { path_ = p; }

    void compute_shape();
    //! -----------------

private:
    friend struct CheckpointAccess;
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
} // namespace mu::engraving
