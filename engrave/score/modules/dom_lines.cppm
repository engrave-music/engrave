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

export module engrave.score.dom:lines;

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

export namespace engrave::score {

struct TextLineBaseSegmentData : LineSegmentDataBase {
    loia::Optional<ValueTextData> begin_text;
    loia::Optional<ValueTextData> end_text;
    loia::Array<PointF, 6> points{};
    PolygonF joined_hairpin;
    PolygonF begin_arrow;
    PolygonF end_arrow;
    int npoints = 0;
    double line_length = 0.0;
    bool two_lines = false;
    bool draw_circled_tip = false;
    PointF circled_tip;
    double circled_tip_radius = 0.0;
    SnapNode snapped_before;
    SnapNode snapped_after;
};

struct TextLineBase : SLine {
private:

    M_PROPERTY(bool, line_visible, set_line_visible)
    M_PROPERTY2(HookType, begin_hook_type, set_begin_hook_type, HookType::NONE)
    M_PROPERTY2(HookType, end_hook_type, set_end_hook_type, HookType::NONE)
    M_PROPERTY(Spatium, begin_hook_height, set_begin_hook_height)
    M_PROPERTY(Spatium, end_hook_height, set_end_hook_height)
    M_PROPERTY(Spatium, begin_line_arrow_height, set_begin_line_arrow_height)
    M_PROPERTY(Spatium, begin_line_arrow_width, set_begin_line_arrow_width)
    M_PROPERTY(Spatium, begin_filled_arrow_height, set_begin_filled_arrow_height)
    M_PROPERTY(Spatium, begin_filled_arrow_width, set_begin_filled_arrow_width)
    M_PROPERTY(Spatium, end_line_arrow_height, set_end_line_arrow_height)
    M_PROPERTY(Spatium, end_line_arrow_width, set_end_line_arrow_width)
    M_PROPERTY(Spatium, end_filled_arrow_height, set_end_filled_arrow_height)
    M_PROPERTY(Spatium, end_filled_arrow_width, set_end_filled_arrow_width)
    M_PROPERTY(Spatium, gap_between_text_and_line, set_gap_between_text_and_line)

    M_PROPERTY2(TextPlace, begin_text_place, set_begin_text_place, TextPlace::AUTO)
    StyledText begin_text_value;
public:
    inline const StyledText &begin_content() const { return begin_text_value; }

    inline loia::String begin_text() const { return serialize_rich_text_xml(begin_text_value); }

    inline void set_begin_text(const loia::String &val) {
        before_write();
        begin_text_value = parse_rich_text_xml(val.view());
    }
private:
    M_PROPERTY(Align, begin_text_align, set_begin_text_align)
    M_PROPERTY(AlignH, begin_text_position, set_begin_text_position)
    M_PROPERTY(loia::String, begin_font_family, set_begin_font_family)
    M_PROPERTY(double, begin_font_size, set_begin_font_size)
    M_PROPERTY(FontStyle, begin_font_style, set_begin_font_style)
    M_PROPERTY2(double, begin_text_musical_symbols_scale, set_begin_text_musical_symbols_scale, 1.0)
    M_PROPERTY2(double, begin_text_music_symbols_size, set_begin_text_music_symbols_size, 12.0)
    M_PROPERTY(PointF, begin_text_offset, set_begin_text_offset)

    M_PROPERTY2(TextPlace, continue_text_place, set_continue_text_place, TextPlace::AUTO)
    M_PROPERTY2(double, continue_text_musical_symbols_scale, set_continue_text_musical_symbols_scale, 1.0)
    M_PROPERTY2(double, continue_text_music_symbols_size, set_continue_text_music_symbols_size, 12.0)
    StyledText continue_text_value;
public:
    inline const StyledText &continue_content() const { return continue_text_value; }

    inline loia::String continue_text() const { return serialize_rich_text_xml(continue_text_value); }

    inline void set_continue_text(const loia::String &val) {
        before_write();
        continue_text_value = parse_rich_text_xml(val.view());
    }
private:
    M_PROPERTY(Align, continue_text_align, set_continue_text_align)
    M_PROPERTY(AlignH, continue_text_position, set_continue_text_position)
    M_PROPERTY(loia::String, continue_font_family, set_continue_font_family)
    M_PROPERTY(double, continue_font_size, set_continue_font_size)
    M_PROPERTY(FontStyle, continue_font_style, set_continue_font_style)
    M_PROPERTY(PointF, continue_text_offset, set_continue_text_offset)

    M_PROPERTY2(TextPlace, end_text_place, set_end_text_place, TextPlace::AUTO)
    M_PROPERTY2(double, end_text_musical_symbols_scale, set_end_text_musical_symbols_scale, 1.0)
    M_PROPERTY2(double, end_text_music_symbols_size, set_end_text_music_symbols_size, 12.0)
    StyledText end_text_value;
public:
    inline const StyledText &end_content() const { return end_text_value; }

    inline loia::String end_text() const { return serialize_rich_text_xml(end_text_value); }

    inline void set_end_text(const loia::String &val) {
        before_write();
        end_text_value = parse_rich_text_xml(val.view());
    }
private:
    M_PROPERTY(Align, end_text_align, set_end_text_align)
    M_PROPERTY(AlignH, end_text_position, set_end_text_position)
    M_PROPERTY(loia::String, end_font_family, set_end_font_family)
    M_PROPERTY(double, end_font_size, set_end_font_size)
    M_PROPERTY(FontStyle, end_font_style, set_end_font_style)
    M_PROPERTY(PointF, end_text_offset, set_end_text_offset)
    M_PROPERTY(bool, text_size_spatium_dependent, set_text_size_spatium_dependent)

public:
    struct LayoutData : public SLine::LayoutData {
        loia::Vec<TextLineBaseSegmentData> segments;

        LayoutData() noexcept = default;
        LayoutData(LayoutData &&) noexcept = default;
        LayoutData &operator=(LayoutData &&) noexcept = default;
        ~LayoutData() noexcept;
    };
    DECLARE_LAYOUTDATA_METHODS(TextLineBase)

    TextLineBase(const ElementType &type, EngravingObject *parent, ElementFlags = ElementFlag::NOTHING);

    const loia::Vec<TextLineBaseSegmentData> &text_line_segments() const;
    TextLineBaseSegmentData *text_line_segment_at(loia::usize idx);
    const TextLineBaseSegmentData *text_line_segment_at(loia::usize idx) const;
    TextLineBaseSegmentData *front_text_line_segment();
    const TextLineBaseSegmentData *front_text_line_segment() const;
    TextLineBaseSegmentData *back_text_line_segment();
    const TextLineBaseSegmentData *back_text_line_segment() const;

    static RectF bounding_box_of_line(const PointF &p1, const PointF &p2, double lw2, bool is_dotted_line);

    void spatium_changed_impl(double /*oldValue*/, double /*newValue*/);

    PropertyValue get_property_impl(Pid id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;
    PropertyFlags property_flags_impl(Pid) const;
    void set_property_flags_impl(Pid, PropertyFlags);

    static const loia::Array<Pid, 45> &text_line_base_property_ids();

    void reset_impl();
};

inline TextLineBase *to_text_line_base(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_text_line_base());
    return static_cast<TextLineBase *>(e);
}

inline const TextLineBase *to_text_line_base(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_text_line_base());
    return static_cast<const TextLineBase *>(e);
}

inline bool is_system_text_line(const EngravingItem *element) { return element && element->is_text_line_base() && element->system_flag(); }
} // namespace engrave::score

export namespace engrave::score {
//---------------------------------------------------------
//   @@ ChordTextLineBase
//---------------------------------------------------------

struct ChordTextLineBase : TextLineBase {
public:
    ChordTextLineBase(const ElementType &type, EngravingObject *parent, ElementFlags = ElementFlag::NOTHING);

    void do_compute_end_element_impl();
};
} // namespace engrave::score

export namespace engrave::score {

struct TextLine final : TextLineBase {
    friend struct TxTraits<TextLine>;
private:
    TextLine(TextLine &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::TEXTLINE)

public:
    TextLine(DummyParentOr<EngravingItem> parent, bool system = false);
    TextLine(const TextLine &);

    inline ~TextLine() {}

    void change_property_impl(Pid id, const PropertyValue &, PropertyFlags ps);

    void init_style();

    static const ElementStyle &style_for_system(bool system);

    PropertyValue property_default_impl(Pid) const;
    bool set_property_impl(Pid id, const PropertyValue &);
    PropertyValue get_property_impl(Pid id) const;
};

inline TextLine *to_text_line(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_text_line());
    return static_cast<TextLine *>(e);
}

inline const TextLine *to_text_line(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_text_line());
    return static_cast<const TextLine *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

enum struct HairpinType : signed char { INVALID = -1, CRESC_HAIRPIN, DIM_HAIRPIN, CRESC_LINE, DIM_LINE };

struct Hairpin final : TextLineBase {
private:
    DECLARE_CLASSOF(ElementType::HAIRPIN)

public:
    Hairpin(DummyParentOr<EngravingItem> parent);

    struct LayoutData : TextLineBase::LayoutData {
        loia::Optional<PlacementV> voice_placement;
    };
    DECLARE_LAYOUTDATA_METHODS(Hairpin)

    inline PlacementV placement_impl() const {
        const auto *ld = ldata();
        return is_layout_data_current() && ld->voice_placement ? *ld->voice_placement : directed_placement();
    }

    DynamicType dynamic_type_from() const;
    DynamicType dynamic_type_to() const;
    // Source endpoint matching, shared by automation and visual snapping.
    TextBase *find_start_dynamic_or_expression(PlacementV placement, bool ignore_invisible = true) const;
    TextBase *find_end_dynamic_or_expression(PlacementV placement, bool ignore_invisible, bool require_playable) const;
    SnapNode find_element_to_snap_before(PlacementV seg_placement, bool ignore_invisible = true) const;
    SnapNode find_element_to_snap_after(PlacementV seg_placement, bool ignore_invisible = true, bool require_playable = false) const;

    const Dynamic *dynamic_snapped_before() const;
    const Dynamic *dynamic_snapped_after() const;

    inline HairpinType hairpin_type() const { return hairpin_type_; }

    void set_hairpin_type(HairpinType val);

    inline bool hairpin_circled_tip() const { return hairpin_circled_tip_; }

    inline void set_hairpin_circled_tip(bool val) {
        before_write();
        hairpin_circled_tip_ = val;
    }

    inline int velo_change() const { return velo_change_; }

    inline void set_velo_change(int v) {
        before_write();
        velo_change_ = v;
    }

    inline Spatium hairpin_height() const { return hairpin_height_; }

    inline void set_hairpin_height(Spatium val) {
        before_write();
        hairpin_height_ = val;
    }

    inline Spatium hairpin_cont_height() const { return hairpin_cont_height_; }

    inline void set_hairpin_cont_height(Spatium val) {
        before_write();
        hairpin_cont_height_ = val;
    }

    inline bool single_note_dynamics() const { return single_note_dynamics_; }

    inline void set_single_note_dynamics(bool val) {
        before_write();
        single_note_dynamics_ = val;
    }

    inline ChangeMethod velo_change_method() const { return velo_change_method_; }

    inline void set_velo_change_method(ChangeMethod val) {
        before_write();
        velo_change_method_ = val;
    }

    inline bool is_crescendo() const { return hairpin_type_ == HairpinType::CRESC_HAIRPIN || hairpin_type_ == HairpinType::CRESC_LINE; }

    inline bool is_decrescendo() const { return hairpin_type_ == HairpinType::DIM_HAIRPIN || hairpin_type_ == HairpinType::DIM_LINE; }

    PropertyValue get_property_impl(Pid id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;

    inline bool is_line_type() const { return hairpin_type_ == HairpinType::CRESC_LINE || hairpin_type_ == HairpinType::DIM_LINE; }

    PointF line_pos_impl(Grip grip, System **system) const;

    void reset_impl();

    inline void set_voice_assignment(VoiceAssignment v) {
        before_write();
        voice_assignment_ = v;
    }

    inline VoiceAssignment voice_assignment() const { return voice_assignment_; }

    inline void set_direction(DirectionV v) {
        before_write();
        direction_ = v;
    }

    inline DirectionV direction() const { return direction_; }

    inline void set_center_between_staves(AutoOnOff v) {
        before_write();
        center_between_staves_ = v;
    }

    inline AutoOnOff center_between_staves() const { return center_between_staves_; }

    inline bool snap_to_item_before() const { return snap_to_item_before_; }

    inline void set_snap_to_item_before(bool v) {
        before_write();
        snap_to_item_before_ = v;
    }

    inline bool snap_to_item_after() const { return snap_to_item_after_; }

    inline void set_snap_to_item_after(bool v) {
        before_write();
        snap_to_item_after_ = v;
    }

private:
    friend struct PropertyDispatch;

    Sid get_property_style_impl(Pid) const;

    HairpinType hairpin_type_ = HairpinType::INVALID;
    int velo_change_ = 0;
    bool hairpin_circled_tip_ = false;
    bool single_note_dynamics_ = false;
    ChangeMethod velo_change_method_ = ChangeMethod::NORMAL;

    Spatium hairpin_height_;
    Spatium hairpin_cont_height_;

    VoiceAssignment voice_assignment_ = VoiceAssignment::ALL_VOICE_IN_INSTRUMENT;
    DirectionV direction_ = DirectionV::AUTO;
    AutoOnOff center_between_staves_ = AutoOnOff::AUTO;

    bool snap_to_item_before_ = true;
    bool snap_to_item_after_ = true;
};

inline Hairpin *to_hairpin(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_hairpin());
    return static_cast<Hairpin *>(e);
}

inline const Hairpin *to_hairpin(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_hairpin());
    return static_cast<const Hairpin *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

struct Volta final : TextLineBase {
private:
    DECLARE_CLASSOF(ElementType::VOLTA)

public:
    enum struct Type : char { OPEN, CLOSED };

    Volta(DummyParentOr<EngravingItem> parent);

    void set_channel();

    inline const loia::Vec<int> &endings() const { return endings_; }

    void set_endings(const loia::Vec<int> &l);
    void set_text(const loia::String &s);
    loia::String text() const;

    bool has_ending(int repeat) const;
    int first_ending() const;
    int last_ending() const;
    void set_volta_type(Volta::Type); // deprecated
    Type volta_type() const;          // deprecated

    inline bool is_first_volta() const { return endings_.size() == 1 && has_ending(1); }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    PointF line_pos_impl(Grip grip, System **system) const;

private:
    loia::Vec<int> endings_;
};

inline Volta *to_volta(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_volta());
    return static_cast<Volta *>(e);
}

inline const Volta *to_volta(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_volta());
    return static_cast<const Volta *>(e);
}
} // namespace engrave::score

export namespace engrave::score {
struct OttavaE {
    int offset = 0;
    unsigned start = 0;
    unsigned end = 0;
};

enum struct OttavaType : unsigned char { OTTAVA_8VA, OTTAVA_8VB, OTTAVA_15MA, OTTAVA_15MB, OTTAVA_22MA, OTTAVA_22MB };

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
    friend struct TxTraits<Ottava>;
private:
    Ottava(Ottava &&) noexcept = default;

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
} // namespace engrave::score

export namespace engrave::score {
struct Pedal final : TextLineBase {
private:
    DECLARE_CLASSOF(ElementType::PEDAL)

    friend struct PropertyDispatch;

    Sid get_property_style_impl(Pid) const;

public:
    static const loia::String pedal_symbol;
    static const loia::String star_symbol;

    Pedal(DummyParentOr<EngravingItem> parent);

    PointF line_pos_impl(Grip, System **) const;
    PropertyValue property_default_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);

    Pedal *find_next_in_staff() const;
    bool connect45_hook_to_next() const;

    friend struct PedalLine;
};

inline Pedal *to_pedal(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_pedal());
    return static_cast<Pedal *>(e);
}

inline const Pedal *to_pedal(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_pedal());
    return static_cast<const Pedal *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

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

    inline void set_snap_to_item_after(bool v) {
        before_write();
        snap_to_item_after_ = v;
    }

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
} // namespace engrave::score

export namespace engrave::score {

struct Trill final : SLine {
    friend struct TxTraits<Trill>;
private:
    Trill(Trill &&) noexcept = default;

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

    inline void set_ornament_style(OrnamentStyle val) {
        before_write();
        ornament_style_ = val;
    }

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
} // namespace engrave::score

export namespace engrave::score {
struct Vibrato final : SLine {
    Vibrato(const Vibrato &) = default;

    friend struct TxTraits<Vibrato>;
private:
    Vibrato(Vibrato &&) noexcept = default;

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

    inline void set_vibrato_type(VibratoType tt) {
        before_write();
        vibrato_type_ = tt;
    }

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
} // namespace engrave::score

export namespace engrave::score {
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
} // namespace engrave::score

export namespace engrave::score {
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
} // namespace engrave::score

export namespace engrave::score {
struct PickScrape final : ChordTextLineBase {
private:
    DECLARE_CLASSOF(ElementType::PICK_SCRAPE)

public:
    PickScrape(DummyParentOr<EngravingItem> parent);

    PropertyValue property_default_impl(Pid property_id) const;
    Sid get_property_style_impl(Pid) const;
};

inline PickScrape *to_pick_scrape(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_pick_scrape());
    return static_cast<PickScrape *>(e);
}

inline const PickScrape *to_pick_scrape(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_pick_scrape());
    return static_cast<const PickScrape *>(e);
}
} // namespace engrave::score

export namespace engrave::score {
struct Rasgueado final : ChordTextLineBase {
private:
    DECLARE_CLASSOF(ElementType::RASGUEADO)

public:
    Rasgueado(DummyParentOr<EngravingItem> parent);

    PropertyValue property_default_impl(Pid property_id) const;
    Sid get_property_style_impl(Pid) const;
};

inline Rasgueado *to_rasgueado(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_rasgueado());
    return static_cast<Rasgueado *>(e);
}

inline const Rasgueado *to_rasgueado(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_rasgueado());
    return static_cast<const Rasgueado *>(e);
}
} // namespace engrave::score

export namespace engrave::score {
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
} // namespace engrave::score

export namespace engrave::score {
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
} // namespace engrave::score

export namespace engrave::score {
struct NoteLine final : TextLineBase {
    friend struct TxTraits<NoteLine>;
private:
    NoteLine(NoteLine &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::NOTELINE)

public:
    NoteLine(EngravingObject *parent);
    NoteLine(const NoteLine &);

    inline ~NoteLine() {}

    PropertyValue property_default_impl(Pid) const;
    PropertyValue get_property_impl(Pid) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);

    inline NoteLineEndPlacement line_end_placement() { return line_end_placement_; }

    inline void set_line_end_placement(NoteLineEndPlacement v) {
        before_write();
        line_end_placement_ = v;
    }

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
} // namespace engrave::score
